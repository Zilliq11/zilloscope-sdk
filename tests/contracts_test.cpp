// The core's contracts read from shared vector files, built natively (tools/run_tests.py) and to WebAssembly (run
// by Node there): the device's compiler and Emscripten's must give the same results.
//   tests/format/vectors.txt   the text of a value by a format (components/zilloscope/value_format.h)
//   tests/glyphs/vectors.txt   the glyphs a UTF-8 text is drawn with (components/zilloscope_gfx/canvas.h)
//   tests/icon-drawing/vectors.txt   an icon drawn at a time (components/zilloscope_gfx/icon.h)
//   tests/input-history/vectors.txt  the history of Home Assistant values (components/zilloscope/inputs.h)
//   tests/transitions/vectors.txt    a transition from one picture to the next (components/zilloscope_gfx/transition.h)
//   tests/image-decoding/vectors.txt  a PNG or a GIF decoded (components/zilloscope_gfx/image_decoder.h)
//   tests/image-decoding/icons.txt    an icon read from an image (components/zilloscope_gfx/remote_icon.h)
//   tests/media-position/vectors.txt  a media player's position (components/zilloscope_mode_media/media_position.h)
//   tests/flights/vectors.txt         the flights contract (components/zilloscope_mode_flights/flights_contract.h)
//
//   zs_contracts_test <tests folder>
#include <cstdio>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "../components/zilloscope/value_format.h"
#include "../components/zilloscope_fonts/fonts.h"
#include "../components/zilloscope_gfx/angle.h"
#include "../components/zilloscope_gfx/canvas.h"
#include "../components/zilloscope_gfx/icon.h"
#include "../components/zilloscope_gfx/image_decoder.h"
#include "../components/zilloscope_gfx/remote_icon.h"
#include "../components/zilloscope_gfx/transition.h"
#include "../components/zilloscope/inputs.h"
#include "../components/zilloscope_mode_media/media_position.h"
#include "../components/zilloscope_mode_flights/flights_contract.h"
#include "../sim/arguments.h"

using namespace zilloscope;

namespace {

int g_failures = 0;
int g_checked = 0;

void fail(const std::string &where, const std::string &what) {
  std::printf("FAIL %s: %s\n", where.c_str(), what.c_str());
  g_failures++;
}

// The fields of a vector line, split on the bars that are not escaped (escapes kept for unescape).
std::vector<std::string> fields(const std::string &line) {
  std::vector<std::string> out(1);
  for (size_t i = 0; i < line.size(); i++) {
    if (line[i] == '\\' && i + 1 < line.size()) {
      out.back() += line.substr(i, 2);
      i++;
    } else if (line[i] == '|') {
      out.emplace_back();
    } else {
      out.back() += line[i];
    }
  }
  for (std::string &field : out) {
    const size_t begin = field.find_first_not_of(' '), end = field.find_last_not_of(' ');
    field = begin == std::string::npos ? std::string() : field.substr(begin, end - begin + 1);
  }
  return out;
}

// \s a space, \_ the narrow no-break space, \xHH a byte, \| a bar, \\ a backslash.
std::string unescape(const std::string &text) {
  std::string out;
  for (size_t i = 0; i < text.size(); i++) {
    if (text[i] != '\\' || i + 1 >= text.size()) {
      out += text[i];
      continue;
    }
    const char c = text[++i];
    if (c == 'x' && i + 2 < text.size()) {
      out += char(std::stoi(text.substr(i + 1, 2), nullptr, 16));
      i += 2;
    } else {
      out += c == 's' ? std::string(" ") : c == '_' ? std::string(kNarrowSpace) : std::string(1, c);
    }
  }
  return out;
}

bool read_format(const std::string &options, ValueFormat &format, uint64_t &now_ms, std::string &error) {
  std::istringstream words(options);
  std::string word;
  while (words >> word) {
    if (word == "-")
      continue;
    const size_t equal = word.find('=');
    const std::string key = word.substr(0, equal);
    const std::string value = equal == std::string::npos ? std::string() : unescape(word.substr(equal + 1));
    if (key == "locale" && (value == "en" || value == "fr")) {
      format.locale = value == "fr" ? Locale::FR : Locale::EN;
    } else if (key == "decimals") {
      format.decimals = std::stoi(value);
    } else if (key == "scale") {
      if (!parse_decimal(value, format.scale))
        return error = "scale: " + value, false;
    } else if (key == "compact") {
      format.compact = true;
    } else if (key == "thousands") {
      format.thousands = true;
    } else if (key == "duration" && (value == "units" || value == "clock")) {
      format.duration = value == "units" ? DurationStyle::UNITS : DurationStyle::CLOCK;
    } else if (key == "countdown") {
      format.countdown = true;
    } else if (key == "now") {
      now_ms = std::stoull(value);
    } else if (key == "prefix") {
      format.prefix = value;
    } else if (key == "suffix") {
      format.suffix = value;
    } else if (key == "states") {
      std::istringstream pairs(value);
      std::string pair;
      while (std::getline(pairs, pair, ',')) {
        const size_t colon = pair.find(':');
        if (colon == std::string::npos)
          return error = "states: " + pair, false;
        format.states.push_back({pair.substr(0, colon), pair.substr(colon + 1)});
      }
    } else {
      return error = "unknown option " + word, false;
    }
  }
  return true;
}

void format_vectors(const std::string &file) {
  std::ifstream in(file);
  if (!in) {
    fail(file, "cannot be read");
    return;
  }
  std::string line;
  int number = 0, count = 0;
  while (std::getline(in, line)) {
    number++;
    if (line.empty() || line[0] == '#')
      continue;
    const std::string where = file + ":" + std::to_string(number);
    const std::vector<std::string> parts = fields(line);
    if (parts.size() != 3) {
      fail(where, "not <options> | <state> | <expected>");
      continue;
    }
    ValueFormat format;
    uint64_t now_ms = 0;
    std::string error;
    if (!read_format(parts[0], format, now_ms, error)) {
      fail(where, error);
      continue;
    }
    const std::string state = unescape(parts[1]), expected = unescape(parts[2]);
    const std::string got = format_value(state, format, now_ms);
    if (got != expected)
      fail(where, "\"" + state + "\" gives \"" + got + "\", expected \"" + expected + "\"");
    count++;
  }
  g_checked += count;
  std::printf("format: %d vector(s)\n", count);
}

const Font *font_named(const std::string &name) {
  if (name == "HUD_5")
    return &fonts::HUD_5;
  if (name == "PIXELMIX_8")
    return &fonts::PIXELMIX_8;
  if (name == "PRESS_START_8")
    return &fonts::PRESS_START_8;
  return nullptr;
}

// The glyphs written in a vector: ASCII stand-ins, \_ a half space, \d the degree slot, \s a space.
std::vector<TextGlyph> expected_glyphs(const Font &font, const std::string &text) {
  std::vector<TextGlyph> out;
  for (size_t i = 0; i < text.size(); i++) {
    uint8_t code = uint8_t(text[i]);
    bool half = false;
    if (code == '\\' && i + 1 < text.size()) {
      const char c = text[++i];
      code = c == 'd' ? kDegreeSlot : (c == 's' || c == '_') ? ' ' : uint8_t(c);
      half = c == '_';
    }
    const uint8_t advance = font.glyphs[code - font.first].advance;
    out.push_back({code, uint8_t(half ? (advance + 1) / 2 : advance)});
  }
  return out;
}

std::string shown(const std::vector<TextGlyph> &glyphs) {
  std::string out;
  for (const TextGlyph &g : glyphs)
    out += (g.code == kDegreeSlot ? std::string("\\d") : std::string(1, char(g.code))) + "/" +
           std::to_string(g.advance) + " ";
  return out;
}

void glyph_vectors(const std::string &file) {
  std::ifstream in(file);
  if (!in) {
    fail(file, "cannot be read");
    return;
  }
  std::string line;
  int number = 0, count = 0;
  while (std::getline(in, line)) {
    number++;
    if (line.empty() || line[0] == '#')
      continue;
    const std::string where = file + ":" + std::to_string(number);
    const std::vector<std::string> parts = fields(line);
    const Font *font = parts.size() == 3 ? font_named(parts[0]) : nullptr;
    if (font == nullptr) {
      fail(where, "not <font> | <text> | <glyphs>, with a known font");
      continue;
    }
    const std::string text = unescape(parts[1]);
    const std::vector<TextGlyph> got = text_glyphs(*font, text.c_str());
    const std::vector<TextGlyph> expected = expected_glyphs(*font, parts[2]);
    bool same = got.size() == expected.size();
    for (size_t i = 0; same && i < got.size(); i++)
      same = got[i].code == expected[i].code && got[i].advance == expected[i].advance;
    if (!same)
      fail(where, "gives " + shown(got) + "expected " + shown(expected));
    count++;
  }
  g_checked += count;
  std::printf("glyphs: %d vector(s)\n", count);
}

uint32_t crc32(const uint8_t *data, size_t length) {
  uint32_t crc = 0xFFFFFFFF;
  for (size_t i = 0; i < length; i++) {
    crc ^= data[i];
    for (int k = 0; k < 8; k++)
      crc = (crc >> 1) ^ (0xEDB88320 & (0 - (crc & 1)));
  }
  return ~crc;
}

// An icon written in a vector file, its arrays packed as components/zilloscope/icons.py packs them.
struct TestIcon {
  std::string name;
  std::vector<uint16_t> palette;
  std::vector<IconFrame> frames;
  std::vector<uint8_t> pixels;
  Icon icon{};

  void finish(int width, int height, int bits) {
    icon = {name.c_str(), uint16_t(width), uint16_t(height), uint8_t(bits), uint8_t(palette.size()),
            palette.data(), uint16_t(frames.size()), frames.data(), pixels.data()};
  }
};

void icon_vectors(const std::string &file) {
  std::ifstream in(file);
  if (!in) {
    fail(file, "cannot be read");
    return;
  }
  std::vector<std::unique_ptr<TestIcon>> icons;
  int width = 0, height = 0, bits = 4;
  std::string line;
  int number = 0, count = 0;
  while (std::getline(in, line)) {
    number++;
    if (line.empty() || line[0] == '#')
      continue;
    const std::string where = file + ":" + std::to_string(number);
    std::istringstream words(line);
    std::string word;
    words >> word;
    if (word == "icon") {
      std::string palette;
      icons.emplace_back(new TestIcon());
      words >> icons.back()->name >> width >> height >> bits >> palette;
      std::istringstream colors(palette);
      std::string color;
      while (std::getline(colors, color, ','))
        icons.back()->palette.push_back(uint16_t(std::stoul(color, nullptr, 16)));
    } else if (word == "frame" && !icons.empty()) {
      TestIcon &icon = *icons.back();
      unsigned duration;
      words >> duration;
      icon.frames.push_back({uint32_t(icon.pixels.size()), uint16_t(duration)});
      std::string row;
      for (int y = 0; y < height && words >> row; y++) {
        const int digits = bits == 4 ? 1 : 2;
        for (int x = 0; x < width; x++) {
          const uint8_t index = uint8_t(std::stoul(row.substr(size_t(x * digits), size_t(digits)), nullptr, 16));
          if (bits == 8)
            icon.pixels.push_back(index);
          else if (x % 2 == 0)
            icon.pixels.push_back(uint8_t(index << 4));
          else
            icon.pixels.back() |= index;
        }
      }
      // The frames' offsets point into pixels, which moves as it grows: set the icon again after each frame.
      icon.finish(width, height, bits);
    } else if (word == "at" && !icons.empty()) {
      uint64_t elapsed;
      unsigned expected;
      words >> elapsed >> expected;
      const uint16_t got = icon_frame_at(icons.back()->icon, elapsed);
      if (got != expected)
        fail(where, "frame " + std::to_string(got) + ", expected " + std::to_string(expected));
      count++;
    } else if (word == "draw" && !icons.empty()) {
      int canvas_width, canvas_height, x, y;
      uint64_t elapsed;
      std::string expected;
      words >> canvas_width >> canvas_height >> x >> y >> elapsed >> expected;
      Canvas canvas{uint16_t(canvas_width), uint16_t(canvas_height)};
      draw_icon(canvas, x, y, icons.back()->icon, elapsed);
      char got[9];
      std::snprintf(got, sizeof(got), "%08x", crc32(canvas.data(), size_t(canvas_width) * canvas_height * 3));
      if (expected != got)
        fail(where, std::string("crc32 ") + got + ", expected " + expected);
      count++;
    } else {
      fail(where, "unknown line");
    }
  }
  g_checked += count;
  std::printf("icon drawing: %d vector(s)\n", count);
}

std::string number_text(float value) {
  if (std::isnan(value))
    return "nan";
  char text[32];
  std::snprintf(text, sizeof(text), "%g", double(value));
  return text;
}

void input_vectors(const std::string &file) {
  std::ifstream in(file);
  if (!in) {
    fail(file, "cannot be read");
    return;
  }
  std::map<std::string, Inputs> tables;
  Inputs *inputs = nullptr;
  std::string line;
  int number = 0, count = 0;
  while (std::getline(in, line)) {
    number++;
    if (line.empty() || line[0] == '#')
      continue;
    const std::string where = file + ":" + std::to_string(number);
    std::istringstream words(line);
    std::string word, key;
    words >> word;
    if (word == "table") {
      words >> key;
      inputs = &tables[key];
      continue;
    }
    if (inputs == nullptr) {
      fail(where, "no table");
      continue;
    }
    words >> key;
    if (word == "set") {
      std::string value;
      unsigned long step;
      words >> value >> step;
      inputs->set(key, unescape(value), uint32_t(step));
    } else if (word == "expect") {
      std::string value, previous, step, ms;
      words >> value >> previous >> step >> ms;
      const std::string *got_value = inputs->usable(key), *got_previous = inputs->previous(key);
      uint32_t got_step = 0;
      uint64_t got_ms = 0;
      const bool has_step = inputs->changed_step(key, got_step);
      inputs->changed_ms(key, got_ms);
      const std::string got = (got_value ? *got_value : "-") + " " + (got_previous ? *got_previous : "-") + " " +
                              (has_step ? std::to_string(got_step) + " " + std::to_string(got_ms) : "- -");
      const std::string expected = (value == "-" ? value : unescape(value)) + " " +
                                   (previous == "-" ? previous : unescape(previous)) + " " + step + " " + ms;
      if (got != expected)
        fail(where, "'" + got + "', expected '" + expected + "'");
      count++;
    } else if (word == "age") {
      unsigned long long now_ms;
      std::string expected;
      words >> now_ms >> expected;
      uint64_t age = 0;
      const std::string got = inputs->change_age_ms(key, now_ms, age) ? std::to_string(age) : "-";
      if (got != expected)
        fail(where, "age '" + got + "', expected '" + expected + "'");
      count++;
    } else if (word == "number") {
      std::string value, previous;
      words >> value >> previous;
      const std::string got = number_text(inputs->number(key)) + " " + number_text(inputs->previous_number(key));
      if (got != value + " " + previous)
        fail(where, "'" + got + "', expected '" + value + " " + previous + "'");
      count++;
    } else {
      fail(where, "unknown line");
    }
  }
  g_checked += count;
  std::printf("input history: %d vector(s)\n", count);
}

void transition_vectors(const std::string &file) {
  std::ifstream in(file);
  if (!in) {
    fail(file, "cannot be read");
    return;
  }
  std::string line;
  int number = 0, count = 0;
  while (std::getline(in, line)) {
    number++;
    if (line.empty() || line[0] == '#')
      continue;
    const std::string where = file + ":" + std::to_string(number);
    std::istringstream words(line);
    std::string name, expected;
    int width = 0, height = 0;
    unsigned long elapsed = 0, duration = 0, seed = 0;
    words >> name >> width >> height >> elapsed >> duration >> seed >> expected;
    Transition transition;
    if (!transition_from_name(name, transition) || transition_name(transition) != name) {
      fail(where, "unknown transition " + name);
      continue;
    }
    Canvas from{uint16_t(width), uint16_t(height)}, to{uint16_t(width), uint16_t(height)};
    Canvas out{uint16_t(width), uint16_t(height)};
    for (int y = 0; y < height; y++)
      for (int x = 0; x < width; x++) {
        from.set(x, y, Rgb(uint8_t((7 * x + 3 * y) & 255), uint8_t((x * y) & 255), 40));
        to.set(x, y, Rgb(uint8_t((255 - 5 * x) & 255), uint8_t((9 * y) & 255), 200));
      }
    compose_transition(out, from, to, transition, uint32_t(elapsed), uint32_t(duration), uint32_t(seed));
    char got[9];
    std::snprintf(got, sizeof(got), "%08x", crc32(out.data(), size_t(width) * height * 3));
    if (expected != got)
      fail(where, std::string("crc32 ") + got + ", expected " + expected);
    count++;
  }
  g_checked += count;
  std::printf("transitions: %d vector(s)\n", count);
}

// Each frame's CRC-32 over its rows: per pixel its colour (2 bytes, little-endian), then its opacity.
class FrameCrcs : public ImageSink {
 public:
  bool begin(uint16_t width, uint16_t height) override {
    width_ = width, height_ = height, begun++;
    return true;
  }
  bool frame(uint16_t duration_ms) override {
    close_();
    frames.push_back({duration_ms, 0});
    bytes_.clear();
    rows_ = 0;
    return true;
  }
  bool row(uint16_t y, const uint16_t *colors, const uint8_t *opaque) override {
    if (y != rows_++)
      order_ok = false;
    for (uint16_t x = 0; x < width_; x++) {
      bytes_.push_back(uint8_t(colors[x] & 0xFF));
      bytes_.push_back(uint8_t(colors[x] >> 8));
      bytes_.push_back(opaque[x]);
    }
    return true;
  }
  void finish() { close_(); }
  struct Frame {
    uint16_t duration;
    uint32_t crc;
  };
  std::vector<Frame> frames;
  uint16_t width_{0}, height_{0};
  int begun{0};
  bool order_ok{true};

 private:
  void close_() {
    if (frames.empty())
      return;
    if (rows_ != height_)
      order_ok = false;
    frames.back().crc = crc32(bytes_.data(), bytes_.size());
  }
  std::vector<uint8_t> bytes_;
  uint16_t rows_{0};
};

void image_vectors(const std::string &tests) {
  const std::string file = tests + "/image-decoding/vectors.txt";
  std::ifstream in(file);
  if (!in) {
    fail(file, "cannot be read");
    return;
  }
  std::string line;
  int number = 0, count = 0;
  while (std::getline(in, line)) {
    number++;
    if (line.empty() || line[0] == '#')
      continue;
    const std::string where = file + ":" + std::to_string(number);
    std::istringstream words(line);
    std::string path, result;
    int width = 0, height = 0;
    words >> path >> width >> height >> result;
    ImageCrop crop = ImageCrop::NONE;
    if (result == "square") {
      crop = ImageCrop::CENTER_SQUARE;
      words >> result;
    }
    std::ifstream image(tests + "/" + path, std::ios::binary);
    if (!image) {
      fail(where, path + " cannot be read");
      continue;
    }
    const std::vector<uint8_t> data((std::istreambuf_iterator<char>(image)), std::istreambuf_iterator<char>());
    FrameCrcs sink;
    const ImageResult got = decode_image(data.data(), data.size(), uint16_t(width), uint16_t(height), sink, crop);
    sink.finish();
    count++;
    if (result != image_result_name(got)) {
      fail(where, std::string(path) + ": " + image_result_name(got) + ", expected " + result);
      continue;
    }
    if (got != ImageResult::OK)
      continue;
    int out_width = 0, out_height = 0;
    size_t frames = 0;
    words >> out_width >> out_height >> frames;
    if (sink.begun != 1 || sink.width_ != out_width || sink.height_ != out_height || !sink.order_ok) {
      fail(where, path + ": size " + std::to_string(sink.width_) + "x" + std::to_string(sink.height_) +
                      " or rows out of order");
      continue;
    }
    if (sink.frames.size() != frames) {
      fail(where, path + ": " + std::to_string(sink.frames.size()) + " frame(s), expected " + std::to_string(frames));
      continue;
    }
    uint16_t size_w = 0, size_h = 0;
    if (!image_size(data.data(), data.size(), size_w, size_h))
      fail(where, path + ": image_size refuses it");
    for (size_t k = 0; k < frames; k++) {
      std::string expected;
      words >> expected;
      char got_text[24];
      std::snprintf(got_text, sizeof(got_text), "%u:%08x", unsigned(sink.frames[k].duration), sink.frames[k].crc);
      if (expected != got_text)
        fail(where, path + " frame " + std::to_string(k) + ": " + got_text + ", expected " + expected);
    }
  }
  g_checked += count;
  std::printf("image decoding: %d vector(s)\n", count);
}

// The arrays' CRC-32, as make_vectors.py's icon_arrays_crc.
uint32_t icon_arrays_crc(const Icon &icon) {
  std::vector<uint8_t> data{icon.bits};
  for (int i = 0; i < icon.palette_size; i++) {
    data.push_back(uint8_t(icon.palette[i] & 0xFF));
    data.push_back(uint8_t(icon.palette[i] >> 8));
  }
  for (uint16_t f = 0; f < icon.frame_count; f++) {
    for (int k = 0; k < 4; k++)
      data.push_back(uint8_t(icon.frames[f].offset >> (8 * k)));
    data.push_back(uint8_t(icon.frames[f].duration_ms & 0xFF));
    data.push_back(uint8_t(icon.frames[f].duration_ms >> 8));
  }
  const uint32_t row_bytes = icon.bits == 4 ? (uint32_t(icon.width) + 1) / 2 : icon.width;
  data.insert(data.end(), icon.pixels, icon.pixels + size_t(row_bytes) * icon.height * icon.frame_count);
  return crc32(data.data(), data.size());
}

void icon_image_vectors(const std::string &tests) {
  const std::string file = tests + "/image-decoding/icons.txt";
  std::ifstream in(file);
  if (!in) {
    fail(file, "cannot be read");
    return;
  }
  std::string line;
  int number = 0, count = 0;
  while (std::getline(in, line)) {
    number++;
    if (line.empty() || line[0] == '#')
      continue;
    const std::string where = file + ":" + std::to_string(number);
    std::istringstream words(line);
    std::string path, result;
    int size = 0;
    words >> path >> size >> result;
    std::ifstream image(tests + "/" + path, std::ios::binary);
    if (!image) {
      fail(where, path + " cannot be read");
      continue;
    }
    const std::vector<uint8_t> data((std::istreambuf_iterator<char>(image)), std::istreambuf_iterator<char>());
    OwnedIcon icon;
    icon.name = "test";
    icon.rebind();
    const ImageResult got = icon_from_image(data.data(), data.size(), uint16_t(size), icon);
    count++;
    if (result != image_result_name(got)) {
      fail(where, path + ": " + image_result_name(got) + ", expected " + result);
      continue;
    }
    if (got != ImageResult::OK) {
      if (icon.icon.frame_count != 0)
        fail(where, path + ": a failure changed the icon");
      continue;
    }
    int bits = 0, entries = 0, frames = 0;
    std::string expected;
    words >> bits >> entries >> frames >> expected;
    char crc[9];
    std::snprintf(crc, sizeof(crc), "%08x", icon_arrays_crc(icon.icon));
    if (icon.icon.bits != bits || icon.icon.palette_size != entries || icon.icon.frame_count != frames ||
        expected != crc || icon.icon.width != size || std::string(icon.icon.name) != "test")
      fail(where, path + ": bits " + std::to_string(icon.icon.bits) + ", " + std::to_string(icon.icon.palette_size) +
                      " entries, " + std::to_string(icon.icon.frame_count) + " frames, crc32 " + crc + "; expected " +
                      std::to_string(bits) + ", " + std::to_string(entries) + ", " + std::to_string(frames) + ", " +
                      expected);
  }
  g_checked += count;
  std::printf("icons from images: %d vector(s)\n", count);
}

// tests/media-position/vectors.txt: media_position_ms and step_epoch_ms.
void media_position_vectors(const std::string &file) {
  std::ifstream in(file);
  if (!in) {
    fail(file, "cannot be read");
    return;
  }
  std::string line;
  int number = 0, count = 0;
  auto optional = [](const std::string &word, std::string &out) {
    out = unescape(word);
    return word == "-" ? nullptr : &out;
  };
  while (std::getline(in, line)) {
    number++;
    if (line.empty() || line[0] == '#')
      continue;
    const std::string where = file + ":" + std::to_string(number);
    std::istringstream words(line);
    std::string kind;
    words >> kind;
    if (kind == "position") {
      std::string state, position, at, duration, position_text, at_text, duration_text;
      long long epoch_ms = 0, expected = 0;
      words >> state >> position >> at >> duration >> epoch_ms >> expected;
      const int64_t got = media_position_ms(state, optional(position, position_text), optional(at, at_text),
                                            optional(duration, duration_text), int64_t(epoch_ms));
      if (got != int64_t(expected))
        fail(where, "position " + std::to_string(got) + ", expected " + std::to_string(expected));
    } else if (kind == "step") {
      unsigned long long now_ms = 0;
      int year, month, day, hour, minute, second, offset;
      long long expected = 0;
      words >> now_ms >> year >> month >> day >> hour >> minute >> second >> offset >> expected;
      WallClock clock;
      clock.valid = true;
      clock.year = int16_t(year);
      clock.month = int8_t(month);
      clock.day = int8_t(day);
      clock.hour = int8_t(hour);
      clock.minute = int8_t(minute);
      clock.second = int8_t(second);
      clock.utc_offset_min = int16_t(offset);
      const int64_t got = step_epoch_ms(uint64_t(now_ms), clock);
      if (got != int64_t(expected))
        fail(where, "step " + std::to_string(got) + ", expected " + std::to_string(expected));
    } else {
      fail(where, "unknown line");
      continue;
    }
    count++;
  }
  g_checked += count;
  std::printf("media position: %d vector(s)\n", count);
}

// A word of the flights vectors' expected values: - when empty, a '-' as \x2d, the rest as make_vectors.py escapes.
std::string flights_word(const std::string &text) {
  if (text.empty())
    return "-";
  if (text == "-")
    return "\\x2d";
  std::string out;
  char hex[5];
  for (unsigned char c : text) {
    if (c == ' ') {
      out += "\\s";
    } else if (c == '|') {
      out += "\\|";
    } else if (c == '\\') {
      out += "\\\\";
    } else if (c >= 0x21 && c < 0x7f) {
      out += char(c);
    } else {
      std::snprintf(hex, sizeof(hex), "\\x%02x", c);
      out += hex;
    }
  }
  return out;
}

std::string flights_number(int64_t value, int64_t unknown) {
  return value == unknown ? std::string("-") : std::to_string(value);
}

// A reading as make_vectors.py writes it.
std::string flights_dump(const flights::Reading &r) {
  static const char *const kStates[] = {"ok", "error", "limit", "off"};
  std::string out = std::to_string(r.time_ms) + " " + std::to_string(r.radius_km) + " " + kStates[int(r.state)] +
                    " " + flights_number(r.resume_ms, -1) + " " + flights_number(r.tracked, -1) + " " +
                    std::to_string(r.aircraft.size());
  for (const flights::Aircraft &a : r.aircraft) {
    std::string flags;
    if (a.emergency)
      flags += 'E';
    if (a.military)
      flags += 'M';
    out += " / " + a.hex + " " + std::to_string(a.east_hm) + " " + std::to_string(a.north_hm) + " " +
           flights_number(a.track, flights::kUnknown) + " " + flights_number(a.speed_kt, flights::kUnknown) + " " +
           (a.ground ? std::string("G") : flights_number(a.altitude_ft, flights::kNoAltitude)) + " " +
           flights_number(a.vertical_fpm, flights::kNoVertical) + " " + flights_word(a.callsign) + " " +
           flights_word(a.registration) + " " + flights_word(a.type) + " " + flights_word(a.operator_name) + " " +
           flights_word(a.from) + " " + flights_word(a.to) + " " + flights_word(a.category) + " " +
           flights_word(flags);
  }
  return out;
}

// A number of the vectors' inputs: - for unknown.
int64_t flights_input(const std::string &word, int64_t unknown) {
  return word == "-" ? unknown : std::stoll(word);
}

// tests/flights/vectors.txt: the flights contract read, and what the display computes from it.
void flights_vectors(const std::string &file) {
  std::ifstream in(file);
  if (!in) {
    fail(file, "cannot be read");
    return;
  }
  std::string line;
  int number = 0, count = 0;
  while (std::getline(in, line)) {
    number++;
    if (line.empty() || line[0] == '#')
      continue;
    const std::string where = file + ":" + std::to_string(number);
    const std::vector<std::string> f = fields(line);
    if (f.size() != 3) {
      fail(where, "not three fields");
      continue;
    }
    std::istringstream words(f[1]);
    std::vector<std::string> in_words;
    for (std::string word; words >> word;)
      in_words.push_back(word);
    std::string got;
    if (f[0] == "parse") {
      flights::Reading reading;
      std::string why;
      got = flights::parse(unescape(f[1]), reading, &why) ? flights_dump(reading) : "refused " + why;
    } else if (f[0] == "move" && in_words.size() == 6) {
      flights::Aircraft a;
      a.east_hm = int32_t(std::stoll(in_words[0]));
      a.north_hm = int32_t(std::stoll(in_words[1]));
      a.track = int(flights_input(in_words[2], flights::kUnknown));
      a.speed_kt = int(flights_input(in_words[3], flights::kUnknown));
      const flights::Position p = flights::position_at(a, std::stoll(in_words[4]), std::stoll(in_words[5]));
      got = std::to_string(p.east_m) + " " + std::to_string(p.north_m);
    } else if (f[0] == "blend" && in_words.size() == 6) {
      flights::Position from, to;
      from.east_m = int32_t(std::stoll(in_words[0]));
      from.north_m = int32_t(std::stoll(in_words[1]));
      to.east_m = int32_t(std::stoll(in_words[2]));
      to.north_m = int32_t(std::stoll(in_words[3]));
      const flights::Position p = flights::blend(from, to, std::stoll(in_words[4]), std::stoll(in_words[5]));
      got = std::to_string(p.east_m) + " " + std::to_string(p.north_m);
    } else if (f[0] == "approach" && in_words.size() == 4) {
      flights::Aircraft a;
      a.track = int(flights_input(in_words[2], flights::kUnknown));
      a.speed_kt = int(flights_input(in_words[3], flights::kUnknown));
      flights::Position p;
      p.east_m = int32_t(std::stoll(in_words[0]));
      p.north_m = int32_t(std::stoll(in_words[1]));
      const flights::Approach result = flights::approach(a, p);
      got = result.known ? std::to_string(result.time_ms) + " " + std::to_string(result.miss_m) + " " +
                               std::to_string(result.along_m)
                         : std::string("unknown");
    } else if ((f[0] == "distance" || f[0] == "compass") && in_words.size() == 2) {
      flights::Position p;
      p.east_m = int32_t(std::stoll(in_words[0]));
      p.north_m = int32_t(std::stoll(in_words[1]));
      got = std::to_string(f[0] == "distance" ? flights::distance_m(p) : flights::compass8(p));
    } else if (f[0] == "heading" && in_words.size() == 1) {
      got = std::to_string(flights::heading8(std::stoi(in_words[0])));
    } else if (f[0] == "sin" && in_words.size() == 1) {
      const int degrees = std::stoi(in_words[0]);
      got = std::to_string(zilloscope::sin_q14(degrees)) + " " + std::to_string(zilloscope::cos_q14(degrees));
    } else {
      fail(where, "unknown line");
      continue;
    }
    if (got != f[2])
      fail(where, f[0] + ": " + got + "; expected " + f[2]);
    count++;
  }
  g_checked += count;
  std::printf("flights contract: %d vector(s)\n", count);
}

// The simulator's arguments (sim/arguments.h), the text that web/simulator/server/arguments.test.ts writes.
void simulator_arguments() {
  const std::map<std::string, std::string> expected = {
      {"thresholds", "70\t#ff9000\n90\t#ff2020"}, {"path", "C:\\new"}, {"text", "a=b\r\nc"}, {"empty", ""}};
  g_checked++;
  if (parse_arguments("thresholds=70\t#ff9000\\n90\t#ff2020\npath=C:\\\\new\ntext=a=b\\r\\nc\nempty=") != expected)
    fail("sim/arguments.h", "the values are not those written");
}

}  // namespace

int main(int argc, char **argv) {
  if (argc != 2) {
    std::printf("usage: zs_contracts_test <tests folder>\n");
    return 2;
  }
  const std::string tests = argv[1];
  format_vectors(tests + "/format/vectors.txt");
  glyph_vectors(tests + "/glyphs/vectors.txt");
  icon_vectors(tests + "/icon-drawing/vectors.txt");
  input_vectors(tests + "/input-history/vectors.txt");
  transition_vectors(tests + "/transitions/vectors.txt");
  image_vectors(tests);
  icon_image_vectors(tests);
  media_position_vectors(tests + "/media-position/vectors.txt");
  flights_vectors(tests + "/flights/vectors.txt");
  simulator_arguments();
  std::printf("contracts: %d vector(s), %d failure(s)\n", g_checked, g_failures);
  return g_failures == 0 ? 0 : 1;
}

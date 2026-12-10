// The core's contracts read from shared vector files, built natively (tools/run_tests.py) and to WebAssembly (run
// by Node there): the device's compiler and Emscripten's must give the same results.
//   tests/format/vectors.txt   the text of a value by a format (components/zilloscope/value_format.h)
//   tests/glyphs/vectors.txt   the glyphs a UTF-8 text is drawn with (components/zilloscope_gfx/canvas.h)
//
//   zs_contracts_test <tests folder>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../components/zilloscope/value_format.h"
#include "../components/zilloscope_fonts/fonts.h"
#include "../components/zilloscope_gfx/canvas.h"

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

}  // namespace

int main(int argc, char **argv) {
  if (argc != 2) {
    std::printf("usage: zs_contracts_test <tests folder>\n");
    return 2;
  }
  const std::string tests = argv[1];
  format_vectors(tests + "/format/vectors.txt");
  glyph_vectors(tests + "/glyphs/vectors.txt");
  std::printf("contracts: %d vector(s), %d failure(s)\n", g_checked, g_failures);
  return g_failures == 0 ? 0 : 1;
}

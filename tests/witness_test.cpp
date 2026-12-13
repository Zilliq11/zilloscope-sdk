// Pixel witness of a display project on the zilloscope core: replays a scenario
// (projects/<project>/tests/witness/*.txt) on the core's controller, configured by a YAML of the project (its generated
// zilloscope_config.h, one build of this file per configuration: CMakeLists.txt), and fingerprints the canvas at every
// step.
//
//   zs_<name>_witness_test <scenario.txt> <file.witness>
//       compares with the witness, exit 1 on any difference
//   zs_<name>_witness_test <scenario.txt> <file.witness> --record
//       writes the witness, after a deliberate change of a drawing (tools/run_tests.py --record-witness)
//
// ZS_WITNESS_DUMP=<folder>: also writes the canvas of some steps as PPM images, <scenario>-<step>.ppm, to see what
// differs between two machines (the steps of ZS_WITNESS_DUMP_STEPS, comma-separated; the first one by default).
//
// Witness lines: "<step> <section> <state> <mode> <fingerprint>", the fingerprint a 64-bit FNV-1a of the RGB canvas.
// State and mode are there to read, only the fingerprint is compared.
//
// Megazillo's was first recorded on Megazillo's own firmware, before its move to the core.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "e131_packets.h"
#include "zilloscope_config.h"

namespace {

using zilloscope::kStepMs;

// 2026-11-26 07:59:30 UTC: the first step of the scenario.
constexpr int64_t kStartEpochMs = 1795679970000LL;

uint64_t fingerprint(const uint8_t *data, size_t size) {
  uint64_t h = 14695981039346656037ull;
  for (size_t i = 0; i < size; i++) {
    h ^= data[i];
    h *= 1099511628211ull;
  }
  return h;
}

// Civil date of a day count from 1970-01-01 (H. Hinnant's algorithm), and the reverse.
void civil_from_days(int64_t z, int &year, int &month, int &day) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  day = int(doy - (153 * mp + 2) / 5 + 1);
  month = int(mp < 10 ? mp + 3 : mp - 9);
  year = int(yoe + era * 400 + (month <= 2));
}

int64_t days_from_civil(int year, int month, int day) {
  year -= month <= 2;
  const int64_t era = (year >= 0 ? year : year - 399) / 400;
  const int64_t yoe = year - era * 400;
  const int64_t doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

zilloscope::WallClock wall_clock(int64_t epoch_ms, bool valid) {
  zilloscope::WallClock c;
  if (!valid)
    return c;
  const int64_t seconds = epoch_ms / 1000;
  const int64_t days = seconds / 86400;
  const int64_t in_day = seconds % 86400;
  int year, month, day;
  civil_from_days(days, year, month, day);
  c.valid = true;
  c.year = int16_t(year);
  c.month = int8_t(month);
  c.day = int8_t(day);
  c.weekday = int8_t((days + 4) % 7);  // 1970-01-01 was a Thursday
  c.hour = int8_t(in_day / 3600);
  c.minute = int8_t(in_day / 60 % 60);
  c.second = int8_t(in_day % 60);
  return c;
}

// Words of a scenario line; a value between double quotes keeps its spaces (arg="a b" too).
std::vector<std::string> split(const std::string &line) {
  std::vector<std::string> words;
  std::string word;
  bool quoted = false, any = false;
  for (char ch : line) {
    if (ch == '"') {
      quoted = !quoted;
      any = true;
    } else if (ch == ' ' && !quoted) {
      if (any)
        words.push_back(word);
      word.clear();
      any = false;
    } else {
      word += ch;
      any = true;
    }
  }
  if (any)
    words.push_back(word);
  return words;
}

// A value of an input line: \n stands for a line break (the flights contract's lines).
std::string unescape(const std::string &value) {
  std::string out;
  for (size_t i = 0; i < value.size(); i++) {
    if (value[i] == '\\' && i + 1 < value.size() && value[i + 1] == 'n') {
      out += '\n';
      i++;
    } else {
      out += value[i];
    }
  }
  return out;
}

// The weather mode's keys of the lows and highs, under the names Megazillo's original scenario gives them.
std::string input_key(const std::string &key) {
  if (key == "weather.temp_low")
    return "weather.low";
  if (key == "weather.temp_high")
    return "weather.high";
  return key;
}

struct Registered {
  zilloscope::Registry registry;
  Registered() { zilloscope_config::register_types(registry); }
};

struct Runner {
  Registered types;
  zilloscope::ControllerConfig config{zilloscope_config::controller_config()};
  zilloscope::Controller controller{config, types.registry};
  const uint32_t first_step{zilloscope::step_of_epoch_ms(uint64_t(kStartEpochMs))};
  uint32_t step{first_step - 1};
  int64_t clock_offset_ms{0};  // wall clock - step time
  bool clock_valid{false};
  uint8_t sequence{0};
  uint32_t frame{0};
  std::string section{"start"};
  std::vector<std::string> lines;
  std::string folder;  // the scenario's, for the files of `icon`
  std::vector<zilloscope::IconRequest> icon_requests;  // what the controller asked for, not answered yet

  Runner() {
    zilloscope_config::configure(controller);
    controller.setup();
  }

  int64_t step_ms(uint32_t s) const { return kStartEpochMs + int64_t(s - first_step) * kStepMs; }

  void record(const zilloscope::Canvas &canvas, const char *state, const std::string &mode) {
    dump(canvas, step - first_step + 1);
    char hash[17];
    std::snprintf(hash, sizeof(hash), "%016llx",
                  (unsigned long long)fingerprint(canvas.data(), size_t(canvas.width()) * canvas.height() * 3));
    std::ostringstream line;
    line << (step - first_step + 1) << ' ' << section << ' ' << state << ' ' << (mode.empty() ? "-" : mode) << ' '
         << hash;
    lines.push_back(line.str());
  }

  // ZS_WITNESS_DUMP: the canvas of the steps asked for, as a PPM image (the file header comment).
  std::string dump_name;
  void dump(const zilloscope::Canvas &canvas, uint32_t number) const {
    const char *folder = std::getenv("ZS_WITNESS_DUMP");
    if (folder == nullptr || *folder == 0)
      return;
    const char *steps = std::getenv("ZS_WITNESS_DUMP_STEPS");
    const std::string wanted = "," + std::string(steps && *steps ? steps : "1") + ",";
    if (wanted.find("," + std::to_string(number) + ",") == std::string::npos)
      return;
    std::ofstream out(std::string(folder) + "/" + dump_name + "-" + std::to_string(number) + ".ppm", std::ios::binary);
    out << "P6\n" << canvas.width() << ' ' << canvas.height() << "\n255\n";
    out.write(reinterpret_cast<const char *>(canvas.data()), std::streamsize(canvas.width()) * canvas.height() * 3);
  }

  void run(int steps) {
    for (int i = 0; i < steps; i++) {
      step++;
      controller.set_time(wall_clock(step_ms(step) + clock_offset_ms, clock_valid));
      controller.tick(step);
      record(controller.canvas(), zilloscope::state_name(controller.state()), controller.mode());
    }
  }

  // One frame of the test pattern, sent for the step to come, from one source (CID ...01, priority 100).
  void send_frame(bool terminated) {
    const int lights = int(config.width) * config.height;
    sequence++;
    for (int u = 0; u < controller.e131_universe_count(); u++) {
      zilloscope_test::PacketSpec s;
      s.universe = uint16_t(controller.e131_first_universe() + u);
      const int count = std::min(170, lights - u * 170);
      s.values.resize(size_t(count) * 3);
      for (int i = 0; i < count; i++) {
        const int index = u * 170 + i, x = index % config.width, y = index / config.width;
        s.values[size_t(i) * 3] = uint8_t(x * 4 + frame);
        s.values[size_t(i) * 3 + 1] = uint8_t(y * 4);
        s.values[size_t(i) * 3 + 2] = uint8_t(x + y + frame * 3);
      }
      s.cid[15] = 1;
      s.sequence = sequence;
      if (terminated)
        s.options = zilloscope::kE131OptionStreamTerminated;
      const auto p = zilloscope_test::build_packet(s);
      controller.e131(p.data(), p.size());
    }
    frame++;
  }

  bool settime(const std::string &date, const std::string &time) {
    int year, month, day, hour, minute, second;
    if (std::sscanf(date.c_str(), "%d-%d-%d", &year, &month, &day) != 3 ||
        std::sscanf(time.c_str(), "%d:%d:%d", &hour, &minute, &second) != 3)
      return false;
    const int64_t wall = (days_from_civil(year, month, day) * 86400 + hour * 3600 + minute * 60 + second) * 1000;
    clock_offset_ms = wall - step_ms(step + 1);  // the next step starts at that time
    return true;
  }

  bool command(const std::vector<std::string> &w) {
    const std::string &c = w[0];
    if (c == "section" && w.size() == 2) {
      section = w[1];
    } else if (c == "clock" && w.size() == 2 && (w[1] == "on" || w[1] == "off")) {
      clock_valid = w[1] == "on";
    } else if (c == "settime" && w.size() == 3) {
      return settime(w[1], w[2]);
    } else if (c == "input" && w.size() == 3) {
      controller.set_input(input_key(w[1]), unescape(w[2]));
    } else if (c == "call" && w.size() >= 2) {
      zilloscope::ServiceArgs args;
      for (size_t i = 2; i < w.size(); i++) {
        const size_t eq = w[i].find('=');
        if (eq == std::string::npos)
          return false;
        args[w[i].substr(0, eq)] = w[i].substr(eq + 1);
      }
      if (!controller.call(w[1], args)) {
        std::printf("service refused: %s\n", w[1].c_str());
        return false;
      }
    } else if (c == "stream" && w.size() == 2) {
      for (int i = 0, n = std::stoi(w[1]); i < n; i++) {
        send_frame(false);
        run(1);
      }
    } else if (c == "stream_end" && w.size() == 1) {
      send_frame(true);
    } else if (c == "ota" && w.size() == 1) {
      controller.on_ota_start();
    } else if (c == "shutdown" && w.size() == 1) {
      controller.on_shutdown();
    } else if (c == "offline" && w.size() == 3) {
      // The offline screen of the YAML, as the mirrors draw it (Controller::set_offline): the controller runs on
      // underneath.
      controller.set_offline(true, w[2]);
      for (int i = 0, n = std::stoi(w[1]); i < n; i++) {
        step++;
        controller.set_time(wall_clock(step_ms(step) + clock_offset_ms, clock_valid));
        controller.tick(step);
        record(controller.frame(), "offline", "-");
      }
      controller.set_offline(false, "");
    } else if (c == "icon" && w.size() == 3) {
      // The answer to the last request for a downloaded icon (remote_icons.h): a file of the scenario's folder, or
      // "-" for a download that failed.
      for (auto &request : controller.icon_requests())
        icon_requests.push_back(request);
      auto request = std::find_if(icon_requests.rbegin(), icon_requests.rend(),
                                  [&](const zilloscope::IconRequest &r) { return r.name == w[1]; });
      if (request == icon_requests.rend()) {
        std::printf("no request for icon %s\n", w[1].c_str());
        return false;
      }
      const zilloscope::IconRequest asked = *request;
      icon_requests.erase(std::remove_if(icon_requests.begin(), icon_requests.end(),
                                         [&](const zilloscope::IconRequest &r) { return r.name == w[1]; }),
                          icon_requests.end());
      if (w[2] == "-") {
        controller.icon_failed(asked.name, asked.generation);
      } else {
        std::ifstream in(folder + w[2], std::ios::binary);
        const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const zilloscope::ImageResult result =
            controller.icon_bytes(asked.name, asked.generation, bytes.data(), bytes.size(), "");
        if (!in.eof() && !in.good()) {
          std::printf("cannot read %s\n", (folder + w[2]).c_str());
          return false;
        }
        if (result != zilloscope::ImageResult::OK) {
          std::printf("icon %s: %s\n", w[1].c_str(), zilloscope::image_result_name(result));
          return false;
        }
      }
    } else if (c == "run" && w.size() == 2) {
      run(std::stoi(w[1]));
    } else {
      return false;
    }
    return true;
  }
};

std::vector<std::string> read_lines(const char *path, bool &ok) {
  std::ifstream in(path);
  ok = bool(in);
  std::vector<std::string> lines;
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    lines.push_back(line);
  }
  return lines;
}

}  // namespace

// Differing steps by section, in scenario order, with the first difference of each.
struct Differences {
  std::vector<std::string> order;
  std::map<std::string, std::pair<int, std::string>> sections;
  bool length_differs{false};
};

Differences compare(const std::vector<std::string> &witness, const std::vector<std::string> &replayed) {
  Differences d;
  const size_t n = std::min(witness.size(), replayed.size());
  for (size_t i = 0; i < n; i++) {
    if (witness[i] == replayed[i])
      continue;
    const std::vector<std::string> expected = split(witness[i]);
    const std::string section = expected.size() > 1 ? expected[1] : "?";
    auto &entry = d.sections[section];
    if (entry.first++ == 0) {
      entry.second = "expected " + witness[i] + "\n      got " + replayed[i];
      d.order.push_back(section);
    }
  }
  d.length_differs = witness.size() != replayed.size();
  return d;
}

int main(int argc, char **argv) {
  const bool record = argc == 4 && std::strcmp(argv[3], "--record") == 0;
  if (!(argc == 3 || record)) {
    std::printf("usage: zs_<name>_witness_test <scenario.txt> <file.witness> [--record]\n");
    return 2;
  }
  bool ok;
  const std::vector<std::string> scenario = read_lines(argv[1], ok);
  if (!ok) {
    std::printf("cannot read %s\n", argv[1]);
    return 2;
  }
  Runner runner;
  const std::string path = argv[1];
  runner.folder = path.substr(0, path.find_last_of('/') + 1);
  runner.dump_name = std::string(zilloscope_config::kProject) + "-" +
                     path.substr(path.find_last_of('/') + 1, path.rfind('.') - path.find_last_of('/') - 1);
  for (size_t i = 0; i < scenario.size(); i++) {
    const std::vector<std::string> words = split(scenario[i]);
    if (words.empty() || words[0][0] == '#')
      continue;
    if (!runner.command(words)) {
      std::printf("%s:%zu: invalid line: %s\n", argv[1], i + 1, scenario[i].c_str());
      return 2;
    }
  }

  if (record) {
    std::ofstream out(argv[2]);
    for (const std::string &line : runner.lines)
      out << line << '\n';
    std::printf("%s witness: %zu steps recorded in %s\n", zilloscope_config::kProject, runner.lines.size(), argv[2]);
    return out ? 0 : 1;
  }

  const std::vector<std::string> witness = read_lines(argv[2], ok);
  if (!ok) {
    std::printf("cannot read %s (record it with --record)\n", argv[2]);
    return 2;
  }
  const Differences d = compare(witness, runner.lines);
  for (const std::string &section : d.order)
    std::printf("DIFF %s: %d step(s)\n      %s\n", section.c_str(), d.sections.at(section).first,
                d.sections.at(section).second.c_str());
  if (d.length_differs)
    std::printf("DIFF length: %zu steps in the witness, %zu replayed\n", witness.size(), runner.lines.size());
  const bool same = d.order.empty() && !d.length_differs;
  const char *slash = std::strrchr(argv[1], '/');
  std::printf("%s witness (%s): %zu steps, %s\n", zilloscope_config::kProject, slash ? slash + 1 : argv[1],
              runner.lines.size(),
              same ? "identical" : "DIFFERENT (a deliberate change: tools/run_tests.py --record-witness)");
  return same ? 0 : 1;
}

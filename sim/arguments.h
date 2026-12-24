#pragma once
// The names and values the server and the pages give as a text (web/simulator/shared/messages.ts, argumentLines): one
// "name=value" a line, the values escaped: \\ for a backslash, \n and \r for the line breaks a value holds (a
// notification's text, a list among a mode's options), so that they arrive whole, as on the device.
#include <cstddef>
#include <map>
#include <string>

namespace zilloscope {

inline std::map<std::string, std::string> parse_arguments(const char *text) {
  std::map<std::string, std::string> parsed;
  std::string line;
  for (const char *p = text;; p++) {
    if (*p == '\n' || *p == 0) {
      const size_t eq = line.find('=');
      if (eq != std::string::npos) {
        std::string value;
        for (size_t i = eq + 1; i < line.size(); i++) {
          if (line[i] == '\\' && i + 1 < line.size()) {
            const char next = line[++i];
            value += next == 'n' ? '\n' : next == 'r' ? '\r' : next;
          } else {
            value += line[i];
          }
        }
        parsed[line.substr(0, eq)] = value;
      }
      line.clear();
      if (*p == 0)
        break;
    } else {
      line += *p;
    }
  }
  return parsed;
}

}  // namespace zilloscope

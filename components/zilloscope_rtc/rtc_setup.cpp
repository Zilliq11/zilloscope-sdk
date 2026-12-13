#include "rtc_setup.h"

#include <cmath>
#include <cstdio>

#include "../zilloscope/extension.h"

namespace zilloscope {

std::string rtc_offset_text(float offset_s) {
  if (!std::isfinite(offset_s) || std::fabs(offset_s) < 1.0f)
    return "0 s";
  char text[24];
  std::snprintf(text, sizeof(text), "%+.0f s", double(offset_s));
  return text;
}

std::string rtc_time_text(int32_t seconds_of_day, float offset_s) {
  int32_t t = (seconds_of_day + int32_t(std::lround(std::isfinite(offset_s) ? offset_s : 0))) % 86400;
  if (t < 0)
    t += 86400;
  char text[16];
  std::snprintf(text, sizeof(text), "%02d:%02d:%02d", int(t / 3600), int(t / 60 % 60), int(t % 60));
  return text;
}

RtcProcedure::RtcProcedure() {
  info_.title = "RTC";
  info_.version = 1;  // a check: no result kept
  SetupStepInfo check;
  check.instruction = "RTC CHECK";
  check.values = {{"chip", "RTC chip", ""},
                  {"chip_time", "Its time", ""},
                  {"offset", "Its offset", ""},
                  {"system", "System time", ""},
                  {"last", "Last", ""}};
  SetupControl read;
  read.key = "read";
  read.label = "Read it again";
  SetupControl write;
  write.key = "write";
  write.label = "Write the time now";
  check.controls = {read, write};
  info_.steps = {check};
}

void RtcProcedure::begin(const StepContext &) {
  chip_ = Chip::UNKNOWN;
  offset_s_ = 0;
  request_ = RtcRequest::READ;
  last_ = "reading";
}

RtcRequest RtcProcedure::take_request() {
  const RtcRequest request = request_;
  request_ = RtcRequest::NONE;
  return request;
}

void RtcProcedure::report_read(bool running, float offset_s) {
  chip_ = running ? Chip::RUNNING : Chip::STOPPED;
  offset_s_ = running ? offset_s : 0;
  last_ = running ? "read" : "no time read";
}

void RtcProcedure::report_write(bool ok) {
  if (ok) {
    chip_ = Chip::RUNNING;  // writing starts a halted oscillator again
    offset_s_ = 0;
  }
  last_ = ok ? "written" : "not written";
}

void RtcProcedure::on_command(size_t, const std::string &key, const std::string &) {
  if (key == "read") {
    request_ = RtcRequest::READ;
    last_ = "reading";
  } else if (key == "write") {
    if (!synced_) {
      last_ = "refused: the system time is not the network's";
    } else if (!writable_) {
      last_ = "refused: this chip cannot be written";
    } else {
      request_ = RtcRequest::WRITE;
      last_ = "writing";
    }
  }
}

void RtcProcedure::on_step(size_t, const StepContext &context, SetupValues &live) {
  const WallClock &clock = context.clock;
  const int32_t now = int32_t(clock.hour) * 3600 + int32_t(clock.minute) * 60 + int32_t(clock.second);
  live["chip"] = chip_ == Chip::RUNNING ? "running" : chip_ == Chip::STOPPED ? "stopped (its battery?)" : "-";
  // Its time: the system's shifted by the offset while the system's is the network's; else the system's is the chip's
  live["chip_time"] = chip_ == Chip::RUNNING && clock.valid ? rtc_time_text(now, synced_ ? offset_s_ : 0) : "-";
  live["offset"] = chip_ == Chip::RUNNING ? rtc_offset_text(offset_s_) : "-";
  live["system"] = !clock.valid ? "not set" : rtc_time_text(now, 0) + (synced_ ? " (network)" : " (RTC chip)");
  live["last"] = last_;
}

}  // namespace zilloscope

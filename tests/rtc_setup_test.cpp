// Native tests of the rtc capability's setup assistant (components/zilloscope_rtc/rtc_setup.h): a check that
// reads the chip when it begins, shows its offset and its time, a stopped chip, the time written only when the
// system's is the network's and the chip can be written, and the offset as shown.
#include <cstdio>
#include <string>

#include "../components/zilloscope_rtc/rtc_extension.h"
#include "../components/zilloscope_rtc/rtc_setup.h"

using namespace zilloscope;

namespace {

int g_failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %s\n", what.c_str());
    g_failures++;
  }
}

SetupValues step(RtcProcedure &procedure, int hour, int minute, int second) {
  StepContext context;
  context.clock.valid = true;
  context.clock.hour = int8_t(hour);
  context.clock.minute = int8_t(minute);
  context.clock.second = int8_t(second);
  SetupValues live;
  procedure.on_step(0, context, live);
  return live;
}

void test_text() {
  check(rtc_offset_text(0.4f) == "0 s" && rtc_offset_text(-0.9f) == "0 s", "offset: under a second, 0 s");
  check(rtc_offset_text(3.2f) == "+3 s" && rtc_offset_text(-12.6f) == "-13 s", "offset: whole seconds, signed");
  check(rtc_time_text(23 * 3600 + 59 * 60 + 58, 3) == "00:00:01", "time: around midnight");
  check(rtc_time_text(5, -10) == "23:59:55", "time: back over midnight");
}

void test_check() {
  RtcExtension extension;
  RtcProcedure &procedure = extension.procedure();
  check(extension.setup() == &procedure && procedure.info().results.empty(), "check: nothing kept");
  procedure.set_synced(true);
  procedure.set_writable(true);
  procedure.begin(StepContext());
  check(procedure.take_request() == RtcRequest::READ && procedure.take_request() == RtcRequest::NONE,
        "check: the chip read when it begins, once");
  procedure.report_read(true, 4.2f);
  SetupValues live = step(procedure, 12, 0, 0);
  check(live.at("chip") == "running" && live.at("offset") == "+4 s" && live.at("chip_time") == "12:00:04" &&
            live.at("system") == "12:00:00 (network)",
        "check: running, 4 s ahead (" + live.at("chip_time") + ")");
  check(procedure.ready(0), "check: always ready");
  procedure.on_command(0, "write", "press");
  check(procedure.take_request() == RtcRequest::WRITE, "check: written when the system's time is the network's");
  procedure.report_write(true);
  live = step(procedure, 12, 0, 1);
  check(live.at("offset") == "0 s" && live.at("last") == "written", "check: written, no offset");

  // The reading moved the system's time: it is the chip's until the network's comes back
  procedure.set_synced(false);
  procedure.on_command(0, "write", "press");
  live = step(procedure, 12, 0, 2);
  check(procedure.take_request() == RtcRequest::NONE && live.at("last").rfind("refused", 0) == 0 &&
            live.at("system") == "12:00:02 (RTC chip)",
        "check: refused without the network's time (" + live.at("last") + ")");
  procedure.set_synced(true);
  procedure.set_writable(false);
  procedure.on_command(0, "write", "press");
  live = step(procedure, 12, 0, 3);
  check(procedure.take_request() == RtcRequest::NONE && live.at("last") == "refused: this chip cannot be written",
        "check: refused for a chip that cannot be written");

  // Stopped: no time read (its oscillator halted)
  procedure.on_command(0, "read", "press");
  check(procedure.take_request() == RtcRequest::READ, "check: read again");
  procedure.report_read(false, 0);
  live = step(procedure, 12, 0, 4);
  check(live.at("chip") == "stopped (its battery?)" && live.at("offset") == "-" && live.at("chip_time") == "-",
        "check: a stopped chip");
  StepContext unset;
  SetupValues none;
  procedure.on_step(0, unset, none);
  check(none.at("system") == "not set", "check: no system time yet");
}

}  // namespace

int main() {
  test_text();
  test_check();
  std::printf("rtc setup: %d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}

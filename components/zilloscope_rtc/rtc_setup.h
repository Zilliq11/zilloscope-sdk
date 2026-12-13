#pragma once
// The rtc capability's setup assistant (setup.h; PLAN-CAPABILITIES H20), platform-free: a check, nothing kept. It
// reads the RTC chip and shows its state (running, or stopped: its oscillator halted, a missing or dead
// battery), the system's time and where it comes from (the network, or the chip), and the chip's offset from the
// system's time at the last reading; a command writes the system's time into the chip, only when the system's time is
// the network's (never the chip's own time written back).
//
// The procedure measures nothing itself: it asks the platform (take_request), which reads or writes the chip in its own
// loop and reports (report_read, report_write) — the binding on the device (rtc_esphome.h), the simulator's
// imitation of a chip in the simulator.
#include <cstddef>
#include <cstdint>
#include <string>

#include "../zilloscope/setup.h"

namespace zilloscope {

enum class RtcRequest : uint8_t { NONE, READ, WRITE };

class RtcProcedure : public SetupProcedure {
 public:
  RtcProcedure();
  const SetupInfo &info() const override { return info_; }
  void begin(const StepContext &context) override;
  void on_step(size_t index, const StepContext &context, SetupValues &live) override;
  void on_command(size_t index, const std::string &key, const std::string &value) override;

  // The platform's side
  // Whether the chip can be written (its ESPHome driver has write_time), and whether the system's time is the
  // network's (synced, and not moved by a reading of the chip since).
  void set_writable(bool writable) { writable_ = writable; }
  void set_synced(bool synced) { synced_ = synced; }
  // The request of the session, taken once (NONE without one)
  RtcRequest take_request();
  // A reading: whether the chip gave a time (false: its oscillator halted, or it does not answer), and its offset from
  // the system's time just before, in seconds (positive: ahead)
  void report_read(bool running, float offset_s);
  void report_write(bool ok);

 private:
  enum class Chip : uint8_t { UNKNOWN, RUNNING, STOPPED };
  SetupInfo info_;
  RtcRequest request_{RtcRequest::NONE};
  Chip chip_{Chip::UNKNOWN};
  float offset_s_{0};
  bool writable_{false}, synced_{false};
  std::string last_;
};

// "+2 s", "-0.5 s", "0 s": an offset as shown; within the chip's whole seconds (under 1 s) it is "0 s"
std::string rtc_offset_text(float offset_s);
// "HH:MM:SS" of a time of day in seconds, shifted by `offset_s` (wrapped around midnight)
std::string rtc_time_text(int32_t seconds_of_day, float offset_s);

}  // namespace zilloscope

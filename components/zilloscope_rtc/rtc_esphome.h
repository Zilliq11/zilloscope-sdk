#pragma once
// Binding of the rtc capability (__init__.py): a real-time clock of its own (a time source of a chip), present once it
// has given the system a valid time. It also serves the RTC's setup assistant (rtc_setup.h), in its loop: a reading
// (the source's update(): every RTC driver of ESPHome reads its chip there, and sets the system's time from it when
// they differ by more than a second), timed against the system's time just before, and a writing (the driver's
// write_time, given by __init__.py for the platforms that have it).
#include <sys/time.h>

#include <cmath>
#include <functional>

#include "esphome/components/time/real_time_clock.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include "../zilloscope/capability_esphome.h"
#include "rtc_extension.h"

namespace esphome::zilloscope_esphome {

class RtcBinding : public CapabilityBinding {
 public:
  RtcBinding() : CapabilityBinding(::zilloscope::Capability::RTC) {}
  void set_time(time::RealTimeClock *time) { this->time_ = time; }
  void set_writer(std::function<void()> writer) { this->writer_ = std::move(writer); }
  void setup() override {
    this->set_present_(false);
    // Called when the RTC sets the system time: never for a halted oscillator (its driver refuses to read it)
    this->time_->add_on_time_sync_callback([this] {
      this->set_present_(true);
      this->chip_synced_ = true;
    });
    // The display's time source (Home Assistant's, the network's): the system's time is its own after each sync
    this->network_ = this->parent_->time_source();
    if (this->network_ != nullptr && this->network_ != this->time_)
      this->network_->add_on_time_sync_callback([this] { this->network_synced_ = true; });
  }
  void loop() override {
    ::zilloscope::Controller *controller = this->parent_->controller();
    if (controller == nullptr)
      return;
    if (this->extension_ == nullptr)  // the binding registers it: always a RtcExtension
      this->extension_ = static_cast<::zilloscope::RtcExtension *>(controller->extension("rtc"));
    if (this->extension_ == nullptr)
      return;
    ::zilloscope::RtcProcedure &procedure = this->extension_->procedure();
    procedure.set_writable(this->writer_ != nullptr);
    procedure.set_synced(this->network_synced_);
    switch (procedure.take_request()) {
      case ::zilloscope::RtcRequest::READ:
        this->read_(procedure);
        break;
      case ::zilloscope::RtcRequest::WRITE:
        if (this->writer_ != nullptr && this->network_synced_) {
          this->writer_();
          procedure.report_write(true);
        } else {
          procedure.report_write(false);
        }
        break;
      default:
        break;
    }
  }
  void dump_config() override {
    ESP_LOGCONFIG("zilloscope.rtc", "Capability rtc: a time source of its own%s",
                  this->writer_ != nullptr ? ", written by its setup assistant" : "");
  }

 protected:
  static double now_s_() {
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    return double(tv.tv_sec) + double(tv.tv_usec) / 1e6;
  }

  // Reads the chip: its offset is the jump it gives the system's time (none within a second: the driver leaves it)
  void read_(::zilloscope::RtcProcedure &procedure) {
    const double before = now_s_();
    const uint32_t start_us = micros();
    this->chip_synced_ = false;
    this->time_->update();
    const double expected = before + double(micros() - start_us) / 1e6;
    if (!this->chip_synced_) {
      procedure.report_read(false, 0);
      return;
    }
    const float offset = float(now_s_() - expected);
    if (std::fabs(offset) >= 1.0f && this->network_ != nullptr && this->network_ != this->time_) {
      // The system's time is the chip's now: the network's asked for again
      this->network_synced_ = false;
      this->network_->update();
    }
    procedure.report_read(true, offset);
  }

  time::RealTimeClock *time_{nullptr};
  time::RealTimeClock *network_{nullptr};
  std::function<void()> writer_;
  ::zilloscope::RtcExtension *extension_{nullptr};
  bool chip_synced_{false}, network_synced_{false};
};

}  // namespace esphome::zilloscope_esphome

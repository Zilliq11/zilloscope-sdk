#pragma once
// The memory card (the sd capability, capabilities.h): ESPHome has no component for it, so this one drives it with the
// ESP-IDF's SDMMC host (1 line) and FAT, mounted at /sd. The images of the web channel's "sd" volume
// (storage_feature.h) are .zsi files in /sd/zilloscope, the device's and the simulator's format
// (zilloscope_web/file_image_store.h).
//
// Every access to the card happens in a task of its own: a write or a read takes tens of milliseconds, which ESPHome's
// loop, where the display draws its steps, must not wait for. The loop's side (SdImageStore's ImageStore calls) keeps
// the list of the images and the card's room in memory, queues the writes (begin, append, commit, remove) and asks
// for reads (read_later); poll(), in the loop, takes what the task did. A write the task could not finish takes its
// image out of the list afterwards.
//
// No card-detect pin: the task looks for the card every 2 s, mounts it when it comes, unmounts it when it no longer
// answers. Never formatted: a card that cannot be mounted stays out.
//
// The setup assistant (sd_setup.h) gets the card's state from it (card()) and has it test the card (a witness file,
// in the task) or eject it: unmounted, then only probed (never mounted) until it no longer answers, taken out.
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "esphome/core/component.h"
#include "esp_err.h"
#include "sd_protocol_types.h"  // sdmmc_card_t

#include "../zilloscope/capability_esphome.h"
#include "../zilloscope_web/file_image_store.h"
#include "../zilloscope_web/zilloscope_web_esphome.h"
#include "sd_extension.h"


namespace esphome::zilloscope_esphome {

struct SdPins {
  int clk, cmd, d0, d3;  // 1-line SD mode; D3 held high (else the card would answer in SPI mode)
};

class SdImageStore : public ::zilloscope::ImageStore {
 public:
  // Starts the task (on the other core than ESPHome's loop when there is one).
  bool start(const SdPins &pins);
  // In ESPHome's loop: what the task did; `changed` called when the card came, went, or lost an image.
  void poll();
  std::function<void()> changed;

  std::vector<::zilloscope::StoredImageInfo> list() override { return this->index_.images(); }
  bool exists(const std::string &id) override;
  bool begin(const ::zilloscope::StoredImageInfo &info, size_t length) override;
  bool append(const uint8_t *data, size_t length) override;
  bool commit() override;
  void abort() override;
  // Waits for the task (at most 3 s): only for the HTTP fallback, whose answer is due on return.
  bool read(const std::string &id, size_t length, std::vector<uint8_t> &out) override;
  bool remove(const std::string &id) override;
  size_t used() override { return this->used_; }
  size_t total() override { return this->total_; }
  bool available() override { return this->available_; }
  bool reads_later() const override { return true; }
  bool read_later(const std::string &id, size_t length, std::function<void(const uint8_t *pixels)> done) override;

  // The setup assistant's: the card as the loop knows it; a witness test and an eject, answered to `tested` and
  // `ejected` in poll()
  const ::zilloscope::SdCard &card() const { return this->card_state_; }
  bool test();
  bool eject();
  std::function<void(const ::zilloscope::SdWitness &)> tested;
  std::function<void(bool)> ejected;

 protected:
  // What the loop asks the task to do, in order.
  struct Op {
    enum Kind { BEGIN, APPEND, COMMIT, ABORT, READ, REMOVE, TEST, EJECT } kind;
    ::zilloscope::StoredImageInfo info;  // BEGIN; READ and REMOVE: its id
    size_t length = 0;                   // BEGIN, READ
    std::vector<uint8_t> data;           // APPEND
    uint32_t token = 0;                  // READ
  };
  // What the task tells the loop.
  struct Event {
    enum Kind { MOUNTED, UNMOUNTED, ROOM, LOST, READ, LOOKED, TESTED, EJECTED } kind;
    std::vector<::zilloscope::StoredImageInfo> images;  // MOUNTED
    uint64_t used = 0, total = 0;                       // MOUNTED, ROOM
    std::string id;                                     // LOST
    uint32_t token = 0;                                 // READ
    bool ok = false;                                    // READ, EJECTED
    std::vector<uint8_t> data;                          // READ
    std::string file_system;                            // MOUNTED
    ::zilloscope::SdCard::State state = ::zilloscope::SdCard::NONE;  // LOOKED: no card mounted, and why
    ::zilloscope::SdWitness witness;                    // TESTED
  };

  static void task_(void *self);
  void run_();
  void work_(Op &op);
  void look_for_card_();
  bool mount_();
  void unmount_();
  bool probe_();  // whether a card answers, without mounting it
  void looked_(::zilloscope::SdCard::State state);
  void tell_(Event *event);
  void tell_room_();
  bool ask_(Op *op);
  void handle_(Event &event);

  // The task's
  SdPins pins_{};
  sdmmc_card_t *card_ = nullptr;
  esp_err_t mount_error_ = ESP_OK;  // the last failure to mount, told once (the task's only)
  std::unique_ptr<::zilloscope::FileImageStore> files_;
  bool writing_ok_ = false;
  bool ejected_ = false;  // ejected, not taken out yet
  ::zilloscope::SdCard::State looked_state_ = ::zilloscope::SdCard::NONE;
  // Between the two
  QueueHandle_t ops_ = nullptr;
  QueueHandle_t events_ = nullptr;
  // The loop's
  bool available_ = false;
  ::zilloscope::ImageIndex index_;
  size_t used_ = 0, total_ = 0;
  ::zilloscope::SdCard card_state_;
  bool writing_ = false;
  ::zilloscope::StoredImageInfo writing_info_;  // its length: the pixels'
  uint32_t next_token_ = 1;
  bool changed_ = false;
  std::map<uint32_t, std::function<void(const uint8_t *)>> reads_;
};

// zilloscope_sd: the card's binding. The sd capability present while a card is mounted; its images, the "sd" volume
// of the display's page (zilloscope_web).
class SdBinding : public CapabilityBinding {
 public:
  SdBinding() : CapabilityBinding(::zilloscope::Capability::SD) {}
  void set_pins(int clk, int cmd, int d0, int d3) { this->pins_ = SdPins{clk, cmd, d0, d3}; }
  void set_web(zilloscope_web_esphome::ZilloscopeWebComponent *web) { this->web_ = web; }
  SdImageStore *store() { return &this->store_; }
  void setup() override;
  void loop() override;
  void dump_config() override;

 protected:
  SdPins pins_{};
  SdImageStore store_;
  zilloscope_web_esphome::ZilloscopeWebComponent *web_ = nullptr;
  ::zilloscope::SdExtension *extension_ = nullptr;
};

}  // namespace esphome::zilloscope_esphome

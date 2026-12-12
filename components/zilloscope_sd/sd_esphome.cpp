#include "sd_esphome.h"

#include <sys/stat.h>

#include <algorithm>
#include <cstdint>

#include "driver/gpio.h"
#include "driver/sdmmc_host.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "ff.h"
#include "esphome/core/log.h"
#include "sdmmc_cmd.h"
#include "soc/soc_caps.h"

namespace esphome::zilloscope_esphome {

static const char *const TAG = "zilloscope.sd";
static const char *const MOUNT = "/sd";
static const char *const FOLDER = "/sd/zilloscope";
static constexpr TickType_t kLookEvery = pdMS_TO_TICKS(2000);
static constexpr TickType_t kReadWait = pdMS_TO_TICKS(3000);
static constexpr UBaseType_t kQueue = 64;  // a whole image of Megazillo in pieces of 1000 bytes fits

// ---- The loop's side

bool SdImageStore::start(const SdPins &pins) {
  this->pins_ = pins;
  this->ops_ = xQueueCreate(kQueue, sizeof(Op *));
  this->events_ = xQueueCreate(kQueue, sizeof(Event *));
  if (this->ops_ == nullptr || this->events_ == nullptr)
    return false;
  const BaseType_t core = portNUM_PROCESSORS > 1 ? 1 - xPortGetCoreID() : 0;
  return xTaskCreatePinnedToCore(SdImageStore::task_, "zs_sd", 6144, this, 1, nullptr, core) == pdPASS;
}

bool SdImageStore::ask_(Op *op) {
  if (this->ops_ != nullptr && xQueueSend(this->ops_, &op, 0) == pdTRUE)
    return true;
  delete op;
  return false;
}

void SdImageStore::poll() {
  Event *event;
  while (this->events_ != nullptr && xQueueReceive(this->events_, &event, 0) == pdTRUE) {
    this->handle_(*event);
    delete event;
  }
  if (this->changed_) {
    this->changed_ = false;
    if (this->changed)
      this->changed();
  }
}

void SdImageStore::handle_(Event &event) {
  switch (event.kind) {
    case Event::MOUNTED:
      this->available_ = true;
      this->index_.assign(std::move(event.images));
      this->used_ = size_t(event.used);
      this->total_ = size_t(event.total);
      this->card_state_.state = ::zilloscope::SdCard::MOUNTED;
      this->card_state_.file_system = event.file_system;
      this->card_state_.total = event.total;
      this->card_state_.free = event.total - event.used;
      this->changed_ = true;
      break;
    case Event::LOOKED:
      this->card_state_.state = event.state;
      break;
    case Event::TESTED:
      if (this->tested)
        this->tested(event.witness);
      break;
    case Event::EJECTED:
      if (this->ejected)
        this->ejected(event.ok);
      break;
    case Event::UNMOUNTED: {
      this->available_ = false;
      this->index_.clear();
      this->used_ = this->total_ = 0;
      this->card_state_ = ::zilloscope::SdCard();
      this->writing_ = false;
      auto reads = std::move(this->reads_);
      this->reads_.clear();
      for (auto &read : reads)
        read.second(nullptr);
      this->changed_ = true;
      break;
    }
    case Event::ROOM:
      this->used_ = size_t(event.used);
      this->total_ = size_t(event.total);
      this->card_state_.total = event.total;
      this->card_state_.free = event.total - event.used;
      break;
    case Event::LOST: {
      if (this->index_.erase(event.id))
        this->changed_ = true;
      break;
    }
    case Event::READ: {
      auto found = this->reads_.find(event.token);
      if (found == this->reads_.end())
        break;  // the card went meanwhile: already answered
      auto done = std::move(found->second);
      this->reads_.erase(found);
      done(event.ok ? event.data.data() : nullptr);
      break;
    }
  }
}

bool SdImageStore::exists(const std::string &id) { return this->index_.exists(id); }

bool SdImageStore::begin(const ::zilloscope::StoredImageInfo &info, size_t length) {
  this->abort();
  if (!this->available_ || this->used_ + ::zilloscope::zsi_header_size(info) + length + 32768 > this->total_)  // FAT's clusters
    return false;
  auto *op = new Op{Op::BEGIN};
  op->info = info;
  op->length = length;
  if (!this->ask_(op))
    return false;
  this->writing_ = true;
  this->writing_info_ = info;
  this->writing_info_.length = length;
  return true;
}

bool SdImageStore::append(const uint8_t *data, size_t length) {
  if (!this->writing_)
    return false;
  auto *op = new Op{Op::APPEND};
  op->data.assign(data, data + length);
  if (this->ask_(op))
    return true;
  this->abort();
  return false;
}

bool SdImageStore::commit() {
  if (!this->writing_)
    return false;
  this->writing_ = false;
  auto *op = new Op{Op::COMMIT};
  op->info = this->writing_info_;
  if (!this->ask_(op)) {
    this->ask_(new Op{Op::ABORT});
    return false;
  }
  // In the list at once: the task writes it; if it cannot, LOST takes it out
  ::zilloscope::StoredImageInfo replaced;
  if (this->index_.put(this->writing_info_, &replaced))
    this->used_ -= std::min(this->used_, ::zilloscope::zsi_file_size(replaced));
  this->used_ += ::zilloscope::zsi_file_size(this->writing_info_);
  return true;
}

void SdImageStore::abort() {
  if (!this->writing_)
    return;
  this->writing_ = false;
  this->ask_(new Op{Op::ABORT});
}

bool SdImageStore::read_later(const std::string &id, size_t length, std::function<void(const uint8_t *)> done) {
  if (!this->available_ || !this->exists(id))
    return false;
  auto *op = new Op{Op::READ};
  op->info.id = id;
  op->length = length;
  op->token = this->next_token_++;
  const uint32_t token = op->token;
  if (!this->ask_(op))
    return false;
  this->reads_[token] = std::move(done);
  return true;
}

bool SdImageStore::read(const std::string &id, size_t length, std::vector<uint8_t> &out) {
  bool got = false, ok = false;
  const bool asked = this->read_later(id, length, [&](const uint8_t *pixels) {
    got = true;
    if (pixels != nullptr) {
      out.insert(out.end(), pixels, pixels + length);
      ok = true;
    }
  });
  if (!asked)
    return false;
  // Waits for the answer; what the task tells meanwhile is handled as poll() would
  const TickType_t until = xTaskGetTickCount() + kReadWait;
  Event *event;
  while (!got && int32_t(until - xTaskGetTickCount()) > 0 &&
         xQueueReceive(this->events_, &event, until - xTaskGetTickCount()) == pdTRUE) {
    this->handle_(*event);
    delete event;
  }
  if (!got)  // too slow: the answer will be dropped
    for (auto it = this->reads_.begin(); it != this->reads_.end(); ++it)
      if (it->first == this->next_token_ - 1) {
        this->reads_.erase(it);
        break;
      }
  return ok;
}

bool SdImageStore::test() { return this->available_ && this->ask_(new Op{Op::TEST}); }

bool SdImageStore::eject() { return this->available_ && this->ask_(new Op{Op::EJECT}); }

bool SdImageStore::remove(const std::string &id) {
  if (!this->index_.exists(id))
    return false;
  auto *op = new Op{Op::REMOVE};
  op->info.id = id;
  if (!this->ask_(op))
    return false;
  ::zilloscope::StoredImageInfo removed;
  this->index_.erase(id, &removed);
  this->used_ -= std::min(this->used_, ::zilloscope::zsi_file_size(removed));
  return true;
}

// ---- The task's side

void SdImageStore::task_(void *self) { static_cast<SdImageStore *>(self)->run_(); }

void SdImageStore::run_() {
  // Looking for a card every 2 s while none is in would log ESP-IDF's errors each time: they go, a failure is told once
  // below
  for (const char *tag : {"sdmmc_common", "sdmmc_init", "sdmmc_sd", "sdmmc_cmd", "vfs_fat_sdmmc"})
    esp_log_level_set(tag, ESP_LOG_NONE);
  TickType_t looked = xTaskGetTickCount();
  this->look_for_card_();
  for (;;) {
    Op *op;
    if (xQueueReceive(this->ops_, &op, kLookEvery) == pdTRUE) {
      this->work_(*op);
      delete op;
    }
    if (xTaskGetTickCount() - looked >= kLookEvery) {
      looked = xTaskGetTickCount();
      this->look_for_card_();
    }
  }
}

void SdImageStore::tell_(Event *event) { xQueueSend(this->events_, &event, portMAX_DELAY); }

void SdImageStore::tell_room_() {
  uint64_t total = 0, free = 0;
  if (this->card_ == nullptr || esp_vfs_fat_info(MOUNT, &total, &free) != ESP_OK)
    return;
  auto *event = new Event{Event::ROOM};
  event->used = total - free;
  event->total = total;
  this->tell_(event);
}

void SdImageStore::work_(Op &op) {
  auto *files = this->files_.get();
  switch (op.kind) {
    case Op::BEGIN:
      this->writing_ok_ = files != nullptr && files->begin(op.info, op.length);
      break;
    case Op::APPEND:
      if (this->writing_ok_)
        this->writing_ok_ = files != nullptr && files->append(op.data.data(), op.data.size());
      break;
    case Op::COMMIT: {
      const bool ok = this->writing_ok_ && files != nullptr && files->commit();
      this->writing_ok_ = false;
      if (!ok) {
        if (files != nullptr)
          files->abort();
        ESP_LOGW(TAG, "Image %s not written on the card", op.info.id.c_str());
        auto *event = new Event{Event::LOST};
        event->id = op.info.id;
        this->tell_(event);
      }
      this->tell_room_();
      break;
    }
    case Op::ABORT:
      if (files != nullptr)
        files->abort();
      this->writing_ok_ = false;
      break;
    case Op::READ: {
      auto *event = new Event{Event::READ};
      event->token = op.token;
      event->data.reserve(op.length);
      event->ok = files != nullptr && files->read(op.info.id, op.length, event->data);
      this->tell_(event);
      break;
    }
    case Op::REMOVE:
      if (files != nullptr)
        files->remove(op.info.id);
      this->tell_room_();
      break;
    case Op::TEST: {
      auto *event = new Event{Event::TESTED};
      if (this->card_ != nullptr)
        event->witness = ::zilloscope::sd_witness_test(FOLDER, ::zilloscope::kWitnessBytes,
                                                       [] { return double(esp_timer_get_time()) / 1000.0; });
      else
        event->witness.error = "no card mounted";
      this->tell_(event);
      this->tell_room_();
      break;
    }
    case Op::EJECT: {
      auto *event = new Event{Event::EJECTED};
      event->ok = this->card_ != nullptr;
      if (event->ok) {
        ESP_LOGI(TAG, "Card ejected: it can be taken out");
        this->unmount_();
        this->ejected_ = true;
        this->tell_(new Event{Event::UNMOUNTED});
        this->looked_(::zilloscope::SdCard::EJECTED);
      }
      this->tell_(event);
      break;
    }
  }
}

void SdImageStore::looked_(::zilloscope::SdCard::State state) {
  if (state == this->looked_state_)
    return;
  this->looked_state_ = state;
  auto *event = new Event{Event::LOOKED};
  event->state = state;
  this->tell_(event);
}

void SdImageStore::look_for_card_() {
  if (this->card_ != nullptr) {
    if (sdmmc_get_status(this->card_) == ESP_OK)
      return;
    ESP_LOGI(TAG, "Card taken out");
    this->unmount_();
    this->tell_(new Event{Event::UNMOUNTED});
    this->looked_(::zilloscope::SdCard::NONE);
    return;
  }
  if (this->ejected_) {  // left alone until taken out
    if (this->probe_())
      return;
    ESP_LOGI(TAG, "Ejected card taken out");
    this->ejected_ = false;
    this->looked_(::zilloscope::SdCard::NONE);
    return;
  }
  if (!this->mount_()) {
    this->looked_(this->mount_error_ == ESP_OK || this->mount_error_ == ESP_ERR_TIMEOUT
                      ? ::zilloscope::SdCard::NONE
                      : ::zilloscope::SdCard::UNREADABLE);
    return;
  }
  this->looked_state_ = ::zilloscope::SdCard::MOUNTED;
  uint64_t total = 0, free = 0;
  esp_vfs_fat_info(MOUNT, &total, &free);
  auto *event = new Event{Event::MOUNTED};
  FATFS *fs = nullptr;
  DWORD free_clusters = 0;
  if (f_getfree("0:", &free_clusters, &fs) == FR_OK && fs != nullptr)
    event->file_system = fs->fs_type == FS_FAT32 ? "FAT32" : fs->fs_type == FS_FAT16 ? "FAT16" : "FAT12";
  event->images = this->files_->list();
  event->used = total - free;
  event->total = total;
  ESP_LOGI(TAG, "Card in: %u images, %llu of %llu MB used", unsigned(event->images.size()),
           (unsigned long long) (event->used >> 20), (unsigned long long) (total >> 20));
  this->tell_(event);
}

// The SDMMC host and its slot, 1 line, on the binding's pins
static void sd_host(const SdPins &pins, sdmmc_host_t &host, sdmmc_slot_config_t &slot) {
  // D3 high: the card stays in SD mode (low at its first command, it would answer in SPI mode)
  if (pins.d3 >= 0) {
    gpio_reset_pin(gpio_num_t(pins.d3));
    gpio_set_direction(gpio_num_t(pins.d3), GPIO_MODE_INPUT);
    gpio_pullup_en(gpio_num_t(pins.d3));
  }
  host = SDMMC_HOST_DEFAULT();
  host.max_freq_khz = SDMMC_FREQ_DEFAULT;
  slot = SDMMC_SLOT_CONFIG_DEFAULT();
  slot.width = 1;
#ifdef SOC_SDMMC_USE_GPIO_MATRIX  // the ESP32-S3: any pins; the ESP32's are fixed (the YAML must give those)
  slot.clk = gpio_num_t(pins.clk);
  slot.cmd = gpio_num_t(pins.cmd);
  slot.d0 = gpio_num_t(pins.d0);
  slot.d1 = slot.d2 = slot.d3 = GPIO_NUM_NC;
  slot.d4 = slot.d5 = slot.d6 = slot.d7 = GPIO_NUM_NC;
#endif
  slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
}

bool SdImageStore::probe_() {
  sdmmc_host_t host;
  sdmmc_slot_config_t slot;
  sd_host(this->pins_, host, slot);
  if (host.init() != ESP_OK)
    return false;
  bool answers = false;
  if (sdmmc_host_init_slot(host.slot, &slot) == ESP_OK) {
    sdmmc_card_t card{};
    answers = sdmmc_card_init(&host, &card) == ESP_OK;
  }
  host.deinit();
  return answers;
}

bool SdImageStore::mount_() {
  sdmmc_host_t host;
  sdmmc_slot_config_t slot;
  sd_host(this->pins_, host, slot);
  esp_vfs_fat_mount_config_t mount{};
  mount.format_if_mount_failed = false;  // never: the card may hold someone's files
  mount.max_files = 3;
  mount.allocation_unit_size = 16 * 1024;
  sdmmc_card_t *card = nullptr;
  const esp_err_t error = esp_vfs_fat_sdmmc_mount(MOUNT, &host, &slot, &mount, &card);
  if (error != ESP_OK) {  // no card (looked for again in 2 s), or one without a FAT file system
    if (error != this->mount_error_ && error != ESP_ERR_TIMEOUT)  // a card is in, but not readable: told once
      ESP_LOGW(TAG, "A card that cannot be mounted (%s): FAT32 only, never formatted here", esp_err_to_name(error));
    this->mount_error_ = error;
    return false;
  }
  this->mount_error_ = ESP_OK;
  this->card_ = card;
  mkdir(FOLDER, 0775);
  this->files_.reset(new ::zilloscope::FileImageStore(FOLDER, SIZE_MAX));  // the room: the card's (tell_room_)
  if (!this->files_->open()) {
    ESP_LOGW(TAG, "Card in, but %s cannot be read", FOLDER);
    this->unmount_();
    return false;
  }
  return true;
}

void SdImageStore::unmount_() {
  this->files_.reset();  // closes and forgets what it was writing
  this->writing_ok_ = false;
  if (this->card_ != nullptr)
    esp_vfs_fat_sdcard_unmount(MOUNT, this->card_);
  this->card_ = nullptr;
}

// ---- The binding

void SdBinding::setup() {
  this->store_.changed = [this] {
    this->set_present_(this->store_.available());
    if (this->web_ != nullptr)
      this->web_->storage_volumes_changed();
  };
  this->set_present_(false);
  if (!this->store_.start(this->pins_)) {
    ESP_LOGE(TAG, "No task for the card");
    this->mark_failed();
  }
}

void SdBinding::loop() {
  this->store_.poll();
  if (this->extension_ == nullptr) {
    ::zilloscope::Controller *controller = this->parent_->controller();
    if (controller == nullptr)
      return;
    // The binding registers it: always an SdExtension
    this->extension_ = static_cast<::zilloscope::SdExtension *>(controller->extension("sd"));
    if (this->extension_ == nullptr)
      return;
    ::zilloscope::SdProcedure *procedure = &this->extension_->procedure();
    this->store_.tested = [procedure](const ::zilloscope::SdWitness &witness) { procedure->report_test(witness); };
    this->store_.ejected = [procedure](bool ok) { procedure->report_eject(ok); };
  }
  ::zilloscope::SdProcedure &procedure = this->extension_->procedure();
  procedure.set_card(this->store_.card());
  switch (procedure.take_request()) {
    case ::zilloscope::SdRequest::TEST:
      if (!this->store_.test())
        procedure.report_test(::zilloscope::SdWitness{false, 0, 0, "no card mounted"});
      break;
    case ::zilloscope::SdRequest::EJECT:
      if (!this->store_.eject())
        procedure.report_eject(false);
      break;
    default:
      break;
  }
}

void SdBinding::dump_config() {
  ESP_LOGCONFIG(TAG, "Capability sd: a memory card, SDMMC 1 line (CLK %d, CMD %d, D0 %d, D3 %d), FAT at %s",
                this->pins_.clk, this->pins_.cmd, this->pins_.d0, this->pins_.d3, MOUNT);
}

}  // namespace esphome::zilloscope_esphome

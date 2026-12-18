#include "zilloscope_esphome.h"
#include "service_adapter_esphome.h"
#include "hash.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <new>
#include <sys/time.h>

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/components/api/api_server.h"
#include "esphome/core/log.h"
#ifdef USE_ZILLOSCOPE_OTA_LIGHT
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif
#ifdef USE_ESP32
#include <lwip/pbuf.h>
#include <lwip/tcpip.h>
#include <lwip/udp.h>
#endif
#ifdef USE_ZILLOSCOPE_REMOTE_ICONS
#include <esp_heap_caps.h>
#endif

namespace esphome::zilloscope_esphome {

static const char *const TAG = "zilloscope";
// The core's extension (extension.h): its entities are the zilloscope: block's (__init__.py, CORE_ENTITIES).
static const char *const kCore = ::zilloscope::kCoreExtension;

// A percentage as the number entities take it ("%g").
static std::string percent_text(float percent) {
  char text[24];
  std::snprintf(text, sizeof(text), "%g", double(percent));
  return text;
}

// The screens, modes and effects of the YAML, refused one by one if the registry does not know them (the schema
// checks them first: a refusal here means a component's Python and C++ registrations differ).
bool ZilloscopeComponent::configure_() {
  bool ok = true;
  for (const auto &screen : this->screens_)
    if (!this->controller_->set_screen(screen.name, screen.type, screen.params)) {
      ESP_LOGE(TAG, "Screen %s: type %s refused", screen.name.c_str(), screen.type.c_str());
      ok = false;
    }
  for (const auto &icon : this->remote_icons_)  // before the modes: they find them by name
    if (!this->controller_->add_remote_icon(icon.name, icon.type, icon.params)) {
      ESP_LOGE(TAG, "Icon %s: %s refused", icon.name.c_str(), icon.type.c_str());
      ok = false;
    }
  for (const auto &mode : this->modes_)
    if (!this->controller_->add_mode(mode.name, mode.type, mode.params)) {
      ESP_LOGE(TAG, "Mode %s: type %s refused", mode.name.c_str(), mode.type.c_str());
      ok = false;
    }
  for (const auto &effect : this->effects_)
    if (!this->controller_->add_effect(effect.name, effect.type, effect.params)) {
      ESP_LOGE(TAG, "Effect %s: type %s refused", effect.name.c_str(), effect.type.c_str());
      ok = false;
    }
  if (!this->controller_->ready()) {
    ESP_LOGE(TAG, "A screen slot has no screen, or there is no mode");
    ok = false;
  }
  this->screens_.clear();
  this->modes_.clear();
  this->effects_.clear();
  this->remote_icons_.clear();
  return ok;
}

// The Home Assistant values the modes read, each stored under its key (mode.h, InputSpec).
void ZilloscopeComponent::subscribe_inputs_() {
#ifdef USE_API
  for (const auto &spec : this->controller_->inputs()) {
    const std::string key = spec.key;
    api::global_api_server->subscribe_home_assistant_state(
        spec.entity, optional<std::string>(spec.attribute),
        std::function<void(StringRef)>([this, key](StringRef state) { this->controller_->set_input(key, state.str()); }));
  }
#endif
}

void ZilloscopeComponent::setup() {
  if (this->display_->get_width() != this->config_.width || this->display_->get_height() != this->config_.height)
    ESP_LOGW(TAG, "The display is %dx%d, the screens are drawn for %ux%u", this->display_->get_width(),
             this->display_->get_height(), (unsigned) this->config_.width, (unsigned) this->config_.height);
  this->controller_ = std::make_unique<::zilloscope::Controller>(this->config_, this->registry_);
  if (!this->configure_()) {
    // No controller: the entities, the buttons and the web page (controller()) see none, rather than a controller
    // half configured and never set up.
    this->controller_.reset();
    this->mark_failed();
    return;
  }
#ifdef USE_ZILLOSCOPE_REMOTE_ICONS
  if (!this->icon_downloader_.start())
    ESP_LOGE(TAG, "Icons: the download task could not start");
#endif
  // The extensions without hardware, and where every extension publishes its entities (extension.h).
  for (const std::string &name : this->extensions_)
    if (!this->controller_->add_extension(name))
      ESP_LOGW(TAG, "Extension %s: no implementation registered", name.c_str());
  this->controller_->set_extension_publisher(
      [this](const std::string &extension, const std::string &key, const std::string &value) {
        this->publish_extension(extension, key, value);
      });
  // The declared settings, read back by the controller's setup() (settings_store.h).
  this->controller_->set_settings_store(&this->settings_store_);
  for (const ExtensionSetting &setting : this->extension_settings_)
    this->controller_->add_extension_setting(setting.extension, setting.key, setting.initial, setting.version);
  for (const SetupDefault &value : this->setup_defaults_)
    this->controller_->add_setup_default(value.extension, value.key, value.value);
  this->high_frequency_.start();
  if (this->effect_timing_)
    this->controller_->set_timing_clock([]() -> uint32_t { return micros(); });
  // The core's entities: what Home Assistant setting one does, and the controller's published states to its text
  // sensors.
  this->core_entities_ = std::make_unique<::zilloscope::CoreEntities>(
      *this->controller_, ::zilloscope::CoreEntities::Hooks{[this](float percent) { this->on_brightness(percent); },
                                                            [this](bool on) { this->on_display(on); }});
  this->controller_->set_state_listener([this](const char *key, const std::string &value) {
    if (this->publish_paused_)
      return;
    if (const char *sensor = ::zilloscope::CoreEntities::sensor_of(key))
      this->publish_extension(kCore, sensor, value);
  });

  // Stream mode: E1.31 received here, decided by the controller.
  this->setup_e131_();

  // The frames are pushed by loop(): the display must not redraw on its own. ESPHome's 888 blocks are b, g, r in
  // memory (the LVGL layout, for every driver: the base per pixel copy as hub75's block copy), the canvas is r, g, b:
  // swapped into a buffer of the same size.
  this->display_->set_writer([this](display::Display &it) {
    const auto &canvas = this->controller_->frame();
    const size_t size = size_t(canvas.width()) * size_t(canvas.height()) * 3;
    if (this->frame_bgr_.size() != size)
      this->frame_bgr_.resize(size);
    const uint8_t *rgb = canvas.data();
    uint8_t *bgr = this->frame_bgr_.data();
    for (size_t i = 0; i < size; i += 3) {
      bgr[i] = rgb[i + 2];
      bgr[i + 1] = rgb[i + 1];
      bgr[i + 2] = rgb[i];
    }
    it.draw_pixels_at(0, 0, canvas.width(), canvas.height(), bgr, display::COLOR_BITNESS_888, false);
  });

  // The extensions' services (service_adapter_esphome.h), the core's included: handed to their extension, the core's
  // to the controller (Controller::extension_service).
#ifdef USE_API_CUSTOM_SERVICES
  for (const ExtensionService &service : this->extension_services_) {
    const std::string extension = service.extension;
    ServiceAdapter::add(service.info, [this, extension](const char *name, const ::zilloscope::ServiceArgs &args) {
      if (this->controller_ == nullptr || !this->controller_->extension_service(extension, name, args))
        ESP_LOGW(TAG, "Service %s (extension %s) refused", name, extension.c_str());
    });
  }
#endif

  this->subscribe_inputs_();

  // Brightness and display power, as kept before the reboot (the number's preference is its entity's, as when it had
  // a class of its own: the value kept by an older firmware is read back).
  float percent = 100.0f;
  if (EntityBase *number = this->core_entity_("brightness_number")) {
    this->brightness_pref_ = number->make_entity_preference<float>();
    float saved;
    if (this->brightness_pref_.load(&saved) && saved >= 0.0f && saved <= 100.0f)
      percent = saved;
  }
  this->controller_->set_brightness_percent(percent);
  this->publish_extension(kCore, "brightness_number", percent_text(percent));
  bool on = true;
  if (EntityBase *display = this->core_entity_("display_switch"))
    on = static_cast<switch_::Switch *>(display)->get_initial_state_with_restore_mode().value_or(true);
  this->controller_->set_display_on(on);
  this->publish_extension(kCore, "display_switch", on ? "true" : "false");
  this->apply_brightness_();
  this->publish_extension(kCore, "notification_text", this->core_entities_->notification_text());
  this->publish_extension(kCore, "notification_type", this->core_entities_->notification_type());

  this->controller_->setup();
#ifdef USE_OTA_STATE_LISTENER
  ota::get_global_ota_callback()->add_global_state_listener(this);
#endif
}

#ifdef USE_OTA_STATE_LISTENER
void ZilloscopeComponent::on_ota_global_state(ota::OTAState state, float progress, uint8_t error,
                                              ota::OTAComponent *component) {
  switch (state) {
    case ota::OTA_STARTED:
      if (this->ota_active_)
        return;
      this->ota_active_ = true;
      this->ota_progress_ = 0;
      this->controller_->on_ota_start();  // published from the loop: the state changes to "ota"
      this->publish_paused_ = true;
      this->ota_frame_(0);
#ifdef USE_ZILLOSCOPE_OTA_LIGHT
      if (this->ota_light_ != nullptr) {
        this->ota_task_run_ = true;
        this->ota_task_alive_ = true;
        // Core 0: ESPHome's loop, which receives the update and writes the flash, runs on core 1 with ESP-IDF.
        // Priority 1: Wi-Fi, timers and lwIP all come first.
        if (xTaskCreatePinnedToCore(&ZilloscopeComponent::ota_task_, "zs_ota", 4096, this, 1, nullptr, 0) != pdPASS) {
          this->ota_task_run_ = false;
          this->ota_task_alive_ = false;
          ESP_LOGW(TAG, "OTA: no display task, the progress only");
        }
      }
#endif
      break;
    case ota::OTA_IN_PROGRESS:
      if (!this->ota_active_)
        return;
      this->ota_progress_ = progress / 100.0f;
      if (!this->ota_task_alive_)
        this->ota_frame_(this->ota_progress_);
      break;
    case ota::OTA_COMPLETED:
    case ota::OTA_ERROR:
    case ota::OTA_ABORT: {
      if (!this->ota_active_)
        return;  // a failed handshake: nothing was shown
      this->ota_stop_task_();
      const bool success = state == ota::OTA_COMPLETED;
      this->controller_->on_ota_end(success);
      if (!this->ota_task_alive_)  // else the task, late to stop, still draws: not two at once
        this->ota_frame_(success ? 1.0f : this->ota_progress_.load());
      this->ota_active_ = false;
      if (!success) {  // no reboot: back to the mode after a moment on the error
        this->set_timeout("zs_ota_resume", 3000, [this]() {
          this->publish_paused_ = false;
          this->controller_->on_ota_resume();
        });
      }
      break;
    }
  }
}

void ZilloscopeComponent::ota_frame_(float progress) {
  this->controller_->on_ota_progress(progress);
  const uint32_t step = this->current_step_();
  if (step != this->last_step_) {
    this->last_step_ = step;
    this->controller_->tick(step);
  }
  // The writer copies the frame. With an addressable light, its pixels are set and a write is scheduled for the
  // light's loop, which the OTA blocks: the frame is sent here. The first update runs on the loop task and enables
  // the light's loop; it stays enabled (the write it waits for never runs), so later updates from the task do not
  // touch the loop list.
  this->display_->update();
#ifdef USE_ZILLOSCOPE_OTA_LIGHT
  if (this->ota_light_ != nullptr) {
    // The strip drops (and schedules for the next loop) a frame sent within its refresh time: keep 20 ms apart.
    while (micros() - this->ota_last_push_us_ < 20000)
      delay(1);
    static_cast<light::AddressableLight *>(this->ota_light_->get_output())->write_state(this->ota_light_);
    this->ota_last_push_us_ = micros();
  }
#endif
}

void ZilloscopeComponent::ota_stop_task_() {
  if (!this->ota_task_alive_)
    return;
  this->ota_task_run_ = false;
  const uint32_t start = millis();
  while (this->ota_task_alive_ && millis() - start < 500)
    delay(5);
  if (this->ota_task_alive_)
    ESP_LOGW(TAG, "OTA: the display task did not stop");
}

#ifdef USE_ZILLOSCOPE_OTA_LIGHT
// At the display's pace (a step, 33 ms): the OTA screen with the progress moving on between two callbacks at the
// rate of the last two, never beyond the next one, never backwards (they come about once per second).
void ZilloscopeComponent::ota_task_(void *arg) {
  auto *self = static_cast<ZilloscopeComponent *>(arg);
  float last = 0, previous = 0, shown = 0;
  uint32_t last_ms = millis(), previous_ms = last_ms;
  while (self->ota_task_run_) {
    const float progress = self->ota_progress_;
    const uint32_t now = millis();
    if (progress != last) {
      previous = last, previous_ms = last_ms;
      last = progress, last_ms = now;
    }
    float target = last;
    if (last > previous && last_ms != previous_ms)
      target += std::min((last - previous) * float(now - last_ms) / float(last_ms - previous_ms), last - previous);
    shown = std::max(shown, std::min(1.0f, target));
    self->ota_frame_(shown);
    vTaskDelay(pdMS_TO_TICKS(::zilloscope::kStepMs));
  }
  self->ota_task_alive_ = false;
  vTaskDelete(nullptr);
}
#endif
#endif

void ZilloscopeComponent::on_brightness(float percent) {
  if (!this->controller_)  // setup() failed
    return;
  this->controller_->set_brightness_percent(percent);
  percent = this->controller_->brightness_percent();
  this->brightness_pref_.save(&percent);
  this->publish_extension(kCore, "brightness_number", percent_text(percent));
  this->apply_brightness_();
}

void ZilloscopeComponent::on_display(bool on) {
  if (!this->controller_)  // setup() failed
    return;
  this->controller_->set_display_on(on);
  this->publish_extension(kCore, "display_switch", on ? "true" : "false");
  this->apply_brightness_();
}

void ZilloscopeComponent::apply_brightness_() {
  if (this->brightness_writer_)
    this->brightness_writer_(this->controller_->brightness());
}

EntityBase *ZilloscopeComponent::core_entity_(const char *key) const {
  for (const LinkedEntity &linked : this->extension_entities_)
    if (linked.extension == kCore && linked.key == key)
      return linked.entity;
  return nullptr;
}

void ZilloscopeComponent::loop() {
  this->read_e131_();
  // During an OTA the display is the OTA's (ota_frame_, from its callbacks or its task): an OTA that does not block
  // the loop (web_server's) would otherwise have both drawing at once, on two cores, without a lock.
  if (this->ota_active_ || this->ota_task_alive_)
    return;
  const uint32_t step = this->current_step_();
  if (step == this->last_step_)
    return;
  if (this->effect_timing_)
    this->report_effect_timing_(step);
  this->last_step_ = step;
  this->update_time_();
  this->update_capabilities_();
#ifdef USE_API
  // Home Assistant's connection (Controller::set_api_connected): a client subscribed to the states, not the
  // dashboard's log reader; without one for ha_grace, its values become "unavailable".
  this->controller_->set_api_connected(api::global_api_server != nullptr &&
                                       api::global_api_server->is_connected(true));
#endif
  this->controller_->tick(step);
  this->display_->update();  // runs the writer above, then flips the buffers of hub75
#ifdef USE_ZILLOSCOPE_REMOTE_ICONS
  this->serve_icons_();
#endif
}

#ifdef USE_ZILLOSCOPE_REMOTE_ICONS
std::string ZilloscopeComponent::homeassistant_base_() const {
  if (!this->homeassistant_url_.empty())
    return this->homeassistant_url_;
#ifdef USE_API
  // The API client Home Assistant connects as ("Home Assistant 2026.12.1"), on its usual port; not the dashboard's
  // log reader nor another client of the API.
  if (api::global_api_server == nullptr)
    return std::string();
  for (const auto &client : api::global_api_server->active_clients()) {
    const char *name = client->get_name();
    if (name == nullptr || std::strncmp(name, "Home Assistant", 14) != 0)
      continue;
    std::array<char, socket::SOCKADDR_STR_LEN> peer{};
    client->get_peername_to(peer);
    if (peer[0] == '\0')
      continue;
    const std::string host(peer.data());
    return "http://" + (host.find(':') != std::string::npos ? "[" + host + "]" : host) + ":8123";
  }
#endif
  return std::string();
}

void ZilloscopeComponent::serve_icons_() {
  // The controller keeps those relative to Home Assistant until its address is known
  std::string base;
  auto home_assistant = [this, &base] {
    base = this->homeassistant_base_();
    return base;
  };
  for (::zilloscope::IconRequest &request : this->controller_->network_icon_requests(home_assistant)) {
    if (::zilloscope::relative_to_home_assistant(request.url))
      request.url = base + request.url;
    ESP_LOGD(TAG, "Icon %s: fetching %s", request.name.c_str(), request.url.c_str());
    this->icon_downloader_.submit(request);
  }
  // One a loop: decoding a large image takes a while, the next frame comes first.
  IconDownloader::Result result;
  if (!this->icon_downloader_.take(result))
    return;
  const ::zilloscope::IconRequest &request = result.request;
  if (result.status == IconDownloader::Result::UNCHANGED) {
    this->controller_->icon_not_modified(request.name, request.generation);
    ESP_LOGD(TAG, "Icon %s: unchanged", request.name.c_str());
  } else if (result.status == IconDownloader::Result::FAILED) {
    this->controller_->icon_failed(request.name, request.generation);
    ESP_LOGW(TAG, "Icon %s: %s (%s)", request.name.c_str(), result.reason.c_str(), request.url.c_str());
  } else if (request.picture_size > 0) {
    // A picture: decoded by the download task, its pixels handed over.
    const ::zilloscope::ImageResult decoded = this->controller_->picture_decoded(
        request.name, request.generation, result.decoded, std::move(result.picture), result.etag);
    if (decoded == ::zilloscope::ImageResult::OK) {
      if (result.streamed)
        ESP_LOGI(TAG, "Picture %s: fetched and decoded as it arrived in %u ms, internal heap %u KB least",
                 request.name.c_str(), unsigned(result.elapsed_ms),
                 unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
      else
        ESP_LOGI(TAG, "Picture %s: fetched in %u ms, decoded in %u ms by the download task, internal heap %u KB least",
                 request.name.c_str(), unsigned(result.elapsed_ms), unsigned(result.decode_us / 1000),
                 unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
      if (const ::zilloscope::Picture *picture = this->controller_->remote_icons().picture(request.name)) {
        // Its pixels' FNV-1a, to compare with a decoding of the same bytes elsewhere.
        uint32_t hash = ::zilloscope::fnv1a(::zilloscope::kFnvOffset, picture->colors.data(), picture->colors.size() * 2);
        hash = ::zilloscope::fnv1a(hash, picture->opaque.data(), picture->opaque.size());
        ESP_LOGD(TAG, "Picture %s: %u x %u, pixels %08x", request.name.c_str(), unsigned(picture->width),
                 unsigned(picture->height), unsigned(hash));
      }
    } else if (decoded != ::zilloscope::ImageResult::STOPPED) {
      ESP_LOGW(TAG, "Picture %s: %s (%s)", request.name.c_str(), ::zilloscope::image_result_name(decoded),
               request.url.c_str());
    }
  } else {
    const ::zilloscope::ImageResult decoded = this->controller_->icon_bytes(
        request.name, request.generation, result.bytes.data(), result.bytes.size(), result.etag);
    if (decoded == ::zilloscope::ImageResult::OK) {
      ESP_LOGI(TAG, "Icon %s: %u bytes shown", request.name.c_str(), unsigned(result.bytes.size()));
      const std::string resized = this->controller_->remote_icons().resized_note(request.name);
      if (!resized.empty())
        ESP_LOGW(TAG, "Icon %s: %s, draw it at that size for sharp pixels (%s)", request.name.c_str(),
                 resized.c_str(), request.url.c_str());
    } else if (decoded != ::zilloscope::ImageResult::STOPPED)  // STOPPED: a newer request is on its way
      ESP_LOGW(TAG, "Icon %s: %s (%s)", request.name.c_str(), ::zilloscope::image_result_name(decoded),
               request.url.c_str());
  }
}
#endif

uint32_t ZilloscopeComponent::current_step_() {
  const uint32_t now = millis();
#ifdef USE_TIME
  if (this->time_ != nullptr) {
    if (this->time_->now().is_valid()) {
      // The system time to the millisecond (the time source sets it), against millis(): both run on the same timer,
      // so the base stays put between two syncs. Whole seconds would not do: within a second the base read from
      // them falls by up to 999 ms, and moving the anchor back stalls the scenes (the controller skips past steps).
      struct timeval tv;
      gettimeofday(&tv, nullptr);
      const int64_t base = int64_t(tv.tv_sec) * 1000 + int64_t(tv.tv_usec / 1000) - int64_t(now);
      // A few milliseconds of rounding are not a move of the clock: kept, the steps do not jitter.
      const int64_t moved = base - this->epoch_base_ms_;
      if (!this->epoch_valid_ || moved > 20 || moved < -20) {
        this->epoch_base_ms_ = base;
        this->epoch_valid_ = true;
      }
    }
  }
#endif
  this->epoch_ms_ = this->epoch_valid_ ? uint64_t(this->epoch_base_ms_ + now) : uint64_t(now);
  return ::zilloscope::step_of_epoch_ms(this->epoch_ms_);
}

#ifdef USE_ESP32
// lwIP's raw API: the datagram, as the network stack's task receives it.
static void e131_received(void *self, struct udp_pcb *, struct pbuf *datagram, const ip_addr_t *, u16_t) {
  static_cast<ZilloscopeComponent *>(self)->e131_take_(datagram);
}

void ZilloscopeComponent::setup_e131_() {
  // Four frames of every universe, and a little more: the loop takes them all at each tick, but may be held up
  // (two frames overflowed on Megazillo, now and then).
  this->e131_slot_count_ = size_t(4 * this->controller_->e131_universe_count() + 8);
  this->e131_slots_.reset(new (std::nothrow) uint8_t[this->e131_slot_count_ * kE131SlotSize]);
  this->e131_lengths_.reset(new (std::nothrow) uint16_t[this->e131_slot_count_]);
  if (!this->e131_slots_ || !this->e131_lengths_ || tcpip_callback(&ZilloscopeComponent::e131_open_, this) != ERR_OK) {
    ESP_LOGW(TAG, "E1.31: could not listen on UDP %u (%u slots)", (unsigned) ::zilloscope::kE131Port,
             (unsigned) this->e131_slot_count_);
    this->e131_slots_.reset();
    this->e131_lengths_.reset();
  }
}

void ZilloscopeComponent::e131_open_(void *self) {
  auto *component = static_cast<ZilloscopeComponent *>(self);
#if LWIP_IPV6
  struct udp_pcb *pcb = udp_new_ip_type(IPADDR_TYPE_ANY);
#else
  struct udp_pcb *pcb = udp_new();
#endif
  if (pcb == nullptr || udp_bind(pcb, IP_ANY_TYPE, ::zilloscope::kE131Port) != ERR_OK) {
    ESP_LOGW(TAG, "E1.31: could not listen on UDP %u", (unsigned) ::zilloscope::kE131Port);
    if (pcb != nullptr)
      udp_remove(pcb);
    return;
  }
  udp_recv(pcb, &e131_received, component);
  component->e131_bound_.store(true, std::memory_order_release);
}

// Copied into the next slot unless the ring is full (the loop held up); a datagram too long for a data packet
// (universe discovery, another protocol) is left out, the controller would ignore it.
void ZilloscopeComponent::e131_take_(struct pbuf *datagram) {
  const size_t length = datagram->tot_len;
  const uint32_t head = this->e131_head_.load(std::memory_order_relaxed);
  if (length >= kE131SlotSize) {
  } else if (head - this->e131_tail_.load(std::memory_order_acquire) >= this->e131_slot_count_) {
    this->e131_dropped_.fetch_add(1, std::memory_order_relaxed);
  } else {
    const size_t slot = head % this->e131_slot_count_;
    pbuf_copy_partial(datagram, this->e131_slots_.get() + slot * kE131SlotSize, uint16_t(length), 0);
    this->e131_lengths_[slot] = uint16_t(length);
    this->e131_head_.store(head + 1, std::memory_order_release);
  }
  pbuf_free(datagram);
}

bool ZilloscopeComponent::e131_listening_() const { return this->e131_bound_.load(std::memory_order_acquire); }

// Every queued datagram, at each loop: a frame is one packet per 170 lights (73 for 192 x 64).
void ZilloscopeComponent::read_e131_() {
  if (!this->e131_slots_)
    return;
  const size_t count = this->e131_slot_count_;
  uint32_t tail = this->e131_tail_.load(std::memory_order_relaxed);
  const uint32_t head = this->e131_head_.load(std::memory_order_acquire);
  for (; tail != head; tail++) {
    this->e131_datagrams_++;
    this->controller_->e131(this->e131_slots_.get() + (tail % count) * kE131SlotSize, this->e131_lengths_[tail % count]);
  }
  this->e131_tail_.store(tail, std::memory_order_release);
  this->report_e131_();
}
#else
void ZilloscopeComponent::setup_e131_() {
  this->e131_socket_ = socket::socket_ip_udp(IPPROTO_IP);
  if (!this->e131_socket_) {
    ESP_LOGW(TAG, "E1.31: could not create the socket (errno %d)", errno);
    return;
  }
  int enable = 1;
  this->e131_socket_->setsockopt(SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable));
  struct sockaddr_storage address;
  const socklen_t length =
      socket::set_sockaddr_any(reinterpret_cast<struct sockaddr *>(&address), sizeof(address), ::zilloscope::kE131Port);
  if (this->e131_socket_->setblocking(false) != 0 || length == 0 ||
      this->e131_socket_->bind(reinterpret_cast<struct sockaddr *>(&address), length) != 0) {
    ESP_LOGW(TAG, "E1.31: could not listen on UDP %u (errno %d)", (unsigned) ::zilloscope::kE131Port, errno);
    this->e131_socket_.reset();
  }
}

bool ZilloscopeComponent::e131_listening_() const { return this->e131_socket_ != nullptr; }

// Every queued datagram, at each loop.
void ZilloscopeComponent::read_e131_() {
  if (!this->e131_socket_)
    return;
  uint8_t buffer[1460];
  ssize_t length;
  while ((length = this->e131_socket_->read(buffer, sizeof(buffer))) > 0) {
    this->e131_datagrams_++;
    this->controller_->e131(buffer, size_t(length));
  }
  this->report_e131_();
}
#endif

// effect_timing: counts the loop's ticks (a tick that moves more than one step catches up steps it missed: the
// image stutters), and every 10 s logs them with the render times of the running effect, or of the mode shown
// ("mode:<name>", its view's) outside the effects mode, then starts again.
void ZilloscopeComponent::report_effect_timing_(uint32_t step) {
  const uint32_t now = millis();
  if (this->timing_since_ == 0) {
    this->timing_since_ = now;
    this->controller_->take_effect_timing();
    return;
  }
  this->timing_ticks_++;
  if (step - this->last_step_ > 1)
    this->timing_late_++;
  if (now - this->timing_since_ < 10000)
    return;
  const ::zilloscope::Controller::EffectTiming timing = this->controller_->take_effect_timing();
  ESP_LOGI(TAG, "effect timing: %s renders %u avg %u us max %u us steps late %u/%u",
           this->controller_->timed().c_str(),
           (unsigned) timing.renders,
           timing.renders > 0 ? (unsigned) (timing.total_us / timing.renders) : 0u, (unsigned) timing.max_us,
           (unsigned) this->timing_late_, (unsigned) this->timing_ticks_);
  this->timing_ticks_ = this->timing_late_ = 0;
  this->timing_since_ = now;
}

// Every 10 s while datagrams come in, what the link delivered over that time: datagrams read, packets shown, and
// the sequence counters of the shown sources. At 30 fps, 73 universes (192 x 64) give about 2 190 packets/s.
void ZilloscopeComponent::report_e131_() {
  const uint32_t now = millis();
  if (now - this->e131_report_.ms < 10000)
    return;
  const uint32_t datagrams = this->e131_datagrams_;
#ifdef USE_ESP32
  const uint32_t dropped = this->e131_dropped_.load(std::memory_order_relaxed);
#else
  const uint32_t dropped = this->e131_dropped_;
#endif
  const uint32_t packets = this->controller_->e131_packets();
  const ::zilloscope::E131Counts counts = this->controller_->e131_counts();
  E131Report &last = this->e131_report_;
  if (datagrams != last.datagrams) {
    const float seconds = float(now - last.ms) / 1000.0f;
    const uint32_t shown = packets - last.packets;
    const uint32_t missing = counts.missing - last.missing;
    const uint32_t late = counts.late - last.late;
    const uint32_t lost = missing > late ? missing - late : 0;
    const uint32_t expected = shown + lost;
    ESP_LOGI(TAG, "E1.31: %.0f datagrams/s, %.0f shown/s, lost %u (%.2f %%), late %u, ring full %u, over %.0f s",
             (datagrams - last.datagrams) / seconds, shown / seconds, (unsigned) lost,
             expected > 0 ? 100.0f * float(lost) / float(expected) : 0.0f, (unsigned) late,
             (unsigned) (dropped - last.dropped), seconds);
  }
  last = E131Report{now, datagrams, dropped, packets, counts.missing, counts.late};
}

// The capabilities as their bindings last gave them: the controller takes them at the start of the step.
void ZilloscopeComponent::update_capabilities_() {
  if (this->config_.capabilities == 0)
    return;
  for (size_t i = 0; i < ::zilloscope::kCapabilityCount; i++) {
    const auto capability = ::zilloscope::Capability(i);
    const bool present = (this->capabilities_present_ & ::zilloscope::capability_bit(capability)) != 0;
    this->controller_->set_capability_present(capability, present);
  }
  this->controller_->set_sensed(this->sensed_);
}

void ZilloscopeComponent::update_time_() {
#ifdef USE_TIME
  if (this->time_ == nullptr)
    return;
  // The time at the start of the step (types.h, step_start_ms), as the mirrors show it for the same step.
  const time_t epoch = time_t(::zilloscope::step_start_ms(this->epoch_ms_) / 1000);
  const ESPTime t = this->epoch_valid_ && this->time_->now().is_valid() ? ESPTime::from_epoch_local(epoch) : ESPTime{};
  ::zilloscope::WallClock clock;
  clock.valid = t.is_valid();
  if (clock.valid) {
    // The offset of this step's local time: its fields read as UTC, minus the epoch (exact at a change of summer
    // time, unlike ESPTime::timezone_offset(), which takes the present moment).
    ESPTime local = t;
    local.recalc_timestamp_utc();
    clock.utc_offset_min = int16_t((int64_t(local.timestamp) - int64_t(epoch)) / 60);
    clock.year = t.year;
    clock.month = t.month;
    clock.day = t.day_of_month;
    clock.weekday = t.day_of_week - 1;  // ESPTime: 1 = Sunday; controller: 0 = Sunday
    clock.hour = t.hour;
    clock.minute = t.minute;
    clock.second = t.second;
  }
  this->controller_->set_time(clock);
#endif
}

void ZilloscopeComponent::on_shutdown() {
  if (this->controller_) {
    this->controller_->on_shutdown();
    this->controller_->tick(this->current_step_() + 1);
    this->display_->update();
  }
}

void ZilloscopeComponent::dump_config() {
  if (!this->controller_) {
    ESP_LOGCONFIG(TAG, "Zilloscope: not configured (see the errors above)");
    return;
  }
  std::string modes, effects;
  for (const auto &name : this->controller_->modes())
    modes += (modes.empty() ? "" : ", ") + name;
  for (const auto &name : this->controller_->effects())
    effects += (effects.empty() ? "" : ", ") + name;
  ESP_LOGCONFIG(TAG,
                "Zilloscope:\n"
                "  Size: %dx%d\n"
                "  Modes: %s (default: %s)\n"
                "  Effects: %s\n"
                "  Splash: %s\n"
                "  Seed: 0x%08X\n"
                "  Max brightness: %u/255%s\n"
                "  E1.31: UDP %u, universes %u-%u%s",
                this->config_.width, this->config_.height, modes.c_str(),
                this->config_.default_mode.empty() ? "the first" : this->config_.default_mode.c_str(),
                effects.empty() ? "none" : effects.c_str(), YESNO(this->config_.splash), (unsigned) this->config_.seed,
                (unsigned) this->config_.max_brightness,
                this->brightness_writer_ ? "" : " (not applied: the display has no brightness control)",
                (unsigned) ::zilloscope::kE131Port, (unsigned) this->controller_->e131_first_universe(),
                (unsigned) (this->controller_->e131_first_universe() + this->controller_->e131_universe_count() - 1),
                this->e131_listening_() ? "" : " (not listening)");
}

void ZilloscopeComponent::call_(const char *service, const ::zilloscope::ServiceArgs &args) {
  if (!this->controller_) {  // setup() failed: the buttons and the selects still call
    ESP_LOGW(TAG, "Service %s: the display is not configured", service);
    return;
  }
  if (!this->controller_->call(service, args))
    ESP_LOGW(TAG, "Service %s refused", service);
}

// ---- the extensions' entities

ESPPreferenceObject &PreferencesSettingsStore::preference_(const std::string &extension, const std::string &key) {
  const uint32_t hash = fnv1_hash("zilloscope_" + extension + "." + key);
  auto found = this->preferences_.find(hash);
  if (found == this->preferences_.end())
    found = this->preferences_.emplace(hash, global_preferences->make_preference<Record>(hash, true)).first;
  return found->second;
}

bool PreferencesSettingsStore::load(const std::string &extension, const std::string &key, uint32_t version,
                                    std::string &value) {
  Record record{};
  if (!preference_(extension, key).load(&record) || record.version == 0 || record.version != version ||
      record.length > kMaxLength)
    return false;
  value.assign(record.value, record.length);
  return true;
}

bool PreferencesSettingsStore::save(const std::string &extension, const std::string &key, uint32_t version,
                                    const std::string &value) {
  if (value.size() > kMaxLength)
    return false;
  Record record{};
  record.version = version;
  record.length = uint8_t(value.size());
  std::memcpy(record.value, value.data(), value.size());
  if (!this->preference_(extension, key).save(&record))
    return false;
  global_preferences->sync();  // at once, not at ESPHome's next periodic write
  return true;
}

void ExtensionEntity::forward_(const std::string &value) {
  if (this->parent_ != nullptr)
    this->parent_->extension_control(this->extension_, this->key_, value);
}

void ExtensionNumber::control(float value) {
  this->publish_state(value);
  char text[24];
  std::snprintf(text, sizeof(text), "%g", double(value));
  this->forward_(text);
}

void ZilloscopeComponent::extension_control(const char *extension, const char *key, const std::string &value) {
  if (std::strcmp(extension, kCore) == 0) {
    if (this->core_entities_ != nullptr && !this->core_entities_->control(key, value))
      ESP_LOGW(TAG, "%s: refused", key);  // a notification without text, a service refused
  } else if (this->controller_ != nullptr)
    this->controller_->extension_control(extension, key, value);
}

void ZilloscopeComponent::publish_extension(const std::string &extension, const std::string &key,
                                            const std::string &value) {
  for (const LinkedEntity &linked : this->extension_entities_) {
    if (linked.extension != extension || linked.key != key)
      continue;
    const bool on = value == "true";
    const float number = value.empty() ? NAN : std::strtof(value.c_str(), nullptr);
    switch (linked.platform) {
#ifdef USE_BINARY_SENSOR
      case ExtensionPlatform::BINARY_SENSOR: {
        auto *entity = static_cast<binary_sensor::BinarySensor *>(linked.entity);
        if (!entity->has_state() || entity->state != on)
          entity->publish_state(on);
        break;
      }
#endif
#ifdef USE_SENSOR
      case ExtensionPlatform::SENSOR:
        static_cast<sensor::Sensor *>(linked.entity)->publish_state(number);
        break;
#endif
      case ExtensionPlatform::TEXT_SENSOR:
        static_cast<text_sensor::TextSensor *>(linked.entity)->publish_state(value);
        break;
      case ExtensionPlatform::NUMBER:
        static_cast<ExtensionNumber *>(linked.entity)->publish_state(number);
        break;
      case ExtensionPlatform::SWITCH:
        static_cast<ExtensionSwitch *>(linked.entity)->publish_state(on);
        break;
      case ExtensionPlatform::SELECT:
        static_cast<ExtensionSelect *>(linked.entity)->publish_state(value);
        break;
      case ExtensionPlatform::TEXT:
        static_cast<ExtensionText *>(linked.entity)->publish_state(value);
        break;
#ifdef USE_EVENT
      case ExtensionPlatform::EVENT:
        static_cast<event::Event *>(linked.entity)->trigger(value);
        break;
#endif
      default:
        break;  // a button has no state
    }
    return;
  }
}

}  // namespace esphome::zilloscope_esphome

#pragma once
// ESPHome binding of the shared controller (controller.h): the only file of the component that knows ESPHome.
// It configures the controller from the YAML (screens, modes, effects: the generated code calls set_screen,
// add_mode and add_effect, applied in setup()), registers the extensions' services (the core's included), feeds Home Assistant
// states (the modes' inputs) and the time to the controller, and copies each rendered frame to the display. It
// also receives E1.31 itself (UDP 5568, unicast) and hands every datagram to the controller (stream mode:
// controller.h): ESPHome's e131 component drops packets while its light effect is not running, so it cannot start
// the stream mode by itself (seen on Megazillo). The simulator does the same in
// sim/port/sim.cpp. Kept after ESPHome's e131 gained source arbitration (esphome/esphome#23329): the device and
// the simulator parse and arbitrate with the same code.
// Display steps are numbered from the epoch (types.h): the time source gives the epoch, millis() the fraction.
#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "esphome/components/api/custom_api_device.h"
#include "esphome/components/button/button.h"
#include "esphome/components/display/display.h"
#include "esphome/components/number/number.h"
#include "esphome/components/socket/socket.h"
#include "esphome/components/select/select.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/text/text.h"
#include "esphome/components/text_sensor/text_sensor.h"
#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif
#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif
#ifdef USE_EVENT
#include "esphome/components/event/event.h"
#endif
#include <map>

#include "esphome/core/component.h"
#include "icon_downloader_esphome.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "esphome/core/string_ref.h"
#ifdef USE_TIME
#include "esphome/components/time/real_time_clock.h"
#endif
#ifdef USE_OTA_STATE_LISTENER
#include <atomic>
#include "esphome/components/ota/ota_backend.h"
#endif
#ifdef USE_ZILLOSCOPE_OTA_LIGHT
#include "esphome/components/light/addressable_light.h"
#include "esphome/components/light/light_state.h"
#endif

#include "controller.h"
#include "core_entities.h"
#include "registry.h"

struct pbuf;  // lwIP's (zilloscope_esphome.cpp, ESP32)

namespace esphome::zilloscope_esphome {

class ZilloscopeComponent;

// ---- the extensions' entities (extension.h, extension.py): linked to their extension by (extension, key). The
// writable ones hand Home Assistant's value to it as text (and show it at once); the read-only ones are ESPHome's own
// classes, published by the extension through the component (publish_extension). Same order as registry.py's
// ENTITY_PLATFORMS.
enum class ExtensionPlatform : uint8_t { BINARY_SENSOR, SENSOR, TEXT_SENSOR, NUMBER, SWITCH, SELECT, TEXT, BUTTON, EVENT };

class ExtensionEntity {
 public:
  void link(ZilloscopeComponent *parent, const char *extension, const char *key) {
    this->parent_ = parent;
    this->extension_ = extension;
    this->key_ = key;
  }

 protected:
  void forward_(const std::string &value);
  ZilloscopeComponent *parent_{nullptr};
  const char *extension_{""};
  const char *key_{""};
};

class ExtensionNumber : public number::Number, public ExtensionEntity {
 protected:
  void control(float value) override;
};

class ExtensionSwitch : public switch_::Switch, public ExtensionEntity {
 protected:
  void write_state(bool state) override {
    this->publish_state(state);
    this->forward_(state ? "true" : "false");
  }
};

class ExtensionSelect : public select::Select, public ExtensionEntity {
 protected:
  void control(size_t index) override {
    this->publish_state(index);
    this->forward_(this->option_at(index));
  }
};

class ExtensionText : public text::Text, public ExtensionEntity {
 protected:
  void control(const std::string &value) override {
    this->publish_state(value);
    this->forward_(value);
  }
};

class ExtensionButton : public button::Button, public ExtensionEntity {
 protected:
  void press_action() override { this->forward_("press"); }
};

// The extensions' declared settings in ESPHome's preferences (NVS on the ESP32; settings_store.h): a record per
// (extension, key), its key the hash of "zilloscope_<extension>.<key>", written at once (sync).
class PreferencesSettingsStore : public ::zilloscope::SettingsStore {
 public:
  // The longest value kept (registry.py, SETTING_MAX_LENGTH).
  static constexpr size_t kMaxLength = 123;
  bool load(const std::string &extension, const std::string &key, uint32_t version, std::string &value) override;
  bool save(const std::string &extension, const std::string &key, uint32_t version, const std::string &value) override;
  // ESPHome's preferences cannot remove a value: an empty one under version 0, which no setting has.
  bool erase(const std::string &extension, const std::string &key) override { return this->save(extension, key, 0, ""); }

 private:
  struct Record {
    uint32_t version;
    uint8_t length;
    char value[kMaxLength];
  };
  // One object per key, made once: ESPHome's make_preference allocates a backend that is never freed (one per call
  // leaked the heap within seconds while the setup page read the states at every step, PLAN-CAPABILITIES H24).
  ESPPreferenceObject &preference_(const std::string &extension, const std::string &key);
  std::map<uint32_t, ESPPreferenceObject> preferences_;
};

class ZilloscopeComponent : public Component,
                            public api::CustomAPIDevice
#ifdef USE_OTA_STATE_LISTENER
    ,
                            public ota::OTAGlobalStateListener
#endif
{
 public:
  void setup() override;
  // The controller, made by setup() (nullptr before): the web channel's features reach it through this.
  // nullptr when setup() failed (a configuration the core refused).
  ::zilloscope::Controller *controller() { return this->controller_.get(); }
  void loop() override;
  void dump_config() override;
  void on_shutdown() override;
  float get_setup_priority() const override { return setup_priority::AFTER_CONNECTION; }

  // Types the device can use: the generated code calls each component's <component>_register on it.
  ::zilloscope::Registry &registry() { return this->registry_; }
  void set_screen(const std::string &slot, const std::string &type, const ::zilloscope::Params &params) {
    this->screens_.push_back({slot, type, params});
  }
  void add_mode(const std::string &name, const std::string &type, const ::zilloscope::Params &params) {
    this->modes_.push_back({name, type, params});
  }
  // Home Assistant's address for a relative picture address (a cover); empty: the API client's (serve_icons_).
  void set_homeassistant_url(const std::string &url) { this->homeassistant_url_ = url; }
  // An icon the display downloads (remote_icons.h), declared before the modes.
  void add_remote_icon(const std::string &name, const std::string &url, const ::zilloscope::Params &params) {
    this->remote_icons_.push_back({name, url, params});
  }
  void add_effect(const std::string &name, const std::string &type, const ::zilloscope::Params &params) {
    this->effects_.push_back({name, type, params});
  }
  // An extension without hardware the YAML compiles (extension.h), added to the controller in setup().
  void add_extension(const std::string &name) { this->extensions_.push_back(name); }
  // An extension's entity (extension.py), by its platform (ExtensionPlatform): its states come from the extension.
  void add_extension_entity(const char *extension, const char *key, uint8_t platform, EntityBase *entity) {
    this->extension_entities_.push_back({extension, key, ExtensionPlatform(platform), entity});
  }
  // A declared setting of an extension (extension.py): the value the YAML gives and its declaration's version, kept
  // in the preferences (PreferencesSettingsStore), given to the controller in setup().
  void add_extension_setting(const char *extension, const char *key, const char *initial, uint32_t version) {
    this->extension_settings_.push_back({extension, key, initial, version});
  }
  // A binding's calibration (capability.py): a value its extension's setup assistant uses while nothing is kept.
  void add_setup_default(const char *extension, const char *key, const char *value) {
    this->setup_defaults_.push_back({extension, key, value});
  }
  // An extension's service: registered with the API in setup(), handed to the extension.
  void add_extension_service(const char *extension, const ::zilloscope::ServiceInfo &info) {
    this->extension_services_.push_back({extension, info});
  }
  // A state of an extension's entity, as text (extension.h, Extension::publish); nothing for an entity the YAML does
  // not declare. Also the capabilities' bindings, for their present sensor.
  void publish_extension(const std::string &extension, const std::string &key, const std::string &value);
  // Home Assistant set an extension's entity (ExtensionEntity): to the extension, once the controller is there; the
  // core's to CoreEntities (core_entities.h).
  void extension_control(const char *extension, const char *key, const std::string &value);
  void set_size(uint16_t width, uint16_t height) {
    this->config_.width = width;
    this->config_.height = height;
  }
  void set_full_white_watts(float watts) { this->config_.full_white_watts = watts; }
  void set_power_gamma(float gamma) { this->config_.power_gamma = gamma; }
  void set_max_watts(float watts) { this->config_.max_watts = watts; }
  // The capabilities the YAML enables (zilloscope: capabilities:), a CapabilityMask.
  void set_capabilities(uint32_t capabilities) { this->config_.capabilities = capabilities; }
  // One of an extension's settings (registry.py, extension_settings; types.h, ControllerConfig::extension_params),
  // before the controller is created.
  void set_extension_param(const char *extension, const char *key, const char *value) {
    this->config_.extension_params[extension][key] = value;
  }
  // Capabilities (capabilities.h): their bindings (zilloscope_<capability> components, capability_esphome.h) say
  // here, at any time, whether each one is present and what it senses; each step hands both to the controller.
  void set_capability_present(::zilloscope::Capability capability, bool present) {
    if (present)
      this->capabilities_present_ |= ::zilloscope::capability_bit(capability);
    else
      this->capabilities_present_ &= ~::zilloscope::capability_bit(capability);
  }
  ::zilloscope::Sensed &sensed() { return this->sensed_; }
  // A peak a binding measures faster than the steps, for the setup assistants (Controller::raw_peak)
  void raw_peak(const char *key, float value) {
    if (this->controller_)
      this->controller_->raw_peak(key, value);
  }
  void set_identity(const std::string &project, const std::string &fingerprint) {
    this->config_.project = project;
    this->config_.fingerprint = fingerprint;
  }

  void set_display(display::Display *display) { this->display_ = display; }
#ifdef USE_TIME
  void set_time(time::RealTimeClock *time) { this->time_ = time; }
  // The display's time source (its time_id): the rtc binding tells the network's time from its chip's by it
  time::RealTimeClock *time_source() { return this->time_; }
#endif
  void set_default_mode(const std::string &mode) { this->config_.default_mode = mode; }
  void set_splash(bool splash) { this->config_.splash = splash; }
  void set_waiting_min_ms(uint32_t ms) { this->config_.waiting_min_ms = ms; }
  void set_seed(uint32_t seed) { this->config_.seed = seed; }
  void set_e131_universe(uint16_t universe) { this->config_.e131_universe = universe; }
#ifdef USE_ESP32
  // A datagram of the E1.31 port, from lwIP's raw API in the network stack's task: queued for the loop, then freed.
  void e131_take_(struct pbuf *datagram);
#endif
  void set_ha_grace_ms(uint32_t ms) { this->config_.ha_grace_ms = ms; }
  // A measurement build: the running effect's render times logged every 10 s (tools/measure_effects.py reads them).
  void set_effect_timing(bool on) { this->effect_timing_ = on; }
  void set_max_brightness(uint8_t brightness) { this->config_.max_brightness = brightness; }
  // How the panels get the brightness (hub75: set_brightness); without one, nothing is applied.
  void set_brightness_writer(std::function<void(uint8_t)> writer) { this->brightness_writer_ = std::move(writer); }
  // Brightness (0..100 % of max_brightness, kept across reboots) and display power, from Home Assistant or the page:
  // the controller's, its entity published, the panels' brightness applied.
  void on_brightness(float percent);
  void on_display(bool on);
#ifdef USE_OTA_STATE_LISTENER
  // OTA: the controller's OTA screen while the update is received. The OTA blocks ESPHome's loop until it ends, so
  // the frames are pushed from here: from the OTA's callbacks (about once per second), and with an addressable light
  // (ota_light_id) from a task on the other core at the display's pace, the progress smoothed between two callbacks
  // (tried on the Zillo Devkit).
  void on_ota_global_state(ota::OTAState state, float progress, uint8_t error, ota::OTAComponent *component) override;
#endif
#ifdef USE_ZILLOSCOPE_OTA_LIGHT
  void set_ota_light(light::LightState *light) { this->ota_light_ = light; }
#endif

 protected:
  void call_(const char *service, const ::zilloscope::ServiceArgs &args = {});
  // One of the core's entities (CORE_ENTITIES of __init__.py) by its option, nullptr when the YAML does not declare it.
  EntityBase *core_entity_(const char *key) const;

  bool configure_();
  void subscribe_inputs_();
  void update_time_();
  void update_capabilities_();
  void apply_brightness_();
  void setup_e131_();
  void read_e131_();
  void report_e131_();
  uint32_t current_step_();
#ifdef USE_OTA_STATE_LISTENER
  void ota_frame_(float progress);  // the OTA screen at the current step, pushed to the display
  void ota_stop_task_();
#ifdef USE_ZILLOSCOPE_OTA_LIGHT
  static void ota_task_(void *arg);
#endif
#endif

  struct Configured {
    std::string name, type;
    ::zilloscope::Params params;
  };

  ::zilloscope::ControllerConfig config_;
  ::zilloscope::Registry registry_;
  ::zilloscope::CapabilityMask capabilities_present_{0};  // as the bindings last said
  ::zilloscope::Sensed sensed_;
  std::vector<Configured> screens_, modes_, effects_, remote_icons_;  // from the YAML, applied in setup()
  std::vector<std::string> extensions_;  // the extensions without hardware, added in setup()
  struct LinkedEntity {
    std::string extension, key;
    ExtensionPlatform platform;
    EntityBase *entity;
  };
  std::vector<LinkedEntity> extension_entities_;
  struct ExtensionService {
    std::string extension;
    ::zilloscope::ServiceInfo info;
  };
  std::deque<ExtensionService> extension_services_;  // a deque: the API's adapters keep a reference to each info
  struct ExtensionSetting {
    const char *extension, *key, *initial;
    uint32_t version;
  };
  std::vector<ExtensionSetting> extension_settings_;
  struct SetupDefault {
    const char *extension, *key, *value;
  };
  std::vector<SetupDefault> setup_defaults_;
  PreferencesSettingsStore settings_store_;
  // The datagrams of the E1.31 port, for the loop. A frame's universes come in one burst (73 for 192 x 64, every
  // 33 ms): read from a socket once per loop, all but about 6 were lost, the network stack keeping no more (seen on
  // Megazillo, 2026-12-18); read by a task of their own, lwIP's queue of the socket (64 at most) still lost some.
  // On the ESP32, lwIP's raw API hands each datagram to e131_take_, in the network stack's task, which copies it
  // into a ring (one writer, that task; one reader, the loop). Elsewhere the loop reads a socket itself.
  bool e131_listening_() const;
#ifdef USE_ESP32
  static void e131_open_(void *self);  // in the network stack's task (tcpip_callback)
  static constexpr size_t kE131SlotSize = 640;  // an E1.31 data packet is at most 638 bytes; larger ones are not data
  std::unique_ptr<uint8_t[]> e131_slots_;       // e131_slot_count_ x kE131SlotSize (PSRAM from 16 KB, when there is some)
  std::unique_ptr<uint16_t[]> e131_lengths_;
  size_t e131_slot_count_{0};
  std::atomic<bool> e131_bound_{false};
  std::atomic<uint32_t> e131_head_{0};     // datagrams queued since the start (the network stack's task)
  std::atomic<uint32_t> e131_tail_{0};     // datagrams taken since the start (the loop)
  std::atomic<uint32_t> e131_dropped_{0};  // received but not queued: the ring was full
#else
  std::unique_ptr<socket::UDPSocket> e131_socket_;
  uint32_t e131_dropped_{0};
#endif
  uint32_t e131_datagrams_{0};  // taken from the E1.31 port since the start
  struct E131Report {
    uint32_t ms{0};
    uint32_t datagrams{0};
    uint32_t dropped{0};
    uint32_t packets{0};
    uint32_t missing{0};
    uint32_t late{0};
  } e131_report_;  // the counters at the last report
  std::unique_ptr<::zilloscope::Controller> controller_;
  display::Display *display_{nullptr};
  // The frame as ESPHome's 888 block layout wants it: b, g, r in memory (the canvas is r, g, b).
  // In PSRAM when there is some (RAMAllocator): read once per frame, in order, by the driver's copy; the internal RAM
  // stays for the drivers, the Wi-Fi and the audio
  std::vector<uint8_t, RAMAllocator<uint8_t>> frame_bgr_;
#ifdef USE_TIME
  time::RealTimeClock *time_{nullptr};
#endif
  // epoch_ms = millis() + epoch_base_ms_, once the time source is valid (before: millis() alone, the controller
  // shifts its scenes when the clock arrives). The base comes from the system time to the millisecond, so it only
  // moves when the time source sets the clock.
  int64_t epoch_base_ms_{0};
  bool epoch_valid_{false};
  uint64_t epoch_ms_{0};  // of the last current_step_() call
  uint32_t last_step_{0};
  // The loop runs without ESPHome's sleep between two passes (loop_interval, 16 ms): a step must not wait for it, or a
  // pass that ends just before a step sleeps past it (a frame shown up to 16 ms late, or one in two missed).
  HighFrequencyLoopRequester high_frequency_;
  // effect_timing: loop ticks and those that caught up more than one step, since the last report (ms)
  bool effect_timing_{false};
  std::string homeassistant_url_;
  uint32_t timing_ticks_{0}, timing_late_{0}, timing_since_{0};
  void report_effect_timing_(uint32_t step);
  std::function<void(uint8_t)> brightness_writer_;
  ESPPreferenceObject brightness_pref_;
  // What Home Assistant setting one of the core's entities does (core_entities.h), made with the controller.
  std::unique_ptr<::zilloscope::CoreEntities> core_entities_;
  bool publish_paused_{false};  // during the OTA: no entity is published (frames come from another task)
#ifdef USE_OTA_STATE_LISTENER
  // Set by the OTA's callbacks, which run on the loop (the esphome platform) or on another task (web_server's): read
  // by the loop, which leaves the display to the OTA meanwhile.
  std::atomic<bool> ota_active_{false};
  std::atomic<float> ota_progress_{0};  // the last progress the OTA gave, 0 to 1 (written by its callbacks)
  std::atomic<bool> ota_task_run_{false}, ota_task_alive_{false};
  uint32_t ota_last_push_us_{0};
#endif
#ifdef USE_ZILLOSCOPE_OTA_LIGHT
  light::LightState *ota_light_{nullptr};
#endif
#ifdef USE_ZILLOSCOPE_REMOTE_ICONS
  // The icons it downloads: the controller's requests given to the downloader, its results handed back (one a loop).
  void serve_icons_();
  // Home Assistant's address (homeassistant_url_, else the API client's), "" while none is known.
  std::string homeassistant_base_() const;
  IconDownloader icon_downloader_;
#endif
};

}  // namespace esphome::zilloscope_esphome

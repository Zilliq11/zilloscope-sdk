#pragma once
// ESPHome binding of the web channel (protocol.h): the only file of the component that knows ESPHome and ESP-IDF.
//
// - On ESPHome's web_server_base (port 80): our page at /, /zilloscope/info, the HTTP fallback of the channel
//   (POST /zilloscope/message), with esphome_ui the script of ESPHome's v3 interface, with mirror the display's
//   mirror module (/zilloscope/mirror.js). The channel always has the home feature (home_feature.h) and the live
//   feature (live_feature.h). Our handler is added before web_server's (setup priority), so it is asked first for /.
// - A second ESP-IDF HTTP server (ws_port) for the WebSocket of the channel: ESPHome's server answers every URL
//   with one handler, a WebSocket handler added to it would never be reached (PLAN-WEB, study W1).
// The HTTP servers run their handlers on their own tasks: messages are queued, ESPHome's loop is woken up and
// hands them to the WebApi, which answers through the sender (async sends queued back on the WebSocket server).
// Nagle is off on every socket: ESP-IDF writes a header and its payload in two sends, the second waited for the
// client's delayed ACK (about 60 ms; PLAN-WEB, W1).
#include <cstdint>
#include <mutex>
#include <vector>

#include <esp_http_server.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/components/web_server_base/web_server_base.h"
#ifdef USE_ZILLOSCOPE_WEB_BRIGHTNESS_LIGHT
#include "esphome/components/light/light_state.h"
#endif

#include "../zilloscope/zilloscope_esphome.h"
#include "home_feature.h"
#include "live_feature.h"
#ifdef USE_ZILLOSCOPE_WEB_SETUP
#include "setup_feature.h"
#endif
#include "image_store_esphome.h"
#include "storage_feature.h"
#include "storage_icons.h"
#include "protocol.h"

namespace esphome::zilloscope_web_esphome {

class ZilloscopeWebComponent : public Component, public AsyncWebHandler {
 public:
  explicit ZilloscopeWebComponent(web_server_base::WebServerBase *base) : base_(base) {}

  void setup() override;
  void loop() override;
#if defined(USE_ZILLOSCOPE_WEB_STORAGE) || defined(USE_ZILLOSCOPE_SD)
  // Another volume of the storage feature (storage_feature.h): the memory card of zilloscope_sd, given before setup
  // (by the generated code), so that the feature exists even without the flash partition.
  void add_storage_volume(const std::string &name, ::zilloscope::ImageStore *store, bool removable) {
    this->storage_.add_volume(name, store, removable);
    this->other_volumes_ = true;
  }
  // A volume was taken out or put back: every client gets the list again.
  void storage_volumes_changed() { this->storage_.volumes_changed(); }
#endif
  void dump_config() override;
  // Before web_server (WIFI - 1): our handler comes first.
  float get_setup_priority() const override { return setup_priority::WIFI - 0.5f; }

  void set_parent(zilloscope_esphome::ZilloscopeComponent *parent) { this->parent_ = parent; }
  void set_size(uint16_t width, uint16_t height) { this->api_.set_size(width, height); }
  void set_ws_port(uint16_t port) { this->ws_port_ = port; }
  // At most kMaxWsClients: the broadcast lists the server's clients into an array of that size.
  void set_ws_clients(uint8_t clients) { this->ws_clients_ = clients < kMaxWsClients ? clients : kMaxWsClients; }
  void set_project(const std::string &project) { this->project_ = project; }
  void set_mirror(bool mirror) { this->mirror_ = mirror; }
  void set_gallery(const std::string &gallery) { this->gallery_ = gallery; }
  // The entities the home tab drives, a JSON list of "domain/name" (told to the page: its ESPHome tab tags them)
  void set_home_entities(const std::string &json) { this->home_entities_ = json; }
  // The tabs the extensions bring (registry.extension_tabs), a JSON list.
  void set_tabs(const std::string &json) { this->tabs_ = json; }
#ifdef USE_ZILLOSCOPE_WEB_BRIGHTNESS_LIGHT
  // The display's brightness is this light's (the Zillominee): the home tab sets and shows the light's.
  void set_brightness_light(light::LightState *light) { this->brightness_light_ = light; }
#endif
  // The channel, for the features (they add themselves before setup()).
  ::zilloscope::WebApi &api() { return this->api_; }
  // The storage feature, for the paint extension (zilloscope_paint): its images, of no volume without storage.
  ::zilloscope::StorageFeature *storage() { return &this->storage_; }

  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;
  void handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) override;
  bool isRequestHandlerTrivial() const override { return false; }

 protected:
  static constexpr uint8_t kMaxWsClients = 8;

  struct Queued {
    ::zilloscope::WebClient client;
    std::vector<uint8_t> data;
    uint32_t http_seq{0};  // the POST it comes from (kWebHttpClient)
    bool closed{false};    // not a message: the client's socket closed (close_fn)
  };

  void enqueue_(Queued &&item);
  void send_(::zilloscope::WebClient client, ::zilloscope::WebClient except, std::vector<uint8_t> &&message);
  void send_info_(AsyncWebServerRequest *request);
  void handle_message_post_(AsyncWebServerRequest *request);
  bool start_ws_();
  static esp_err_t ws_handler_(httpd_req_t *req);
  // Before the WebSocket's handshake: a browser's only from the display's page (web_origin_allowed), and with the
  // token of /zilloscope/info when web_server asks for a password (that page is behind it, port 81 is not).
  static esp_err_t ws_pre_handshake_(httpd_req_t *req);

  web_server_base::WebServerBase *base_;
  zilloscope_esphome::ZilloscopeComponent *parent_{nullptr};
  uint16_t ws_port_{81};
  uint8_t ws_clients_{4};
  ::zilloscope::WebApi api_;
  ::zilloscope::HomeFeature home_;
  ::zilloscope::LiveFeature live_;  // the values a mirror follows a live effect from (the add-on's relay)
#ifdef USE_ZILLOSCOPE_WEB_SETUP
  ::zilloscope::SetupFeature setup_;  // the extensions' setup assistants (the page's Setup tab)
#endif
#ifdef USE_ZILLOSCOPE_WEB_STORAGE
  LittleFsImageStore store_;
#endif
#if defined(USE_ZILLOSCOPE_WEB_STORAGE) || defined(USE_ZILLOSCOPE_SD)
  ::zilloscope::StorageFeature storage_;
  bool storage_attached_{false};  // it has a volume: its kept icons are served (storage_icons.h)
  bool other_volumes_{false};
#endif
  std::string project_;
  bool mirror_{false};
  std::string home_entities_ = "[]";
  std::string tabs_ = "[]";
  std::string gallery_;  // the add-on's gallery of the display, told to the page (/zilloscope/info)
  std::string ws_token_;  // with web_server's auth: drawn at setup, given by /zilloscope/info (behind the password)
#ifdef USE_ZILLOSCOPE_WEB_BRIGHTNESS_LIGHT
  light::LightState *brightness_light_{nullptr};
#endif
  httpd_handle_t ws_server_{nullptr};

  std::mutex mutex_;
  std::vector<Queued> queue_;  // guarded by mutex_

  // HTTP fallback: ESPHome's server has one task, so one POST at a time. Its body, then the loop's answers. Each
  // POST has a number: a POST that gave up (504) leaves its message in the queue, whose answers, gathered later by
  // the loop, must go neither to the next POST nor into its buffer while it reads it.
  std::vector<uint8_t> body_;
  bool body_too_long_{false};
  uint32_t http_seq_{0};               // the last POST's number (the server's task)
  uint32_t http_waiting_{0};           // the number of the POST waiting on http_done_, 0: none; guarded by mutex_
  std::vector<uint8_t> http_replies_;  // the answers for http_waiting_; guarded by mutex_
  std::vector<uint8_t> http_collect_;  // the loop: the answers of the message it is handling
  SemaphoreHandle_t http_done_{nullptr};
};

}  // namespace esphome::zilloscope_web_esphome

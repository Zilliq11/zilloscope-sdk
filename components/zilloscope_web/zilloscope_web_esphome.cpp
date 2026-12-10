#include "zilloscope_web_esphome.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

#include <lwip/sockets.h>
#include <unistd.h>

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

// Written by __init__.py into main.cpp: our page, and the script of ESPHome's v3 interface (gzip).
extern const uint8_t ZILLOSCOPE_WEB_PAGE_GZ[];
extern const size_t ZILLOSCOPE_WEB_PAGE_GZ_SIZE;
#ifdef USE_ZILLOSCOPE_WEB_ESPHOME_UI
extern const uint8_t ZILLOSCOPE_WEB_ESPHOME_JS_GZ[];
extern const size_t ZILLOSCOPE_WEB_ESPHOME_JS_GZ_SIZE;
#endif
#ifdef USE_ZILLOSCOPE_WEB_MIRROR
extern const uint8_t ZILLOSCOPE_WEB_MIRROR_GZ[];
extern const size_t ZILLOSCOPE_WEB_MIRROR_GZ_SIZE;
#endif

namespace esphome::zilloscope_web_esphome {

static const char *const TAG = "zilloscope_web";
static const char *const PREFIX = "/zilloscope/";
static const size_t QUEUE_LIMIT = 32;
static const uint32_t HTTP_WAIT_MS = 500;

static void set_nodelay(int fd) {
  int one = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
}

namespace {
// The frames given to the WebSocket server's task and not sent yet. Each holds internal RAM (the work, its buffer, the
// server's control message) until the task sends it, one client after the other: when the task falls behind (a slow
// client, a burst), a broadcast beyond kMaxInFlight is dropped rather than exhaust the memory (the setup assistant's
// live values once took the heap from 71 KB to 23 bytes in 15 s, PLAN-CAPABILITIES H24); an answer, beyond
// kMaxInFlightAnswers.
constexpr int kMaxInFlight = 24;
constexpr int kMaxInFlightAnswers = 48;
std::atomic<int> g_in_flight{0};
uint32_t g_dropped = 0, g_dropped_logged_ms = 0;

// A frame to send from the WebSocket server's task (httpd_queue_work). The clients of a broadcast share its buffer:
// a CANVAS of Megazillo (36 KB) is not copied once per client.
struct SendWork {
  httpd_handle_t server;
  int fd;
  std::shared_ptr<std::vector<uint8_t>> data;
};

void send_work(void *arg) {
  auto *work = static_cast<SendWork *>(arg);
  httpd_ws_frame_t frame = {};
  frame.type = HTTPD_WS_TYPE_BINARY;
  frame.payload = work->data->data();
  frame.len = work->data->size();
  httpd_ws_send_frame_async(work->server, work->fd, &frame);
  delete work;
  g_in_flight--;
}
}  // namespace

void ZilloscopeWebComponent::setup() {
  this->queue_.reserve(QUEUE_LIMIT);
#ifdef USE_WEBSERVER_AUTH
  char token[33];
  for (int i = 0; i < 4; i++)
    std::snprintf(token + 8 * i, 9, "%08x", (unsigned) random_uint32());
  this->ws_token_ = token;
#endif
  this->http_done_ = xSemaphoreCreateBinary();
  this->api_.set_sender([this](::zilloscope::WebClient client, ::zilloscope::WebClient except,
                               std::vector<uint8_t> &&message) { this->send_(client, except, std::move(message)); });
  ::zilloscope::HomeFeature::Hooks hooks;
  hooks.project = this->project_;
  hooks.mirror = this->mirror_;
  hooks.set_power = [this](bool on) { this->parent_->on_display(on); };
#ifdef USE_ZILLOSCOPE_WEB_BRIGHTNESS_LIGHT
  if (this->brightness_light_ != nullptr) {
    hooks.set_brightness = [this](float percent) {
      auto call = this->brightness_light_->make_call();
      call.set_brightness(percent / 100.0f);
      call.perform();
    };
    hooks.brightness = [this] { return this->brightness_light_->remote_values.get_brightness() * 100.0f; };
  }
#endif
  if (!hooks.set_brightness)
    hooks.set_brightness = [this](float percent) { this->parent_->on_brightness(percent); };
  this->home_.attach(this->api_, [this] { return this->parent_->controller(); }, std::move(hooks));
  this->live_.attach(this->api_, [this] { return this->parent_->controller(); });
#ifdef USE_ZILLOSCOPE_WEB_SETUP
  this->setup_.attach(this->api_, [this] { return this->parent_->controller(); });
#endif
#if defined(USE_ZILLOSCOPE_WEB_STORAGE) || defined(USE_ZILLOSCOPE_SD)
  // The images kept on the display: its flash partition (without it, a firmware sent by OTA: no flash volume), and
  // other volumes (a memory card). No volume at all: no storage feature.
  ::zilloscope::ImageStore *flash = nullptr;
#ifdef USE_ZILLOSCOPE_WEB_STORAGE
  if (this->store_.mount("zsimages"))
    flash = &this->store_;
#endif
  if (flash != nullptr || this->other_volumes_) {
    this->storage_attached_ = this->storage_.attach(this->api_, flash, [] { return millis(); });
    // The icons it keeps (storage_icons.h): one sent anew is shown again
    ::zilloscope::watch_kept_icons(this->storage_, [this] { return this->parent_->controller(); });
  }
#endif
  this->base_->init();
  this->base_->add_handler(this);
  if (!this->start_ws_())
    this->status_set_warning();
}

void ZilloscopeWebComponent::dump_config() {
  ESP_LOGCONFIG(TAG,
                "Zilloscope web page:\n"
                "  Size: %u x %u\n"
                "  WebSocket port: %u (%s)\n"
                "  ESPHome interface: %s\n"
                "  Mirror: %s",
                this->api_.width(), this->api_.height(), this->ws_port_,
                this->ws_server_ != nullptr ? "running" : "NOT STARTED",
#ifdef USE_ZILLOSCOPE_WEB_ESPHOME_UI
                "yes"
#else
                "no"
#endif
                ,
                this->mirror_ ? "yes" : "no");
  if (!this->gallery_.empty()) {  // braces: ESP_LOGCONFIG is empty below the CONFIG log level
    ESP_LOGCONFIG(TAG, "  Gallery: %s", this->gallery_.c_str());
  }
  for (const auto &feature : this->api_.features())
    ESP_LOGCONFIG(TAG, "  Feature: %s", feature.c_str());
}

void ZilloscopeWebComponent::enqueue_(Queued &&item) {
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (this->queue_.size() >= QUEUE_LIMIT && !item.closed) {  // a closing is kept: a feature forgets its client
      ESP_LOGW(TAG, "Queue full: a message is dropped");
      return;
    }
    this->queue_.push_back(std::move(item));
  }
  App.wake_loop_threadsafe();  // else the loop may sleep for up to its 16 ms interval (PLAN-WEB, W2)
}

void ZilloscopeWebComponent::loop() {
#if defined(USE_ZILLOSCOPE_WEB_STORAGE) || defined(USE_ZILLOSCOPE_SD)
  if (this->storage_attached_)
    if (::zilloscope::Controller *controller = this->parent_->controller())
      ::zilloscope::serve_kept_icons(*controller, this->storage_,
                                     [](const std::string &icon, const std::string &what, bool problem) {
                                       if (problem)
                                         ESP_LOGW(TAG, "Icon %s: %s", icon.c_str(), what.c_str());
                                       else if (what == "unchanged")
                                         ESP_LOGD(TAG, "Icon %s: unchanged", icon.c_str());
                                       else
                                         ESP_LOGI(TAG, "Icon %s: %s", icon.c_str(), what.c_str());
                                     });
#endif
  this->home_.update();
  this->live_.update();
#ifdef USE_ZILLOSCOPE_WEB_SETUP
  this->setup_.update();
#endif
  std::vector<Queued> items;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (this->queue_.empty())
      return;
    items.swap(this->queue_);
    this->queue_.reserve(QUEUE_LIMIT);
  }
  for (size_t i = 0; i < items.size(); i++) {
    const Queued &item = items[i];
    if (item.closed) {
      this->api_.closed(item.client);
      continue;
    }
    if (item.client == ::zilloscope::kWebHttpClient) {
      this->http_collect_.clear();
      this->api_.handle(::zilloscope::kWebHttpClient, item.data.data(), item.data.size());
      bool waited = false;
      {
        std::lock_guard<std::mutex> lock(this->mutex_);
        if (item.http_seq == this->http_waiting_) {  // else its POST gave up: the answers are dropped
          this->http_replies_.swap(this->http_collect_);
          waited = true;
        }
      }
      if (waited)
        xSemaphoreGive(this->http_done_);
      continue;
    }
    // A message from a client that has left since: its socket may be another client's by now.
    bool left = false;
    for (size_t j = i + 1; j < items.size() && !left; j++)
      left = items[j].closed && items[j].client == item.client;
    if (!left)
      this->api_.handle(item.client, item.data.data(), item.data.size());
  }
}

// Called in the loop, by the WebApi.
void ZilloscopeWebComponent::send_(::zilloscope::WebClient client, ::zilloscope::WebClient except,
                                   std::vector<uint8_t> &&message) {
  if (client == ::zilloscope::kWebHttpClient) {
    // Framed for the POST's answer (__init__.py refuses a display whose images would not fit)
    if (!::zilloscope::web_http_frame(this->http_collect_, message.data(), message.size()))
      ESP_LOGW(TAG, "A %u-byte answer does not fit the HTTP fallback: dropped", unsigned(message.size()));
    return;
  }
  if (this->ws_server_ == nullptr)
    return;
  int fds[kMaxWsClients];
  size_t count = 0;
  if (client == ::zilloscope::kBroadcast) {
    size_t listed = sizeof(fds) / sizeof(fds[0]);
    if (httpd_get_client_list(this->ws_server_, &listed, fds) != ESP_OK)
      return;
    for (size_t i = 0; i < listed; i++) {
      if (fds[i] != except && httpd_ws_get_fd_info(this->ws_server_, fds[i]) == HTTPD_WS_CLIENT_WEBSOCKET)
        fds[count++] = fds[i];
    }
  } else {
    fds[count++] = client;
  }
  auto shared = std::make_shared<std::vector<uint8_t>>(std::move(message));
  const int limit = client == ::zilloscope::kBroadcast ? kMaxInFlight : kMaxInFlightAnswers;
  for (size_t i = 0; i < count; i++) {
    if (g_in_flight >= limit) {
      g_dropped++;
      continue;
    }
    auto *work = new SendWork{this->ws_server_, fds[i], shared};
    g_in_flight++;
    if (httpd_queue_work(this->ws_server_, send_work, work) != ESP_OK) {
      delete work;
      g_in_flight--;
    }
  }
  if (g_dropped > 0 && millis() - g_dropped_logged_ms >= 10000) {
    ESP_LOGW(TAG, "%u frame(s) dropped: the WebSocket server falls behind", unsigned(g_dropped));
    g_dropped = 0;
    g_dropped_logged_ms = millis();
  }
}

bool ZilloscopeWebComponent::canHandle(AsyncWebServerRequest *request) const {
  char buf[AsyncWebServerRequest::URL_BUF_SIZE];
  StringRef url = request->url_to(buf);
  if (url == "/" || url == "/favicon.ico")
    return true;
  return url.size() > strlen(PREFIX) && strncmp(url.c_str(), PREFIX, strlen(PREFIX)) == 0;
}

void ZilloscopeWebComponent::handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index,
                                        size_t total) {
  if (index == 0) {
    this->body_.clear();
    this->body_too_long_ = total > ::zilloscope::kWebMaxMessage;
    if (!this->body_too_long_)
      this->body_.reserve(total);
  }
  if (!this->body_too_long_)
    this->body_.insert(this->body_.end(), data, data + len);
}

void ZilloscopeWebComponent::send_info_(AsyncWebServerRequest *request) {
  ::zilloscope::WebInfo info;
  info.name = App.get_friendly_name().empty() ? App.get_name().str() : App.get_friendly_name().str();
  info.ws_port = this->ws_port_;
#ifdef USE_ZILLOSCOPE_WEB_ESPHOME_UI
  info.esphome_ui = true;
#endif
  info.gallery = this->gallery_;
  info.home_entities = this->home_entities_;
  info.tabs = this->tabs_;
  info.ws_token = this->ws_token_;
  // The features are fixed after setup: safe from the server's task
  auto *response = request->beginResponse(200, "application/json", ::zilloscope::web_info_json(this->api_, info));
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

// The channel's fallback: one message in the body, the answers of the loop in the response (framed by send_).
void ZilloscopeWebComponent::handle_message_post_(AsyncWebServerRequest *request) {
  if (this->body_too_long_ || this->body_.empty()) {
    request->send(request->beginResponse(this->body_too_long_ ? 413 : 400, "text/plain", std::string("bad body")));
    return;
  }
  uint32_t seq = ++this->http_seq_;
  if (seq == 0)  // 0 means no POST waiting
    seq = ++this->http_seq_;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->http_waiting_ = seq;
    this->http_replies_.clear();
  }
  xSemaphoreTake(this->http_done_, 0);  // a give left by a POST that gave up just as its answers came
  Queued item{::zilloscope::kWebHttpClient, std::move(this->body_)};
  item.http_seq = seq;
  this->enqueue_(std::move(item));
  this->body_.clear();
  const bool answered = xSemaphoreTake(this->http_done_, pdMS_TO_TICKS(HTTP_WAIT_MS)) == pdTRUE;
  std::vector<uint8_t> replies;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->http_waiting_ = 0;  // from now on, the loop drops this message's answers
    if (answered)
      replies.swap(this->http_replies_);
  }
  if (!answered) {
    request->send(request->beginResponse(504, "text/plain", std::string("no answer")));
    return;
  }
  // Sent at once (httpd_resp_send): `replies` outlives it.
  request->send(request->beginResponse(200, "application/octet-stream", replies.data(), replies.size()));
}

void ZilloscopeWebComponent::handleRequest(AsyncWebServerRequest *request) {
  set_nodelay(httpd_req_to_sockfd(*request));
  char buf[AsyncWebServerRequest::URL_BUF_SIZE];
  StringRef url = request->url_to(buf);
  if (url == "/") {
    auto *response =
        request->beginResponse(200, "text/html", ZILLOSCOPE_WEB_PAGE_GZ, ZILLOSCOPE_WEB_PAGE_GZ_SIZE);
    response->addHeader("Content-Encoding", "gzip");
    response->addHeader("Cache-Control", "no-cache");
    request->send(response);
  } else if (url == "/favicon.ico") {
    request->send(request->beginResponse(204, "image/x-icon"));
  } else if (url == "/zilloscope/info") {
    this->send_info_(request);
  } else if (url == "/zilloscope/message" && request->method() == HTTP_POST) {
    this->handle_message_post_(request);
#ifdef USE_ZILLOSCOPE_WEB_ESPHOME_UI
  } else if (url == "/zilloscope/esphome.js") {
    auto *response = request->beginResponse(200, "text/javascript", ZILLOSCOPE_WEB_ESPHOME_JS_GZ,
                                            ZILLOSCOPE_WEB_ESPHOME_JS_GZ_SIZE);
    response->addHeader("Content-Encoding", "gzip");
    response->addHeader("Cache-Control", "no-cache");
    request->send(response);
#endif
#ifdef USE_ZILLOSCOPE_WEB_MIRROR
  } else if (url == "/zilloscope/mirror.js") {
    auto *response =
        request->beginResponse(200, "text/javascript", ZILLOSCOPE_WEB_MIRROR_GZ, ZILLOSCOPE_WEB_MIRROR_GZ_SIZE);
    response->addHeader("Content-Encoding", "gzip");
    response->addHeader("Cache-Control", "no-cache");
    request->send(response);
#endif
  } else {
    request->send(request->beginResponse(404, "text/plain", std::string("not found")));
  }
}

bool ZilloscopeWebComponent::start_ws_() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = this->ws_port_;
  config.ctrl_port = config.ctrl_port + 1;  // ESPHome's server keeps the default one
  config.max_open_sockets = this->ws_clients_;
  config.lru_purge_enable = true;
  config.stack_size = 4096;
  config.open_fn = [](httpd_handle_t, int fd) {
    set_nodelay(fd);
    return ESP_OK;
  };
  // A closed socket: the features forget its client (an upload in progress), in the loop. The server leaves the
  // socket to this callback once one is set.
  config.global_user_ctx = this;
  config.global_user_ctx_free_fn = [](void *) {};  // not free()d by the server: the component owns itself
  config.close_fn = [](httpd_handle_t server, int fd) {
    auto *self = static_cast<ZilloscopeWebComponent *>(httpd_get_global_user_ctx(server));
    Queued item{fd, {}};
    item.closed = true;
    self->enqueue_(std::move(item));
    close(fd);
  };
  if (httpd_start(&this->ws_server_, &config) != ESP_OK) {
    ESP_LOGE(TAG, "WebSocket server not started on port %u", this->ws_port_);
    this->ws_server_ = nullptr;
    return false;
  }
  httpd_uri_t uri = {};
  uri.uri = "/ws";
  uri.method = HTTP_GET;
  uri.handler = ZilloscopeWebComponent::ws_handler_;
  uri.user_ctx = this;
  uri.is_websocket = true;
  uri.ws_pre_handshake_cb = ZilloscopeWebComponent::ws_pre_handshake_;
  httpd_register_uri_handler(this->ws_server_, &uri);
  return true;
}

namespace {

// A header of the request, "" when absent or longer than ESPHome's guard reads (MAX_ORIGIN_LENGTH)
std::string header_of(httpd_req_t *req, const char *name) {
  char value[128];
  const size_t length = httpd_req_get_hdr_value_len(req, name);
  if (length == 0 || length >= sizeof(value) || httpd_req_get_hdr_value_str(req, name, value, sizeof(value)) != ESP_OK)
    return length == 0 ? std::string() : std::string("\x01");  // too long: never a page's own
  return value;
}

bool same_token(const std::string &a, const std::string &b) {
  if (a.size() != b.size())
    return false;
  uint8_t diff = 0;
  for (size_t i = 0; i < a.size(); i++)
    diff |= uint8_t(a[i] ^ b[i]);
  return diff == 0;
}

}  // namespace

// On the WebSocket server's task, before the handshake (ESP_FAIL: the socket is closed after the 403).
esp_err_t ZilloscopeWebComponent::ws_pre_handshake_(httpd_req_t *req) {
  auto *self = static_cast<ZilloscopeWebComponent *>(req->user_ctx);
  const std::string origin = header_of(req, "Origin");
  if (!::zilloscope::web_origin_allowed(origin, header_of(req, "Host"), self->ws_port_, self->base_->get_port())) {
    ESP_LOGW(TAG, "WebSocket refused: opened by a page of another site (%s)", origin.c_str());
    httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, nullptr);
    return ESP_FAIL;
  }
  if (!self->ws_token_.empty()) {
    char query[64] = {}, token[40] = {};
    const bool given = httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK &&
                       httpd_query_key_value(query, "token", token, sizeof(token)) == ESP_OK;
    if (!given || !same_token(token, self->ws_token_)) {
      ESP_LOGW(TAG, "WebSocket refused: without the token of /zilloscope/info (web_server has a password)");
      httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, nullptr);
      return ESP_FAIL;
    }
  }
  return ESP_OK;
}

// On the WebSocket server's task, once per frame (ESP-IDF answers the handshake without calling it: the client asks
// for HELLO itself).
esp_err_t ZilloscopeWebComponent::ws_handler_(httpd_req_t *req) {
  auto *self = static_cast<ZilloscopeWebComponent *>(req->user_ctx);
  const int fd = httpd_req_to_sockfd(req);
  httpd_ws_frame_t frame = {};
  esp_err_t err = httpd_ws_recv_frame(req, &frame, 0);
  if (err != ESP_OK)
    return err;
  if (frame.type != HTTPD_WS_TYPE_BINARY)
    return ESP_OK;  // control frames are answered by the server; text frames are not ours
  if (frame.len > ::zilloscope::kWebMaxMessage) {
    // Not read: answered TOO_LONG (type and request unknown, 0) at once, before the server closes the connection
    // (an answer queued for the loop would come after the closing).
    const uint8_t payload[] = {uint8_t(::zilloscope::ErrorCode::TOO_LONG), 0};
    auto error = ::zilloscope::WebApi::message(::zilloscope::MessageType::ERROR, payload, sizeof(payload));
    httpd_ws_frame_t answer = {};
    answer.type = HTTPD_WS_TYPE_BINARY;
    answer.payload = error.data();
    answer.len = error.size();
    httpd_ws_send_frame(req, &answer);
    return ESP_ERR_INVALID_SIZE;
  }
  std::vector<uint8_t> data(frame.len);
  frame.payload = data.data();
  err = httpd_ws_recv_frame(req, &frame, frame.len);
  if (err != ESP_OK)
    return err;
  self->enqueue_({fd, std::move(data)});
  return ESP_OK;
}

}  // namespace esphome::zilloscope_web_esphome

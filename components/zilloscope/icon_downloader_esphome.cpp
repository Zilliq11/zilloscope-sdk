#include "icon_downloader_esphome.h"

#ifdef USE_ZILLOSCOPE_REMOTE_ICONS
#include <strings.h>

#include <algorithm>
#include <utility>

#include <esp_crt_bundle.h>
#include <esp_http_client.h>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::zilloscope_esphome {

static const char *const TAG = "zilloscope.icons";
static constexpr int kMaxRedirects = 3;
static constexpr uint32_t kStackBytes = 8192;  // the TLS handshake's (the decoders keep their tables on the heap)

bool IconDownloader::start() {
  if (this->task_ != nullptr)
    return true;
  // Core 0, beside the network stack; low priority: the loop (core 1) draws on, the download takes what is left.
  return xTaskCreatePinnedToCore(&IconDownloader::entry_, "zs_icons", kStackBytes, this, 1, &this->task_, 0) == pdPASS;
}

void IconDownloader::submit(const ::zilloscope::IconRequest &request) {
  {
    std::lock_guard<std::mutex> guard(this->lock_);
    auto same = std::find_if(this->waiting_.begin(), this->waiting_.end(),
                             [&](const ::zilloscope::IconRequest &r) { return r.name == request.name; });
    if (same != this->waiting_.end())
      *same = request;
    else
      this->waiting_.push_back(request);
  }
  if (this->task_ != nullptr)
    xTaskNotifyGive(this->task_);
}

bool IconDownloader::take(Result &out) {
  std::lock_guard<std::mutex> guard(this->lock_);
  if (this->done_.empty())
    return false;
  out = std::move(this->done_.front());
  this->done_.pop_front();
  return true;
}

void IconDownloader::entry_(void *arg) { static_cast<IconDownloader *>(arg)->run_(); }

void IconDownloader::run_() {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    for (;;) {
      Result result;
      {
        std::lock_guard<std::mutex> guard(this->lock_);
        if (this->waiting_.empty())
          break;
        result.request = std::move(this->waiting_.front());
        this->waiting_.pop_front();
      }
      const uint32_t start = millis();
      this->download_(result);
      result.elapsed_ms = millis() - start;
      if (result.status == Result::OK && result.request.picture_size > 0) {
        const uint32_t decode_start = micros();
        result.decoded = ::zilloscope::picture_from_image(result.bytes.data(), result.bytes.size(),
                                                          result.request.picture_size, result.picture);
        result.decode_us = micros() - decode_start;
        std::vector<uint8_t>().swap(result.bytes);  // the file is not needed any more
      }
      std::lock_guard<std::mutex> guard(this->lock_);
      this->done_.push_back(std::move(result));
    }
  }
}

// The response's ETag, as the client reads the headers.
static esp_err_t on_event(esp_http_client_event_t *event) {
  if (event->event_id == HTTP_EVENT_ON_HEADER && strcasecmp(event->header_key, "ETag") == 0)
    static_cast<IconDownloader::Result *>(event->user_data)->etag = event->header_value;
  return ESP_OK;
}

void IconDownloader::download_(Result &result) {
  esp_http_client_config_t config = {};
  config.url = result.request.url.c_str();
  config.timeout_ms = kTimeoutMs;
  config.event_handler = &on_event;
  config.user_data = &result;
  config.buffer_size = 1024;
  config.buffer_size_tx = 1024;
  config.max_redirection_count = kMaxRedirects;
#if CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
  config.crt_bundle_attach = esp_crt_bundle_attach;
#endif
  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (client == nullptr) {
    result.reason = "no HTTP client";
    return;
  }
  if (!result.request.etag.empty())
    esp_http_client_set_header(client, "If-None-Match", result.request.etag.c_str());

  int status = 0;
  int64_t length = 0;
  for (int redirects = 0;; redirects++) {
    const esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
      result.reason = esp_err_to_name(err);
      esp_http_client_cleanup(client);
      return;
    }
    length = esp_http_client_fetch_headers(client);
    status = esp_http_client_get_status_code(client);
    const bool redirect = status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
    if (!redirect || redirects >= kMaxRedirects)
      break;
    esp_http_client_flush_response(client, nullptr);
    esp_http_client_set_redirection(client);
    esp_http_client_close(client);
  }

  if (status == 304) {
    result.status = Result::UNCHANGED;
  } else if (status != 200) {
    result.reason = "HTTP " + std::to_string(status);
  } else if (length > int64_t(kMaxBytes)) {
    result.reason = "larger than " + std::to_string(kMaxBytes) + " bytes";
  } else {
    std::vector<uint8_t> &bytes = result.bytes;
    bytes.reserve(length > 0 ? size_t(length) : 4096);
    for (;;) {
      const size_t at = bytes.size();
      if (at >= kMaxBytes) {
        result.reason = "larger than " + std::to_string(kMaxBytes) + " bytes";
        break;
      }
      bytes.resize(std::min(kMaxBytes, at + 2048));
      const int read = esp_http_client_read(client, reinterpret_cast<char *>(bytes.data() + at), int(bytes.size() - at));
      if (read < 0) {
        result.reason = "read error";
        break;
      }
      bytes.resize(at + size_t(read));
      if (read == 0) {
        result.status = Result::OK;
        break;
      }
    }
    if (result.status != Result::OK)
      std::vector<uint8_t>().swap(bytes);
  }
  esp_http_client_close(client);
  esp_http_client_cleanup(client);
}

}  // namespace esphome::zilloscope_esphome
#endif

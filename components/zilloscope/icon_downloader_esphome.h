#pragma once
// ESPHome binding of the icons a display downloads (remote_icons.h): a task on the other core fetches each request
// with ESP-IDF's HTTP client (a conditional request when the image held has an ETag), the main loop hands the bytes
// to the controller, which decodes them (image_decoder.h). A picture (a cover: a photo, 100 ms or more to decode on an
// ESP32-S3) is decoded by the task itself, and the main loop hands over the decoded picture (RemoteIcons::decoded); a
// JPEG picture is decoded as it arrives, a few kilobytes held (a cover of 160 KB on an ESP32 without PSRAM). A file
// read whole is refused when the heap could not hold it. Compiled only when the YAML names a downloaded icon
// (__init__.py defines USE_ZILLOSCOPE_REMOTE_ICONS and asks ESPHome for the HTTP client and the certificate bundle).
#ifdef USE_ZILLOSCOPE_REMOTE_ICONS
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_http_client.h>

#include "remote_icons.h"

namespace esphome::zilloscope_esphome {

class IconDownloader {
 public:
  struct Result {
    enum Status : uint8_t { OK, UNCHANGED, FAILED };
    ::zilloscope::IconRequest request;
    Status status{FAILED};
    std::vector<uint8_t> bytes;
    std::string etag;    // the server's, for the next conditional request
    std::string reason;  // FAILED: why, for the log
    uint32_t elapsed_ms{0};  // the request's time, for the log
    // A picture's (request.picture_size > 0), when OK: decoded by the task, its bytes then freed.
    ::zilloscope::ImageResult decoded{::zilloscope::ImageResult::OK};
    ::zilloscope::Picture picture;
    uint32_t decode_us{0};
    bool streamed{false};  // a JPEG picture decoded as it arrived (decode_us: the download's time with it)
  };

  // The largest file fetched: an icon's GIF is a few kilobytes, a photo to resize a few hundred.
  static constexpr size_t kMaxBytes = 256 * 1024;
  static constexpr uint32_t kTimeoutMs = 10000;

  // Starts the task (once); false if it could not be made.
  bool start();
  // A request of the controller; one still waiting for the same icon is replaced (only the last is shown).
  void submit(const ::zilloscope::IconRequest &request);
  // A finished download, if any.
  bool take(Result &out);

 private:
  static void entry_(void *arg);
  void run_();
  void download_(Result &result);
  // A JPEG picture decoded as it arrives (picture_from_jpeg over the response); `head` its first bytes, already read.
  static void stream_picture_(esp_http_client_handle_t client, const uint8_t *head, size_t count, Result &result);
  // The body read whole (an icon, a picture that is not a JPEG), at most `limit` bytes; `head` its first bytes.
  static void read_whole_(esp_http_client_handle_t client, const uint8_t *head, size_t count, int64_t length,
                          size_t limit, Result &result);

  std::mutex lock_;
  TaskHandle_t task_{nullptr};
  std::deque<::zilloscope::IconRequest> waiting_;
  std::deque<Result> done_;
};

}  // namespace esphome::zilloscope_esphome
#endif

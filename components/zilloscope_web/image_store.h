#pragma once
// Where a display keeps images (PLAN-WEB, study E1): the "storage" feature of the web channel (storage_feature.h)
// saves and reads them through this interface. On the device, a LittleFS partition (zilloscope_web storage:, the
// store in image_store_esphome.*); in the simulator and the tests, memory. No platform dependency here.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace zilloscope {

struct StoredImageInfo {
  std::string id;
  std::string name;
  uint32_t saved = 0;  // when, in seconds since the epoch (the page's clock)
  size_t length = 0;   // its pixels' bytes: the display's size when it was saved, maybe not the current one
  // An icon of the tiles mode (source storage or sd, remote_icons.h) rather than an image: the file as sent (a GIF or
  // a PNG, decoded where it is shown), `length` its bytes, `name` the icon's name.
  bool icon = false;
};

class ImageStore {
 public:
  virtual ~ImageStore() = default;
  // Newest first.
  virtual std::vector<StoredImageInfo> list() = 0;
  virtual bool exists(const std::string &id) = 0;
  // Writing an image, in pieces: begin, append in order, commit. False at any step: the image is not kept (abort()
  // forgets what was begun).
  virtual bool begin(const StoredImageInfo &info, size_t length) = 0;
  virtual bool append(const uint8_t *data, size_t length) = 0;
  virtual bool commit() = 0;
  virtual void abort() = 0;
  // Appends the image's pixels to `out` (a message being built: no copy aside) if it has `length` bytes; false for an
  // unknown id, or an image saved for another size (the display's size changed in its YAML since).
  virtual bool read(const std::string &id, size_t length, std::vector<uint8_t> &out) = 0;
  virtual bool remove(const std::string &id) = 0;
  // Bytes used and in all (0 in all: unknown).
  virtual size_t used() = 0;
  virtual size_t total() = 0;
  // False while it cannot be used (a memory card taken out): its images are not listed, nothing is written.
  virtual bool available() { return true; }
  // A store whose reading would make its caller wait (a memory card, read in a task of its own): read_later() gives
  // the pixels afterwards, on the caller's thread (the store's own polling), to `done` (nullptr: not read); false if
  // the read cannot even be asked. read() stays, and may wait.
  virtual bool reads_later() const { return false; }
  virtual bool read_later(const std::string &id, size_t length, std::function<void(const uint8_t *pixels)> done) {
    return false;
  }
};

// In memory, up to a number of bytes of pixels: the simulator's store, and the tests'.
class MemoryImageStore : public ImageStore {
 public:
  explicit MemoryImageStore(size_t capacity) : capacity_(capacity) {}
  std::vector<StoredImageInfo> list() override;
  bool exists(const std::string &id) override { return this->images_.count(id) != 0; }
  bool begin(const StoredImageInfo &info, size_t length) override;
  bool append(const uint8_t *data, size_t length) override;
  bool commit() override;
  void abort() override;
  bool read(const std::string &id, size_t length, std::vector<uint8_t> &out) override;
  bool remove(const std::string &id) override { return this->images_.erase(id) != 0; }
  size_t used() override;
  size_t total() override { return this->capacity_; }

 private:
  struct Image {
    StoredImageInfo info;
    std::vector<uint8_t> pixels;
  };
  size_t capacity_;
  std::map<std::string, Image> images_;
  bool writing_ = false;
  Image pending_;
  size_t expected_ = 0;
};

}  // namespace zilloscope

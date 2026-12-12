#pragma once
// The device's image store (image_store.h) on a LittleFS partition (zilloscope_web storage:): a FileImageStore
// (file_image_store.h: the same files, the same list) in the partition, mounted at /zs (esp_littlefs) and formatted
// the first time; only its room is the partition's own, as LittleFS counts it (its blocks included).
// The list of the images and the partition's use are read once, at the mount, then kept up to date by commit() and
// remove(): LIST, ITEMS and SAVE do not read the flash in ESPHome's loop (only GET reads its image).
#include "esphome/core/defines.h"
#ifdef USE_ZILLOSCOPE_WEB_STORAGE
#include <string>

#include "file_image_store.h"

namespace esphome {
namespace zilloscope_web_esphome {

class LittleFsImageStore : public ::zilloscope::FileImageStore {
 public:
  LittleFsImageStore();
  // Mounts the partition: false without it (a firmware sent by OTA keeps the partition table of its first flash).
  bool mount(const char *label);
  bool commit() override;
  bool remove(const std::string &id) override;
  size_t used() override { return this->used_; }
  size_t total() override { return this->total_; }

 protected:
  bool has_room_(size_t bytes, size_t replaced) const override;

 private:
  void measure_();  // used_ and total_, from the partition
  std::string label_;
  size_t used_ = 0, total_ = 0;
};

}  // namespace zilloscope_web_esphome
}  // namespace esphome
#endif

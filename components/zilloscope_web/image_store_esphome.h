#pragma once
// The device's image store (image_store.h) on a LittleFS partition (zilloscope_web storage:): one file per image,
// <id>.zsi, a header ("ZSI1", or "ZSF1" for an icon; saved u32, name: length u8 and bytes: file_image_store.h) then
// the RGB bytes (an icon: its file); an image being written goes
// to .part, renamed once whole. The partition is mounted at /zs (esp_littlefs), formatted the first time.
// The list of the images and the partition's use are read once, at the mount, then kept up to date by commit() and
// remove(): LIST, ITEMS and SAVE do not read the flash in ESPHome's loop (only GET reads its image).
#include "esphome/core/defines.h"
#ifdef USE_ZILLOSCOPE_WEB_STORAGE
#include <cstdio>
#include <string>
#include <vector>

#include "image_store.h"

namespace esphome {
namespace zilloscope_web_esphome {

class LittleFsImageStore : public ::zilloscope::ImageStore {
 public:
  // Mounts the partition: false without it (a firmware sent by OTA keeps the partition table of its first flash).
  bool mount(const char *label);
  std::vector<::zilloscope::StoredImageInfo> list() override;
  bool exists(const std::string &id) override;
  bool begin(const ::zilloscope::StoredImageInfo &info, size_t length) override;
  bool append(const uint8_t *data, size_t length) override;
  bool commit() override;
  void abort() override;
  bool read(const std::string &id, size_t length, std::vector<uint8_t> &out) override;
  bool remove(const std::string &id) override;
  size_t used() override;
  size_t total() override;

 private:
  std::string path_(const std::string &id) const;
  std::vector<::zilloscope::StoredImageInfo> scan_() const;
  void measure_();  // used_ and total_, from the partition
  std::string label_;
  std::vector<::zilloscope::StoredImageInfo> index_;  // newest first
  size_t used_ = 0, total_ = 0;
  ::zilloscope::StoredImageInfo writing_info_;
  FILE *writing_ = nullptr;
  size_t expected_ = 0, written_ = 0;
};

}  // namespace zilloscope_web_esphome
}  // namespace esphome
#endif

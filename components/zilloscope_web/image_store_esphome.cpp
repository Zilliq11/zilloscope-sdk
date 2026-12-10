#include "image_store_esphome.h"
#ifdef USE_ZILLOSCOPE_WEB_STORAGE
#include <dirent.h>

#include <algorithm>
#include <cstring>

#include "esp_littlefs.h"
#include "esphome/core/log.h"
#include "file_image_store.h"

namespace esphome {
namespace zilloscope_web_esphome {

static const char *const TAG = "zilloscope_web.storage";
static const char *const BASE = "/zs";

bool LittleFsImageStore::mount(const char *label) {
  this->label_ = label;
  esp_vfs_littlefs_conf_t conf{};
  conf.base_path = BASE;
  conf.partition_label = label;
  conf.format_if_mount_failed = true;
  const esp_err_t err = esp_vfs_littlefs_register(&conf);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "No image storage: partition '%s' %s (its partition table comes with a flash over USB)", label,
             esp_err_to_name(err));
    return false;
  }
  std::remove((std::string(BASE) + "/.part").c_str());
  this->index_ = this->scan_();
  this->measure_();
  ESP_LOGI(TAG, "Image storage: %u images, %u of %u bytes used", unsigned(this->index_.size()), unsigned(this->used_),
           unsigned(this->total_));
  return true;
}

// Newest first, then by id.
static bool newer(const ::zilloscope::StoredImageInfo &a, const ::zilloscope::StoredImageInfo &b) {
  return a.saved != b.saved ? a.saved > b.saved : a.id > b.id;
}

void LittleFsImageStore::measure_() {
  size_t total = 0, used = 0;
  if (esp_littlefs_info(this->label_.c_str(), &total, &used) == ESP_OK) {
    this->total_ = total;
    this->used_ = used;
  }
}

std::string LittleFsImageStore::path_(const std::string &id) const { return std::string(BASE) + "/" + id + ".zsi"; }

std::vector<::zilloscope::StoredImageInfo> LittleFsImageStore::list() { return this->index_; }

// Every image's header, from the files (at the mount only).
std::vector<::zilloscope::StoredImageInfo> LittleFsImageStore::scan_() const {
  std::vector<::zilloscope::StoredImageInfo> out;
  DIR *dir = opendir(BASE);
  if (dir == nullptr)
    return out;
  while (struct dirent *entry = readdir(dir)) {
    std::string name = entry->d_name;
    if (name.size() < 5 || name.compare(name.size() - 4, 4, ".zsi") != 0)
      continue;
    ::zilloscope::StoredImageInfo info;
    info.id = name.substr(0, name.size() - 4);
    FILE *file = std::fopen(this->path_(info.id).c_str(), "rb");
    if (file == nullptr)
      continue;
    if (::zilloscope::read_zsi_header(file, info))
      out.push_back(std::move(info));
    std::fclose(file);
  }
  closedir(dir);
  std::sort(out.begin(), out.end(), newer);
  return out;
}

bool LittleFsImageStore::exists(const std::string &id) {
  return std::any_of(this->index_.begin(), this->index_.end(),
                     [&id](const ::zilloscope::StoredImageInfo &image) { return image.id == id; });
}

bool LittleFsImageStore::begin(const ::zilloscope::StoredImageInfo &info, size_t length) {
  this->abort();
  const size_t header = 9 + info.name.size();
  if (this->total_ != 0 && this->used_ + header + length + 8192 > this->total_)  // LittleFS's own blocks
    return false;
  this->writing_ = std::fopen((std::string(BASE) + "/.part").c_str(), "wb");
  if (this->writing_ == nullptr)
    return false;
  const std::vector<uint8_t> head = ::zilloscope::zsi_header(info);  // file_image_store.h: the same files
  if (std::fwrite(head.data(), 1, head.size(), this->writing_) != head.size()) {
    this->abort();
    return false;
  }
  this->writing_info_ = info;
  this->expected_ = length;
  this->written_ = 0;
  return true;
}

bool LittleFsImageStore::append(const uint8_t *data, size_t length) {
  if (this->writing_ == nullptr || this->written_ + length > this->expected_ ||
      std::fwrite(data, 1, length, this->writing_) != length)
    return false;
  this->written_ += length;
  return true;
}

bool LittleFsImageStore::commit() {
  if (this->writing_ == nullptr || this->written_ != this->expected_)
    return false;
  const bool closed = std::fclose(this->writing_) == 0;
  this->writing_ = nullptr;
  const std::string part = std::string(BASE) + "/.part";
  if (!closed || std::rename(part.c_str(), this->path_(this->writing_info_.id).c_str()) != 0) {
    std::remove(part.c_str());
    this->measure_();
    return false;
  }
  this->writing_info_.length = this->expected_;
  this->index_.insert(std::upper_bound(this->index_.begin(), this->index_.end(), this->writing_info_, newer),
                      this->writing_info_);
  this->measure_();
  ESP_LOGD(TAG, "Image %s kept", this->writing_info_.id.c_str());
  return true;
}

void LittleFsImageStore::abort() {
  if (this->writing_ != nullptr) {
    std::fclose(this->writing_);
    this->writing_ = nullptr;
    std::remove((std::string(BASE) + "/.part").c_str());
  }
}

bool LittleFsImageStore::read(const std::string &id, size_t length, std::vector<uint8_t> &out) {
  FILE *file = std::fopen(this->path_(id).c_str(), "rb");
  if (file == nullptr)
    return false;
  ::zilloscope::StoredImageInfo info;
  bool ok = ::zilloscope::read_zsi_header(file, info) && info.length == length;
  if (ok) {
    const size_t at = out.size();
    out.resize(at + length);
    ok = std::fread(out.data() + at, 1, length, file) == length;
    if (!ok)
      out.resize(at);
  }
  std::fclose(file);
  return ok;
}

bool LittleFsImageStore::remove(const std::string &id) {
  if (std::remove(this->path_(id).c_str()) != 0)
    return false;
  this->index_.erase(std::remove_if(this->index_.begin(), this->index_.end(),
                                    [&id](const ::zilloscope::StoredImageInfo &image) { return image.id == id; }),
                     this->index_.end());
  this->measure_();
  return true;
}

size_t LittleFsImageStore::used() { return this->used_; }

size_t LittleFsImageStore::total() { return this->total_; }

}  // namespace zilloscope_web_esphome
}  // namespace esphome
#endif

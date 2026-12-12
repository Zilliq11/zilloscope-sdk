#include "image_store_esphome.h"
#ifdef USE_ZILLOSCOPE_WEB_STORAGE
#include "esp_littlefs.h"
#include "esphome/core/log.h"

namespace esphome {
namespace zilloscope_web_esphome {

static const char *const TAG = "zilloscope_web.storage";
static const char *const BASE = "/zs";
static constexpr size_t kLittleFsMargin = 8192;  // LittleFS's own blocks, beyond the files' bytes

// No capacity of its own: has_room_ asks the partition
LittleFsImageStore::LittleFsImageStore() : FileImageStore(BASE, 0) {}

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
  if (!this->open()) {
    ESP_LOGW(TAG, "No image storage: %s cannot be read", BASE);
    return false;
  }
  this->measure_();
  ESP_LOGI(TAG, "Image storage: %u images, %u of %u bytes used", unsigned(this->list().size()), unsigned(this->used_),
           unsigned(this->total_));
  return true;
}

void LittleFsImageStore::measure_() {
  size_t total = 0, used = 0;
  if (esp_littlefs_info(this->label_.c_str(), &total, &used) == ESP_OK) {
    this->total_ = total;
    this->used_ = used;
  }
}

// The partition's use, without counting back the file it replaces (LittleFS frees its blocks only once renamed)
bool LittleFsImageStore::has_room_(size_t bytes, size_t /*replaced*/) const {
  return this->total_ == 0 || this->used_ + bytes + kLittleFsMargin <= this->total_;
}

bool LittleFsImageStore::commit() {
  const bool kept = FileImageStore::commit();
  this->measure_();
  if (kept)
    ESP_LOGD(TAG, "Image kept");
  return kept;
}

bool LittleFsImageStore::remove(const std::string &id) {
  if (!FileImageStore::remove(id))
    return false;
  this->measure_();
  return true;
}

}  // namespace zilloscope_web_esphome
}  // namespace esphome
#endif

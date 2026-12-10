#include "storage_feature.h"

#include <algorithm>
#include <cstdio>

namespace zilloscope {

namespace {

bool valid_icon_name(const std::string &name) {
  if (name.empty() || name.size() > StorageFeature::kMaxName)
    return false;
  for (char c : name)
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || c == '_'))
      return false;
  return true;
}

bool valid_id(const std::string &id) {
  if (id.empty() || id.size() > 16)
    return false;
  for (char c : id)
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')))
      return false;
  return true;
}

}  // namespace

bool StorageFeature::attach(WebApi &api, ImageStore *flash, std::function<uint32_t()> clock) {
  this->api_ = &api;
  if (flash != nullptr)
    this->volumes_.insert(this->volumes_.begin(), Volume{"flash", flash, false});
  this->revision_++;
  this->clock_ = std::move(clock);
  return api.add_feature(
      "storage", web_protocol::storage::kFirst, web_protocol::storage::kLast,
      [this](const WebRequest &request, const uint8_t *payload, size_t length) {
        return this->handle_(request, payload, length);
      },
      [this](WebClient client) {
        if (this->uploading_ && client == this->uploader_)  // its page closed during the upload: the file is dropped
          this->end_upload_();
      });
}

void StorageFeature::add_volume(const std::string &name, ImageStore *store, bool removable) {
  this->volumes_.push_back(Volume{name, store, removable});
  this->revision_++;
}

int StorageFeature::default_volume_() const {
  int first = -1;
  for (size_t i = 0; i < this->volumes_.size(); i++) {
    if (!this->volumes_[i].store->available())
      continue;
    if (this->volumes_[i].removable)
      return int(i);
    if (first < 0)
      first = int(i);
  }
  return first;
}

int StorageFeature::find_(const std::string &id, const std::string &volume) const {
  for (size_t i = 0; i < this->volumes_.size(); i++) {
    const Volume &v = this->volumes_[i];
    if ((volume.empty() || v.name == volume) && v.store->available() && v.store->exists(id))
      return int(i);
  }
  return -1;
}

bool StorageFeature::taken_(const std::string &id) const { return this->find_(id, "") >= 0; }

void StorageFeature::volumes_changed() {
  this->revision_++;
  if (this->uploading_ && !this->volumes_[this->upload_volume_].store->available())
    this->end_upload_();
  if (this->api_ != nullptr)
    this->api_->broadcast(WebApi::message(kItems, this->items()));
}

std::string StorageFeature::items() const {
  const size_t size = this->image_size_();
  struct Entry {
    StoredImageInfo info;
    const std::string *volume;
  };
  std::vector<Entry> images;
  for (const Volume &v : this->volumes_)
    if (v.store->available())
      for (auto &image : v.store->list())
        images.push_back(Entry{std::move(image), &v.name});
  std::stable_sort(images.begin(), images.end(), [](const Entry &a, const Entry &b) {
    return a.info.saved != b.info.saved ? a.info.saved > b.info.saved : a.info.id > b.info.id;
  });
  std::string json = "{\"images\":[";
  bool first = true;
  for (const Entry &image : images) {
    json += std::string(first ? "" : ",") + "{\"id\":" + web_json_string(image.info.id) +
            ",\"name\":" + web_json_string(image.info.name) + ",\"saved\":" + std::to_string(image.info.saved) +
            ",\"volume\":" + web_json_string(*image.volume) +
            (image.info.icon ? ",\"icon\":true,\"length\":" + std::to_string(image.info.length) + "}"
             : image.info.length != size ? ",\"other_size\":true}"
                                         : "}");
    first = false;
  }
  const int chosen = this->default_volume_();
  ImageStore *store = chosen < 0 ? nullptr : this->volumes_[chosen].store;
  json += "],\"used\":" + std::to_string(store ? store->used() : 0) +
          ",\"total\":" + std::to_string(store ? store->total() : 0) + ",\"volumes\":[";
  first = true;
  for (size_t i = 0; i < this->volumes_.size(); i++) {
    const Volume &v = this->volumes_[i];
    if (!v.store->available())
      continue;
    json += std::string(first ? "" : ",") + "{\"name\":" + web_json_string(v.name) +
            ",\"used\":" + std::to_string(v.store->used()) + ",\"total\":" + std::to_string(v.store->total()) +
            ",\"default\":" + (int(i) == chosen ? "true}" : "false}");
    first = false;
  }
  return json + "]}";
}

void StorageFeature::send_next_(const WebRequest &request, uint32_t offset) const {
  auto message = WebApi::begin_message(kNext, 4);
  ByteWriter(message).u32(offset);
  this->api_->reply(request, std::move(message));
}

void StorageFeature::end_upload_() {
  if (this->uploading_)
    this->volumes_[this->upload_volume_].store->abort();
  this->uploading_ = false;
}

ErrorCode StorageFeature::save_(const WebRequest &request, ByteReader &in) {
  const uint32_t saved = in.u32();
  const std::string name = in.text();
  // An icon: kind 1, its file's length, its volume (empty: the default one)
  bool icon = false;
  size_t length = this->image_size_();
  std::string volume_name;
  if (in.ok() && !in.done()) {
    icon = in.u8() == 1;
    length = in.u32();
    volume_name = in.text();
    if (!icon || !valid_icon_name(name) || length == 0 || length > kMaxIconFile)
      return ErrorCode::REFUSED;
  }
  if (!in.done() || name.size() > kMaxName)
    return ErrorCode::REFUSED;
  // Another page is sending its image. The HTTP fallback's clients all have one number (kWebHttpClient): one of them
  // may be another page, so its SAVE waits too, as another client's would.
  const bool other = request.client != this->uploader_ || request.client == kWebHttpClient;
  if (this->uploading_ && other && (!this->clock_ || this->now_() - this->last_data_ms_ < kStaleMs))
    return ErrorCode::BUSY;
  this->end_upload_();      // this client's own, or one left without data: dropped
  // The id: the time, in hexadecimal, then a letter while it is taken
  char text[16];
  std::snprintf(text, sizeof(text), "%lx", static_cast<unsigned long>(saved));
  std::string id = text;
  for (char suffix = 'a'; this->taken_(id) && suffix <= 'z'; suffix++)
    id = std::string(text) + suffix;
  int volume = this->default_volume_();
  if (!volume_name.empty()) {
    volume = -1;
    for (size_t i = 0; i < this->volumes_.size(); i++)
      if (this->volumes_[i].name == volume_name && this->volumes_[i].store->available())
        volume = int(i);
  }
  StoredImageInfo info{id, name, saved};
  info.icon = icon;
  if (volume < 0 || this->taken_(id) || !this->volumes_[volume].store->begin(info, length))
    return ErrorCode::REFUSED;
  this->uploading_ = true;
  this->upload_volume_ = volume;
  this->uploader_ = request.client;
  this->received_ = 0;
  this->expected_ = length;
  this->upload_info_ = info;
  this->last_data_ms_ = this->now_();
  this->send_next_(request, 0);
  return ErrorCode::NONE;
}

ErrorCode StorageFeature::data_(const WebRequest &request, ByteReader &in) {
  if (!this->uploading_ || request.client != this->uploader_)
    return ErrorCode::REFUSED;
  const uint32_t offset = in.u32();
  const size_t count = in.left();
  const size_t image_size = this->expected_;
  ImageStore *store = this->volumes_[this->upload_volume_].store;
  if (!in.ok() || offset != this->received_ || this->received_ + count > image_size || !store->append(in.rest(), count)) {
    this->end_upload_();
    return ErrorCode::REFUSED;
  }
  this->received_ += uint32_t(count);
  this->last_data_ms_ = this->now_();
  if (this->received_ < image_size) {
    this->send_next_(request, this->received_);
    return ErrorCode::NONE;
  }
  this->uploading_ = false;
  if (!store->commit()) {
    store->abort();
    return ErrorCode::REFUSED;
  }
  // An icon sent again replaces the one of its name on its volume: the older files go (one file per icon)
  if (this->upload_info_.icon)
    for (const StoredImageInfo &older : store->list())
      if (older.icon && older.name == this->upload_info_.name && older.id != this->upload_info_.id)
        store->remove(older.id);
  this->revision_++;
  this->send_next_(request, this->received_);
  this->api_->broadcast(WebApi::message(kItems, this->items()));
  if (this->upload_info_.icon && this->icon_listener_)
    this->icon_listener_(this->volumes_[this->upload_volume_].name, this->upload_info_.name);
  return ErrorCode::NONE;
}

bool StorageFeature::icon_(const std::string &volume, const std::string &name, StoredImageInfo &info,
                           int &index) const {
  bool found = false;
  for (size_t i = 0; i < this->volumes_.size(); i++) {
    const Volume &v = this->volumes_[i];
    if (v.name != volume || !v.store->available())
      continue;
    for (const StoredImageInfo &entry : v.store->list())
      if (entry.icon && entry.name == name &&
          (!found || entry.saved > info.saved || (entry.saved == info.saved && entry.id > info.id))) {
        info = entry;
        index = int(i);
        found = true;
      }
  }
  return found;
}

std::string StorageFeature::icon_id(const std::string &volume, const std::string &name) const {
  StoredImageInfo info;
  int index = -1;
  return this->icon_(volume, name, info, index) ? info.id : std::string();
}

bool StorageFeature::read_icon(const std::string &volume, const std::string &name,
                               std::function<void(const uint8_t *data, size_t size, const std::string &id)> done) {
  StoredImageInfo info;
  int index = -1;
  if (!this->icon_(volume, name, info, index))
    return false;
  ImageStore *store = this->volumes_[index].store;
  const std::string id = info.id;
  const size_t size = info.length;
  if (store->reads_later())
    return store->read_later(id, size, [done, id, size](const uint8_t *data) { done(data, size, id); });
  std::vector<uint8_t> bytes;
  const bool read = store->read(id, size, bytes);
  done(read ? bytes.data() : nullptr, size, id);
  return true;
}

size_t StorageFeature::length_of_(int volume, const std::string &id) const {
  for (const StoredImageInfo &info : this->volumes_[volume].store->list())
    if (info.id == id)
      return info.icon ? info.length : this->image_size_();
  return this->image_size_();
}

size_t StorageFeature::image_count() const {
  size_t count = 0;
  for (const Volume &v : this->volumes_)
    if (v.store->available())
      for (const StoredImageInfo &info : v.store->list())
        count += info.icon ? 0 : 1;
  return count;
}

bool StorageFeature::read_named(const std::string &name, std::function<void(const uint8_t *pixels)> done) {
  if (this->api_ == nullptr)
    return false;
  const size_t size = this->image_size_();
  ImageStore *store = nullptr;
  StoredImageInfo newest;
  for (const Volume &v : this->volumes_) {
    if (!v.store->available())
      continue;
    for (const StoredImageInfo &info : v.store->list())
      if (!info.icon && info.name == name && info.length == size &&
          (store == nullptr || info.saved > newest.saved)) {
        store = v.store;
        newest = info;
      }
  }
  if (store == nullptr)
    return false;
  if (store->reads_later())
    return store->read_later(newest.id, size, std::move(done));
  std::vector<uint8_t> pixels;
  done(store->read(newest.id, size, pixels) ? pixels.data() : nullptr);
  return true;
}

ErrorCode StorageFeature::handle_(const WebRequest &request, const uint8_t *payload, size_t length) {
  ByteReader in(payload, length);
  switch (request.type) {
    case kList:
      this->api_->reply(request, WebApi::message(kItems, this->items()));
      return ErrorCode::NONE;
    case kSave:
      return this->save_(request, in);
    case kData:
      return this->data_(request, in);
    case kGet: {
      const std::string id = in.text();
      const std::string volume = in.done() ? std::string() : in.text();
      const int found = in.done() && valid_id(id) ? this->find_(id, volume) : -1;
      if (found < 0)
        return ErrorCode::REFUSED;
      // Built in place: the pixels read from the store straight after the id
      const size_t size = this->length_of_(found, id);
      ImageStore *store = this->volumes_[found].store;
      // A store read in a task of its own: answered once read (not over HTTP, whose answer is due on return)
      if (store->reads_later() && request.client != kWebHttpClient) {
        WebApi *api = this->api_;
        const bool asked = store->read_later(id, size, [api, request, id, size](const uint8_t *pixels) {
          if (pixels == nullptr) {
            api->refuse(request, ErrorCode::REFUSED);
            return;
          }
          auto message = WebApi::begin_message(kImage, 1 + id.size() + size);
          ByteWriter(message).text(id);
          message.insert(message.end(), pixels, pixels + size);
          api->reply(request, std::move(message));
        });
        return asked ? ErrorCode::NONE : ErrorCode::REFUSED;
      }
      auto message = WebApi::begin_message(kImage, 1 + id.size() + size);
      ByteWriter(message).text(id);
      if (!store->read(id, size, message))
        return ErrorCode::REFUSED;
      this->api_->reply(request, std::move(message));
      return ErrorCode::NONE;
    }
    case kDelete: {
      const std::string id = in.text();
      const std::string volume = in.done() ? std::string() : in.text();
      const int found = in.done() && valid_id(id) ? this->find_(id, volume) : -1;
      StoredImageInfo removed;
      if (found >= 0)
        for (const StoredImageInfo &info : this->volumes_[found].store->list())
          if (info.id == id)
            removed = info;
      if (found < 0 || !this->volumes_[found].store->remove(id))
        return ErrorCode::REFUSED;
      if (removed.icon && this->icon_listener_)
        this->icon_listener_(this->volumes_[found].name, removed.name);
      this->revision_++;
      const std::string json = this->items();
      this->api_->reply(request, WebApi::message(kItems, json));
      this->api_->broadcast(WebApi::message(kItems, json), request.client);
      return ErrorCode::NONE;
    }
    default:
      return ErrorCode::REFUSED;  // ITEMS, NEXT, IMAGE: the device's own
  }
}

}  // namespace zilloscope

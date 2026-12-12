#include "file_image_store.h"

#include <dirent.h>

#include <algorithm>
#include <cstring>

namespace zilloscope {

namespace {

const char kMagic[4] = {'Z', 'S', 'I', '1'};
const char kIconMagic[4] = {'Z', 'S', 'F', '1'};

const size_t kMaxName = 255;  // its length is one byte

bool newer(const StoredImageInfo &a, const StoredImageInfo &b) {
  return a.saved != b.saved ? a.saved > b.saved : a.id > b.id;
}

}  // namespace

size_t zsi_header_size(const StoredImageInfo &info) { return 9 + std::min(info.name.size(), kMaxName); }

const StoredImageInfo *ImageIndex::find(const std::string &id) const {
  for (const auto &image : this->images_)
    if (image.id == id)
      return &image;
  return nullptr;
}

bool ImageIndex::put(const StoredImageInfo &info, StoredImageInfo *replaced) {
  const bool had = this->erase(info.id, replaced);
  this->images_.insert(std::upper_bound(this->images_.begin(), this->images_.end(), info, newer), info);
  return had;
}

bool ImageIndex::erase(const std::string &id, StoredImageInfo *erased) {
  for (auto it = this->images_.begin(); it != this->images_.end(); ++it)
    if (it->id == id) {
      if (erased != nullptr)
        *erased = std::move(*it);
      this->images_.erase(it);
      return true;
    }
  return false;
}

void ImageIndex::assign(std::vector<StoredImageInfo> images) {
  this->images_ = std::move(images);
  std::sort(this->images_.begin(), this->images_.end(), newer);
}

std::vector<uint8_t> zsi_header(const StoredImageInfo &info) {
  const char *magic = info.icon ? kIconMagic : kMagic;
  std::vector<uint8_t> head(magic, magic + 4);
  for (int i = 0; i < 4; i++)
    head.push_back(uint8_t(info.saved >> (8 * i)));
  const size_t name = std::min(info.name.size(), kMaxName);
  head.push_back(uint8_t(name));
  head.insert(head.end(), info.name.begin(), info.name.begin() + name);
  return head;
}

bool read_zsi_header(FILE *file, StoredImageInfo &info) {
  uint8_t head[9];
  if (std::fread(head, 1, sizeof(head), file) != sizeof(head))
    return false;
  info.icon = std::memcmp(head, kIconMagic, 4) == 0;
  if (!info.icon && std::memcmp(head, kMagic, 4) != 0)
    return false;
  info.saved = uint32_t(head[4]) | uint32_t(head[5]) << 8 | uint32_t(head[6]) << 16 | uint32_t(head[7]) << 24;
  info.name.resize(head[8]);
  if (head[8] != 0 && std::fread(&info.name[0], 1, head[8], file) != head[8])
    return false;
  const long start = std::ftell(file);
  if (start < 0 || std::fseek(file, 0, SEEK_END) != 0)
    return false;
  const long end = std::ftell(file);
  if (end < start || std::fseek(file, start, SEEK_SET) != 0)
    return false;
  info.length = size_t(end - start);
  return true;
}

void FileImageStore::set_available(bool available) {
  if (available == this->available_)
    return;
  this->abort();
  this->index_.clear();
  this->used_ = 0;
  this->available_ = available && this->open();
}

bool FileImageStore::open() {
  this->abort();
  std::remove(this->part_().c_str());
  DIR *dir = opendir(this->folder_.c_str());
  if (dir == nullptr)
    return false;
  std::vector<StoredImageInfo> images;
  this->used_ = 0;
  while (struct dirent *entry = readdir(dir)) {
    const std::string name = entry->d_name;
    if (name.size() < 5 || name.compare(name.size() - 4, 4, ".zsi") != 0)
      continue;
    StoredImageInfo info;
    info.id = name.substr(0, name.size() - 4);
    FILE *file = std::fopen(this->path_(info.id).c_str(), "rb");
    if (file == nullptr)
      continue;
    if (read_zsi_header(file, info)) {
      this->used_ += zsi_file_size(info);
      images.push_back(std::move(info));
    }
    std::fclose(file);
  }
  closedir(dir);
  this->index_.assign(std::move(images));
  return true;
}

bool FileImageStore::exists(const std::string &id) { return this->index_.exists(id); }

bool FileImageStore::begin(const StoredImageInfo &info, size_t length) {
  this->abort();
  if (!this->available_)
    return false;
  const std::vector<uint8_t> head = zsi_header(info);
  // An image of the same id replaces its file: its room comes back.
  const StoredImageInfo *same = this->index_.find(info.id);
  if (!this->has_room_(head.size() + length, same != nullptr ? zsi_file_size(*same) : 0))
    return false;
  this->writing_ = std::fopen(this->part_().c_str(), "wb");
  if (this->writing_ == nullptr)
    return false;
  if (std::fwrite(head.data(), 1, head.size(), this->writing_) != head.size()) {
    this->abort();
    return false;
  }
  this->writing_info_ = info;
  this->writing_info_.name.resize(head.size() - 9);
  this->expected_ = length;
  this->written_ = 0;
  return true;
}

bool FileImageStore::append(const uint8_t *data, size_t length) {
  if (this->writing_ == nullptr || this->written_ + length > this->expected_ ||
      std::fwrite(data, 1, length, this->writing_) != length)
    return false;
  this->written_ += length;
  return true;
}

bool FileImageStore::commit() {
  if (this->writing_ == nullptr || this->written_ != this->expected_)
    return false;
  const bool closed = std::fclose(this->writing_) == 0;
  this->writing_ = nullptr;
  const std::string part = this->part_();
  if (!closed || std::rename(part.c_str(), this->path_(this->writing_info_.id).c_str()) != 0) {
    std::remove(part.c_str());
    return false;
  }
  this->writing_info_.length = this->expected_;
  StoredImageInfo replaced;
  if (this->index_.put(this->writing_info_, &replaced))
    this->used_ -= zsi_file_size(replaced);
  this->used_ += zsi_file_size(this->writing_info_);
  return true;
}

void FileImageStore::abort() {
  if (this->writing_ != nullptr) {
    std::fclose(this->writing_);
    this->writing_ = nullptr;
    std::remove(this->part_().c_str());
  }
}

bool FileImageStore::read(const std::string &id, size_t length, std::vector<uint8_t> &out) {
  if (!this->exists(id))
    return false;
  FILE *file = std::fopen(this->path_(id).c_str(), "rb");
  if (file == nullptr)
    return false;
  StoredImageInfo info;
  bool ok = read_zsi_header(file, info) && info.length == length;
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

bool FileImageStore::remove(const std::string &id) {
  StoredImageInfo removed;
  if (!this->index_.exists(id) || std::remove(this->path_(id).c_str()) != 0)
    return false;
  this->index_.erase(id, &removed);
  this->used_ -= zsi_file_size(removed);
  return true;
}

}  // namespace zilloscope

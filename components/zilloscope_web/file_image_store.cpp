#include "file_image_store.h"

#include <dirent.h>

#include <algorithm>
#include <cstring>

namespace zilloscope {

namespace {

const char kMagic[4] = {'Z', 'S', 'I', '1'};
const char kIconMagic[4] = {'Z', 'S', 'F', '1'};

// Newest first, then by id (as MemoryImageStore and the device's store).
bool newer(const StoredImageInfo &a, const StoredImageInfo &b) {
  return a.saved != b.saved ? a.saved > b.saved : a.id > b.id;
}

size_t file_size(const StoredImageInfo &info) { return 9 + info.name.size() + info.length; }

}  // namespace

std::vector<uint8_t> zsi_header(const StoredImageInfo &info) {
  const char *magic = info.icon ? kIconMagic : kMagic;
  std::vector<uint8_t> head(magic, magic + 4);
  for (int i = 0; i < 4; i++)
    head.push_back(uint8_t(info.saved >> (8 * i)));
  const size_t name = std::min<size_t>(info.name.size(), 255);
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
  this->index_.clear();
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
      this->used_ += file_size(info);
      this->index_.push_back(std::move(info));
    }
    std::fclose(file);
  }
  closedir(dir);
  std::sort(this->index_.begin(), this->index_.end(), newer);
  return true;
}

bool FileImageStore::exists(const std::string &id) {
  return std::any_of(this->index_.begin(), this->index_.end(),
                     [&id](const StoredImageInfo &image) { return image.id == id; });
}

bool FileImageStore::begin(const StoredImageInfo &info, size_t length) {
  this->abort();
  if (!this->available_)
    return false;
  const std::vector<uint8_t> head = zsi_header(info);
  // An image of the same id replaces its file: its room comes back.
  size_t used = this->used_;
  for (const auto &image : this->index_)
    if (image.id == info.id)
      used -= file_size(image);
  if (used + head.size() + length > this->capacity_)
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
  const std::string id = this->writing_info_.id;
  for (auto it = this->index_.begin(); it != this->index_.end(); ++it)
    if (it->id == id) {
      this->used_ -= file_size(*it);
      this->index_.erase(it);
      break;
    }
  this->used_ += file_size(this->writing_info_);
  this->index_.insert(std::upper_bound(this->index_.begin(), this->index_.end(), this->writing_info_, newer),
                      this->writing_info_);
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
  auto found = std::find_if(this->index_.begin(), this->index_.end(),
                            [&id](const StoredImageInfo &image) { return image.id == id; });
  if (found == this->index_.end() || std::remove(this->path_(id).c_str()) != 0)
    return false;
  this->used_ -= file_size(*found);
  this->index_.erase(found);
  return true;
}

}  // namespace zilloscope

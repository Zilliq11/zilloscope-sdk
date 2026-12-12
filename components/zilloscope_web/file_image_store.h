#pragma once
// An image store (image_store.h) in a folder: the simulator's, in a folder of the host (Node's file system, through
// Emscripten's NODERAWFS), so that its images outlive a restart; the device's LittleFS partition
// (image_store_esphome.h) and its memory card (zilloscope_sd) are this store too, only their room counted otherwise.
// One file per image, <id>.zsi, a header ("ZSI1", saved u32 little endian, the name's length u8 and its bytes) then the
// RGB bytes; an image being written goes to .part, renamed once whole.
// Plain C stdio and POSIX dirent: what the ESP-IDF VFS, Emscripten and the native tests all have.
// The list of the images is read once, at open(), then kept up to date by commit() and remove().
#include <cstdio>
#include <string>
#include <vector>

#include "image_store.h"

namespace zilloscope {

// The header of an image file. zsi_header: its bytes; read_zsi_header: reads it from `file`, sets the info's time,
// name, length (that of the pixels after the header) and kind, and leaves the file at its pixels; false if not one.
// An image's header starts "ZSI1", an icon's "ZSF1" (a file kept as sent: StoredImageInfo::icon); the rest is alike.
std::vector<uint8_t> zsi_header(const StoredImageInfo &info);
bool read_zsi_header(FILE *file, StoredImageInfo &info);
// The bytes of that header (the name cut at 255 bytes, as written), and of the whole file.
size_t zsi_header_size(const StoredImageInfo &info);
inline size_t zsi_file_size(const StoredImageInfo &info) { return zsi_header_size(info) + info.length; }

// The list of a store's images, newest first, then by id: the order of every store (MemoryImageStore too).
class ImageIndex {
 public:
  const std::vector<StoredImageInfo> &images() const { return this->images_; }
  const StoredImageInfo *find(const std::string &id) const;
  bool exists(const std::string &id) const { return this->find(id) != nullptr; }
  // Adds an image in its place; one of the same id leaves first, given to `replaced` if any: true then.
  bool put(const StoredImageInfo &info, StoredImageInfo *replaced = nullptr);
  // Takes an image out, given to `erased` if any: false if it was not there.
  bool erase(const std::string &id, StoredImageInfo *erased = nullptr);
  void assign(std::vector<StoredImageInfo> images);  // in any order
  void clear() { this->images_.clear(); }

 private:
  std::vector<StoredImageInfo> images_;
};

class FileImageStore : public ImageStore {
 public:
  // In `folder` (which must exist), up to `capacity` bytes of files.
  FileImageStore(std::string folder, size_t capacity) : folder_(std::move(folder)), capacity_(capacity) {}
  ~FileImageStore() override { this->abort(); }
  // Reads the images there, and forgets an image left half written. False if the folder cannot be read.
  bool open();
  std::vector<StoredImageInfo> list() override { return this->index_.images(); }
  bool exists(const std::string &id) override;
  bool begin(const StoredImageInfo &info, size_t length) override;
  bool append(const uint8_t *data, size_t length) override;
  bool commit() override;
  void abort() override;
  bool read(const std::string &id, size_t length, std::vector<uint8_t> &out) override;
  bool remove(const std::string &id) override;
  size_t used() override { return this->used_; }
  size_t total() override { return this->capacity_; }
  bool available() override { return this->available_; }
  // A volume that can be taken out (the simulator's memory card): out, it forgets what it was writing and lists
  // nothing; back in, it reads its folder again (open()).
  void set_available(bool available);

 protected:
  // Whether a file of `bytes` fits, once `replaced` bytes (a file of the same id) leave: the files' bytes against
  // the capacity here; a volume that counts its own room (a partition, a card) says otherwise.
  virtual bool has_room_(size_t bytes, size_t replaced) const {
    return this->used_ - replaced + bytes <= this->capacity_;
  }

 private:
  std::string path_(const std::string &id) const { return this->folder_ + "/" + id + ".zsi"; }
  std::string part_() const { return this->folder_ + "/.part"; }
  std::string folder_;
  size_t capacity_;
  bool available_ = true;
  ImageIndex index_;
  size_t used_ = 0;  // the files' bytes, headers included
  StoredImageInfo writing_info_;
  FILE *writing_ = nullptr;
  size_t expected_ = 0, written_ = 0;
};

}  // namespace zilloscope

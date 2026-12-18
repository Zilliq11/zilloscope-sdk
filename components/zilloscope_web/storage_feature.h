#pragma once
// The "storage" feature of the web channel (protocol.h): the images a display keeps itself, for every browser of its
// page. Present only when the display has a store. Its stores (image_store.h) are its volumes: "flash" (zilloscope_web
// storage:, a LittleFS partition), "sd" (a memory card, the sd capability), each with its own images and room. A
// volume that can be taken out is the default one while it is there (SAVE goes to it), the first other one otherwise;
// taken out, its images leave the list (volumes_changed()).
//
// Message types, from 32 (payloads little endian; a text: its length u8, then its bytes):
//   LIST    32  client -> device: no payload; answered by ITEMS
//   ITEMS   33  device -> client: JSON {"images":[{"id","name","saved","volume"}],"used","total","volumes":[{"name",
//               "used","total","default"}]} (images newest first, of the volumes there; saved: seconds since the epoch,
//               as SAVE gave it; used and total: bytes of the default volume, then of each volume there); an image
//               saved for another size of the display (its YAML changed since) has "other_size":true, and GET
//               refuses it. An icon of the tiles mode (a GIF or a PNG kept as sent, remote_icons.h) has
//               "icon":true and "length" (its bytes). Sent to the other clients after a change (request 0), and to
//               every client when a volume is taken out or put back
//   SAVE    34  client -> device: saved u32 (seconds since the epoch), name (text, 64 bytes at most): an image of
//               the display's size (width x height RGB bytes, rows from the top) follows in DATA messages; kept on
//               the default volume, with an id no volume has. Or, after the name, an icon: kind u8 (1), length u32
//               (its file's bytes, kMaxIconFile at most), volume (text; empty: the default one): its file follows
//               in DATA messages, its name an icon's ([a-z0-9_]); once kept, it replaces the icon of that name on
//               its volume (one file per icon)
//   DATA    35  client -> device: offset u32, then bytes (in order, from 0)
//   NEXT    36  device -> client: the offset u32 expected next, after SAVE and each DATA (the client sends one DATA at
//               a time: the device queues few messages); the whole length once kept, then ITEMS to every client
//   GET     37  client -> device: id (text), then its volume (text, optional: else the first volume that has the id);
//               answered by IMAGE (from a memory card, once read: other messages may come before)
//   IMAGE   38  device -> client: id (text), then the image's RGB bytes (an icon: its file)
//   DELETE  39  client -> device: id (text), then its volume (text, optional, as GET); answered by ITEMS, also sent
//               to the other clients
// A refused message (no room, an unknown id, a DATA out of order) is answered by ERROR REFUSED (protocol.h); a
// refused SAVE or DATA ends the upload. One upload at a time: a SAVE while another client's upload goes on is
// answered by ERROR BUSY, unless that upload got no DATA for kStaleMs (its page gone without closing): it is dropped.
// The HTTP fallback's clients cannot be told apart (protocol.h, kWebHttpClient): a SAVE over HTTP during an upload
// over HTTP is answered by BUSY too, so that two pages behind a proxy do not mix their pieces.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "image_store.h"
#include "protocol.h"

namespace zilloscope {

class StorageFeature {
 public:
  static constexpr uint8_t kList = web_protocol::storage::kList, kItems = web_protocol::storage::kItems,
                           kSave = web_protocol::storage::kSave, kData = web_protocol::storage::kData,
                           kNext = web_protocol::storage::kNext, kGet = web_protocol::storage::kGet,
                           kImage = web_protocol::storage::kImage,
                           kDelete = web_protocol::storage::kDelete;  // protocol.json
  static constexpr size_t kMaxName = 64;
  // An icon's file, at most: its IMAGE fits the HTTP fallback's frames (a length u16), as the relay reads it.
  static constexpr size_t kMaxIconFile = 60000;
  static constexpr uint32_t kStaleMs = 10000;

  // `flash`: the "flash" volume, or none. `clock`: the platform's milliseconds, to drop an upload left without data
  // (none: an upload holds until its client leaves).
  bool attach(WebApi &api, ImageStore *flash, std::function<uint32_t()> clock = nullptr);
  // Another volume, before or after attach(). `removable`: it can be taken out (store->available()), and is the
  // default volume while it is there.
  void add_volume(const std::string &name, ImageStore *store, bool removable);
  // A volume was taken out or put back: an upload to it ends, and every client gets ITEMS.
  void volumes_changed();
  std::string items() const;

  // The icons kept (source storage or sd, remote_icons.h): the newest of that name on that volume, its file given to
  // `done` with its id (data nullptr: not read), at once or, from a store read in a task of its own, later. False,
  // and `done` not called, for none.
  bool read_icon(const std::string &volume, const std::string &name,
                 std::function<void(const uint8_t *data, size_t size, const std::string &id)> done);
  // Its id ("" for none): it changes with each file sent under that name.
  std::string icon_id(const std::string &volume, const std::string &name) const;
  // Told of an icon kept or deleted (its volume and name), for its display to show it again.
  void set_icon_listener(std::function<void(const std::string &volume, const std::string &name)> listener) {
    this->icon_listener_ = std::move(listener);
  }

  // For the paint extension (zilloscope_paint): a number that changes with the images listed (one kept or deleted, a
  // volume taken out or put back), and how many there are, of the volumes there (images only, not icons).
  uint32_t revision() const { return this->revision_; }
  size_t image_count() const;
  // The newest image of that name, of the volumes there, saved at the display's size: its pixels given to `done`
  // (nullptr: not read), at once or, from a store read in a task of its own, later. False, and `done` not called, for
  // none (or before attach()).
  bool read_named(const std::string &name, std::function<void(const uint8_t *pixels)> done);

 private:
  ErrorCode handle_(const WebRequest &request, const uint8_t *payload, size_t length);
  ErrorCode save_(const WebRequest &request, ByteReader &in);
  ErrorCode data_(const WebRequest &request, ByteReader &in);
  void send_next_(const WebRequest &request, uint32_t offset) const;
  void end_upload_();
  struct Volume {
    std::string name;
    ImageStore *store;
    bool removable;
  };
  int default_volume_() const;  // -1: none there
  // The volume of an image: the one named, else the first there that has the id; -1 if none
  int find_(const std::string &id, const std::string &volume) const;
  bool taken_(const std::string &id) const;  // by an image of a volume there
  // The newest icon of that name on that volume, and the volume's index; false for none
  bool icon_(const std::string &volume, const std::string &name, StoredImageInfo &info, int &index) const;
  size_t length_of_(int volume, const std::string &id) const;  // what GET sends: an icon's file, else an image
  uint32_t now_() const { return this->clock_ ? this->clock_() : 0; }
  size_t image_size_() const { return size_t(this->api_->width()) * this->api_->height() * 3; }

  WebApi *api_ = nullptr;
  std::vector<Volume> volumes_;
  int upload_volume_ = -1;
  std::function<uint32_t()> clock_;
  bool uploading_ = false;
  WebClient uploader_ = 0;
  uint32_t received_ = 0;
  size_t expected_ = 0;          // the upload's bytes
  StoredImageInfo upload_info_;  // what it keeps (an icon: told to the listener once kept)
  std::function<void(const std::string &, const std::string &)> icon_listener_;
  uint32_t last_data_ms_ = 0;  // the upload's last SAVE or DATA
  uint32_t revision_ = 0;
};

}  // namespace zilloscope

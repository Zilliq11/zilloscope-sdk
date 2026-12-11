#pragma once
// The icons a display downloads (the tiles mode's study, decisions 26 and 27): declared by its configuration, each
// with its URL, its size, the modes that show it and the input that reloads it. Registered in the registry's icon
// table under their name at once, so the types find them as they find the compiled ones; drawn as nothing until their
// first image is decoded, then as the last one decoded (a new one replaces it only once decoded).
//
// No platform here: the controller asks (requests(), each request given once, numbered by a generation) and every
// platform fetches the bytes its own way (the device over HTTP in a task, the simulator's server and the mirrors with
// fetch), then hands them back (deliver, not_modified, failed). A delivery of an older generation than the last asked
// is dropped. The images are decoded by the core (remote_icon.h): the same bytes give the same pixels everywhere;
// the device and a mirror get them at different steps, as they get Home Assistant's values.
//
// Reloaded (decision 27) when the controller starts, when a mode that shows it is entered, and when a reloading input
// changes (a mode's reload_entity_id; its first value does not count).
//
// Pictures too (picture.h: a media player's cover, the media mode's study § 4.2): their address is a Home Assistant
// value, given at each step by the mode shown (Mode::pictures). A new image is asked only when it changes the picture
// (picture_identity: the cache= of Home Assistant's proxy, its token may change alone), with the last address given;
// the picture held is shown until the next one is decoded. An empty address, a failed download or an image that
// cannot be decoded shows none. The address may be relative to Home Assistant (/api/...): the device and the
// simulator complete it with Home Assistant's address, a card fetches it from its own origin; a request carries the
// player's entity_picture_local too, which a card prefers (same origin: an absolute address of another server, as
// Music Assistant's, may refuse the card's).
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../zilloscope_gfx/icon.h"
#include "../zilloscope_gfx/picture.h"
#include "../zilloscope_gfx/remote_icon.h"

namespace zilloscope {

struct IconRequest {
  std::string name;
  std::string url;
  std::string etag;  // of the image held, for a conditional request (If-None-Match); empty: none
  uint32_t generation{0};
  std::string local;  // a picture's other address of the same bytes, relative to Home Assistant (a card's); or empty
  uint16_t picture_size{0};  // a picture's side (its bytes may be decoded away from the loop: decoded()); 0: an icon
};

// A picture a mode shows (Mode::pictures): `name` unique (the mode's name, then its own), its side in pixels, its
// address (entity_picture) and the same image's on Home Assistant's origin (entity_picture_local; or empty).
struct PictureWant {
  std::string name;
  uint16_t size{0};
  std::string url, local;
};

// What makes a picture another: the address of Home Assistant's media player proxy without its token (its path and
// cache= parameter), else the whole address.
std::string picture_identity(const std::string &url);
// An address relative to Home Assistant ("/api/..."): the device and the simulator put Home Assistant's before it.
inline bool relative_to_home_assistant(const std::string &url) { return !url.empty() && url[0] == '/'; }

// Where a request's image is: on the network (an http or https URL: the device's downloader, the simulator's server),
// or kept by the display (storage:<name> on its flash volume, sd:<name> on its memory card: zilloscope_web's storage
// feature, storage_icons.h). A mirror is given both: it asks the relay for those the display keeps.
enum class IconWhere : uint8_t { ANY, NETWORK, KEPT };
bool icon_kept(const std::string &url);  // storage: or sd:

// Requests as text, one a line: "name\tgeneration\turl\tetag\tlocal" (the simulator's and the mirrors' modules give
// them so to their JavaScript; no field has a tab nor a line break: names are [a-z0-9_.], URLs and ETags are encoded).
std::string icon_requests_text(const std::vector<IconRequest> &requests);

class RemoteIcons {
 public:
  explicit RemoteIcons(IconTable &table) : table_(table) {}

  // Declares an icon, registered in the table at once. The same name again adds a mode and a reloading input (its URL
  // and size must be the same, else false). False too if the table already has a compiled icon of that name.
  bool add(const std::string &name, const std::string &url, uint16_t size, const std::string &mode,
           const std::string &reload_key);

  // A picture of the mode shown, at each step (created at its first): a new request when its identity changes.
  void want_picture(const PictureWant &want);
  // The picture held, nullptr if none.
  const Picture *picture(const std::string &name) const;

  // Asks again for the icons a mode shows (empty: every icon); pictures are not.
  void reload(const std::string &mode);
  // Asks again for the icons of that address (a file kept by the display, sent anew).
  void reload_url(const std::string &url);
  // The inputs that reload icons, and the modes they reload.
  std::vector<std::pair<std::string, std::string>> reload_keys() const;

  // The requests not given yet, each once.
  std::vector<IconRequest> requests();
  // The bytes of a request: decoded and shown if they are of the last generation asked. OK when shown.
  ImageResult deliver(const std::string &name, uint32_t generation, const uint8_t *data, size_t size,
                      const std::string &etag = std::string());
  // A picture's request decoded by the platform (picture_from_image at its picture_size, away from the loop: a photo
  // takes 100 ms or more on an ESP32-S3): shown if of the last generation asked, as deliver() would. OK when shown.
  ImageResult decoded(const std::string &name, uint32_t generation, ImageResult result, Picture &&picture,
                      const std::string &etag = std::string());
  // The server's image did not change (a conditional request's 304), or it could not be fetched: the image held stays.
  void not_modified(const std::string &name, uint32_t generation);
  void failed(const std::string &name, uint32_t generation);

  size_t size() const { return icons_.size(); }
  // nullptr if unknown.
  const Icon *find(const std::string &name) const;
  // Whether an image of it was decoded.
  bool loaded(const std::string &name) const;
  // Of the image last shown: "a 32 x 32 image, resized to 48 x 48" when its own size is not the icon's (its pixels
  // then blurred or lost: worth drawing at the icon's size), else empty (a picture: always). For the logs of the device
  // and the simulator.
  std::string resized_note(const std::string &name) const;

 private:
  struct Entry {
    bool is_picture{false};
    OwnedIcon owned;
    Picture image;                 // a picture's
    std::string identity, local;   // a picture's
    std::string url, etag;
    uint16_t size{0};
    std::vector<std::string> modes, reload_keys;
    uint32_t wanted{0}, asked{0};  // the generation to ask for, and the last asked
    bool loaded{false};
    uint16_t image_width{0}, image_height{0};  // the own size of the image shown (0: unknown)
  };
  Entry *entry_(const std::string &name) const;

  IconTable &table_;
  std::vector<std::unique_ptr<Entry>> icons_;  // their Icon at a fixed address: the table points to it
};

}  // namespace zilloscope

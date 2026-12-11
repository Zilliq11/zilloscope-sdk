#include "remote_icons.h"

#include <algorithm>
#include <utility>

namespace zilloscope {

bool icon_kept(const std::string &url) { return url.rfind("storage:", 0) == 0 || url.rfind("sd:", 0) == 0; }

std::string icon_requests_text(const std::vector<IconRequest> &requests) {
  std::string out;
  for (const IconRequest &request : requests)
    out += request.name + "\t" + std::to_string(request.generation) + "\t" + request.url + "\t" + request.etag + "\t" +
           request.local + "\n";
  return out;
}

std::string picture_identity(const std::string &url) {
  const size_t query = url.find('?');
  if (query == std::string::npos || url.find("/api/media_player_proxy/") == std::string::npos)
    return url;
  size_t at = query + 1;
  while (at < url.size()) {
    size_t end = url.find('&', at);
    if (end == std::string::npos)
      end = url.size();
    if (url.compare(at, 6, "cache=") == 0)
      return url.substr(0, query) + "?" + url.substr(at, end - at);
    at = end + 1;
  }
  return url;
}

namespace {
// An address: relative to Home Assistant or with a scheme; else none (Home Assistant sends "None" for a missing
// attribute).
std::string picture_address(const std::string &value) {
  return relative_to_home_assistant(value) || value.find("://") != std::string::npos ? value : std::string();
}
}  // namespace

void RemoteIcons::want_picture(const PictureWant &given) {
  PictureWant want = given;
  want.url = picture_address(want.url);
  want.local = picture_address(want.local);
  Entry *entry = entry_(want.name);
  if (entry == nullptr) {
    if (want.name.empty() || want.size == 0 || table_.find(want.name) != nullptr)
      return;
    icons_.emplace_back(new Entry());
    entry = icons_.back().get();
    entry->is_picture = true;
    entry->owned.name = want.name;
    entry->size = want.size;
  } else if (!entry->is_picture) {
    return;
  }
  const std::string identity = picture_identity(want.url.empty() ? want.local : want.url);
  entry->url = want.url.empty() ? want.local : want.url;  // the last address given: its token the latest
  entry->local = want.local;
  if (identity == entry->identity)
    return;
  entry->identity = identity;
  entry->etag.clear();
  if (identity.empty()) {  // no picture: none shown, the requests still on their way dropped
    entry->loaded = false;
    entry->image = Picture();
    entry->asked = entry->wanted = entry->asked + 1;
    return;
  }
  entry->wanted = entry->asked + 1;
}

const Picture *RemoteIcons::picture(const std::string &name) const {
  const Entry *entry = entry_(name);
  return entry != nullptr && entry->is_picture && entry->loaded ? &entry->image : nullptr;
}

RemoteIcons::Entry *RemoteIcons::entry_(const std::string &name) const {
  for (const auto &entry : icons_)
    if (entry->owned.name == name)
      return entry.get();
  return nullptr;
}

bool RemoteIcons::add(const std::string &name, const std::string &url, uint16_t size, const std::string &mode,
                      const std::string &reload_key) {
  Entry *entry = entry_(name);
  if (entry == nullptr) {
    if (name.empty() || url.empty() || size == 0 || table_.find(name) != nullptr)
      return false;
    icons_.emplace_back(new Entry());
    entry = icons_.back().get();
    entry->owned.name = name;
    entry->owned.icon.width = entry->owned.icon.height = size;
    entry->owned.icon.bits = 4;
    entry->owned.rebind();
    entry->url = url;
    entry->size = size;
    entry->wanted = 1;  // asked for at once
    table_.add(&entry->owned.icon);
  } else if (entry->url != url || entry->size != size) {
    return false;
  }
  if (!mode.empty() && std::find(entry->modes.begin(), entry->modes.end(), mode) == entry->modes.end())
    entry->modes.push_back(mode);
  if (!reload_key.empty() &&
      std::find(entry->reload_keys.begin(), entry->reload_keys.end(), reload_key) == entry->reload_keys.end())
    entry->reload_keys.push_back(reload_key);
  return true;
}

void RemoteIcons::reload(const std::string &mode) {
  for (const auto &entry : icons_) {
    const bool shows = mode.empty() || std::find(entry->modes.begin(), entry->modes.end(), mode) != entry->modes.end();
    if (!entry->is_picture && shows && entry->wanted <= entry->asked)
      entry->wanted = entry->asked + 1;
  }
}

void RemoteIcons::reload_url(const std::string &url) {
  for (const auto &entry : icons_)
    if (!entry->is_picture && entry->url == url && entry->wanted <= entry->asked)
      entry->wanted = entry->asked + 1;
}

std::vector<std::pair<std::string, std::string>> RemoteIcons::reload_keys() const {
  std::vector<std::pair<std::string, std::string>> out;
  for (const auto &entry : icons_)
    for (const std::string &key : entry->reload_keys)
      for (const std::string &mode : entry->modes) {
        const std::pair<std::string, std::string> pair{key, mode};
        if (std::find(out.begin(), out.end(), pair) == out.end())
          out.push_back(pair);
      }
  return out;
}

std::vector<IconRequest> RemoteIcons::requests() {
  std::vector<IconRequest> out;
  for (const auto &entry : icons_)
    if (entry->wanted > entry->asked) {
      entry->asked = entry->wanted;
      out.push_back({entry->owned.name, entry->url, entry->loaded ? entry->etag : std::string(), entry->asked,
                     entry->local, entry->is_picture ? entry->size : uint16_t(0)});
    }
  return out;
}

ImageResult RemoteIcons::deliver(const std::string &name, uint32_t generation, const uint8_t *data, size_t size,
                                 const std::string &etag) {
  Entry *entry = entry_(name);
  if (entry == nullptr || generation != entry->asked)
    return ImageResult::STOPPED;  // unknown, or an older request's
  if (entry->is_picture) {
    Picture picture;
    const ImageResult result = picture_from_image(data, size, entry->size, picture);
    return decoded(name, generation, result, std::move(picture), etag);
  }
  const ImageResult result = icon_from_image(data, size, entry->size, entry->owned);
  if (result == ImageResult::OK) {
    entry->loaded = true;
    entry->etag = etag;
    if (!image_size(data, size, entry->image_width, entry->image_height))
      entry->image_width = entry->image_height = 0;
  }
  return result;
}

void RemoteIcons::not_modified(const std::string &name, uint32_t generation) {}

ImageResult RemoteIcons::decoded(const std::string &name, uint32_t generation, ImageResult result, Picture &&picture,
                                 const std::string &etag) {
  Entry *entry = entry_(name);
  if (entry == nullptr || !entry->is_picture || generation != entry->asked)
    return ImageResult::STOPPED;  // unknown, or an older request's
  entry->loaded = result == ImageResult::OK;  // another track's cover is not shown in place of this one's
  entry->etag = entry->loaded ? etag : std::string();
  entry->image = entry->loaded ? std::move(picture) : Picture();
  return result;
}

void RemoteIcons::failed(const std::string &name, uint32_t generation) {
  Entry *entry = entry_(name);
  if (entry != nullptr && entry->is_picture && generation == entry->asked) {
    entry->loaded = false;  // the previous track's cover is not this one's
    entry->image = Picture();
  }
}

const Icon *RemoteIcons::find(const std::string &name) const {
  const Entry *entry = entry_(name);
  return entry != nullptr && !entry->is_picture ? &entry->owned.icon : nullptr;
}

bool RemoteIcons::loaded(const std::string &name) const {
  const Entry *entry = entry_(name);
  return entry != nullptr && entry->loaded;
}

std::string RemoteIcons::resized_note(const std::string &name) const {
  const Entry *entry = entry_(name);
  if (entry == nullptr || entry->is_picture || !entry->loaded || entry->image_width == 0 ||
      (entry->image_width == entry->size && entry->image_height == entry->size))
    return std::string();
  const std::string size = std::to_string(entry->size);
  return "a " + std::to_string(entry->image_width) + " x " + std::to_string(entry->image_height) +
         " image, resized to " + size + " x " + size;
}

}  // namespace zilloscope

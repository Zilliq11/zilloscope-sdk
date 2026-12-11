#include "remote_icons.h"

#include <algorithm>

namespace zilloscope {

bool icon_kept(const std::string &url) { return url.rfind("storage:", 0) == 0 || url.rfind("sd:", 0) == 0; }

std::string icon_requests_text(const std::vector<IconRequest> &requests) {
  std::string out;
  for (const IconRequest &request : requests)
    out += request.name + "\t" + std::to_string(request.generation) + "\t" + request.url + "\t" + request.etag + "\n";
  return out;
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
  for (const auto &entry : icons_)
    if (mode.empty() || std::find(entry->modes.begin(), entry->modes.end(), mode) != entry->modes.end())
      if (entry->wanted <= entry->asked)
        entry->wanted = entry->asked + 1;
}

void RemoteIcons::reload_url(const std::string &url) {
  for (const auto &entry : icons_)
    if (entry->url == url && entry->wanted <= entry->asked)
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
      out.push_back({entry->owned.name, entry->url, entry->loaded ? entry->etag : std::string(), entry->asked});
    }
  return out;
}

ImageResult RemoteIcons::deliver(const std::string &name, uint32_t generation, const uint8_t *data, size_t size,
                                 const std::string &etag) {
  Entry *entry = entry_(name);
  if (entry == nullptr || generation != entry->asked)
    return ImageResult::STOPPED;  // unknown, or an older request's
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

void RemoteIcons::failed(const std::string &name, uint32_t generation) {}

const Icon *RemoteIcons::find(const std::string &name) const {
  const Entry *entry = entry_(name);
  return entry != nullptr ? &entry->owned.icon : nullptr;
}

bool RemoteIcons::loaded(const std::string &name) const {
  const Entry *entry = entry_(name);
  return entry != nullptr && entry->loaded;
}

std::string RemoteIcons::resized_note(const std::string &name) const {
  const Entry *entry = entry_(name);
  if (entry == nullptr || !entry->loaded || entry->image_width == 0 ||
      (entry->image_width == entry->size && entry->image_height == entry->size))
    return std::string();
  const std::string size = std::to_string(entry->size);
  return "a " + std::to_string(entry->image_width) + " x " + std::to_string(entry->image_height) +
         " image, resized to " + size + " x " + size;
}

}  // namespace zilloscope

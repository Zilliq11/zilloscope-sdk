#include "storage_icons.h"

namespace zilloscope {

bool kept_icon_place(const std::string &url, std::string &volume, std::string &name) {
  if (url.rfind("storage:", 0) == 0) {
    volume = "flash";
    name = url.substr(8);
  } else if (url.rfind("sd:", 0) == 0) {
    volume = "sd";
    name = url.substr(3);
  } else {
    return false;
  }
  return !name.empty();
}

std::string kept_icon_url(const std::string &volume, const std::string &name) {
  return (volume == "flash" ? "storage:" : volume + ":") + name;
}

void serve_kept_icons(Controller &controller, StorageFeature &storage) {
  for (const IconRequest &request : controller.icon_requests(IconWhere::KEPT)) {
    std::string volume, name;
    if (!kept_icon_place(request.url, volume, name)) {
      controller.icon_failed(request.name, request.generation);
      continue;
    }
    const std::string id = storage.icon_id(volume, name);
    if (id.empty()) {
      controller.icon_failed(request.name, request.generation);  // none (yet): nothing drawn, or the image held
      continue;
    }
    if (id == request.etag) {
      controller.icon_not_modified(request.name, request.generation);
      continue;
    }
    Controller *target = &controller;
    const std::string icon = request.name;
    const uint32_t generation = request.generation;
    const bool asked = storage.read_icon(volume, name,
                                         [target, icon, generation](const uint8_t *data, size_t size,
                                                                    const std::string &file) {
                                           if (data == nullptr)
                                             target->icon_failed(icon, generation);
                                           else
                                             target->icon_bytes(icon, generation, data, size, file);
                                         });
    if (!asked)
      controller.icon_failed(request.name, request.generation);
  }
}

void watch_kept_icons(StorageFeature &storage, std::function<Controller *()> controller) {
  storage.set_icon_listener([controller](const std::string &volume, const std::string &name) {
    if (Controller *c = controller())
      c->reload_icon_url(kept_icon_url(volume, name));
  });
}

}  // namespace zilloscope

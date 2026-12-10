#pragma once
// The icons a display keeps (sources storage and sd of the tiles mode, remote_icons.h), served from its storage
// feature (storage_feature.h): the device and its simulator take the controller's requests for them, read the newest
// file of that name on that volume and hand it back (its id as the ETag: unchanged, nothing read). An icon sent anew,
// or deleted, is fetched again. A mirror has no storage: it asks the add-on's relay for the same file.
#include <functional>
#include <string>

#include "../zilloscope/controller.h"
#include "storage_feature.h"

namespace zilloscope {

// "storage:<name>" is on the "flash" volume, "sd:<name>" on "sd": false for another address.
bool kept_icon_place(const std::string &url, std::string &volume, std::string &name);
// The address of the icon of that name on that volume.
std::string kept_icon_url(const std::string &volume, const std::string &name);

// What became of a request, for the device's log: the icon, what happened ("5480 bytes shown", "unchanged", "none
// on flash", the decoder's refusal), and whether it is a problem.
using KeptIconReport = std::function<void(const std::string &icon, const std::string &what, bool problem)>;

// The controller's requests for kept icons, answered (a memory card's maybe later, on the caller's thread).
void serve_kept_icons(Controller &controller, StorageFeature &storage, const KeptIconReport &report = nullptr);
// An icon sent or deleted: the controller (nullptr: none yet) fetches it again.
void watch_kept_icons(StorageFeature &storage, std::function<Controller *()> controller);

}  // namespace zilloscope

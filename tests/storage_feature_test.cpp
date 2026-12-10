// Native tests of the web channel's storage feature (components/zilloscope_web/storage_feature.h) on the memory store:
// an image sent in DATA pieces paced by NEXT, ITEMS to every client once kept, read back by GET, deleted; answers
// with their request's number; refused messages (an upload out of order, another client's DATA, no room, unknown ids);
// another client's upload (BUSY, dropped once left without data); images of another size of the display; the icons
// of the tiles mode kept beside the images (storage_icons.h: served to the controller, fetched again once sent anew).
#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "../components/zilloscope_web/storage_feature.h"
#include "../components/zilloscope_web/storage_icons.h"
#include "web_vectors.h"

using zilloscope::MemoryImageStore;
using zilloscope::StorageFeature;
using zilloscope::WebApi;
using zilloscope::WebClient;

namespace {

int g_failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %s\n", what.c_str());
    g_failures++;
  }
}

using Bytes = std::vector<uint8_t>;

constexpr int W = 35, H = 25;
constexpr size_t kSize = W * H * 3;

struct Device {
  WebApi api{W, H};
  MemoryImageStore store;
  StorageFeature storage;
  uint32_t now_ms = 0;
  struct Sent {
    WebClient to, except;
    uint8_t type, request;
    Bytes payload;
  };
  std::vector<Sent> sent;

  explicit Device(size_t capacity = 10 * kSize) : store(capacity) {
    api.set_sender([this](WebClient to, WebClient except, Bytes &&m) {
      sent.push_back({to, except, m[1], m[2], Bytes(m.begin() + 3, m.end())});
    });
    storage.attach(api, &store, [this] { return now_ms; });
  }

  void receive(WebClient client, uint8_t type, const Bytes &payload, uint8_t request = 0) {
    Bytes message = WebApi::message(type, payload.data(), payload.size());
    message[2] = request;
    api.handle(client, message.data(), message.size());
  }

  const Sent *last() const { return sent.empty() ? nullptr : &sent.back(); }
};

Bytes u32(uint32_t v) { return {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)}; }

Bytes text(const std::string &s) {
  Bytes out{uint8_t(s.size())};
  out.insert(out.end(), s.begin(), s.end());
  return out;
}

Bytes cat(Bytes a, const Bytes &b) {
  a.insert(a.end(), b.begin(), b.end());
  return a;
}

std::string str(const Bytes &b) { return std::string(b.begin(), b.end()); }

uint32_t next_offset(const Device &d) {
  const auto *s = d.last();
  return s && s->type == StorageFeature::kNext && s->payload.size() == 4
             ? uint32_t(s->payload[0]) | s->payload[1] << 8 | s->payload[2] << 16 | uint32_t(s->payload[3]) << 24
             : 0xffffffff;
}

// Sends an image the way the page does: SAVE, then a DATA after each NEXT. True once NEXT says it is all kept.
bool upload(Device &d, WebClient client, uint32_t saved, const std::string &name, uint8_t fill) {
  d.receive(client, StorageFeature::kSave, cat(u32(saved), text(name)));
  const Bytes image(kSize, fill);
  for (int guard = 0; guard < 100; guard++) {
    // The last NEXT for this client
    uint32_t offset = 0xffffffff;
    for (auto it = d.sent.rbegin(); it != d.sent.rend(); ++it)
      if (it->to == client && it->type == StorageFeature::kNext) {
        offset = uint32_t(it->payload[0]) | it->payload[1] << 8 | it->payload[2] << 16 | uint32_t(it->payload[3]) << 24;
        break;
      } else if (it->to == client && it->type == 5) {
        return false;  // ERROR
      }
    if (offset == kSize)
      return true;
    if (offset == 0xffffffff)
      return false;
    const size_t count = std::min<size_t>(1000, kSize - offset);
    d.receive(client, StorageFeature::kData, cat(u32(offset), Bytes(image.begin() + offset, image.begin() + offset + count)));
  }
  return false;
}

void test_save_list_get_delete() {
  Device d;
  check(upload(d, 7, 0x6a000000, "Café", 0x42), "an image is kept after its pieces");
  const auto *items = d.last();  // NEXT with the whole length, then ITEMS
  check(items && items->type == StorageFeature::kItems && items->to == zilloscope::kBroadcast,
        "ITEMS to every client once kept");
  check(items && str(items->payload).find("\"name\":\"Café\"") != std::string::npos, "its name in ITEMS");
  check(items && str(items->payload).find("\"id\":\"6a000000\"") != std::string::npos, "its id: the time in hexadecimal");
  check(upload(d, 7, 0x6a000000, "same second", 0x10), "a second image at the same time");
  check(str(d.last()->payload).find("\"id\":\"6a000000a\"") != std::string::npos, "its id gets a letter");

  d.receive(8, StorageFeature::kGet, text("6a000000"));
  const auto *image = d.last();
  check(image && image->type == StorageFeature::kImage && image->to == 8, "IMAGE to the client that asks");
  check(image && image->payload.size() == 1 + 8 + kSize && image->payload[9] == 0x42 && image->payload.back() == 0x42,
        "the pixels read back");

  d.receive(8, StorageFeature::kDelete, text("6a000000"));
  check(d.last()->type == StorageFeature::kItems && str(d.last()->payload).find("\"6a000000\"") == std::string::npos,
        "deleted, ITEMS without it");
  d.receive(8, StorageFeature::kList, {});
  check(d.last()->type == StorageFeature::kItems && d.last()->to == 8 &&
            str(d.last()->payload).find("\"used\":" + std::to_string(kSize)) != std::string::npos,
        "LIST: ITEMS to the client, with the room used");
}

void test_refused() {
  Device d(kSize + 10);  // room for one image
  check(upload(d, 1, 100, "one", 1), "the first image fits");
  check(!upload(d, 1, 200, "two", 2), "no room for a second one");

  Device e;
  e.receive(1, StorageFeature::kSave, cat(u32(300), text("x")));
  check(next_offset(e) == 0, "NEXT 0 after SAVE");
  e.receive(2, StorageFeature::kData, cat(u32(0), Bytes(10, 0)));
  check(e.last()->type == 5 && e.last()->to == 2, "another client's DATA refused");
  e.receive(1, StorageFeature::kData, cat(u32(500), Bytes(10, 0)));
  check(e.last()->type == 5, "DATA out of order refused");
  e.receive(1, StorageFeature::kData, cat(u32(0), Bytes(10, 0)));
  check(e.last()->type == 5, "the upload ended with it");
  check(e.store.list().empty(), "nothing kept");

  e.receive(1, StorageFeature::kGet, text("nothere"));
  check(e.last()->type == 5, "GET of an unknown id refused");
  e.receive(1, StorageFeature::kDelete, text("../x"));
  check(e.last()->type == 5, "DELETE of an invalid id refused");
  e.receive(1, StorageFeature::kSave, cat(u32(1), text(std::string(65, 'n'))));
  check(e.last()->type == 5, "a name over 64 bytes refused");
}

// A client that leaves during its upload (its page closed): the upload ends, and the store keeps nothing of it.
void test_uploader_leaves() {
  Device d;
  d.receive(3, StorageFeature::kSave, cat(u32(400), text("left")));
  check(next_offset(d) == 0, "leaving: NEXT 0 after SAVE");
  d.receive(3, StorageFeature::kData, cat(u32(0), Bytes(10, 0)));
  d.api.closed(4);  // another client: the upload goes on
  d.receive(3, StorageFeature::kData, cat(u32(10), Bytes(10, 0)));
  check(next_offset(d) == 20, "leaving: another client's leaving does not end it");
  d.api.closed(3);
  d.receive(3, StorageFeature::kData, cat(u32(20), Bytes(10, 0)));
  check(d.last()->type == 5, "leaving: the upload ended when its client left");
  check(d.store.list().empty(), "leaving: nothing kept");
  check(upload(d, 5, 500, "next", 3), "leaving: a new upload works");
}

// Answers carry their request's number; what goes to the other clients carries 0.
void test_request_numbers() {
  Device d;
  check(upload(d, 1, 700, "a", 1), "numbers: an image kept");
  d.sent.clear();
  d.receive(2, StorageFeature::kList, {}, 11);
  check(d.last()->type == StorageFeature::kItems && d.last()->request == 11, "numbers: ITEMS answers LIST");
  d.receive(2, StorageFeature::kGet, text("2bc"), 12);
  check(d.last()->type == StorageFeature::kImage && d.last()->request == 12, "numbers: IMAGE answers GET");
  d.receive(2, StorageFeature::kGet, text("nothere"), 13);
  check(d.last()->type == 5 && d.last()->request == 13, "numbers: an ERROR carries it too");
  d.sent.clear();
  d.receive(2, StorageFeature::kDelete, text("2bc"), 14);
  check(d.sent.size() == 2 && d.sent[0].to == 2 && d.sent[0].request == 14 && d.sent[0].type == StorageFeature::kItems,
        "numbers: ITEMS answers DELETE");
  check(d.sent.size() == 2 && d.sent[1].to == zilloscope::kBroadcast && d.sent[1].except == 2 &&
            d.sent[1].request == 0,
        "numbers: and goes to the others on the device's own");
  d.sent.clear();
  d.receive(3, StorageFeature::kSave, cat(u32(800), text("b")), 20);
  check(d.last()->type == StorageFeature::kNext && d.last()->request == 20, "numbers: NEXT answers SAVE");
}

// One upload at a time: another client is told BUSY while it goes on, and takes over once it is left without data.
void test_busy() {
  Device d;
  d.receive(1, StorageFeature::kSave, cat(u32(900), text("first")));
  d.receive(1, StorageFeature::kData, cat(u32(0), Bytes(10, 0)));
  d.now_ms = StorageFeature::kStaleMs - 1;
  d.receive(2, StorageFeature::kSave, cat(u32(901), text("second")), 4);
  check(d.last()->type == 5 && d.last()->to == 2 && d.last()->request == 4 &&
            d.last()->payload == Bytes{uint8_t(zilloscope::ErrorCode::BUSY), StorageFeature::kSave},
        "busy: another client's SAVE during an upload");
  d.receive(1, StorageFeature::kData, cat(u32(10), Bytes(10, 0)));
  check(next_offset(d) == 20, "busy: the first upload goes on");
  d.now_ms += StorageFeature::kStaleMs;  // no DATA since
  check(upload(d, 2, 902, "second", 2), "busy: an upload left without data is dropped for the new one");
  d.receive(1, StorageFeature::kData, cat(u32(20), Bytes(10, 0)));
  check(d.last()->type == 5, "busy: the dropped upload's DATA refused");
  check(d.store.list().size() == 1 && d.store.list()[0].name == "second", "busy: only the second image kept");
}

// Two pages over the HTTP fallback have the same client number: the second one's SAVE waits for the first upload,
// which its DATA cannot mix with.
void test_busy_over_http() {
  Device d;
  const WebClient http = zilloscope::kWebHttpClient;
  d.receive(http, StorageFeature::kSave, cat(u32(900), text("first")), 1);
  d.receive(http, StorageFeature::kData, cat(u32(0), Bytes(10, 0)), 2);
  check(next_offset(d) == 10, "busy over HTTP: the first upload starts");
  d.receive(http, StorageFeature::kSave, cat(u32(901), text("second")), 3);
  check(d.last()->type == 5 && d.last()->request == 3 &&
            d.last()->payload == Bytes{uint8_t(zilloscope::ErrorCode::BUSY), StorageFeature::kSave},
        "busy over HTTP: another page's SAVE waits");
  d.receive(http, StorageFeature::kData, cat(u32(10), Bytes(10, 0)), 4);
  check(next_offset(d) == 20, "busy over HTTP: the first upload goes on");
  d.now_ms += StorageFeature::kStaleMs;
  d.receive(http, StorageFeature::kSave, cat(u32(902), text("third")), 5);
  check(next_offset(d) == 0, "busy over HTTP: after kStaleMs without data, a new upload");
}

// An image saved before the display's size changed: listed as such, refused by GET, deletable.
void test_other_size() {
  Device d;
  check(d.store.begin({"old", "before", 5}, 12) && d.store.append(Bytes(12, 1).data(), 12) && d.store.commit(),
        "other size: an image of 2 x 2 pixels in the store");
  check(upload(d, 1, 1000, "now", 3), "other size: an image of the display's size");
  d.receive(1, StorageFeature::kList, {});
  const std::string items = str(d.last()->payload);
  check(items.find("{\"id\":\"old\",\"name\":\"before\",\"saved\":5,\"volume\":\"flash\",\"other_size\":true}") !=
            std::string::npos,
        "other size: flagged in ITEMS");
  check(items.find("\"saved\":1000,\"volume\":\"flash\"}") != std::string::npos, "other size: not the display's own size");
  d.receive(1, StorageFeature::kGet, text("old"));
  check(d.last()->type == 5, "other size: GET refused");
  d.receive(1, StorageFeature::kDelete, text("old"));
  check(d.last()->type == StorageFeature::kItems && d.store.list().size() == 1, "other size: deleted");
}

// A memory card: a store that can be taken out (around a memory store: the library has no RTTI to derive from it here).
struct Card : zilloscope::ImageStore {
  MemoryImageStore memory;
  bool in = true;
  explicit Card(size_t capacity) : memory(capacity) {}
  std::vector<zilloscope::StoredImageInfo> list() override { return this->memory.list(); }
  bool exists(const std::string &id) override { return this->memory.exists(id); }
  bool begin(const zilloscope::StoredImageInfo &info, size_t length) override { return this->memory.begin(info, length); }
  bool append(const uint8_t *data, size_t length) override { return this->memory.append(data, length); }
  bool commit() override { return this->memory.commit(); }
  void abort() override { this->memory.abort(); }
  bool read(const std::string &id, size_t length, Bytes &out) override { return this->memory.read(id, length, out); }
  bool remove(const std::string &id) override { return this->memory.remove(id); }
  size_t used() override { return this->memory.used(); }
  size_t total() override { return this->memory.total(); }
  bool available() override { return this->in; }
  // Read later, as the device's card is (its own task): the reads wait for flush()
  bool later = false;
  std::vector<std::function<void()>> pending;
  bool reads_later() const override { return this->later; }
  bool read_later(const std::string &id, size_t length, std::function<void(const uint8_t *)> done) override {
    this->pending.push_back([this, id, length, done] {
      Bytes pixels;
      done(this->memory.read(id, length, pixels) ? pixels.data() : nullptr);
    });
    return true;
  }
  void flush() {
    auto work = std::move(this->pending);
    this->pending.clear();
    for (auto &step : work)
      step();
  }
};

// Two volumes: the card is the default one while it is there; its images leave the list when it is taken out (every
// client told), and come back with it; GET and DELETE by id, with or without the volume; an id no volume has.
void test_volumes() {
  Device d;
  Card card(10 * kSize);
  d.storage.add_volume("sd", &card, true);
  check(upload(d, 1, 1000, "on the card", 1), "volumes: saved");
  check(card.list().size() == 1 && d.store.list().empty(), "volumes: on the card, the default volume");
  d.receive(1, StorageFeature::kList, {});
  std::string items = str(d.last()->payload);
  check(items.find("\"volume\":\"sd\"") != std::string::npos &&
            items.find("{\"name\":\"flash\",\"used\":0,\"total\":" + std::to_string(10 * kSize) +
                       ",\"default\":false}") != std::string::npos &&
            items.find("{\"name\":\"sd\",\"used\":" + std::to_string(kSize) + ",\"total\":" +
                       std::to_string(10 * kSize) + ",\"default\":true}") != std::string::npos &&
            items.find("\"used\":" + std::to_string(kSize) + ",\"total\"") != std::string::npos,
        "volumes: ITEMS gives each image's volume, each volume's room, the default's at the top");

  card.in = false;
  d.sent.clear();
  d.storage.volumes_changed();
  check(d.sent.size() == 1 && d.sent[0].to == zilloscope::kBroadcast && d.sent[0].type == StorageFeature::kItems &&
            str(d.sent[0].payload).find("\"images\":[]") != std::string::npos &&
            str(d.sent[0].payload).find("\"sd\"") == std::string::npos,
        "volumes: card out, its images and its volume leave ITEMS, sent to every client");
  check(upload(d, 1, 1000, "on the flash", 2), "volumes: saved without the card");
  check(d.store.list().size() == 1 && d.store.list()[0].id == "3e8", "volumes: on the flash, with the same time's id");
  d.receive(1, StorageFeature::kGet, text("3e8"));
  check(d.last()->type == StorageFeature::kImage && d.last()->payload[4] == 2, "volumes: GET without the card");

  card.in = true;
  d.storage.volumes_changed();
  d.receive(1, StorageFeature::kList, {});
  items = str(d.last()->payload);
  check(items.find("\"id\":\"3e8\",\"name\":\"on the card\",\"saved\":1000,\"volume\":\"sd\"") != std::string::npos &&
            items.find("\"id\":\"3e8\",\"name\":\"on the flash\",\"saved\":1000,\"volume\":\"flash\"") !=
                std::string::npos,
        "volumes: card back, both images listed (the same id on two volumes: written while the card was out)");
  d.receive(1, StorageFeature::kGet, cat(text("3e8"), text("flash")));
  check(d.last()->type == StorageFeature::kImage && d.last()->payload[4] == 2, "volumes: GET with the volume");
  d.receive(1, StorageFeature::kGet, text("3e8"));
  check(d.last()->type == StorageFeature::kImage && d.last()->payload[4] == 2, "volumes: GET without: the first there (flash)");
  d.receive(1, StorageFeature::kGet, cat(text("3e8"), text("usb")));
  check(d.last()->type == 5, "volumes: GET of an unknown volume refused");
  d.receive(1, StorageFeature::kDelete, cat(text("3e8"), text("sd")));
  check(d.last()->type == StorageFeature::kItems && card.list().empty() && d.store.list().size() == 1,
        "volumes: DELETE on its volume only");
  check(upload(d, 1, 1000, "again", 3) && card.list().size() == 1 && card.list()[0].id == "3e8a",
        "volumes: a new id no volume has");
}

// Sends an icon's file as the page does: SAVE with kind 1, its length and volume, then DATA after each NEXT.
bool upload_icon(Device &d, WebClient client, uint32_t saved, const std::string &name, const Bytes &file,
                 const std::string &volume = "") {
  d.receive(client, StorageFeature::kSave, cat(cat(cat(cat(u32(saved), text(name)), Bytes{1}), u32(uint32_t(file.size()))), text(volume)));
  for (int guard = 0; guard < 200; guard++) {
    const auto *s = d.last();
    if (s == nullptr || s->to != client || s->type != StorageFeature::kNext)
      return s != nullptr && s->type == StorageFeature::kItems;
    const uint32_t offset = next_offset(d);
    if (offset == file.size())
      return true;
    const size_t count = std::min<size_t>(1000, file.size() - offset);
    d.receive(client, StorageFeature::kData, cat(u32(offset), Bytes(file.begin() + offset, file.begin() + offset + count)));
  }
  return false;
}

const Bytes kWhiteGif = {'G', 'I', 'F', '8', '9', 'a', 1, 0, 1, 0, 0x80, 0, 0, 0xFF, 0xFF, 0xFF, 0, 0, 0,
                         ',', 0, 0, 0, 0, 1, 0, 1, 0, 0, 2, 2, 'D', 1, 0, ';'};

void test_icons() {
  Device d;
  Card card(10 * kSize);
  d.storage.add_volume("sd", &card, true);
  std::vector<std::string> told;
  d.storage.set_icon_listener([&told](const std::string &volume, const std::string &name) { told.push_back(volume + "/" + name); });
  Bytes big(3000, 7);
  check(upload_icon(d, 1, 2000, "my_logo", big, "flash"), "icons: kept on the volume asked");
  check(d.store.list().size() == 1 && d.store.list()[0].icon && d.store.list()[0].length == 3000 && card.list().empty(),
        "icons: an icon of its file's length, not on the default volume");
  check(told == std::vector<std::string>{"flash/my_logo"}, "icons: the listener told once kept");
  const std::string items = str(d.last()->payload);
  check(items.find("\"name\":\"my_logo\",\"saved\":2000,\"volume\":\"flash\",\"icon\":true,\"length\":3000}") !=
            std::string::npos && items.find("other_size") == std::string::npos,
        "icons: ITEMS says it is an icon, with its length");
  check(d.storage.image_count() == 0, "icons: not counted among the images (paint)");
  check(!d.storage.read_named("my_logo", [](const uint8_t *) {}), "icons: not an image to show (paint_show)");

  d.receive(2, StorageFeature::kGet, text("7d0"));
  check(d.last()->type == StorageFeature::kImage && d.last()->payload.size() == 1 + 3 + 3000 && d.last()->payload.back() == 7,
        "icons: GET gives the file");
  check(upload_icon(d, 1, 2001, "my_logo", kWhiteGif, "flash"), "icons: sent again under its name");
  check(d.storage.icon_id("flash", "my_logo") == "7d1" && d.storage.icon_id("sd", "my_logo").empty(),
        "icons: the newest one of that name and volume");
  Bytes read;
  std::string id;
  check(d.storage.read_icon("flash", "my_logo", [&](const uint8_t *data, size_t size, const std::string &file) {
          read.assign(data, data + size);
          id = file;
        }) && read == kWhiteGif && id == "7d1",
        "icons: read by name");
  check(!d.storage.read_icon("flash", "nothing", [](const uint8_t *, size_t, const std::string &) {}), "icons: none of that name");

  check(!upload_icon(d, 1, 2002, "My Logo", kWhiteGif), "icons: an icon's name only ([a-z0-9_])");
  check(!upload_icon(d, 1, 2003, "big", Bytes(StorageFeature::kMaxIconFile + 1, 1)), "icons: a file too large refused");
  check(!upload_icon(d, 1, 2004, "usb", kWhiteGif, "usb"), "icons: an unknown volume refused");
  check(upload_icon(d, 1, 2005, "on_card", kWhiteGif) && card.list().size() == 1 && card.list()[0].icon,
        "icons: the default volume without one asked (the card)");

  // Served to the controller (storage_icons.h): storage:<name> on flash, sd:<name> on the card, the id as the ETag
  zilloscope::ControllerConfig config;
  config.width = W;
  config.height = H;
  zilloscope::Registry registry;
  zilloscope::Controller c(config, registry);
  check(c.add_remote_icon("my_logo_8", "storage:my_logo", {{"size", "8"}}) &&
            c.add_remote_icon("on_card_8", "sd:on_card", {{"size", "8"}}) &&
            c.add_remote_icon("gone_8", "storage:gone", {{"size", "8"}}) &&
            c.add_remote_icon("web_8", "https://example.org/web.gif", {{"size", "8"}}),
        "icons: declared");
  c.setup();
  zilloscope::watch_kept_icons(d.storage, [&c] { return &c; });
  std::vector<std::string> outcomes;
  zilloscope::serve_kept_icons(c, d.storage, [&outcomes](const std::string &icon, const std::string &what, bool problem) {
    outcomes.push_back(icon + ": " + what + (problem ? " !" : ""));
  });
  check(c.remote_icons().loaded("my_logo_8") && c.remote_icons().loaded("on_card_8") && !c.remote_icons().loaded("gone_8"),
        "icons: the kept ones served, a missing one not");
  const auto said = [&outcomes](const std::string &line) { return std::find(outcomes.begin(), outcomes.end(), line) != outcomes.end(); };
  check(said("my_logo_8: " + std::to_string(kWhiteGif.size()) + " bytes shown") &&
            said("gone_8: no gone on flash (send it from the page's Home tab) !"),
        "icons: each request's outcome told, for the device's log");
  const auto network = c.icon_requests(zilloscope::IconWhere::NETWORK);
  check(network.size() == 1 && network[0].name == "web_8" && c.icon_requests().empty(),
        "icons: the network's left for the downloader, the kept ones taken");
  check(upload_icon(d, 1, 2006, "my_logo", kWhiteGif, "flash"), "icons: sent anew");
  size_t logos = 0;
  for (const auto &file : d.store.list())
    logos += file.icon && file.name == "my_logo";
  check(logos == 1 && d.storage.icon_id("flash", "my_logo") == "7d6", "icons: one sent anew replaces the older file");
  const auto again = c.icon_requests(zilloscope::IconWhere::KEPT);
  check(again.size() == 1 && again[0].name == "my_logo_8" && again[0].etag == "7d1" && again[0].generation == 2,
        "icons: one sent anew asked again, conditionally (the id held as the ETag)");
}

// A card read in its own task: IMAGE once read, with its request number; a failed read refused then; over HTTP, read
// at once (its answer is due on return).
void test_read_later() {
  Device d;
  Card card(10 * kSize);
  card.later = true;
  d.storage.add_volume("sd", &card, true);
  check(upload(d, 1, 1000, "slow", 9), "read later: saved");
  d.sent.clear();
  d.receive(1, StorageFeature::kGet, text("3e8"), 42);
  check(d.sent.empty() && card.pending.size() == 1, "read later: nothing sent before the read");
  d.receive(1, StorageFeature::kList, {}, 43);
  card.flush();
  check(d.sent.size() == 2 && d.sent[0].type == StorageFeature::kItems && d.sent[0].request == 43 &&
            d.sent[1].type == StorageFeature::kImage && d.sent[1].request == 42 && d.sent[1].to == 1 &&
            d.sent[1].payload.size() == 4 + kSize && d.sent[1].payload[4] == 9,
        "read later: IMAGE once read, to its request, after what came meanwhile");
  d.receive(1, StorageFeature::kGet, text("3e8"), 44);
  card.memory.remove("3e8");  // gone from the card before the read
  d.sent.clear();
  card.flush();
  check(d.sent.size() == 1 && d.sent[0].type == 5 && d.sent[0].request == 44, "read later: a failed read refused");
  check(upload(d, 1, 2000, "again", 8), "read later: another");
  d.sent.clear();
  d.receive(zilloscope::kWebHttpClient, StorageFeature::kGet, text("7d0"), 45);
  check(d.sent.size() == 1 && d.sent[0].type == StorageFeature::kImage && card.pending.empty(),
        "read later: over HTTP, read at once");
}

// A card taken out during an upload: the upload ends, the next DATA is refused.
void test_card_out_while_saving() {
  Device d;
  Card card(10 * kSize);
  d.storage.add_volume("sd", &card, true);
  d.receive(1, StorageFeature::kSave, cat(u32(50), text("cut")));
  check(next_offset(d) == 0, "card out: upload begun");
  card.in = false;
  d.storage.volumes_changed();
  d.receive(1, StorageFeature::kData, cat(u32(0), Bytes(100, 7)));
  check(d.last()->type == 5 && card.list().empty() && d.store.list().empty(), "card out: the upload ended");
}

// SAVE as tests/web-channel/vectors.txt has it, the bytes the page writes: saved at 300 s, "left"; the display
// answers NEXT 0 (the first piece), to that request.
void test_vectors(const zilloscope_test::WebVectors &v) {
  Device d;
  d.api.handle(3, v["save"].data(), v["save"].size());
  const auto *answer = d.last();
  check(answer != nullptr && answer->to == 3 && answer->type == StorageFeature::kNext && answer->request == 9 &&
            answer->payload == u32(0),
        "vectors: save answered by NEXT 0");
  d.api.handle(3, v["save_icon"].data(), v["save_icon"].size());
  answer = d.last();
  check(answer != nullptr && answer->type == StorageFeature::kNext && answer->request == 14 && answer->payload == u32(0),
        "vectors: save_icon answered by NEXT 0");

  // The whole exchange on a 2 x 1 display and a store of 60 bytes: what it writes is the file's.
  WebApi api{2, 1};
  MemoryImageStore store(60);
  StorageFeature storage;
  std::vector<Bytes> out;
  api.set_sender([&](WebClient to, WebClient, Bytes &&m) { out.push_back(std::move(m)); });
  storage.attach(api, &store);
  auto handle = [&](const char *name) {
    out.clear();
    api.handle(3, v[name].data(), v[name].size());
  };
  auto json = [](const Bytes &m) { return std::string(m.begin() + 3, m.end()); };
  handle("save");
  check(out.size() == 1 && out[0] == v["next_0"], "vectors: save answered by next_0");
  handle("data");
  check(out.size() == 2 && out[0] == v["next_6"], "vectors: data answered by next_6");
  check(out.size() == 2 && out[1][1] == StorageFeature::kItems && out[1][2] == 0 && v.same_payload("items", json(out[1])),
        "vectors: kept, items to every client");
  handle("list");
  check(out.size() == 1 && out[0][1] == StorageFeature::kItems && out[0][2] == 11 && v.same_payload("items", json(out[0])),
        "vectors: list answered by items");
  handle("get");
  check(out.size() == 1 && out[0] == v["image"], "vectors: get answered by image");
  handle("delete");
  check(out.size() == 2 && out[0][1] == StorageFeature::kItems && out[0][2] == 13 &&
            v.same_payload("items_empty", json(out[0])),
        "vectors: delete answered by items_empty (and the others told)");
}

}  // namespace

int main(int argc, char **argv) {
  const zilloscope_test::WebVectors vectors(argc, argv);
  test_save_list_get_delete();
  test_refused();
  test_uploader_leaves();
  test_request_numbers();
  test_busy();
  test_busy_over_http();
  test_other_size();
  test_volumes();
  test_card_out_while_saving();
  test_read_later();
  test_icons();
  test_vectors(vectors);
  std::printf("storage feature: %s\n", g_failures ? "FAILED" : "OK");
  return g_failures ? 1 : 0;
}

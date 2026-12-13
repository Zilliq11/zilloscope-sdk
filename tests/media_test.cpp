// Native tests of the media mode (components/zilloscope_mode_media/media_mode.h): the players shown (those that play,
// else those paused, else the "nothing playing" screen), what the view gets (name, state, texts, position, duration,
// volume and its change, the scrolling texts' start, page dots), a player chosen from Home Assistant, and the inputs
// the mode declares, the covers (cover: true: the pictures it asks for, remote_icons.h, and the one the view gets). Its
// options are written as media_config.py writes them. The position itself:
// tests/media-position/vectors.txt (tests/contracts_test.cpp).
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "../components/zilloscope_mode_media/media_mode.h"

using namespace zilloscope;

namespace {

int g_failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %s\n", what.c_str());
    g_failures++;
  }
}

// Remembers what it is asked to draw.
class RecordingView : public MediaView {
 public:
  RecordingView(std::vector<MediaItem> *drawn, int *idle, uint16_t cover = 0)
      : drawn_(drawn), idle_(idle), cover_(cover) {}
  uint16_t cover_size() const override { return cover_; }
  void render(Canvas &canvas, const MediaItem &item, const ViewContext &) override { drawn_->push_back(item); }
  void render_idle(Canvas &, const MediaIdle &, const ViewContext &) override { (*idle_)++; }

 private:
  std::vector<MediaItem> *drawn_;
  int *idle_;
  uint16_t cover_;
};

// Three players, as media_config.params writes them: the second with its own name and dwell.
Params test_params() {
  return {
      {"dwell_ms", "3000"}, {"transition", "slide_left"}, {"transition_ms", "400"}, {"show_volume", "true"},
      {"players", "3"}, {"view", "recording"},
      {"i0.name", "media_player.living_room"}, {"i0.entity", "media_player.living_room"},
      {"i1.name", "Office"}, {"i1.label", "Office"}, {"i1.entity", "media_player.office"}, {"i1.dwell_ms", "5000"},
      {"i2.name", "media_player.kitchen"}, {"i2.entity", "media_player.kitchen"},
  };
}

struct Fixture {
  std::vector<MediaItem> drawn;
  int idle{0};
  std::unique_ptr<MediaMode> mode;
  Inputs inputs;
  WallClock clock{};
  Rng rng{1};

  explicit Fixture(Params params = test_params(), uint16_t cover = 0) {
    mode.reset(new MediaMode(std::unique_ptr<MediaView>(new RecordingView(&drawn, &idle, cover)), params));
    mode->set_name("media");
  }
  void set(const std::string &key, const char *value, uint64_t ms) {
    inputs.set("media." + key, value, uint32_t(ms / kStepMs));
  }
  void render(uint64_t now_ms, const RemoteIcons *images = nullptr) {
    Canvas canvas{16, 8};
    drawn.clear();
    idle = 0;
    mode->render(canvas, ModeContext{now_ms, kStepMs, clock, inputs, rng, nullptr, images});
  }
};

void test_choice() {
  Fixture f;
  f.render(1000);
  check(f.idle == 1 && f.drawn.empty() && f.mode->showable(f.inputs).empty(),
        "choice: no value, the nothing playing screen");
  f.set("i0.state", "paused", 0);
  f.set("i1.state", "idle", 0);
  f.set("i2.state", "paused", 0);
  check(f.mode->showable(f.inputs) == std::vector<int>{0, 2}, "choice: none plays, those paused");
  f.set("i1.state", "playing", 0);
  check(f.mode->showable(f.inputs) == std::vector<int>{1}, "choice: the one that plays, not those paused");
  f.set("i2.state", "buffering", 0);
  check(f.mode->showable(f.inputs) == std::vector<int>{1, 2}, "choice: buffering counts as playing");
  // In turn, each for its dwell (the office 5 s, the kitchen the mode's 3 s).
  check(f.mode->shown(1000, f.inputs).item == 1 && f.mode->shown(5000 + 100, f.inputs).item == 2 &&
            f.mode->shown(8000 + 100, f.inputs).item == 1,
        "choice: the players shown in turn, each for its dwell");
  RotationShown s = f.mode->shown(5000 + 100, f.inputs);
  check(s.previous == 1 && s.transition == Transition::SLIDE_LEFT && s.elapsed_ms == 100,
        "choice: the transition from one player to the next");
  f.set("i1.state", "off", 0);
  f.set("i2.state", "unavailable", 0);
  check(f.mode->showable(f.inputs) == std::vector<int>{0}, "choice: off and unavailable are not shown");
  f.set("i0.state", "idle", 0);
  f.render(1000);
  check(f.idle == 1 && f.drawn.empty(), "choice: nothing plays nor is paused, the nothing playing screen");
}

void test_item() {
  Fixture f;
  f.clock = WallClock{true, 2026, 12, 11, 4, 14, 33, 12, 0};
  f.set("i0.state", "playing", 0);
  f.set("i0.title", "Instant Crush", 0);
  f.set("i0.artist", "Daft Punk", 0);
  f.set("i0.album", "Random Access Memories", 0);
  f.set("i0.duration", "337", 0);
  f.set("i0.position", "62", 0);
  f.set("i0.position_at", "2026-12-11T14:33:10+00:00", 0);
  f.set("i0.volume", "0.55", 0);
  f.set("i0.muted", "off", 0);
  f.set("i0.friendly_name", "Living room", 0);
  // The clock and the step agree: the step that holds 14:33:12.000 starts at 14:33:11.970 (step_epoch_ms).
  const uint64_t now = uint64_t(1796999592) * 1000 / kStepMs % (uint64_t(1) << 32) * kStepMs;
  MediaItem item = f.mode->item(0, now - 600, now, f.clock, f.inputs);
  check(item.name == "Living room" && item.state == MediaState::PLAYING && item.title == "Instant Crush" &&
            item.artist == "Daft Punk" && item.album == "Random Access Memories",
        "item: its name from its friendly_name, its state and its texts");
  check(item.duration_ms == 337000 && item.position_ms == 62000 + 1970,
        "item: the duration, the position advanced since its date (" + std::to_string(item.position_ms) + ")");
  check(item.volume_permille == 550 && !item.muted && item.volume_age_ms == MediaItem::kNoChange,
        "item: the volume, no change since the first value");
  check(item.shown_ms == 600 && item.text_ms == 600 && item.index == 0 && item.count == 1,
        "item: since it came on screen, its place among the players shown");
  // The volume changes: its age, then the mute's.
  f.set("i0.volume", "0.6", now - 330);
  item = f.mode->item(0, now - 600, now, f.clock, f.inputs);
  check(item.volume_permille == 600 && item.volume_age_ms == 330, "item: the volume changed 330 ms ago");
  f.set("i0.muted", "on", now - 99);
  item = f.mode->item(0, now - 600, now, f.clock, f.inputs);
  check(item.muted && item.volume_age_ms == 99, "item: the mute, the later change");
  // The title changes after the player came on screen: the scrolling texts start again.
  f.set("i0.title", "Hoppipolla", now - 66);
  item = f.mode->item(0, now - 600, now, f.clock, f.inputs);
  check(item.text_ms == 66 && item.shown_ms == 600, "item: a new title, its texts from its change");
  // A radio: no duration; a paused player: its position as published.
  f.set("i0.duration", "0", now);
  f.set("i0.state", "paused", now);
  item = f.mode->item(0, now - 600, now, f.clock, f.inputs);
  check(item.duration_ms == -1 && item.position_ms == 62000 && item.state == MediaState::PAUSED,
        "item: no duration, paused at its position");
  // The office has its name: option, the kitchen nothing (its entity id).
  check(f.mode->item(1, 0, 0, f.clock, f.inputs).name == "Office" &&
            f.mode->item(2, 0, 0, f.clock, f.inputs).name == "media_player.kitchen" &&
            f.mode->item(2, 0, 0, f.clock, f.inputs).position_ms == -1 &&
            f.mode->item(2, 0, 0, f.clock, f.inputs).volume_permille == -1,
        "item: a name: option, else the entity id; nothing known");
}

void test_show_volume_off() {
  Params params = test_params();
  params["show_volume"] = "false";
  Fixture f(params);
  f.set("i0.volume", "0.5", 0);
  f.set("i0.volume", "0.6", 3300);
  check(f.mode->item(0, 0, 3333, f.clock, f.inputs).volume_age_ms == MediaItem::kNoChange,
        "show_volume false: no change given to the view");
}

// Home Assistant back after it was gone (Controller::set_api_connected): every value of the player "unavailable" (the
// nothing playing screen), then its values again, a change from "unavailable": no volume gauge, the texts from when
// the player came back on screen.
void test_ha_back() {
  Fixture f;
  const char *fields[] = {"state", "title", "artist", "volume", "muted", "friendly_name"};
  const char *before[] = {"playing", "Instant Crush", "Daft Punk", "0.55", "off", "Living room"};
  const char *after[] = {"playing", "Instant Crush", "Daft Punk", "0.6", "on", "Living room"};
  for (size_t i = 0; i < 6; i++)
    f.set(std::string("i0.") + fields[i], before[i], 0);
  f.render(1000);
  check(f.drawn.size() == 1 && f.idle == 0, "ha back: the player before");
  for (size_t i = 0; i < 6; i++)
    f.set(std::string("i0.") + fields[i], "unavailable", 2013);
  f.render(2100);
  check(f.drawn.empty() && f.idle == 1, "ha back: nothing playing while Home Assistant is gone");
  for (size_t i = 0; i < 6; i++)
    f.set(std::string("i0.") + fields[i], after[i], 3003);
  const MediaItem item = f.mode->item(0, 3003, 3300, f.clock, f.inputs);
  check(item.state == MediaState::PLAYING && item.volume_permille == 600 && item.muted,
        "ha back: the player's values again");
  check(item.volume_age_ms == MediaItem::kNoChange, "ha back: no volume gauge for a change from unavailable");
  check(item.text_ms == item.shown_ms, "ha back: the texts scroll from when the player came on screen");
}

void test_chosen() {
  Fixture f;
  check(f.mode->item_names() == std::vector<std::string>{"media_player.living_room", "Office", "media_player.kitchen"},
        "chosen: the players' names");
  f.set("i0.state", "playing", 0);
  f.set("i1.state", "idle", 0);
  f.set("i2.state", "playing", 0);
  ItemChoice choice;
  choice.item = 1;
  choice.from = 0;
  choice.since_step = 1000;
  choice.rotate = false;
  check(f.mode->shown_item(33000 + 100, f.inputs, choice) == 1, "chosen: a player that plays nothing, held");
  f.render(33000 + 1000);
  check(f.idle == 0 && f.drawn.size() == 1, "chosen: without the choice, the rotation");
  Canvas canvas{16, 8};
  f.drawn.clear();
  f.idle = 0;
  f.mode->render(canvas, ModeContext{33000 + 1000, kStepMs, f.clock, f.inputs, f.rng, &choice});
  check(f.idle == 1 && f.drawn.empty(), "chosen: a player that plays nothing shows the nothing playing screen");
  check(f.mode->step_item(0, 1, f.inputs) == 2 && f.mode->step_item(2, 1, f.inputs) == 0 &&
            f.mode->step_item(1, 1, f.inputs) == 2,
        "chosen: next among the players shown");
}

void test_inputs() {
  Fixture f;
  const std::vector<InputSpec> specs = f.mode->inputs();
  // Ten per player, nine for the office (its name: option, no friendly_name).
  check(specs.size() == 29, "inputs: " + std::to_string(specs.size()) + " declared");
  check(specs[0].key == "media.i0.state" && specs[0].entity == "media_player.living_room" && specs[0].attribute.empty(),
        "inputs: the state");
  check(specs[6].key == "media.i0.position_at" && specs[6].attribute == "media_position_updated_at",
        "inputs: the position's date");
  bool office_name = false;
  for (const InputSpec &spec : specs)
    office_name = office_name || spec.key == "media.i1.friendly_name";
  check(!office_name, "inputs: no friendly_name for a player with its name:");
}

// A white pixel.
const uint8_t kWhiteGif[] = {'G', 'I', 'F', '8', '9', 'a', 1, 0, 1, 0, 0x80, 0, 0, 0xFF, 0xFF, 0xFF, 0, 0, 0,
                             ',', 0, 0, 0, 0, 1, 0, 1, 0, 0, 2, 2, 'D', 1, 0, ';'};

void test_picture_identity() {
  check(picture_identity("/api/media_player_proxy/media_player.tv?token=abc&cache=f00") ==
            "/api/media_player_proxy/media_player.tv?cache=f00",
        "identity: Home Assistant's proxy, its cache= without the token");
  check(picture_identity("/api/media_player_proxy/media_player.tv?cache=f00&token=x") ==
            picture_identity("/api/media_player_proxy/media_player.tv?token=y&cache=f00"),
        "identity: whatever the parameters' order");
  check(picture_identity("http://ma.local:8097/imageproxy?path=a&cache=1&size=0") ==
            "http://ma.local:8097/imageproxy?path=a&cache=1&size=0",
        "identity: another server's address, whole");
  check(picture_identity("/api/media_player_proxy/media_player.tv?token=abc") ==
            "/api/media_player_proxy/media_player.tv?token=abc",
        "identity: no cache=, the whole address");
  check(picture_identity("").empty(), "identity: none");
}

void test_cover() {
  Params params = test_params();
  check(Fixture(params, 4).mode->inputs().size() == 29, "cover: no picture inputs without the option");
  params["cover"] = "true";
  check(Fixture(params, 0).mode->inputs().size() == 29, "cover: none for a view that draws no cover");
  Fixture f(params, 4);
  const std::vector<InputSpec> specs = f.mode->inputs();
  check(specs.size() == 35 && specs[10].key == "media.i0.picture" && specs[10].attribute == "entity_picture" &&
            specs[11].key == "media.i0.picture_local" && specs[11].attribute == "entity_picture_local",
        "cover: entity_picture and entity_picture_local of each player");

  IconTable table;
  RemoteIcons images(table);
  auto want = [&]() {
    std::vector<PictureWant> wants;
    f.mode->pictures(f.inputs, wants);
    for (const PictureWant &w : wants)
      images.want_picture(w);
    return wants;
  };
  f.set("i0.state", "playing", 0);
  f.set("i0.title", "Hoppipolla", 0);
  std::vector<PictureWant> wants = want();
  check(wants.size() == 3 && wants[0].name == "media.cover0" && wants[0].size == 4 && wants[0].url.empty(),
        "cover: a picture for each player, at the view's size");
  check(images.requests().empty(), "cover: nothing asked without an address");
  f.set("i0.picture", "/api/media_player_proxy/media_player.living_room?token=t1&cache=c1", 0);
  f.set("i0.picture_local", "/local/c1.jpg", 0);
  want();
  std::vector<IconRequest> asked = images.requests();
  check(asked.size() == 1 && asked[0].name == "media.cover0" && asked[0].generation == 1 &&
            asked[0].url == "/api/media_player_proxy/media_player.living_room?token=t1&cache=c1" &&
            asked[0].local == "/local/c1.jpg",
        "cover: asked once its address is known, with its local address");
  want();
  check(images.requests().empty(), "cover: asked once");
  f.render(1000, &images);
  check(f.drawn.size() == 1 && f.drawn[0].cover == nullptr, "cover: none until decoded");
  check(images.deliver("media.cover0", 1, kWhiteGif, sizeof(kWhiteGif)) == ImageResult::OK, "cover: decoded");
  f.render(1000, &images);
  const Picture *cover = f.drawn.empty() ? nullptr : f.drawn[0].cover;
  check(cover != nullptr && cover->width == 4 && cover->height == 4 && cover->colors[0] == 0xFFFF && cover->opaque[15] == 1,
        "cover: the view gets it, at its size");
  // A new token alone: the same picture, not asked again.
  f.set("i0.picture", "/api/media_player_proxy/media_player.living_room?token=t2&cache=c1", 33);
  want();
  check(images.requests().empty() && images.picture("media.cover0") != nullptr, "cover: a new token alone, kept");
  // Another track: asked, with the last token; the cover held until the next one is decoded.
  f.set("i0.picture", "/api/media_player_proxy/media_player.living_room?token=t2&cache=c2", 66);
  want();
  asked = images.requests();
  check(asked.size() == 1 && asked[0].generation == 2 && asked[0].url.find("token=t2&cache=c2") != std::string::npos &&
            images.picture("media.cover0") != nullptr,
        "cover: another track's asked, the one held still shown");
  check(images.deliver("media.cover0", 1, kWhiteGif, sizeof(kWhiteGif)) == ImageResult::STOPPED,
        "cover: an older delivery dropped");
  check(asked[0].picture_size == 4, "cover: the request says the picture's size (decoded by the platform)");
  {
    Picture own;
    check(picture_from_image(kWhiteGif, sizeof(kWhiteGif), 4, own) == ImageResult::OK &&
              images.decoded("media.cover0", 1, ImageResult::OK, Picture(own)) == ImageResult::STOPPED &&
              images.decoded("logo", 2, ImageResult::OK, Picture(own)) == ImageResult::STOPPED,
          "cover: a picture decoded by the platform, of an older request or unknown, dropped");
  }
  images.failed("media.cover0", 2);
  check(images.picture("media.cover0") == nullptr, "cover: a failed download shows none, not the last track's");
  f.set("i0.picture", "/api/media_player_proxy/media_player.living_room?token=t2&cache=c3", 99);
  want();
  asked = images.requests();
  check(asked.size() == 1 && images.deliver("media.cover0", asked[0].generation, kWhiteGif, 10) != ImageResult::OK &&
            images.picture("media.cover0") == nullptr,
        "cover: an image that cannot be decoded shows none");
  f.set("i0.picture", "/api/media_player_proxy/media_player.living_room?token=t2&cache=c4", 132);
  want();
  asked = images.requests();
  images.deliver("media.cover0", asked[0].generation, kWhiteGif, sizeof(kWhiteGif));
  f.set("i0.picture", "None", 165);  // Home Assistant's text for a missing attribute
  f.set("i0.picture_local", "None", 165);
  want();
  check(images.picture("media.cover0") == nullptr && images.requests().empty(), "cover: none when the player gives none");
  check(images.find("media.cover0") == nullptr && table.find("media.cover0") == nullptr,
        "cover: a picture is not an icon");
}

}  // namespace

int main() {
  test_choice();
  test_item();
  test_show_volume_off();
  test_chosen();
  test_ha_back();
  test_inputs();
  test_picture_identity();
  test_cover();
  std::printf("media: %d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}

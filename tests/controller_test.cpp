// Native tests of the core controller with the test project (test_project.h), at 35 x 25 and 192 x 64:
// configuration checks, lifecycle, modes and their views, effects, notifications, offline screen, and a mirror
// drawing the same frames as the device, from the start or joining late.
#include <cmath>
#include <functional>
#include <cstdio>
#include <memory>
#include <map>
#include <string>
#include <vector>

#include "test_project.h"
#include "../components/zilloscope/core_entities.h"
#include "../components/zilloscope/settings_store.h"
#include "../components/zilloscope/setup_screen.h"
#include "../components/zilloscope_rtc/rtc_extension.h"
#include "../components/zilloscope_light/light_extension.h"
#include "../components/zilloscope_motion/motion_extension.h"
#include "../components/zilloscope_presence/presence_extension.h"
#include "../components/zilloscope_sd/sd_extension.h"
#include "../components/zilloscope_speaker/speaker_extension.h"
#include "../components/zilloscope_mic/mic_extension.h"
#include "esphome/components/zilloscope_test_extension/test_extension.h"

using namespace zilloscope;
using namespace zilloscope_test;

namespace {

int g_failures = 0;
uint16_t g_width = 192, g_height = 64;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %dx%d %s\n", g_width, g_height, what.c_str());
    g_failures++;
  }
}

constexpr uint32_t kStart = 2000000;
constexpr uint32_t kStartSteps = 3000 / kStepMs + 2;  // the start (splash of the test project, wait), with a margin
constexpr uint32_t kSplashSteps = 600 / kStepMs;  // the test project's splash (test_project.h)

bool g_splash = true;  // the lifecycle under test: with a splash or without
ControllerConfig g_power;  // the power estimate's settings under test (full_white_watts, power_gamma, max_watts)
uint32_t g_ha_grace_ms = ControllerConfig().ha_grace_ms;  // Home Assistant's delay under test

ControllerConfig make_config() {
  ControllerConfig c;
  c.width = g_width;
  c.height = g_height;
  c.splash = g_splash;
  c.full_white_watts = g_power.full_white_watts;
  c.power_gamma = g_power.power_gamma;
  c.max_watts = g_power.max_watts;
  c.ha_grace_ms = g_ha_grace_ms;
  return c;
}

struct Device {
  Registry registry;
  ControllerConfig config{make_config()};
  Controller controller{(register_all(registry), config), registry};
  uint32_t step{kStart};

  explicit Device(bool configured = true) {
    if (configured)
      configure(controller);
    controller.set_time(noon());
    controller.setup();
  }
  void tick(uint32_t steps = 1) {
    for (uint32_t i = 0; i < steps; i++)
      controller.tick(++step);
  }
  Rgb pixel(int x, int y) const {
    const uint8_t *p = controller.frame().data() + (size_t(y) * g_width + x) * 3;
    return Rgb(p[0], p[1], p[2]);
  }
  // Red of the frame's background: the slot index + 1 for a screen (slot_color).
  uint8_t background() const { return pixel(g_width - 1, g_height - 1).r; }
};

uint8_t slot_red(Slot slot) { return uint8_t(slot_color(slot) >> 16); }

void test_configuration() {
  Device empty(false);
  Controller &c = empty.controller;
  check(!c.ready(), "config: nothing configured, not ready");
  check(!c.set_screen("boot", "no_such_screen", {}), "config: unknown screen type refused");
  check(!c.set_screen("no_such_slot", "test_screen", {}), "config: unknown slot refused");
  check(!c.add_mode("stream", "clock", {{"view", "test_clock"}}), "config: the stream name is reserved");
  check(!c.add_mode("time", "clock", {{"view", "no_such_view"}}), "config: unknown view refused");
  check(!c.add_mode("time", "no_such_mode", {}), "config: unknown mode type refused");
  check(!c.add_effect("lefeu", "no_such_effect", {}), "config: unknown effect type refused");
  configure(c);
  check(c.ready(), "config: every slot and a mode, ready");
  check(!c.add_mode("time", "clock", {{"view", "test_clock"}}), "config: a mode name is used once");
  check(!c.add_effect("fill", "fill", {}), "config: an effect name is used once");

  Device partial(false);
  for (size_t i = 0; i < size_t(Slot::COUNT); i++)
    if (Slot(i) != Slot::OFFLINE)
      partial.controller.set_screen(slot_name(Slot(i)), "test_screen", {});
  partial.controller.set_screen(kNotificationSlot, "test_notification", {});
  partial.controller.add_mode("time", "clock", {{"view", "test_clock"}});
  check(!partial.controller.ready(), "config: a missing slot (offline), not ready");

  check(c.modes() == std::vector<std::string>({"time", "meteo", "effects"}), "config: modes in order");
  check(c.effects() == std::vector<std::string>({"sparks", "fill"}), "config: effects in order");
  const std::vector<InputSpec> inputs = c.inputs();
  check(inputs.size() == 3, "config: the weather mode reads three inputs");
  if (inputs.size() == 3) {
    check(inputs[0].key == "meteo.condition" && inputs[0].entity == "weather.home" && inputs[0].attribute.empty(),
          "config: condition from the entity's state, under the mode's name");
    check(inputs[1].key == "meteo.temperature" && inputs[1].attribute == "temperature",
          "config: temperature from its attribute");
    check(inputs[2].key == "meteo.low" && inputs[2].entity == "sensor.low", "config: low from its sensor");
  }
}

// The splash plays at power-on, whole; the waiting screen follows only while the time (Wi-Fi, Home Assistant) is
// missing.
void test_lifecycle() {
  {
    Device d;  // the time is there from the start
    d.tick();
    check(d.controller.state() == State::SPLASH && d.background() == slot_red(Slot::SPLASH), "splash: at power-on");
    d.tick(kSplashSteps - 1);
    check(d.controller.state() == State::SPLASH, "splash: whole, even with the time there");
    d.tick(2);
    check(d.controller.state() == State::MAIN && d.controller.mode() == "time",
          "splash: then the first mode, no waiting screen");
  }
  {
    Device d;
    d.controller.set_time(WallClock{});  // no time yet
    d.tick(kSplashSteps + 2);
    check(d.controller.state() == State::WAITING && d.background() == slot_red(Slot::WAITING),
          "waiting: after the splash, while the time is missing");
    d.tick(kStartSteps + 10);
    check(d.controller.state() == State::WAITING, "waiting: as long as needed");
    d.controller.set_time(noon());
    d.tick();
    check(d.controller.state() == State::MAIN && d.controller.mode() == "time",
          "waiting: the time arrives, the first mode at once (no minimum after a splash)");
  }
  {
    g_splash = false;
    Device d;  // no splash: the waiting screen from power-on, a little at least
    d.tick();
    check(d.controller.state() == State::WAITING, "no splash: the waiting screen at power-on");
    d.tick(3000 / kStepMs - 2);
    check(d.controller.state() == State::WAITING, "no splash: the wait lasts waiting_min_ms, time or not");
    d.tick(4);
    check(d.controller.state() == State::MAIN, "no splash: then the first mode");
    g_splash = true;
  }
  Device d;
  d.tick(kSplashSteps + 2);
  check(d.controller.state() == State::MAIN && d.controller.mode() == "time", "main: the first mode by default");
  const Rgb time = d.pixel(0, 0);
  check(time.r == 12 && time.g == 34 && time.b == 56, "clock: its view gets the wall clock");

  d.controller.call("mode_next", {});
  d.tick();
  check(d.controller.mode() == "meteo", "services: mode_next");
  check(d.pixel(0, 0).r == 0 && d.pixel(1, 0).r == 0, "weather: nothing known yet");
  d.controller.set_input("meteo.condition", "sunny");
  d.controller.set_input("meteo.temperature", "21.4");
  d.controller.set_input("meteo.low", "8");
  d.tick();
  const Rgb weather = d.pixel(0, 0);
  check(weather.r == 21 && weather.g == 8 && weather.b == 0 && d.pixel(1, 0).r == 5,
        "weather: its view gets the inputs stored under the mode's name");
  {
    // A value received between two steps changes from the next one, the value before it kept (inputs.h).
    const uint32_t before = d.controller.step();
    d.controller.set_input("meteo.low", "9");
    uint32_t changed = 0;
    const std::string *previous = d.controller.input_values().previous("meteo.low");
    check(d.controller.input_values().changed_step("meteo.low", changed) && changed == before + 1 &&
              previous != nullptr && *previous == "8",
          "inputs: a change dates from the step it applies from, with the value before it");
    d.controller.set_input("meteo.low", "9");
    check(d.controller.input_values().changed_step("meteo.low", changed) && changed == before + 1,
          "inputs: the same value again changes nothing");
    check(d.controller.input_values().previous("meteo.condition") == nullptr, "inputs: a first value has no previous");
  }

  check(d.controller.call("start_effect", {{"name", "fill"}}), "services: start_effect");
  d.tick(2);
  check(d.controller.mode() == "effects" && d.controller.effect() == "fill", "effects: the effects mode");
  check(d.pixel(3, 3).r == 0x40 && d.pixel(3, 3).g == 0x50, "effects: the effect's options");
  check(!d.controller.call("start_effect", {{"name", "lefeu"}}), "services: unknown effect refused");

  d.controller.call("notify", {{"type", "2"}, {"content", "HELLO"}});
  d.tick(2);
  check(d.controller.state() == State::NOTIFY && d.pixel(0, 0).r == 5 && d.pixel(0, 0).g == 2,
        "notification: its screen gets the notification");
  d.tick(2000 / kStepMs + 2);
  check(d.controller.state() == State::MAIN && d.controller.mode() == "effects", "notification: ends, back");

  d.controller.call("start_stream", {});
  d.tick();
  check(d.background() == slot_red(Slot::STREAM_WAITING), "stream: the waiting screen");

  d.controller.on_ota_start();
  d.tick();
  check(d.background() == slot_red(Slot::OTA), "ota: its screen");
}

// A mirror bounded to a few steps a tick (a page catching up after a pause, MirrorView): behind for some ticks, then
// the device's frames again, after a short pause (every step run) and after a long one (the scenes replayed).
void test_mirror_budget() {
  constexpr uint32_t kBudget = 7;
  Device device;
  Registry registry;
  register_all(registry);
  ControllerConfig config = make_config();
  Controller mirror(config, registry);
  configure(mirror);
  mirror.setup();
  mirror.set_mirror_mode();
  mirror.set_step_budget(kBudget);
  int differences = 0, behind = 0;
  auto feed = [&]() {
    device.tick();
    mirror.set_time(noon());
    mirror.mirror(device.controller.display_state(), device.controller.notification_text());
  };
  // The page shown: a tick for each step of the device; frames compared once caught up
  auto shown = [&](uint32_t steps) {
    for (uint32_t i = 0; i < steps; i++) {
      feed();
      mirror.tick(device.step);
      if (mirror.step() != device.step)
        behind++;
      else if (frame_hash(mirror.frame()) != frame_hash(device.controller.frame()))
        differences++;
    }
  };
  // The page hidden: the states still arrive, no tick
  auto hidden = [&](uint32_t steps) {
    for (uint32_t i = 0; i < steps; i++)
      feed();
  };
  shown(kStartSteps + 40);
  device.controller.call("start_effect", {{"name", "sparks"}});
  shown(60);
  hidden(100);
  shown(40);
  const int short_pause = behind;
  check(short_pause > 0 && short_pause <= int(100 / (kBudget - 1)) + 1,
        "mirror budget: a short pause caught up over several ticks (" + std::to_string(short_pause) + ")");
  device.controller.call("notify", {{"type", "1"}, {"content", "AWAY"}});
  hidden(200);
  device.controller.call("mode", {{"name", "meteo"}});
  hidden(1000);
  device.controller.call("mode", {{"name", "effects"}});
  device.controller.call("start_effect", {{"name", "sparks"}});
  hidden(1500);
  shown(400);
  check(behind > short_pause && mirror.step() == device.step,
        "mirror budget: a long pause caught up (" + std::to_string(behind - short_pause) + " ticks behind)");
  check(differences == 0, "mirror budget: the device's frames once caught up (" + std::to_string(differences) +
                              " different)");
}

void test_mirror() {
  Device device;
  Registry registry;
  register_all(registry);
  ControllerConfig config = make_config();
  Controller mirror(config, registry);
  configure(mirror);
  mirror.setup();
  mirror.set_mirror_mode();
  std::unique_ptr<Controller> late;
  Registry late_registry;
  register_all(late_registry);

  int compared = 0, differences = 0, late_differences = 0;
  auto run = [&](uint32_t steps) {
    for (uint32_t i = 0; i < steps; i++) {
      device.tick();
      mirror.set_time(noon());
      mirror.mirror(device.controller.display_state(), device.controller.notification_text());
      mirror.tick(device.step);
      compared++;
      if (frame_hash(mirror.frame()) != frame_hash(device.controller.frame()))
        differences++;
      if (late) {
        late->set_time(noon());
        late->mirror(device.controller.display_state(), device.controller.notification_text());
        late->tick(device.step);
        if (frame_hash(late->frame()) != frame_hash(device.controller.frame()))
          late_differences++;
      }
    }
  };
  run(kStartSteps + 40);  // splash, time
  device.controller.call("start_effect", {{"name", "sparks"}});
  run(90);
  // A mirror joining in the middle of the effect replays it from its start.
  late.reset(new Controller(config, late_registry));
  configure(*late);
  late->setup();
  late->set_mirror_mode();
  run(60);
  device.controller.call("notify", {{"type", "1"}, {"content", "MIRROR"}});
  run(80);
  device.controller.call("mode", {{"name", "meteo"}});
  run(20);
  // Time jumps (the device stalled, its clock set): beyond kMaxStepsPerTick the device's scenes go on where they
  // were, and a mirror must draw the same frames, a late one included.
  device.controller.call("mode", {{"name", "effects"}});
  device.controller.call("start_effect", {{"name", "sparks"}});
  run(40);
  device.step += 31;
  run(40);
  device.step += 200;
  run(60);
  check(compared > 300 && differences == 0, "mirror: the same frames as the device at every step (" +
                                                 std::to_string(differences) + " different)");
  check(late_differences == 0, "mirror: joining late, the same frames (" + std::to_string(late_differences) +
                                   " different)");

  // A mirror whose first state is a snapshot taken before the device's first step (step 0), on a clock at today's
  // steps (beyond 2^31, so that step 0 looks ahead): it must not hold the later states back (the simulator page went
  // black after a restart of the simulated device).
  {
    Device restarted;
    restarted.step = 2876000000u;
    Controller fresh(config, late_registry);
    configure(fresh);
    fresh.setup();
    fresh.set_mirror_mode();
    fresh.mirror(restarted.controller.display_state(), "");  // before any step: "…;0;splash;0;…"
    int fresh_differences = 0;
    for (uint32_t i = 0; i < kStartSteps + 40; i++) {
      restarted.tick();
      fresh.set_time(noon());
      fresh.mirror(restarted.controller.display_state(), restarted.controller.notification_text());
      fresh.tick(restarted.step);
      if (frame_hash(fresh.frame()) != frame_hash(restarted.controller.frame()))
        fresh_differences++;
    }
    check(fresh_differences == 0, "mirror: a state at step 0 does not hold the queue (" +
                                      std::to_string(fresh_differences) + " different)");
  }

  // The device's time set during the splash: its steps jump from the time since boot to the epoch's, and the splash
  // goes on where it was, on the device and on its mirror.
  {
    Device booting;
    Controller follower(config, late_registry);
    configure(follower);
    follower.setup();
    follower.set_mirror_mode();
    int boot_differences = 0;
    for (uint32_t i = 0; i < kStartSteps + 40; i++) {
      if (i == 5)
        booting.step += 100000;
      booting.tick();
      follower.set_time(noon());
      follower.mirror(booting.controller.display_state(), booting.controller.notification_text());
      follower.tick(booting.step);
      if (frame_hash(follower.frame()) != frame_hash(booting.controller.frame()))
        boot_differences++;
    }
    check(boot_differences == 0, "mirror: the time set during the splash, the same frames (" +
                                     std::to_string(boot_differences) + " different)");
  }

  // A device without the time: the waiting screen says so ("SYNCING TIME"), and its mirror, whose own clock is set,
  // must say the same until the device gets the time.
  {
    Device waiting;
    waiting.controller.set_time(WallClock{});
    Controller follower(config, late_registry);
    configure(follower);
    follower.setup();
    follower.set_mirror_mode();
    int waiting_differences = 0;
    auto follow = [&](uint32_t steps) {
      for (uint32_t i = 0; i < steps; i++) {
        waiting.tick();
        follower.set_time(noon());
        follower.mirror(waiting.controller.display_state(), waiting.controller.notification_text());
        follower.tick(waiting.step);
        if (frame_hash(follower.frame()) != frame_hash(waiting.controller.frame()))
          waiting_differences++;
      }
    };
    follow(kStartSteps + 60);  // splash, then waiting without the time
    check(std::string(state_name(waiting.controller.state())) == "waiting", "mirror: the device waits for the time");
    waiting.controller.set_time(noon());
    follow(40);
    check(waiting_differences == 0, "mirror: the waiting screen tells the device's time (" +
                                        std::to_string(waiting_differences) + " different)");
  }

  mirror.set_offline(true, "SINCE 14:32");
  mirror.tick(device.step + 1);
  const uint8_t *p = mirror.frame().data() + (size_t(g_height - 1) * g_width + g_width - 1) * 3;
  check(p[0] == slot_red(Slot::OFFLINE), "offline: frame() is the offline screen");
  check(frame_hash(mirror.canvas()) != frame_hash(mirror.frame()), "offline: the controller keeps its canvas");
  mirror.set_offline(false, "");
  check(&mirror.frame() == &mirror.canvas(), "offline: back to the display");
}

// The display state's codec (display_state.h): every field back, the longest state under its limit, an older device
// without the last fields, another version refused; and the names the controller accepts.
void test_display_state() {
  DisplayState s;
  s.project = "megazillo";
  s.width = 192;
  s.height = 64;
  s.fingerprint = "31b36a37";
  s.at = 4294967295u;
  s.state = "notify";
  s.since = 123;
  s.mode = "effects";
  s.effect = "sparks";
  s.effect_since = 456;
  s.notification_type = 3;
  s.notification_since = 789;
  s.notification_timeout_ms = 15000;
  s.brightness = 200;
  s.seed = 0x4D5A4C4F;
  s.live = false;
  s.clock = false;
  s.shift = 100000;
  s.utc_offset = -300;
  s.capabilities = 0x5a;
  s.setup_extension = "light";
  s.setup_step = 2;
  s.item.item = 3;
  s.item.from = 1;
  s.item.since_step = 4294967295u;
  s.item.rotate = false;
  DisplayState d;
  const std::string text = encode_display_state(s);
  check(decode_display_state(text, d) && d.project == s.project && d.width == 192 && d.height == 64 &&
            d.fingerprint == s.fingerprint && d.at == s.at && d.state == "notify" && d.since == 123 &&
            d.mode == "effects" && d.effect == "sparks" && d.effect_since == 456 && d.notification_type == 3 &&
            d.notification_since == 789 && d.notification_timeout_ms == 15000 && d.brightness == 200 &&
            d.seed == 0x4D5A4C4F && !d.live && !d.clock && d.shift == 100000 && d.utc_offset_known &&
            d.utc_offset == -300 && d.capabilities == 0x5a && d.setup_extension == "light" && d.setup_step == 2 &&
            d.item == s.item,
        "display state: every field back (" + text + ")");
  DisplayState unchosen = s;
  unchosen.item = ItemChoice();
  check(decode_display_state(encode_display_state(unchosen), d) && d.item == ItemChoice() &&
            encode_display_state(unchosen).back() == ';',
        "display state: no item chosen, an empty field");
  DisplayState idle = s;
  idle.setup_extension.clear();
  check(decode_display_state(encode_display_state(idle), d) && d.setup_extension.empty() && d.setup_step == 0,
        "display state: no setup assistant");
  s.notification_type = -1;
  check(decode_display_state(encode_display_state(s), d) && d.notification_type == -1,
        "display state: no notification");

  // The longest: names at their longest, numbers at their widest.
  const std::string longest(kMaxItemName, 'x');
  DisplayState big = s;
  big.project = longest;
  big.fingerprint = "ffffffff";
  big.state = "shutdown";
  big.mode = longest;
  big.effect = longest;
  big.since = big.effect_since = big.notification_since = big.notification_timeout_ms = big.shift = 4294967295u;
  big.notification_type = -1;
  big.width = big.height = 65535;
  big.utc_offset = -32768;
  big.capabilities = kAllCapabilities;
  big.setup_extension = longest;
  big.setup_step = 4294967295u;
  big.item.item = big.item.from = 15;  // the tiles mode's MAX_ITEMS (16) at most
  big.item.since_step = 4294967295u;
  const size_t length = encode_display_state(big).size();
  check(length <= kMaxDisplayState, "display state: the longest is " + std::to_string(length) + " characters, under " +
                                        std::to_string(kMaxDisplayState));

  // A device before the stream, clock and shift fields: live, with the time, no shift.
  const std::string old = text.substr(0, text.find(";0;0;100000"));
  check(decode_display_state(old, d) && d.live && d.clock && d.shift == 0 && !d.utc_offset_known,
        "display state: an older device's");
  const std::string before_item = text.substr(0, text.rfind(';'));
  check(decode_display_state(before_item, d) && d.setup_extension == "light" && d.item == ItemChoice(),
        "display state: a device before the items, none chosen");
  const std::string before_setup = before_item.substr(0, before_item.rfind(';'));
  check(decode_display_state(before_setup, d) && d.capabilities == 0x5a && d.setup_extension.empty(),
        "display state: a device before the setup assistants, none running");
  const std::string before_capabilities = before_setup.substr(0, before_setup.rfind(';'));
  check(decode_display_state(before_capabilities, d) && d.utc_offset_known && d.utc_offset == -300 &&
            d.capabilities == 0,
        "display state: a device before the capabilities, none present");
  const std::string before_offset = before_capabilities.substr(0, before_capabilities.rfind(';'));
  check(decode_display_state(before_offset, d) && d.shift == 100000 && !d.utc_offset_known,
        "display state: a device before the offset from UTC, its mirrors in their own zone");
  check(!decode_display_state("1;5;main;0;time;none;0;-1;0;0;255;4d5a4c4f", d), "display state: version 1 refused");
  check(!decode_display_state("2;megazillo;192", d), "display state: a truncated one refused");

  check(valid_item_name("time") && valid_item_name(longest), "names: lowercase, up to the longest");
  check(!valid_item_name("") && !valid_item_name(longest + "x") && !valid_item_name("a;b") &&
            !valid_item_name("Time") && !valid_item_name("stream") && !valid_item_name("none"),
        "names: empty, too long, a separator, capitals and the reserved ones refused");
  Registry registry;
  register_all(registry);
  Controller c(make_config(), registry);
  check(!c.add_mode("a;b", "clock", {{"view", "test_clock"}}) && !c.add_effect("a;b", "fill", {}) &&
            !c.redefine_effect("a;b", "fill", {}) && !c.redefine_mode("a;b", "clock", {{"view", "test_clock"}}),
        "names: a separator refused by add and redefine");
}

// Options as text (params.h): decimal unless 0x, booleans in their usual spellings.
void test_params() {
  const Params p{{"ten", "010"}, {"hex", "0x1F"}, {"neg", "-12"}, {"bad", "08x"}, {"on", "yes"}, {"off", "0"},
                 {"odd", "maybe"}, {"hash", "#ff8000"}, {"color", "0x00ff00"}, {"decimal", "255"}};
  check(param_int(p, "ten", 0) == 10 && param_int(p, "hex", 0) == 31 && param_int(p, "neg", 0) == -12 &&
            param_int(p, "bad", 7) == 7 && param_int(p, "missing", 5) == 5,
        "params: integers in base 10, 0x in hexadecimal");
  check(param_bool(p, "on", false) && !param_bool(p, "off", true) && param_bool(p, "odd", true) &&
            !param_bool(p, "missing", false),
        "params: booleans");
  check(param_color(p, "hash", 0) == 0xff8000 && param_color(p, "color", 0) == 0x00ff00 &&
            param_color(p, "decimal", 0) == 255 && param_color(p, "ten", 0) == 10,
        "params: colours");
  const Params f{{"half", "0.5"}, {"nan", "nan"}, {"inf", "-inf"}, {"word", "fast"}};
  check(param_float(f, "half", 0) == 0.5f && param_float(f, "nan", 2) == 2 && param_float(f, "inf", 3) == 3 &&
            param_float(f, "word", 4) == 4,
        "params: floats, not a number nor an infinity (the default instead)");
}

// The core's services, reached as every extension's (extension_service: Controller::call; each declared one has its
// handler: tests/tools/test_core_tables.py); notify's arguments kept in range.
void test_services() {
  for (const char *service : {"mode", "mode_next", "next_effect", "notify", "stop_stream"})
    check(Controller::handles(service), std::string("services: ") + service + " handled");
  check(!Controller::handles("reboot"), "services: an unknown one");
  Registry types;
  register_all(types);
  check(!types.effects().add("fill", nullptr) && types.effects().make("fill", {}, types) != nullptr,
        "registry: a type registered twice keeps the first");

  Device device;
  device.tick(200);  // past the splash
  Controller &c = device.controller;
  DisplayState d;
  check(c.call("notify_timed", {{"type", "3"}, {"content", "x"}, {"timeout", "999999999"}}),
        "services: notify_timed with an unknown type and a timeout past 49 days");
  device.tick(2);
  check(decode_display_state(c.display_state(), d) && d.state == "notify" && d.notification_type == 0 &&
            d.notification_timeout_ms == 4294967000u,
        "services: shown as info, for 49 days (" + c.display_state() + ")");
}

// mode_next and mode_prev, next_effect and previous_effect go round: past the last back to the first, and before the
// first to the last.
void test_stepping() {
  Device device;
  device.tick(kSplashSteps + 2);
  Controller &c = device.controller;
  check(c.mode() == "time", "stepping: the first mode");
  check(c.call("mode_prev", {}) && c.mode() == "effects", "stepping: mode_prev from the first, the last");
  check(c.call("mode_next", {}) && c.mode() == "time", "stepping: mode_next from the last, the first");
  check(c.extension_service(zilloscope::kCoreExtension, "mode_prev", {}) && c.mode() == "effects" &&
            c.extension_service(zilloscope::kCoreExtension, "mode_next", {}) && c.mode() == "time" &&
            !c.extension_service(zilloscope::kCoreExtension, "reboot", {}),
        "services: the core's through extension_service, as Home Assistant's adapter calls them");
  c.call("mode_next", {});
  check(c.mode() == "meteo", "stepping: mode_next, the second");

  check(!c.call("next_effect", {}), "stepping: next_effect refused outside the effects mode");
  c.call("start_effect", {{"name", "sparks"}});
  check(c.call("previous_effect", {}) && c.effect() == "fill", "stepping: previous_effect from the first, the last");
  check(c.call("next_effect", {}) && c.effect() == "sparks", "stepping: next_effect from the last, the first");
  c.call("stop_effect", {});
  check(c.effect().empty() || c.effect() == kNoEffect, "stepping: stopped");
  check(c.call("next_effect", {}) && c.effect() == "fill", "stepping: after a stop, from the last effect shown");
}

// redefine_effect and redefine_mode (the test bench): another type or other options under the same name, a new name
// added, an unknown type refused and nothing changed.
void test_redefine() {
  Device device;
  device.tick(kSplashSteps + 2);
  Controller &c = device.controller;
  c.call("start_effect", {{"name", "fill"}});
  device.tick(2);
  check(device.pixel(3, 3) == Rgb(0x40, 0x50, 0x60), "redefine: the effect as configured");
  check(c.redefine_effect("fill", "fill", {{"color", "0x102030"}}), "redefine: an effect's options");
  device.tick(2);
  check(c.effect() == "fill" && device.pixel(3, 3) == Rgb(0x10, 0x20, 0x30),
        "redefine: the shown effect restarts with them");
  check(!c.redefine_effect("fill", "nowhere", {}), "redefine: an unknown effect type refused");
  device.tick(2);
  check(device.pixel(3, 3) == Rgb(0x10, 0x20, 0x30), "redefine: and the effect left as it was");
  check(c.redefine_effect("lab", "fill", {{"color", "0x010203"}}) &&
            c.effects() == std::vector<std::string>{"sparks", "fill", "lab"},
        "redefine: a new name added at the end");

  c.call("mode", {{"name", "time"}});
  device.tick();
  check(device.pixel(0, 0) == Rgb(12, 34, 56), "redefine: the clock mode as configured");
  check(!c.redefine_mode("time", "nowhere", {}), "redefine: an unknown mode type refused");
  device.tick();
  check(device.pixel(0, 0) == Rgb(12, 34, 56), "redefine: and the mode left as it was");
  check(c.redefine_mode("time", "weather", {{"view", "test_weather"}, {"entity", "weather.home"}}),
        "redefine: the shown mode, another type");
  device.tick();
  check(c.mode() == "time" && device.pixel(0, 0) == Rgb(0, 0, 0), "redefine: drawn by its new type at once");
  check(c.redefine_mode("extra", "clock", {{"view", "test_clock"}}) &&
            c.modes() == std::vector<std::string>{"time", "meteo", "effects", "extra"},
        "redefine: a new mode added at the end");
}

}  // namespace

// The power estimate: the frame's light after the driver's gamma, times full_white_watts, capped at max_watts.
float power_of(uint32_t color, float watts, float gamma, float max_watts) {
  g_power.full_white_watts = watts;
  g_power.power_gamma = gamma;
  g_power.max_watts = max_watts;
  Device device;
  g_power = ControllerConfig();
  device.tick(kSplashSteps + 2);
  char hex[16];
  std::snprintf(hex, sizeof(hex), "0x%06x", unsigned(color));
  device.controller.redefine_effect("fill", "fill", {{"color", hex}});
  device.controller.call("start_effect", {{"name", "fill"}});
  device.tick(2);
  return device.controller.estimated_power_w();
}

// The step's time in 64 bits: past 2^32 ms (49.7 days of steps) the modes' time goes on instead of wrapping to 0.
void test_time_past_32_bits() {
  Device device;
  device.tick(kSplashSteps + 2);
  constexpr uint32_t kLast = uint32_t((uint64_t(1) << 32) / kStepMs);  // the last step below 2^32 ms
  device.step = kLast - 3;
  device.tick(3);
  const Rgb before = device.pixel(1, 0);
  device.tick();
  const Rgb after = device.pixel(1, 0);
  check(device.controller.mode() == "time", "time: the clock mode shown");
  check(before.r == 255 && before.g == 0, "time: just below 2^32 ms");
  check(after.r == 0 && after.g == 1, "time: past 2^32 ms, not back to 0");
}

// A start without the time: the steps are numbered from the start, then jump to those of the epoch when the time
// comes. A jump that looks like more than 2^31 steps back (the epoch's steps go round 2^32 every 1.6 days) is a clock
// jump, not a step from the past: the display leaves its waiting screen. A step a little back still waits.
// Home Assistant gone (Controller::set_api_connected): without a client of the API for ha_grace_ms, its values become
// "unavailable" at one step, those set by hand (the simulator page) stay; a client back within the delay changes
// nothing; Home Assistant back sends its states again.
void test_ha_loss() {
  check(ControllerConfig().ha_grace_ms == 300000, "ha: 5 min by default");
  g_ha_grace_ms = 3300;  // 100 steps, the test shorter
  const uint32_t grace = 100;
  const auto text = [](const Device &d, const char *key) { return d.controller.input_values().text(key); };
  {
    Device d;
    d.tick(kStartSteps);
    d.controller.set_api_connected(true);
    d.controller.set_input("meteo.condition", "sunny");
    d.controller.set_input("meteo.temperature", "21.4");
    d.controller.set_input("meteo.low", "8", InputOrigin::LOCAL);
    d.tick();
    check(d.controller.api_connected() && !d.controller.ha_expired(), "ha: connected");
    d.controller.set_api_connected(false);
    d.tick();
    check(!d.controller.api_connected(), "ha: the client gone, from the next step");
    const uint32_t lost = d.controller.step();
    const uint32_t revision = d.controller.revision();
    d.tick(grace - 1);
    check(text(d, "meteo.condition") == "sunny" && !d.controller.ha_expired() && d.controller.revision() == revision,
          "ha: the values stay during the delay");
    d.tick();
    uint32_t changed = 0;
    check(d.controller.ha_expired() && text(d, "meteo.condition") == "unavailable" &&
              text(d, "meteo.temperature") == "unavailable",
          "ha: after the delay, Home Assistant's values are unavailable");
    check(d.controller.input_values().changed_step("meteo.condition", changed) && changed == lost + grace &&
              d.controller.step() == lost + grace,
          "ha: at one step, the delay's last");
    check(d.controller.revision() != revision, "ha: the page's state changes (revision)");
    check(text(d, "meteo.low") == "8", "ha: a value set by hand stays");
    d.tick(grace);
    check(text(d, "meteo.condition") == "unavailable", "ha: and stay so");

    // Back: nothing changes until Home Assistant sends its states, then a change from "unavailable" (no previous).
    d.controller.set_api_connected(true);
    d.tick();
    check(!d.controller.ha_expired() && text(d, "meteo.condition") == "unavailable",
          "ha: back, the values wait for its states");
    d.controller.set_input("meteo.condition", "sunny");
    d.tick();
    check(text(d, "meteo.condition") == "sunny" && d.controller.input_values().previous("meteo.condition") == nullptr,
          "ha: its states again, a change from unavailable");

    // A value set by hand becomes Home Assistant's when it sends it, and the other way round.
    d.controller.set_input("meteo.low", "9");
    d.controller.set_input("meteo.temperature", "20", InputOrigin::LOCAL);
    d.controller.set_api_connected(false);
    d.tick(grace + 1);
    check(text(d, "meteo.low") == "unavailable" && text(d, "meteo.temperature") == "20",
          "ha: the last origin of a key counts");
  }
  {
    // A client back within the delay: nothing changes, and the delay starts again at the next loss.
    Device d;
    d.tick(kStartSteps);
    d.controller.set_api_connected(true);
    d.controller.set_input("meteo.condition", "rainy");
    d.tick();
    d.controller.set_api_connected(false);
    d.tick(grace - 10);
    d.controller.set_api_connected(true);
    d.tick(2);
    d.controller.set_api_connected(false);
    d.tick(grace);
    check(text(d, "meteo.condition") == "rainy" && !d.controller.ha_expired(),
          "ha: a client back within the delay changes nothing");
    d.tick();
    check(text(d, "meteo.condition") == "unavailable", "ha: the delay counts from the last loss");
  }
  {
    // Never a client (the simulator without Home Assistant): the delay counts from the start, and touches only
    // Home Assistant's values.
    Device d;
    d.controller.set_input("meteo.condition", "cloudy", InputOrigin::LOCAL);
    d.tick(grace + 2);
    check(d.controller.ha_expired() && text(d, "meteo.condition") == "cloudy",
          "ha: without a client from the start, the values set by hand stay");
  }
  {
    // A time jump (clock set, device stalled) shifts the delay as the scenes: it does not end it.
    Device d;
    d.tick(kStartSteps);
    d.controller.set_api_connected(true);
    d.controller.set_input("meteo.condition", "sunny");
    d.tick();
    d.controller.set_api_connected(false);
    d.tick(10);
    d.step += grace * 2;
    d.tick();
    check(text(d, "meteo.condition") == "sunny", "ha: a time jump does not end the delay");
    d.tick(grace - 11);
    check(text(d, "meteo.condition") == "sunny", "ha: the steps run count, not the jump");
    d.tick();
    check(text(d, "meteo.condition") == "unavailable", "ha: then the delay ends");
  }
  {
    // ha_grace 0: never.
    g_ha_grace_ms = 0;
    Device d;
    d.tick(kStartSteps);
    d.controller.set_api_connected(true);
    d.controller.set_input("meteo.condition", "sunny");
    d.tick();
    d.controller.set_api_connected(false);
    d.tick(grace + 2);
    check(text(d, "meteo.condition") == "sunny" && !d.controller.ha_expired(), "ha: a delay of 0 never ends");
    g_ha_grace_ms = 3300;
  }
  {
    // The weather mode: drawn without its values while Home Assistant is gone, then as before when it is back (no
    // transition of its own).
    Device d;
    d.tick(kStartSteps);
    d.controller.call("mode", {{"name", "meteo"}});
    d.controller.set_api_connected(true);
    const char *keys[] = {"meteo.condition", "meteo.temperature", "meteo.low"};
    const char *values[] = {"sunny", "21.4", "8"};
    for (size_t i = 0; i < 3; i++)
      d.controller.set_input(keys[i], values[i]);
    d.tick(2);
    check(d.controller.mode() == "meteo" && d.pixel(0, 0).r == 21, "ha: the weather before");
    const std::vector<uint8_t> before(d.controller.frame().data(),
                                      d.controller.frame().data() + size_t(g_width) * g_height * 3);
    d.controller.set_api_connected(false);
    d.tick(grace + 1);
    check(d.pixel(0, 0).r == 0 && d.pixel(1, 0).r == 0, "ha: the weather without its values");
    d.controller.set_api_connected(true);
    for (size_t i = 0; i < 3; i++)
      d.controller.set_input(keys[i], values[i]);
    d.tick();
    const std::vector<uint8_t> after(d.controller.frame().data(),
                                     d.controller.frame().data() + size_t(g_width) * g_height * 3);
    check(after == before, "ha: the weather back as it was, at once");
  }
  {
    // A mirror ignores it: its values come from Home Assistant (the card) or from the device (the page).
    Device m;
    m.controller.set_mirror_mode();
    m.controller.set_input("meteo.condition", "sunny");
    m.tick(grace + 2);
    check(text(m, "meteo.condition") == "sunny" && !m.controller.ha_expired(), "ha: a mirror ignores it");
  }
  g_ha_grace_ms = ControllerConfig().ha_grace_ms;
}

void test_time_comes_late() {
  for (const uint32_t target : {0x10000000u, 0xAD000000u}) {  // the jump forward, and seemingly back
    Device device;
    Controller &c = device.controller;
    c.set_time(WallClock{});
    device.step = 100;
    device.tick(kSplashSteps + 40);
    DisplayState d;
    check(decode_display_state(c.display_state(), d) && d.state == "waiting", "late time: waiting");
    c.set_time(noon());
    device.step = target;
    device.tick(3);
    check(decode_display_state(c.display_state(), d) && d.state == "main" && c.mode() == "time",
          "late time: the time come, the clock shown, whatever the jump");
    const uint32_t at = d.at;
    device.step -= 100;  // the clock corrected back by 3 s: the steps wait for it
    device.tick(3);
    check(decode_display_state(c.display_state(), d) && d.at == at, "late time: a step a little back, ignored");
  }
}

// The offset from UTC of the time shown is published once the time is there, and again when it changes (summer
// time): a new display state, from the step of the change.
void test_utc_offset() {
  Device device;
  Controller &c = device.controller;
  WallClock clock = noon();
  clock.utc_offset_min = 60;
  c.set_time(clock);
  device.tick(kSplashSteps + 2);
  DisplayState d;
  check(decode_display_state(c.display_state(), d) && d.utc_offset == 60, "utc offset: published");
  const uint32_t at = d.at;
  clock.utc_offset_min = 120;
  c.set_time(clock);
  device.tick();
  check(decode_display_state(c.display_state(), d) && d.utc_offset == 120 && d.at != at,
        "utc offset: a change of summer time, a new display state");
}

// During an update the device publishes nothing: its mirrors show a placeholder, not an OTA screen stuck at 0 %.
void test_ota_not_mirrored() {
  Device device;
  device.tick(kSplashSteps + 2);
  Controller &c = device.controller;
  check(c.mirrorable(), "ota: mirrorable before");
  c.on_ota_start();
  device.tick(2);
  check(c.state() == State::OTA && !c.mirrorable(), "ota: not mirrorable while it runs");
  c.on_ota_end(false);
  c.on_ota_resume();
  device.tick(2);
  check(c.state() != State::OTA && c.mirrorable(), "ota: mirrorable again after a failed update");
}

// A notification longer than Home Assistant keeps a state is cut to 255 bytes, never inside a UTF-8 character.
void test_long_notification() {
  Device device;
  device.tick(kSplashSteps + 2);
  Controller &c = device.controller;
  std::string text(254, 'a');
  text += "\xc3\xa9tait";  // a 2-byte character on bytes 254 and 255: dropped whole
  c.call("notify", {{"content", text}, {"type", "0"}});
  device.tick(2);
  check(c.notification_text().size() == 254 && c.notification_text() == std::string(254, 'a'),
        "notification: cut before the character that crosses 255 bytes");
  const std::string fits(255, 'b');
  c.call("notify", {{"content", fits}});
  check(c.pending_notifications() <= 1, "notification: queued");
}

void test_power() {
  const auto near = [](float a, float b) { return std::fabs(a - b) < 0.05f; };
  check(power_of(0xffffff, 0, 1, 0) == 0, "power: no full_white_watts, no estimate");
  check(near(power_of(0xffffff, 100, 1, 0), 100), "power: full white, full_white_watts");
  check(near(power_of(0x808080, 100, 1, 0), 100 * 128 / 255.0f), "power: grey, linear without a gamma");
  check(near(power_of(0x808080, 100, 2, 0), 100 * (128 / 255.0f) * (128 / 255.0f)), "power: grey, after the gamma");
  check(near(power_of(0xff0000, 90, 1.8f, 0), 30), "power: one channel of three");
  check(near(power_of(0xffffff, 158, 1.8f, 59), 59), "power: capped at max_watts");
  check(near(power_of(0x202020, 158, 1.8f, 59), 158 * std::pow(32 / 255.0f, 1.8f)), "power: under the cap, untouched");
}

// A device (or a mirror) of the test project with capabilities enabled, and its two effects that use them: "tilt"
// (motion required, light optional, both drawn: live) and "glow" (the SD card optional, not drawn: mirrored).
struct CapabilityDevice {
  Registry registry;
  std::unique_ptr<Controller> controller;
  uint32_t step{kStart};

  explicit CapabilityDevice(CapabilityMask enabled, bool mirror = false, const std::string &auto_brightness = "",
                            uint32_t absent_off_ms = 0,
                            const std::function<void(ControllerConfig &)> &tweak = nullptr) {
    register_all(registry);
    light_extension_register(registry);  // the extensions of the capabilities with a rule (extension.h)
    motion_extension_register(registry);
    presence_extension_register(registry);
    speaker_extension_register(registry);
    ControllerConfig config = make_config();
    config.capabilities = enabled;
    if (!auto_brightness.empty())
      config.extension_params["light"]["curve"] = auto_brightness;
    if (absent_off_ms > 0)
      config.extension_params["presence"]["absent_off_ms"] = std::to_string(absent_off_ms);
    if (tweak)
      tweak(config);
    controller.reset(new Controller(config, registry));
    configure(*controller);
    controller->add_effect("tilt", "tilt", {});
    controller->add_effect("glow", "glow", {});
    controller->add_effect("roll", "roll", {});
    controller->set_time(noon());
    controller->setup();
    if (mirror)
      controller->set_mirror_mode();
  }
  void tick(uint32_t steps = 1) {
    for (uint32_t i = 0; i < steps; i++)
      controller->tick(++step);
  }
  DisplayState state() const {
    DisplayState d;
    decode_display_state(controller->display_state(), d);
    return d;
  }
  Rgb pixel(int x, int y) const {
    const uint8_t *p = controller->frame().data() + (size_t(y) * g_width + x) * 3;
    return Rgb(p[0], p[1], p[2]);
  }
};

// Automatic brightness (auto_brightness.h): the setting's text; the curve, on a logarithmic scale of lux; the follower
// (smoothing, hysteresis, the curve's ends reached, the floor, no wavering on a noisy sensor); in the controller,
// Home Assistant's percentage as the ceiling, the limit gone with the light capability, published to the mirrors.
void test_auto_brightness() {
  AutoBrightness a;
  check(parse_auto_brightness("0:10,100:60,1000:100;10000;5;3", a) && a.count == 3 && a.lux[1] == 100 &&
            a.percent[2] == 100 && a.smoothing_ms == 10000 && a.hysteresis == 5 && a.floor == 3,
        "auto brightness: parsed");
  AutoBrightness kept = a;
  check(!parse_auto_brightness("", kept) && !parse_auto_brightness("10:5,5:20;0;0;0", kept) &&
            !parse_auto_brightness("0:120;0;0;0", kept) && !parse_auto_brightness("0:10;0;0", kept) &&
            !parse_auto_brightness("0:10;0;0;0;", kept) && kept.count == 3 && kept.lux[1] == 100,
        "auto brightness: malformed texts refused, nothing set");
  const float ten = auto_brightness_curve(a, 10);  // log10(11) / log10(101) of the way from 10 to 60
  check(auto_brightness_curve(a, 0) == 10 && auto_brightness_curve(a, 100) == 60 &&
            auto_brightness_curve(a, 5000) == 100 &&
            std::fabs(ten - (10 + 50 * std::log10(11.0f) / std::log10(101.0f))) < 0.01f,
        "auto brightness: the curve, logarithmic in lux");

  AutoBrightness fast = a;
  fast.smoothing_ms = 0;
  AutoBrightnessFollower f;
  check(f.limit() == 100 && f.step(fast, 100, kStepMs) == 60, "auto brightness: the first value taken at once");
  check(f.step(fast, 110, kStepMs) == 60, "auto brightness: less than the hysteresis, unchanged");
  check(f.step(fast, 300, kStepMs) > 70, "auto brightness: more, followed");
  f.step(fast, 0.5f, kStepMs);  // 14.4 %: within the hysteresis of 10 %
  const float low = f.limit();
  check(low > 10 && low - 10 < 5 && f.step(fast, 0, kStepMs) == 10, "auto brightness: the curve's end reached");
  int moves = 0;
  float last = f.step(fast, 100, kStepMs);
  for (int i = 0; i < 300; i++) {  // a sensor wavering by 20 %
    const float now = f.step(fast, i % 2 ? 90 : 110, kStepMs);
    moves += now != last;
    last = now;
  }
  check(moves == 0, "auto brightness: no wavering on a noisy sensor");
  AutoBrightness floored = fast;
  floored.floor = 30;
  AutoBrightnessFollower g;
  check(g.step(floored, 0, kStepMs) == 30, "auto brightness: never below the floor");
  AutoBrightnessFollower slow;
  slow.step(a, 0, kStepMs);
  slow.step(a, 1000, kStepMs);
  check(slow.limit() < 15, "auto brightness: smoothed, a sudden light not followed at once");
  for (int i = 0; i < 2000; i++)
    slow.step(a, 1000, kStepMs);
  check(slow.limit() == 100, "auto brightness: then reached, the curve's end at last");
  g.reset();
  check(g.limit() == 100, "auto brightness: reset, no limit");

  // In the controller: max_brightness 255, so a percentage p gives round(2.55 p)
  const CapabilityMask light = capability_bit(Capability::LIGHT);
  CapabilityDevice device(light, false, "0:10,100:60,1000:100;0;5;0");
  Controller &c = *device.controller;
  device.tick(kStartSteps);
  check(c.brightness() == 255, "auto brightness: no light yet, Home Assistant's percentage");
  Sensed sensed;
  sensed.lux = 100;
  c.set_sensed(sensed);
  c.set_capability_present(Capability::LIGHT, true);
  device.tick();
  check(c.brightness() == 153 && device.state().brightness == 153 && c.brightness_percent() == 100,
        "auto brightness: the curve's 60 %, published; Home Assistant's number unchanged");
  c.set_brightness_percent(40);
  check(c.brightness() == 102, "auto brightness: Home Assistant's 40 % is the ceiling");
  c.set_brightness_percent(100);
  sensed.lux = 0;
  c.set_sensed(sensed);
  device.tick();
  check(c.brightness() == 26, "auto brightness: dark, 10 %");
  c.set_capability_present(Capability::LIGHT, false);
  device.tick();
  check(c.brightness() == 255, "auto brightness: the sensor gone, Home Assistant's percentage again");
  CapabilityDevice plain(light);
  plain.tick(kStartSteps);
  plain.controller->set_sensed(sensed);
  plain.controller->set_capability_present(Capability::LIGHT, true);
  plain.tick();
  check(plain.controller->brightness() == 255, "auto brightness: none without a curve");
}

// The core's events (types.h, Event): a notification shown and its type, a mode entered; the speaker capability's rule
// (the types that sound, the quiet hours, the capability present); none in a mirror.
void test_events_and_sound() {
  const CapabilityMask sound = capability_bit(Capability::SPEAKER);
  CapabilityDevice device(sound, false, "", 0, [](ControllerConfig &config) {
    config.extension_params["speaker"] = {{"notifications", "5"},  // info, alert
                                          {"quiet_from_min", std::to_string(22 * 60)},  // 22:00 to 07:00
                                          {"quiet_to_min", std::to_string(7 * 60)}};
  });
  Controller &c = *device.controller;
  std::vector<Event> events;
  c.add_event_listener([&](const Event &event) { events.push_back(event); });
  device.tick(kStartSteps);
  auto count = [&](EventKind kind) {
    int n = 0;
    for (const Event &e : events)
      n += e.kind == kind;
    return n;
  };
  auto notify = [&](int type) {
    events.clear();
    c.call("notify_timed", {{"type", std::to_string(type)}, {"content", "HI"}, {"timeout", "1"}});
    device.tick(60);  // shown, and gone after its second
  };
  notify(2);
  check(count(EventKind::NOTIFICATION) == 1 && events[0].name == "alert" && events[0].value == 2 &&
            count(EventKind::SOUND) == 0,
        "events: a notification and its type; no sound without the capability present");
  c.set_capability_present(Capability::SPEAKER, true);
  device.tick();
  notify(2);
  check(count(EventKind::SOUND) == 1 && events.back().kind == EventKind::SOUND && events.back().name == "alert",
        "events: the alert sounds, the capability present");
  notify(1);
  check(count(EventKind::NOTIFICATION) == 1 && count(EventKind::SOUND) == 0, "events: a warning does not, not listed");
  WallClock night = noon();
  night.hour = 23;
  c.set_time(night);
  const auto *speaker = static_cast<const SpeakerExtension *>(c.extension("speaker"));
  check(speaker->quiet_hours(night), "events: 23:00 within the quiet hours across midnight");
  notify(0);
  check(count(EventKind::NOTIFICATION) == 1 && count(EventKind::SOUND) == 0, "events: no sound in the quiet hours");
  night.hour = 7;
  night.minute = 0;
  c.set_time(night);
  check(!speaker->quiet_hours(night), "events: 07:00, the quiet hours over");
  notify(0);
  check(count(EventKind::SOUND) == 1 && events.back().name == "info", "events: info sounds again");
  c.set_time(noon());

  events.clear();
  c.call("mode", {{"name", "effects"}});
  device.tick();
  check(count(EventKind::MODE) == 1 && events[0].name == "effects" && events[0].step == device.step,
        "events: a mode entered, at its step");

  CapabilityDevice mirror(sound, true);
  std::vector<Event> mirrored;
  mirror.controller->add_event_listener([&](const Event &event) { mirrored.push_back(event); });
  c.call("notify_timed", {{"type", "2"}, {"content", "HI"}, {"timeout", "1"}});
  for (int i = 0; i < 40; i++) {
    device.tick();
    mirror.controller->set_time(noon());
    mirror.controller->mirror(c.display_state(), c.notification_text());
    mirror.controller->tick(device.step);
  }
  check(mirrored.empty(), "events: none in a mirror");
}

// The motion capability's taps (Sensed::taps, a counter): a change is a tap, a TAP event, and with on_tap:
// next_effect the next effect in the effects mode, unless the effect uses the motion capability (it takes the taps);
// the counter's first value, when the capability comes, is none.
// A setup result that acts on the values (Extension::correct): motion's rotation, applied to what the platform gives
// before the effects see it; the raw values and the strongest jolt of each step kept for its assistant (StepContext),
// which shows them as live values.
// The assistants' states and values, which the web channel asks for at every step, read from the store once, then
// again only once they can have changed (applied, reset): the device's store reads its NVS (PLAN-CAPABILITIES H24).
// The core's entities (core_entities.h), as the device's binding and the simulator hand Home Assistant's commands to
// them: brightness and power to the platform's hooks, the notification sent with its text and type, a button calling
// its service, the text sensor of each published state.
// A mode shown item by item, as simple as can be: three items of 1 s each from the epoch, or from the item chosen.
class ItemsMode : public Mode {
 public:
  const char *type() const override { return "items"; }
  void render(Canvas &canvas, const ModeContext &ctx) override {
    canvas.clear(Rgb(uint8_t(10 + shown_item(ctx.now_ms, ctx.inputs, ctx.choice ? *ctx.choice : ItemChoice())), 0, 0));
  }
  std::vector<std::string> item_names() const override { return {"a", "b", "c"}; }
  int shown_item(uint64_t now_ms, const Inputs &, const ItemChoice &choice) override {
    const uint64_t since = uint64_t(choice.since_step) * kStepMs;
    if (choice.item >= 0 && now_ms >= since)
      return choice.rotate ? int((uint64_t(choice.item) + (now_ms - since) / 1000) % 3) : choice.item;
    return int((now_ms / 1000) % 3);
  }
  int step_item(int from, int step, const Inputs &) override { return ((from + step) % 3 + 3) % 3; }
};

std::unique_ptr<Mode> make_items_mode(const Params &, Registry &) { return std::unique_ptr<Mode>(new ItemsMode()); }

// The core's items (decision 5 of the tiles mode): the item service, next, previous, the rotation; the item sensor;
// a mirror following the same items at every step.
void test_items() {
  Registry registry, mirror_registry;
  for (Registry *r : {&registry, &mirror_registry}) {
    register_all(*r);
    r->modes().add("items", make_items_mode);
  }
  const ControllerConfig config = make_config();
  Controller c(config, registry), m(config, mirror_registry);
  for (Controller *each : {&c, &m}) {
    configure(*each);
    each->add_mode("list", "items", {});
    each->set_time(noon());
  }
  std::string item = "?", rotation = "?";
  c.set_state_listener([&](const char *key, const std::string &value) {
    if (std::string(key) == "item")
      item = value;
    if (std::string(key) == "item_rotation")
      rotation = value;
  });
  c.setup();
  m.setup();
  m.set_mirror_mode();
  uint32_t step = kStart;
  int differences = 0;
  auto run = [&](uint32_t steps) {
    for (uint32_t i = 0; i < steps; i++) {
      c.tick(++step);
      m.set_time(noon());
      m.mirror(c.display_state(), c.notification_text());
      m.tick(step);
      if (frame_hash(m.frame()) != frame_hash(c.frame()))
        differences++;
    }
  };
  run(kStartSteps);
  check(item.empty(), "items: none in a mode without items");
  check(rotation == "true", "items: the rotation switch's state published from the start");
  differences = 0;
  check(c.call("item", {{"name", "b"}}) && c.mode() == "list", "items: the item service enters its mode");
  run(2);
  check(item == "b", "items: the item sensor says the item chosen");
  run(1000 / kStepMs + 2);
  check(item == "c", "items: then the rotation from it");
  check(c.call("item_rotation", {{"on", "false"}}) && rotation == "false", "items: the rotation switched off");
  run(3000 / kStepMs);
  check(item == "c", "items: the item shown stays");
  check(c.call("item_next", {}), "items: next");
  run(2);
  check(item == "a", "items: the next one, wrapping");
  check(c.call("item_prev", {}), "items: previous");
  run(3000 / kStepMs);
  check(item == "c", "items: the previous one, and it stays");
  check(c.call("item_rotation", {{"on", "true"}}) && rotation == "true", "items: the rotation on again");
  run(1000 / kStepMs + 2);
  check(item == "a", "items: the rotation from the item shown");
  check(!c.call("item", {{"name", "nothing"}}), "items: an unknown name refused");
  // Entering the mode with the rotation off: its item shown then stays
  c.call("item_rotation", {{"on", "false"}});
  c.call("mode", {{"name", "time"}});
  run(5);
  check(item.empty(), "items: none in the clock");
  c.call("mode", {{"name", "list"}});
  run(2);
  const std::string entered = item;
  run(3000 / kStepMs);
  check(!entered.empty() && item == entered, "items: a mode entered with the rotation off keeps its first item");
  check(differences == 0, "items: the mirror draws the same items (" + std::to_string(differences) + " steps differ)");
}

void test_core_entities() {
  Device device;
  device.tick(200);  // past the splash
  Controller &c = device.controller;
  float brightness = -1;
  int display = -1;
  zilloscope::CoreEntities core(c, {[&](float percent) { brightness = percent; }, [&](bool on) { display = on; }});
  check(core.control("brightness_number", "42.5") && brightness == 42.5f && core.control("display_switch", "false") &&
            display == 0,
        "core entities: brightness and power to the platform");
  check(!core.control("notification_button", "press"), "core entities: no notification without its text");
  check(core.control("notification_text", "hello") && core.control("notification_type", "alert") &&
            std::string(core.notification_type()) == "alert" && core.control("notification_button", "press") &&
            c.pending_notifications() >= 1,
        "core entities: the notification sent with its text and type");
  const std::string mode = c.mode();
  check(core.control("mode_next_button", "press") && c.mode() != mode, "core entities: a button calls its service");
  check(!core.control("unknown", "x"), "core entities: none of them");
  check(core.control("item_rotation_switch", "false"), "core entities: the item rotation switch calls its service");
  check(std::string(zilloscope::CoreEntities::sensor_of("item")) == "item_sensor" &&
            std::string(zilloscope::CoreEntities::sensor_of("item_rotation")) == "item_rotation_switch",
        "core entities: the item sensor and the rotation switch show what the controller publishes");
  check(std::string(zilloscope::CoreEntities::sensor_of("display")) == "display_state_sensor" &&
            zilloscope::CoreEntities::sensor_of("brightness") == nullptr,
        "core entities: the text sensor of a published state");
}

void test_setup_cache() {
  // Wraps the memory store (the core is built without RTTI: no class of it is derived from here).
  struct CountingStore : zilloscope::SettingsStore {
    MemorySettingsStore inner;
    int loads = 0;
    bool load(const std::string &extension, const std::string &key, uint32_t version, std::string &value) override {
      loads++;
      return inner.load(extension, key, version, value);
    }
    bool save(const std::string &extension, const std::string &key, uint32_t version,
              const std::string &value) override {
      return inner.save(extension, key, version, value);
    }
    bool erase(const std::string &extension, const std::string &key) override { return inner.erase(extension, key); }
  } store;
  const CapabilityMask motion = capability_bit(Capability::MOTION);
  CapabilityDevice device(motion);
  Controller &c = *device.controller;
  c.set_settings_store(&store);
  device.tick(kStartSteps);
  store.loads = 0;
  for (int i = 0; i < 30; i++) {
    c.setup_state("motion");
    c.setup_values("motion");
    device.tick();
  }
  const int first = store.loads;
  check(first > 0 && first <= 6, "setup cache: 30 steps, " + std::to_string(first) + " reads");
  c.setup_values("motion");
  check(store.loads == first, "setup cache: no read once known");
  store.save("motion", "setup.rotation", 1, "0,-1,0,1,0,0,0,0,1");
  store.save("motion", "setup.tap_threshold", 1, "0.3");
  check(c.setup_state("motion") == "not set", "setup cache: a store changed behind it is not seen");
  check(c.setup_reset("motion") && c.setup_state("motion") == "not set" && store.loads > first,
        "setup cache: read again after a reset");
}

void test_corrected() {
  const CapabilityMask motion = capability_bit(Capability::MOTION);
  MemorySettingsStore store;
  CapabilityDevice device(motion, false, "", 0, nullptr);
  Controller &c = *device.controller;
  c.set_settings_store(&store);
  // A board turned a quarter: the display's up reads along the IMU's x
  c.extension("motion")->setup()->use({{"rotation", "0,-1,0,1,0,0,0,0,1"}});
  Sensed sensed;
  sensed.acceleration[0] = 1;
  c.set_sensed(sensed);
  c.set_capability_present(Capability::MOTION, true);
  device.tick(kStartSteps);
  check(c.sensed().acceleration[0] == 0 && c.sensed().acceleration[1] == 1,
        "corrected: the effects get (0, 1, 0), not the IMU's (1, 0, 0)");
  check(c.setup_begin("motion"), "corrected: motion's assistant begun");
  c.raw_peak("motion.jolt", 0.03f);
  c.raw_peak("motion.jolt", 0.07f);
  c.raw_peak("motion.jolt", 0.05f);
  device.tick();
  check(c.setup_live().at("x") == "1.00" && c.setup_live().at("y") == "0.00",
        "corrected: the assistant measures the raw values");
  device.tick(MotionProcedure::kUprightSteps);
  check(c.setup_next(), "corrected: upright and still");
  sensed.acceleration[0] = 0.98f;  // tilted about 11 degrees
  sensed.acceleration[1] = -0.2f;
  c.set_sensed(sensed);
  device.tick(MotionProcedure::kTiltedSteps + 1);
  check(c.setup_next(), "corrected: tilted");
  device.tick(MotionProcedure::kSetDownSteps + 1);
  check(c.setup_next(), "corrected: set down");
  device.tick();
  check(c.setup_live().at("noise") == "0.07", "corrected: the strongest jolt of a step, the noise at rest (" +
                                                  c.setup_live().at("noise") + ")");
  c.setup_cancel();
}

void test_taps() {
  const CapabilityMask motion = capability_bit(Capability::MOTION);
  CapabilityDevice device(motion, false, "", 0,
                          [](ControllerConfig &config) { config.extension_params["motion"]["on_tap"] = "next_effect"; });
  Controller &c = *device.controller;
  int taps = 0;
  c.add_event_listener([&](const Event &event) { taps += event.kind == EventKind::TAP; });
  device.tick(kStartSteps);
  c.call("mode", {{"name", "effects"}});
  c.call("start_effect", {{"name", "tilt"}});
  device.tick(3);
  Sensed sensed;
  sensed.taps = 6;  // counted before: not a tap here
  c.set_sensed(sensed);
  c.set_capability_present(Capability::MOTION, true);
  device.tick(3);
  check(taps == 0, "taps: the counter's first value is none");
  sensed.taps = 7;
  c.set_sensed(sensed);
  device.tick();
  check(taps == 1 && c.effect() == "tilt", "taps: an effect that uses motion keeps them");
  c.call("start_effect", {{"name", "glow"}});
  device.tick(3);
  const std::string first = c.effect();
  sensed.taps = 8;
  c.set_sensed(sensed);
  device.tick();
  check(taps == 2 && c.effect() != first, "taps: a tap, the next effect");
  const std::string second = c.effect();
  device.tick(10);
  check(taps == 2 && c.effect() == second, "taps: once per tap");
  c.call("mode", {{"name", "time"}});
  device.tick();
  sensed.taps = 9;
  c.set_sensed(sensed);
  device.tick();
  check(taps == 3 && c.mode() == "time", "taps: outside the effects mode, the event only");
  c.set_capability_present(Capability::MOTION, false);
  device.tick();
  sensed.taps = 10;
  c.set_sensed(sensed);
  device.tick();
  check(taps == 3, "taps: none without the capability");

  CapabilityDevice plain(motion);
  int plain_taps = 0;
  plain.controller->add_event_listener([&](const Event &event) { plain_taps += event.kind == EventKind::TAP; });
  plain.tick(kStartSteps);
  plain.controller->call("mode", {{"name", "effects"}});
  plain.controller->call("start_effect", {{"name", "tilt"}});
  plain.tick();
  plain.controller->set_sensed(sensed);
  plain.controller->set_capability_present(Capability::MOTION, true);
  plain.tick();
  sensed.taps = 11;
  plain.controller->set_sensed(sensed);
  plain.tick();
  check(plain_taps == 1 && plain.controller->effect() == "tilt", "taps: without on_tap, the event, same effect");
}

// The presence capability's rule (its extension's setting absent_off_ms): dark after that long without anyone,
// published (brightness 0) and followed by a mirror; lit again when someone comes back; a switch off by hand kept when
// someone comes back; a switch on by hand during the darkness, which counts the absence again; the sensor gone, lit.
// The presence capability's setup assistant (presence_setup.h) through the controller: the sensor checked live (left,
// came back) without the rule darkening anything while it runs, the delay it keeps applied by the rule in the place of
// the YAML's, then the YAML's again after a reset.
void test_presence_setup() {
  const CapabilityMask presence = capability_bit(Capability::PRESENCE);
  CapabilityDevice device(presence, false, "", 10 * 1000);  // the YAML: 10 s
  Controller &c = *device.controller;
  MemorySettingsStore store;
  c.set_settings_store(&store);
  device.tick(kStartSteps);
  Sensed sensed;
  sensed.presence = true;
  c.set_sensed(sensed);
  c.set_capability_present(Capability::PRESENCE, true);
  device.tick(3);
  check(c.setup_begin("presence"), "presence setup: begun");
  device.tick();
  check(c.setup_live().at("sensor") == "someone there" && c.setup_live().at("after") == "10 s" &&
            c.setup_live().at("minutes") == "0.166667",
        "presence setup: the sensor live, the YAML's delay (" + c.setup_live().at("minutes") + ")");
  sensed.presence = false;
  c.set_sensed(sensed);
  device.tick(20 * 1000 / kStepMs);  // twice the YAML's delay: still lit, the user walked out
  check(!c.rule_off() && c.setup_live().at("check") == "seen leaving: come back",
        "presence setup: nothing dark while it runs");
  sensed.presence = true;
  c.set_sensed(sensed);
  device.tick();
  check(c.setup_live().at("check") == "seen leaving and coming back", "presence setup: back");
  c.setup_command("minutes", "1");
  check(c.setup_next() && c.setup_state("presence").rfind("set", 0) == 0, "presence setup: applied, 1 min kept");
  sensed.presence = false;
  c.set_sensed(sensed);
  device.tick(30 * 1000 / kStepMs);
  check(!c.rule_off(), "presence setup: not dark after the YAML's 10 s");
  device.tick(31 * 1000 / kStepMs);
  check(c.rule_off(), "presence setup: dark after the minute kept");
  check(c.setup_reset("presence"), "presence setup: reset");
  sensed.presence = true;
  c.set_sensed(sensed);
  device.tick();
  sensed.presence = false;
  c.set_sensed(sensed);
  device.tick(11 * 1000 / kStepMs);
  check(c.rule_off(), "presence setup: the YAML's 10 s again");
}

void test_presence_rule() {
  const CapabilityMask presence = capability_bit(Capability::PRESENCE);
  const uint32_t after = 10 * 1000;  // 10 s
  const uint32_t steps = after / kStepMs + 1;
  CapabilityDevice device(presence, false, "", after);
  Controller &c = *device.controller;
  device.tick(kStartSteps);
  Sensed sensed;
  sensed.presence = true;
  c.set_sensed(sensed);
  c.set_capability_present(Capability::PRESENCE, true);
  device.tick(steps * 2);
  check(c.brightness() == 255 && !c.rule_off(), "presence: someone there, lit");
  sensed.presence = false;
  c.set_sensed(sensed);
  device.tick(steps - 2);
  check(c.brightness() == 255, "presence: lit until the delay");
  device.tick(2);
  check(c.rule_off() && c.brightness() == 0 && c.display_on() && device.state().brightness == 0,
        "presence: dark after the delay, the switch still on, published");
  CapabilityDevice mirror(presence, true);
  mirror.controller->mirror(c.display_state(), c.notification_text());
  mirror.controller->tick(device.step);
  check(mirror.controller->brightness() == 0, "presence: the mirror dark too");
  sensed.presence = true;
  c.set_sensed(sensed);
  device.tick();
  check(!c.rule_off() && c.brightness() == 255, "presence: someone back, lit at once");

  // Switched off by hand, then nobody, then someone: off still
  c.set_display_on(false);
  sensed.presence = false;
  c.set_sensed(sensed);
  device.tick(steps + 5);
  check(!c.rule_off() && c.brightness() == 0, "presence: switched off by hand, not the rule's darkness");
  sensed.presence = true;
  c.set_sensed(sensed);
  device.tick();
  check(c.brightness() == 0 && !c.display_on(), "presence: someone back does not switch on what the hand switched off");

  // Dark by the rule, switched on by hand: lit, and the absence counted again from there
  c.set_display_on(true);
  sensed.presence = false;
  c.set_sensed(sensed);
  device.tick(steps + 1);
  check(c.rule_off(), "presence: dark again");
  c.set_display_on(true);
  check(!c.rule_off() && c.brightness() == 255, "presence: switched on by hand, lit");
  device.tick(steps - 2);
  check(c.brightness() == 255, "presence: the absence counted from the switch");
  device.tick(2);
  check(c.rule_off(), "presence: and dark after the delay again");
  c.set_capability_present(Capability::PRESENCE, false);
  device.tick();
  check(!c.rule_off() && c.brightness() == 255, "presence: the sensor gone, lit");

  CapabilityDevice plain(presence);
  plain.tick(kStartSteps);
  plain.controller->set_sensed(sensed);
  plain.controller->set_capability_present(Capability::PRESENCE, true);
  plain.tick(steps * 3);
  check(plain.controller->brightness() == 255, "presence: no rule, never dark");
}

// Capabilities (capabilities.h, effect.h): presence taken at a step and published, the running effect restarted when
// one it uses comes or goes, the unavailable screen while a required one is missing, live effects not mirrored.
void test_capabilities() {
  const CapabilityMask motion = capability_bit(Capability::MOTION), light = capability_bit(Capability::LIGHT),
                       sd = capability_bit(Capability::SD);
  CapabilityDevice device(motion | light | sd);
  Controller &c = *device.controller;
  device.tick(kStartSteps);
  c.call("mode", {{"name", "effects"}});
  c.call("start_effect", {{"name", "tilt"}});
  device.tick(3);
  check(c.effect() == "tilt" && c.capabilities_enabled() == (motion | light | sd) && c.capabilities_present() == 0 &&
            device.state().capabilities == 0,
        "capabilities: enabled, none present yet");

  // Motion missing: the core's unavailable screen, black around amber text, drawn from the step's time (mirrored).
  int lit = 0, amber = 0;
  for (int y = 0; y < g_height; y++)
    for (int x = 0; x < g_width; x++) {
      const Rgb p = device.pixel(x, y);
      if (p.r || p.g || p.b) {
        lit++;
        amber += p.r > 0 && p.b == 0 && p.g <= p.r;
      }
    }
  check(lit > 20 && amber == lit && device.pixel(0, 0).r == 0, "capabilities: the unavailable screen, " +
                                                                    std::to_string(lit) + " lit pixels");
  check(c.mirrorable(), "capabilities: the unavailable screen is mirrored");

  // Motion comes: taken at the next step, which restarts the effect there; its values drawn, so not mirrored.
  c.set_capability_present(Capability::MOTION, true);
  check(c.capabilities_present() == 0, "capabilities: presence waits for the next step");
  device.tick();
  DisplayState d = device.state();
  check(c.capabilities_present() == motion && d.capabilities == motion && d.effect_since == device.step &&
            d.at == device.step,
        "capabilities: motion present from this step, the effect restarted at it");
  check(device.pixel(0, 0).r == 128 && device.pixel(0, 0).g == 0 && !c.mirrorable(),
        "capabilities: the effect draws, at rest, without light; live: not mirrored");

  // Values: rounded, taken at the start of the next step.
  Sensed sensed;
  sensed.acceleration[0] = 0.5f + 1e-4f;  // under 1/256 g: rounded away
  sensed.lux = 40.3f;
  c.set_sensed(sensed);
  device.tick();
  check(c.sensed().acceleration[0] == 0.5f && c.sensed().lux == 40 && device.pixel(0, 0).r == 178 &&
            device.pixel(0, 0).g == 0,
        "capabilities: values rounded, light not drawn while absent");

  // An optional one restarts the effect too; one it does not use, or one not enabled, does not.
  const uint32_t since = device.state().effect_since;
  c.set_capability_present(Capability::SD, true);
  c.set_capability_present(Capability::SPEAKER, true);  // not enabled: never present
  device.tick();
  check(c.capabilities_present() == (motion | sd) && device.state().effect_since == since,
        "capabilities: a capability the effect does not use leaves it running; one not enabled stays absent");
  c.set_capability_present(Capability::LIGHT, true);
  device.tick();
  check(device.state().effect_since == device.step && device.pixel(0, 0).g == 40,
        "capabilities: an optional capability restarts the effect, which then draws it");

  // Motion goes: the unavailable screen again, mirrored again.
  c.set_capability_present(Capability::MOTION, false);
  device.tick();
  check(device.state().effect_since == device.step && device.pixel(0, 0).r == 0 && c.mirrorable(),
        "capabilities: a required one gone, the unavailable screen from this step");

  // A mirror (and a late one) follow the presence: "glow" draws dots that stay, of a colour that depends on the SD
  // card, so a mirror must restart and replay it exactly when the device did.
  CapabilityDevice source(sd);
  CapabilityDevice mirror(sd, true), late(sd, true);
  source.tick(kStartSteps);
  source.controller->call("mode", {{"name", "effects"}});
  source.controller->call("start_effect", {{"name", "glow"}});
  int compared = 0, differences = 0, late_differences = 0;
  auto run = [&](uint32_t steps, bool with_late) {
    for (uint32_t i = 0; i < steps; i++) {
      source.tick();
      for (CapabilityDevice *m : {&mirror, &late}) {
        if (m == &late && !with_late)
          continue;
        m->controller->set_time(noon());
        m->controller->mirror(source.controller->display_state(), source.controller->notification_text());
        m->controller->tick(source.step);
      }
      compared++;
      differences += frame_hash(mirror.controller->frame()) != frame_hash(source.controller->frame());
      if (with_late)
        late_differences += frame_hash(late.controller->frame()) != frame_hash(source.controller->frame());
    }
  };
  run(40, false);
  source.controller->set_capability_present(Capability::SD, true);
  run(30, false);
  run(30, true);  // joins after the card came: replays the effect from its restart
  source.controller->set_capability_present(Capability::SD, false);
  run(40, true);
  check(compared == 140 && differences == 0 && late_differences == 0 &&
            mirror.controller->capabilities_present() == 0 && mirror.controller->frame_known(),
        "capabilities: mirrors follow the presence, the same frames (" + std::to_string(differences) + ", " +
            std::to_string(late_differences) + " different)");
  // The live effect on a mirror: a placeholder while motion is present.
  source.controller->set_capability_present(Capability::MOTION, true);  // not enabled on this display
  run(2, false);
  check(mirror.controller->frame_known(), "capabilities: a capability the display does not enable changes nothing");
}

// A live effect followed by mirrors (zilloscope/live_state.h): without a snapshot, a placeholder; from a snapshot the
// device took (later than the mirror's step, or earlier: the mirror goes back to it) and the values of each step, the
// device's very frames; values that do not come hold the mirror, then a placeholder until the next snapshot.
// Extensions (extension.h): each capability's component registers its implementation under the capability's name;
// the controller creates those of the enabled capabilities whose implementation is registered, in the order of their
// names, and finds them by name.
// A setup assistant of two steps (setup.h): "hold still" until three steps have passed, then a slider; its result,
// the slider's value, is what the extension uses.
class CalibrationProcedure : public SetupProcedure {
 public:
  CalibrationProcedure() {
    info_.title = "CALIB";
    info_.version = 3;
    info_.results = {"gain"};
    SetupStepInfo hold;
    hold.instruction = "HOLD STILL";
    hold.values.push_back({"steps", "Steps", ""});
    SetupStepInfo gain;
    gain.instruction = "SET THE GAIN";
    SetupControl slider;
    slider.kind = SetupControl::Kind::SLIDER;
    slider.key = "gain";
    slider.label = "Gain";
    slider.max = 10;
    gain.controls.push_back(slider);
    info_.steps = {hold, gain};
  }
  const SetupInfo &info() const override { return info_; }
  void begin(const StepContext &) override {
    still_ = 0;
    gain_ = "5";
  }
  void on_step(size_t index, const StepContext &, SetupValues &live) override {
    if (index == 0)
      live["steps"] = std::to_string(++still_);
  }
  void on_command(size_t index, const std::string &key, const std::string &value) override {
    if (index == 1 && key == "gain")
      gain_ = value;
    commands++;
  }
  bool ready(size_t index) const override { return index != 0 || still_ >= 3; }
  SetupValues result() const override { return {{"gain", gain_}}; }
  void use(const SetupValues &kept) override {
    const auto found = kept.find("gain");
    used = found != kept.end() ? found->second : "yaml";
    uses++;
  }
  std::string used = "none";
  int uses = 0;
  int commands = 0;

 private:
  SetupInfo info_;
  int still_ = 0;
  std::string gain_;
};

class CalibrationExtension : public Extension {
 public:
  CalibrationExtension() : Extension("calib") {}
  SetupProcedure *setup() override { return &procedure; }
  CalibrationProcedure procedure;
};

void test_setup() {
  auto make = [](Registry &registry) {
    register_all(registry);
    registry.extensions().add("calib", [](const Params &, Registry &) -> std::unique_ptr<Extension> {
      return std::unique_ptr<Extension>(new CalibrationExtension());
    });
  };
  Registry registry, mirror_registry;
  make(registry);
  make(mirror_registry);
  MemorySettingsStore store;
  auto start = [&](Controller &c, bool kept) {
    configure(c);
    c.add_extension("calib");
    if (kept)
      c.set_settings_store(&store);
    c.set_time(noon());
    c.setup();
  };
  Controller device(make_config(), registry);
  start(device, true);
  Controller mirror(make_config(), mirror_registry);
  start(mirror, false);
  mirror.set_mirror_mode();
  auto *calib = static_cast<CalibrationExtension *>(device.extension("calib"));
  CalibrationProcedure &procedure = calib->procedure;
  check(procedure.used == "yaml" && procedure.uses == 1, "setup: nothing kept, the YAML's values at the start");
  check(device.setup_procedures() == std::vector<std::string>{"calib"}, "setup: the extensions with a procedure");

  uint32_t step = kStart;
  int differences = 0;
  auto tick = [&](uint32_t steps) {
    for (uint32_t i = 0; i < steps; i++) {
      device.tick(++step);
      mirror.set_time(noon());
      mirror.mirror(device.display_state(), device.notification_text());
      mirror.tick(step);
      if (frame_hash(mirror.frame()) != frame_hash(device.frame()))
        differences++;
    }
  };
  check(!device.setup_begin("calib"), "setup: refused before the display shows its modes");
  tick(kStartSteps);
  const uint64_t mode_frame = frame_hash(device.frame());
  check(!device.setup_begin("unknown") && !mirror.setup_begin("calib"),
        "setup: refused for an unknown procedure, and on a mirror");
  check(device.setup_begin("calib") && !device.setup_begin("calib"), "setup: begun, one at a time");
  tick(1);
  DisplayState d;
  decode_display_state(device.display_state(), d);
  check(d.setup_extension == "calib" && d.setup_step == 0 && device.setup_extension() == "calib",
        "setup: the display state names the session and its step");
  check(frame_hash(device.frame()) != mode_frame, "setup: the setup screen instead of the mode");
  check(!device.setup_ready() && !device.setup_next(), "setup: the step's condition not met, no going on");
  tick(2);
  check(device.setup_live().at("steps") == "3" && device.setup_ready(), "setup: live values, the condition met");
  check(device.setup_next() && device.setup_step() == 1 && device.setup_live().empty(), "setup: the next step");
  tick(1);
  const uint64_t second_step = frame_hash(device.frame());
  check(device.setup_command("gain", "7"), "setup: a command of the step");
  check(device.setup_cancel() && device.setup_extension().empty() && procedure.used == "yaml",
        "setup: cancelled, nothing applied, the result before handed back");
  tick(1);
  check(frame_hash(device.frame()) != second_step, "setup: cancelled, the mode again");

  // Again, to the end: applied, kept, used
  check(device.setup_begin("calib"), "setup: begun again");
  tick(3);
  check(device.setup_next(), "setup: second step again");
  tick(1);
  // A slider's value (Controller::setup_command): refused unless wholly a finite number, then bounded by its control
  const int commands = procedure.commands;
  check(!device.setup_command("gain", "") && !device.setup_command("gain", "12abc") &&
            !device.setup_command("gain", "nan") && !device.setup_command("gain", "inf") &&
            procedure.commands == commands,
        "setup: a slider's value that is not a number refused, never handed to the procedure");
  check(device.setup_command("gain", "15") && procedure.result().at("gain") == "10" &&
            device.setup_command("gain", "-2") && procedure.result().at("gain") == "0" &&
            device.setup_command("gain", "2.5") && procedure.result().at("gain") == "2.5",
        "setup: a slider's value bounded by its control: " + procedure.result().at("gain"));
  device.setup_command("gain", "8");
  check(device.setup_next() && device.setup_extension().empty() && procedure.used == "8",
        "setup: applied after the last step, the result used");
  check(device.setup_kept("calib"), "setup: the result kept");
  check(device.setup_state("calib") == "set 2026-11-27", "setup: its state says the day it was applied (" +
                                                             device.setup_state("calib") + ")");
  std::string kept;
  check(store.load("calib", "setup.gain", 3, kept) && kept == "8", "setup: kept under the procedure's version");
  tick(2);
  check(differences == 0, "setup: the mirror draws the same screens (" + std::to_string(differences) + " different)");

  // A restart: the kept result handed at the start; another version of the procedure ignores it
  Registry again_registry;
  make(again_registry);
  Controller again(make_config(), again_registry);
  start(again, true);
  check(static_cast<CalibrationExtension *>(again.extension("calib"))->procedure.used == "8",
        "setup: the kept result used after a restart");
  store.save("calib", "setup.gain", 4, "9");  // a newer form of the result
  Registry newer_registry;
  make(newer_registry);
  Controller newer(make_config(), newer_registry);
  start(newer, true);
  check(static_cast<CalibrationExtension *>(newer.extension("calib"))->procedure.used == "yaml" &&
            !newer.setup_kept("calib"),
        "setup: a result kept under another version ignored");

  // Reset: forgotten, the YAML's values again; refused while it runs
  store.save("calib", "setup.gain", 3, "8");
  check(device.setup_kept("calib"), "setup: kept before the reset");
  check(device.setup_begin("calib") && !device.setup_reset("calib"), "setup: no reset while it runs");
  device.setup_cancel();
  check(device.setup_reset("calib") && !device.setup_kept("calib") && procedure.used == "yaml",
        "setup: reset, the YAML's values again");
  check(!device.setup_reset("unknown"), "setup: no reset of an unknown procedure");
  check(device.setup_state("calib") == "not set", "setup: reset without calibration: not set");

  // A binding's calibration: (hardware YAML): the values used while nothing is kept, and after a reset
  Registry yaml_registry;
  make(yaml_registry);
  MemorySettingsStore yaml_store;
  Controller yaml(make_config(), yaml_registry);
  configure(yaml);
  yaml.add_extension("calib");
  yaml.add_setup_default("calib", "gain", "2");
  yaml.set_settings_store(&yaml_store);
  std::vector<std::string> states;
  yaml.set_extension_publisher([&](const std::string &extension, const std::string &key, const std::string &value) {
    if (key == "setup_state")
      states.push_back(extension + "=" + value);
  });
  yaml.set_time(noon());
  yaml.setup();
  auto &yaml_procedure = static_cast<CalibrationExtension *>(yaml.extension("calib"))->procedure;
  check(yaml_procedure.used == "2" && yaml.setup_state("calib") == "from YAML" &&
            states == std::vector<std::string>{"calib=from YAML"},
        "setup: the YAML's calibration used while nothing is kept, its state published");
  uint32_t yaml_step = kStart;
  for (uint32_t i = 0; i < kStartSteps; i++)
    yaml.tick(++yaml_step);
  yaml.setup_begin("calib");
  for (uint32_t i = 0; i < 3; i++)
    yaml.tick(++yaml_step);
  yaml.setup_next();
  yaml.setup_command("gain", "6");
  yaml.setup_next();
  check(yaml_procedure.used == "6" && states.back() == "calib=set 2026-11-27",
        "setup: applied over the YAML's calibration, the new state published");
  check(yaml.setup_reset("calib") && yaml_procedure.used == "2" && states.back() == "calib=from YAML",
        "setup: reset, the YAML's calibration again");

  // The setup screen at every size: it fits, the bar shows the steps
  Canvas screen(g_width, g_height);
  draw_setup(screen, "CALIB", 0, 2, "HOLD THE DISPLAY STILL ON A FLAT SURFACE");
  int lit = 0;
  for (int x = 0; x < g_width; x++) {
    const uint8_t *p = screen.data() + (size_t(g_height - 1) * g_width + x) * 3;
    lit += p[2] > 100 ? 1 : 0;
  }
  check(lit == g_width / 2, "setup screen: the bar shows one step of two (" + std::to_string(lit) + ")");
}

void test_extensions() {
  void (*const registers[])(Registry &) = {rtc_extension_register,      light_extension_register,
                                           motion_extension_register,   presence_extension_register,
                                           sd_extension_register,       speaker_extension_register,
                                           mic_extension_register};
  Registry all;
  for (auto add : registers)
    add(all);
  for (size_t i = 0; i < kCapabilityCount; i++)
    check(all.extensions().has(kCapabilityNames[i]), "extensions: each capability's implementation registered");

  ControllerConfig config = make_config();
  config.capabilities = capability_bit(Capability::SD) | capability_bit(Capability::LIGHT) |
                        capability_bit(Capability::MOTION);
  Controller c(config, all);
  check(c.extensions().size() == 3 && c.extensions()[0]->name() == "light" && c.extensions()[1]->name() == "motion" &&
            c.extensions()[2]->name() == "sd",
        "extensions: those of the enabled capabilities, by name");
  check(c.extension("motion") != nullptr && c.extension("motion")->name() == "motion" &&
            c.extension("rtc") == nullptr && c.extension("unknown") == nullptr,
        "extensions: found by name, none for a capability not enabled");

  // On the device, a capability enabled but not bound registers nothing: no extension, as if never present.
  Registry bound;
  motion_extension_register(bound);
  Controller device(config, bound);
  check(device.extensions().size() == 1 && device.extension("motion") != nullptr && device.extension("light") == nullptr,
        "extensions: an enabled capability without its implementation has none");

  // An extension without hardware (the test extension): added by name, its entities published through the platform's
  // publisher, Home Assistant's values and its services handed to it.
  Registry with_test;
  zilloscope_test::test_extension_register(with_test);
  Controller t(make_config(), with_test);
  std::vector<std::string> published;
  t.set_extension_publisher([&](const std::string &extension, const std::string &key, const std::string &value) {
    published.push_back(extension + "." + key + "=" + value);
  });
  check(t.add_extension("test") && !t.add_extension("test") && !t.add_extension("unknown") &&
            t.extension("test") != nullptr,
        "extensions: one without hardware added once, by its registered name");
  check(t.extension_service("test", "test_echo", {{"text", "hi"}}) && !t.extension_service("test", "other", {}) &&
            !t.extension_service("unknown", "test_echo", {}),
        "extensions: a service handed to its extension, false for another name");
  check(t.extension_control("test", "level", "3") && !t.extension_control("unknown", "level", "3"),
        "extensions: an entity's value handed to its extension");
  check(published == std::vector<std::string>{"test.echo=hi", "test.echo_length=2", "test.level=3", "test.echo=level 3"},
        "extensions: the extension publishes its entities by key");
}

void test_live_mirror() {
  const CapabilityMask motion = capability_bit(Capability::MOTION);
  CapabilityDevice device(motion);
  Controller &c = *device.controller;
  std::map<uint32_t, uint32_t> frames;  // the device's frame at each step
  std::vector<std::pair<uint32_t, Sensed>> recorded;
  int wrong_mask = 0;
  c.set_live_recorder([&](uint32_t step, const Sensed &sensed, CapabilityMask live) {
    // through the bytes the web channel will carry
    std::vector<uint8_t> bytes;
    ByteWriter w(bytes);
    write_sensed(w, sensed, live);
    ByteReader r(bytes.data(), bytes.size());
    recorded.emplace_back(step, read_sensed(r));
    wrong_mask += live != motion;
  });
  device.tick(kStartSteps);
  c.call("mode", {{"name", "effects"}});
  c.call("start_effect", {{"name", "roll"}});
  c.set_capability_present(Capability::MOTION, true);
  Rng shaking(7);
  Sensed sensed;
  sensed.acceleration[1] = 1;

  struct Follower {
    CapabilityDevice *display;
    uint32_t delay;      // steps in the past it draws
    size_t fed{0};       // recorded values given so far
    bool feeding{true};  // the values come
    int compared{0}, different{0}, unknown{0};
  };
  CapabilityDevice mirror_display(motion, true), late_display(motion, true);
  Follower mirror{&mirror_display, 15}, late{&late_display, 0};
  auto feed = [&](Follower &f) {
    for (; f.fed < recorded.size(); f.fed++)
      if (f.feeding)
        f.display->controller->live_sensed(recorded[f.fed].first, recorded[f.fed].second);
  };
  auto run = [&](uint32_t steps, std::vector<Follower *> followers, bool compare) {
    for (uint32_t i = 0; i < steps; i++) {
      sensed.acceleration[0] = float(int(shaking.below(513)) - 256) / 256;
      if (shaking.below(40) == 0)
        sensed.taps++;
      c.set_sensed(sensed);
      device.tick();
      frames[device.step] = frame_hash(c.frame());
      for (Follower *f : followers) {
        Controller &m = *f->display->controller;
        m.set_time(noon());
        m.mirror(c.display_state(), c.notification_text());
        feed(*f);
        m.tick(device.step - f->delay);
        if (!compare)
          continue;
        f->compared++;
        if (!m.frame_known())
          f->unknown++;
        else if (frame_hash(m.frame()) != frames[m.step()])
          f->different++;
      }
    }
  };
  auto snapshot = [&]() {
    std::vector<uint8_t> bytes;
    check(c.live_snapshot(bytes), "live: the device writes a snapshot of the running live effect");
    return bytes;
  };

  run(100, {&mirror}, false);
  check(!mirror_display.controller->frame_known() && !recorded.empty() && wrong_mask == 0,
        "live: without a snapshot, the mirror shows a placeholder; the device records the live values only");

  // A snapshot taken now, ahead of the mirror (it draws 15 steps in the past): followed from its step on
  const std::vector<uint8_t> first = snapshot();
  check(mirror_display.controller->live_state(first.data(), first.size()), "live: a snapshot read");
  run(20, {&mirror}, false);  // the mirror reaches the snapshot's step
  run(2000, {&mirror}, true);
  check(mirror.compared == 2000 && mirror.different == 0 && mirror.unknown == 0 &&
            mirror_display.controller->live_following(),
        "live: from the snapshot, the device's frames (" + std::to_string(mirror.different) + " different, " +
            std::to_string(mirror.unknown) + " unknown)");

  // A snapshot that comes late (taken 20 steps before): a mirror already past it goes back there
  const std::vector<uint8_t> earlier = snapshot();
  late.fed = recorded.size();  // the values from the snapshot on
  run(20, {&mirror}, false);
  check(late_display.controller->live_state(earlier.data(), earlier.size()), "live: a late snapshot read");
  late.fed = 0;
  while (late.fed < recorded.size() && recorded[late.fed].first <= device.step - 20)
    late.fed++;
  run(300, {&mirror, &late}, true);
  check(late.compared == 300 && late.different == 0 && late.unknown == 0,
        "live: a snapshot taken before the mirror's step, the device's frames (" + std::to_string(late.different) +
            " different, " + std::to_string(late.unknown) + " unknown)");

  // The values stop: the mirror holds its frame a while, then a placeholder; a new snapshot, followed again
  mirror.feeding = false;
  const uint32_t held_from = mirror_display.controller->step();
  run(10, {&mirror}, false);
  check(mirror_display.controller->frame_known() && mirror_display.controller->step() - held_from <= 15,
        "live: values late, the mirror holds");
  run(60, {&mirror}, false);
  check(!mirror_display.controller->frame_known() && !mirror_display.controller->live_following() &&
            mirror_display.controller->step() == device.step - mirror.delay,
        "live: values gone for more than a second, a placeholder");
  mirror.feeding = true;
  const std::vector<uint8_t> again = snapshot();
  mirror_display.controller->live_state(again.data(), again.size());
  run(20, {&mirror}, false);
  mirror.compared = mirror.different = mirror.unknown = 0;
  run(200, {&mirror}, true);
  check(mirror.different == 0 && mirror.unknown == 0, "live: the next snapshot, followed again");

  // A restart (another effect, then roll again): the old snapshot is not loaded
  c.call("start_effect", {{"name", "tilt"}});
  run(5, {&mirror}, false);
  c.call("start_effect", {{"name", "roll"}});
  run(40, {&mirror}, false);
  check(!mirror_display.controller->frame_known(), "live: after a restart, a placeholder until its own snapshot");
  std::vector<uint8_t> none;
  c.call("start_effect", {{"name", "glow"}});
  device.tick();
  check(!c.live_snapshot(none), "live: no snapshot of an effect that is not live");
}

// A GIF of one white pixel: an icon's image, any size.
const uint8_t kWhiteGif[] = {'G', 'I', 'F', '8', '9', 'a', 1, 0, 1, 0, 0x80, 0, 0, 0xFF, 0xFF, 0xFF, 0, 0, 0,
                             ',', 0, 0, 0, 0, 1, 0, 1, 0, 0, 2, 2, 'D', 1, 0, ';'};

// Remote icons (remote_icons.h): registered with the compiled ones, asked for at the start, at the entry of a mode
// that shows them and when their reloading input changes (not at its first value); a delivery of an older request
// dropped; a failed decoding keeps the image held.
void test_remote_icons() {
  Device d(false);
  Controller &c = d.controller;
  check(c.add_remote_icon("logo_8", "https://example.org/logo_8.gif", {{"size", "8"}, {"mode", "meteo"}, {"reload_key", "meteo.reload"}}),
        "remote icons: declared");
  check(c.add_remote_icon("logo_8", "https://example.org/logo_8.gif", {{"size", "8"}, {"mode", "time"}}), "remote icons: another mode");
  check(!c.add_remote_icon("logo_8", "https://example.org/other.gif", {{"size", "8"}, {"mode", "time"}}),
        "remote icons: one URL for a name");
  configure(c);
  c.setup();
  const Icon *icon = d.registry.icons().find("logo_8");
  check(icon != nullptr && icon == c.remote_icons().find("logo_8") && icon->frame_count == 0 && icon->width == 8,
        "remote icons: in the icon table, nothing to draw before its image");
  std::vector<IconRequest> asked = c.icon_requests();
  check(asked.size() == 1 && asked[0].name == "logo_8" && asked[0].url == "https://example.org/logo_8.gif" &&
            asked[0].generation == 1 && asked[0].etag.empty(),
        "remote icons: asked for at the start");
  check(c.icon_requests().empty(), "remote icons: a request given once");
  check(c.icon_bytes("logo_8", 1, kWhiteGif, sizeof(kWhiteGif), "\"v1\"") == ImageResult::OK &&
            icon->frame_count == 1 && icon->palette_size == 2 && icon->palette[1] == 0xFFFF &&
            icon_index(*icon, 0, 7, 7) == 1,
        "remote icons: its image decoded at its size, in place");
  check(c.remote_icons().resized_note("logo_8") == "a 1 x 1 image, resized to 8 x 8",
        "remote icons: an image of another size than the icon's, told for the logs");
  {
    IconTable table;
    RemoteIcons own(table);
    own.add("dot_1", "https://example.org/dot_1.gif", 1, "", "");
    own.requests();
    check(own.resized_note("dot_1").empty(), "remote icons: nothing to tell before an image");
    check(own.deliver("dot_1", 1, kWhiteGif, sizeof(kWhiteGif)) == ImageResult::OK &&
              own.resized_note("dot_1").empty() && own.resized_note("unknown").empty(),
          "remote icons: nothing to tell of an image at the icon's size");
  }
  d.tick(kStartSteps);
  check(c.icon_requests().empty(), "remote icons: nothing more while nothing happens");
  c.call("mode", {{"name", "meteo"}});
  d.tick();
  std::vector<IconRequest> again = c.icon_requests();
  check(again.size() == 1 && again[0].generation == 2 && again[0].etag == "\"v1\"",
        "remote icons: asked again when a mode that shows it is entered, with its etag");
  c.call("mode", {{"name", "effects"}});
  d.tick();
  check(c.icon_requests().empty(), "remote icons: not for a mode that does not show it");
  check(c.icon_bytes("logo_8", 1, kWhiteGif, sizeof(kWhiteGif)) == ImageResult::STOPPED,
        "remote icons: an older request's bytes dropped");
  check(c.icon_bytes("logo_8", 2, kWhiteGif, 10) == ImageResult::TRUNCATED && icon->frame_count == 1,
        "remote icons: a failed decoding keeps the image held");
  c.set_input("meteo.reload", "a");
  d.tick();
  check(c.icon_requests().empty(), "remote icons: not at the reloading input's first value");
  c.set_input("meteo.reload", "b");
  d.tick(2);
  std::vector<IconRequest> third = c.icon_requests();
  check(third.size() == 1 && third[0].generation == 3, "remote icons: asked again when the reloading input changes");
  c.setup();
  std::vector<IconRequest> fourth = c.icon_requests();
  check(fourth.size() == 1 && fourth[0].generation == 4, "remote icons: and at a new start");
  // An address relative to Home Assistant: it waits while Home Assistant's address is unknown, a newer request of the
  // same name replacing it, then goes, its address as asked (network_icon_requests: the caller completes it).
  check(c.add_remote_icon("ha_8", "/api/image/ha.png", {{"size", "8"}, {"mode", "time"}}), "remote icons: relative");
  c.setup();
  int asked_base = 0;
  auto unknown = [&asked_base] {
    asked_base++;
    return std::string();
  };
  std::vector<IconRequest> network = c.network_icon_requests(unknown);
  check(network.size() == 1 && network[0].name == "logo_8" && asked_base == 1,
        "remote icons: the absolute one goes, the relative one waits for Home Assistant (asked once)");
  c.setup();
  network = c.network_icon_requests(unknown);
  check(network.size() == 1 && network[0].name == "logo_8" && network[0].generation == 6,
        "remote icons: still waiting, replaced by the newer request");
  network = c.network_icon_requests([] { return std::string("http://ha.local:8123"); });
  check(network.size() == 1 && network[0].name == "ha_8" && network[0].url == "/api/image/ha.png" &&
            network[0].generation == 2,
        "remote icons: once Home Assistant is known");
  check(c.network_icon_requests([] { return std::string("http://ha.local:8123"); }).empty(),
        "remote icons: given once");
  check(!c.add_remote_icon("", "https://example.org/x.gif", {{"size", "8"}}) && !c.add_remote_icon("x_8", "", {{"size", "8"}}) &&
            !c.add_remote_icon("x_8", "https://example.org/x.gif", {}),
        "remote icons: a name, a URL and a size needed");
}

// Factories<T>::add<C>: C built from the type's options when it takes them, else with none.
struct OptionsEffect : zilloscope::Effect {
  explicit OptionsEffect(const zilloscope::Params &params) : label(zilloscope::param_text(params, "label")) {}
  const char *type() const override { return "options"; }
  std::string label;
};
struct PlainEffect : zilloscope::Effect {
  const char *type() const override { return "plain"; }
};

void test_short_factories() {
  zilloscope::Registry registry;
  check(registry.effects().add<OptionsEffect>("options"), "add<C>: registered");
  check(registry.effects().add<PlainEffect>("plain"), "add<C>: a type without options registered");
  check(!registry.effects().add<PlainEffect>("options"), "add<C>: the first registration stays");
  auto options = registry.effects().make("options", {{"label", "seen"}}, registry);
  check(options && static_cast<OptionsEffect *>(options.get())->label == "seen", "add<C>: C built from the options");
  auto plain = registry.effects().make("plain", {{"label", "ignored"}}, registry);
  check(plain && std::string(plain->type()) == "plain", "add<C>: C built with none");
}

int main() {
  test_short_factories();
  const uint16_t sizes[][2] = {{35, 25}, {192, 64}};
  for (const auto &size : sizes) {
    g_width = size[0];
    g_height = size[1];
    const int before = g_failures;
    test_configuration();
    test_lifecycle();
    test_mirror();
    test_mirror_budget();
    test_display_state();
    test_params();
    test_services();
    test_stepping();
    test_redefine();
    test_power();
    test_long_notification();
    test_ota_not_mirrored();
    test_utc_offset();
    test_time_past_32_bits();
    test_time_comes_late();
    test_ha_loss();
    test_capabilities();
    test_auto_brightness();
    test_presence_rule();
    test_presence_setup();
    test_events_and_sound();
    test_taps();
    test_corrected();
    test_setup_cache();
    test_core_entities();
    test_items();
    test_live_mirror();
    test_extensions();
    test_setup();
    test_remote_icons();
    std::printf("controller, %d x %d: %d failure(s)\n", g_width, g_height, g_failures - before);
  }
  return g_failures == 0 ? 0 : 1;
}

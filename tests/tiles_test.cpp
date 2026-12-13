// Native tests of the tiles mode (components/zilloscope_mode_tiles/tiles_mode.h): the rotation in time and the items
// it skips (unavailable values, show_if), show_on_change, the transitions between items, what the view gets (formats,
// units, gauges, thresholds, the previous value and the age of a change, milestones, details, icons, page dots), and
// the inputs the mode declares. Its options are written as tiles_config.py writes them.
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "../components/zilloscope_mode_tiles/tiles_mode.h"

using namespace zilloscope;

namespace {

int g_failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %s\n", what.c_str());
    g_failures++;
  }
}

// Remembers every item it is asked to draw, and draws its index + 1 in red, its count in green.
class RecordingView : public TilesView {
 public:
  explicit RecordingView(std::vector<TileItem> *drawn) : drawn_(drawn) {}
  void render(Canvas &canvas, const TileItem &item, const ViewContext &ctx) override {
    drawn_->push_back(item);
    canvas.clear(Rgb(uint8_t(item.index + 1), uint8_t(item.count), uint8_t(item.label.size())));
  }

 private:
  std::vector<TileItem> *drawn_;
};

const uint16_t kPalette[] = {0x0000, 0xF800};
const IconFrame kFrames[] = {{0, 100}};
const uint8_t kPixels[] = {0x11};
const Icon kIcon = {"square_2", 2, 1, 4, 2, kPalette, 1, kFrames, kPixels};

// The testbed's tiles mode (tests/esphome/devices/testbed.yaml), as tiles_config.params writes it.
Params testbed_params() {
  return {
      {"change_ms", "1000"}, {"dwell_ms", "3000"}, {"items", "3"}, {"show_on_change", "false"},
      {"transition", "slide_left"}, {"transition_ms", "500"}, {"view", "recording"},
      {"i0.icon", "square_2"}, {"i0.label", "VIEWS"}, {"i0.rows", "1"}, {"i0.r0.entity", "sensor.test_views"},
      {"i0.r0.format.compact", "true"}, {"i0.r0.format.decimals", "2"}, {"i0.r0.milestone", "1000000"},
      {"i0.r0.on_change", "roll"}, {"i0.r0.style", "value"},
      {"i1.icon", "nothing_2"}, {"i1.label", "USAGE"}, {"i1.rows", "2"}, {"i1.transition", "dissolve"},
      {"i1.r0.label", "SESSION"}, {"i1.r0.entity", "sensor.test_session"}, {"i1.r0.unit", "auto"},
      {"i1.r0.style", "gauge"}, {"i1.r0.min", "0"}, {"i1.r0.max", "100"},
      {"i1.r0.thresholds", "70\t#ff9000\n90\t#ff2020"}, {"i1.r0.on_change", "flash"},
      {"i1.r0.detail.entity", "sensor.test_session_reset"}, {"i1.r0.detail.format.countdown", "true"},
      {"i1.r0.detail.format.duration", "units"},
      {"i1.r1.label", "WEEK"}, {"i1.r1.entity", "sensor.test_week"}, {"i1.r1.format.decimals", "0"},
      {"i1.r1.format.suffix", "%"}, {"i1.r1.on_change", "roll"}, {"i1.r1.style", "value"},
      {"i2.label", "STATE"}, {"i2.rows", "1"}, {"i2.dwell_ms", "2000"}, {"i2.transition", "fade"},
      {"i2.if.entity", "sensor.test_state"}, {"i2.if.states", "printing\npaused"},
      {"i2.r0.entity", "sensor.test_state"}, {"i2.r0.states", "printing\tPRINTING"}, {"i2.r0.on_change", "roll"},
      {"i2.r0.style", "value"},
  };
}

struct Fixture {
  std::vector<TileItem> drawn;
  IconTable icons;
  std::unique_ptr<TilesMode> mode;
  Inputs inputs;
  WallClock clock{};
  Rng rng{1};

  explicit Fixture(Params params = testbed_params()) {
    icons.add(&kIcon);
    mode.reset(new TilesMode(std::unique_ptr<TilesView>(new RecordingView(&drawn)), params, icons));
    mode->set_name("tiles");
  }
  void set(const char *key, const char *value, uint64_t ms) { inputs.set(key, value, uint32_t(ms / kStepMs)); }
  // Draws at now_ms; the item drawn last (the incoming one, during a transition).
  const TileItem &render(uint64_t now_ms, Canvas *canvas = nullptr) {
    Canvas own{32, 8};
    drawn.clear();
    mode->render(canvas ? *canvas : own, ModeContext{now_ms, kStepMs, clock, inputs, rng});
    return drawn.back();
  }
};

void test_rotation() {
  Fixture f;
  // Nothing received: the items whose condition holds (0 and 1), their values unavailable.
  TilesMode::Shown s = f.mode->shown(600, f.inputs);
  check(s.item == 0 && s.previous < 0, "rotation: without values, the items whose condition holds");
  f.set("tiles.i0.r0", "1234567", 0);
  s = f.mode->shown(600, f.inputs);
  check(s.item == 0 && s.previous < 0 && s.since_ms == 0, "rotation: a single item, no transition");
  check(f.mode->shown(4000, f.inputs).item == 0, "rotation: a single item stays");
  f.set("tiles.i1.r1", "16", 0);  // one row of two is enough
  // Two items of 3 s: a cycle of 6 s from the epoch.
  s = f.mode->shown(600, f.inputs);
  check(s.item == 0 && s.previous < 0, "rotation: item 0 in its slot");
  s = f.mode->shown(3100, f.inputs);
  check(s.item == 1 && s.previous == 0 && s.elapsed_ms == 100 && s.transition == Transition::DISSOLVE,
        "rotation: item 1 comes with its own transition, item 0 before it");
  s = f.mode->shown(6000 * 1000 + 200, f.inputs);
  check(s.item == 0 && s.previous == 1 && s.elapsed_ms == 200 && s.transition == Transition::SLIDE_LEFT &&
            s.since_ms == 6000 * 1000,
        "rotation: item 0 back after item 1, with the mode's transition");
  check(f.mode->shown(3600, f.inputs).previous < 0, "rotation: the transition lasts transition_ms");
  // show_if: the state's item joins the rotation (8 s: 3 + 3 + 2) only while printing or paused.
  f.set("tiles.i2.r0", "printing", 0);
  f.set("tiles.i2.if", "printing", 0);
  s = f.mode->shown(8000 * 5 + 6100, f.inputs);
  check(s.item == 2 && s.previous == 1 && s.transition == Transition::FADE, "show_if: true, the item is shown");
  check(f.mode->shown(8000 * 5 + 7999, f.inputs).item == 2, "show_if: for its own dwell");
  check(f.mode->shown(8000 * 5 + 8000, f.inputs).item == 0, "show_if: then the first again");
  f.set("tiles.i2.if", "idle", 100);
  check(f.mode->shown(6000 * 7 + 3100, f.inputs).item == 1, "show_if: false, the item is skipped");
  f.set("tiles.i1.r1", "unavailable", 100);
  check(f.mode->shown(6000 * 7 + 3100, f.inputs).item == 0,
        "rotation: an item whose values are unavailable is skipped");
}

// Home Assistant's choice (decision 5 of the tiles mode): the item from its step, then the rotation from the one after
// it; held with the rotation off, even an item show_if hides.
void test_choice() {
  Fixture f;
  f.set("tiles.i0.r0", "1234567", 0);
  f.set("tiles.i1.r1", "16", 0);
  check(f.mode->item_names() == std::vector<std::string>{"VIEWS", "USAGE", "STATE"}, "choice: the items' names");
  ItemChoice choice;
  choice.item = 1;
  choice.from = 0;
  choice.since_step = 1000;  // 33 000 ms
  TilesMode::Shown s = f.mode->shown(33000 + 100, f.inputs, choice);
  check(s.item == 1 && s.previous == 0 && s.elapsed_ms == 100 && s.transition == Transition::DISSOLVE &&
            s.since_ms == 33000,
        "choice: the item chosen, from its step, with its transition from the one shown then");
  check(f.mode->shown(33000 + 2999, f.inputs, choice).item == 1, "choice: for its dwell");
  s = f.mode->shown(33000 + 3000 + 100, f.inputs, choice);
  check(s.item == 0 && s.previous == 1 && s.since_ms == 36000 && s.transition == Transition::SLIDE_LEFT,
        "choice: then the rotation from the item after it (wrapping), coming from it");
  s = f.mode->shown(36000 + 3000 + 100, f.inputs, choice);
  check(s.item == 1 && s.previous == 0 && s.since_ms == 39000, "choice: the rotation goes on from there");
  check(f.mode->shown(32000, f.inputs, choice).item == 0, "choice: before its step, the rotation from the epoch");
  choice.rotate = false;
  check(f.mode->shown(33000 + 100000, f.inputs, choice).item == 1, "choice: held while the rotation is off");
  // The state's item: its show_if false, shown all the same when chosen
  choice.item = 2;
  choice.from = 1;
  choice.rotate = true;
  check(f.mode->shown(33000 + 1999, f.inputs, choice).item == 2, "choice: an item show_if hides, for its dwell");
  check(f.mode->shown(33000 + 2000, f.inputs, choice).item == 0, "choice: then the first after it (wrapping)");
  check(f.mode->shown_item(33000 + 100, f.inputs, choice) == 2, "choice: shown_item says the same");
  // Next and previous, among the items it would show
  check(f.mode->step_item(0, 1, f.inputs) == 1 && f.mode->step_item(1, 1, f.inputs) == 0 &&
            f.mode->step_item(0, -1, f.inputs) == 1 && f.mode->step_item(2, 1, f.inputs) == 0 &&
            f.mode->step_item(-1, 1, f.inputs) == 0,
        "choice: next and previous wrap, from a hidden item or none too");
}

void test_view_data() {
  Fixture f;
  f.set("tiles.i0.r0", "999999", 0);
  f.set("tiles.i1.r0", "42", 0);
  f.set("tiles.i1.r0.unit", "%", 0);
  f.set("tiles.i1.r1", "16.4", 0);
  f.set("tiles.i1.r0.detail", "2026-12-10T15:02:00+01:00", 0);
  check(f.render(3600).rows[0].detail.empty(), "view: no countdown without the wall clock");
  // The wall clock of the step, in Paris: 2026-12-10 13:00:04 local, 12:00:04 UTC; the reset at 14:02:00 UTC.
  f.clock = WallClock{true, 2026, 12, 10, 4, 13, 0, 4, 60};
  const TileItem &usage = f.render(3600);
  check(usage.label == "USAGE" && usage.icon == nullptr && usage.index == 1 && usage.count == 2 &&
            usage.shown_ms == 600,
        "view: the item, its unknown icon left out, its place among the items shown, since it came");
  check(usage.rows.size() == 2 && usage.rows[0].label == "SESSION" && usage.rows[0].text == "42" &&
            usage.rows[0].unit == "%" && usage.rows[0].style == "gauge" && usage.rows[0].fraction_permille == 420 &&
            !usage.rows[0].has_color && usage.rows[0].on_change == "flash",
        "view: a gauge row, its unit from Home Assistant");
  check(usage.rows[0].detail == "2" "\xe2\x80\xaf" "h" "\xe2\x80\xaf" "01",
        "view: the detail, a countdown on the wall clock: " + usage.rows[0].detail);
  check(usage.rows[1].text == "16%" && usage.rows[1].unit.empty() && usage.rows[1].fraction_permille == -1,
        "view: a value row, its format: " + usage.rows[1].text);
  check(usage.rows[0].change_age_ms == TileRow::kNoChange && usage.rows[0].previous_text.empty(),
        "view: a first value, no change");
  f.set("tiles.i1.r0", "75", 3300);
  const TileItem &warm = f.render(3600);
  check(warm.rows[0].has_color && warm.rows[0].color == Rgb::hex(0xff9000) && warm.rows[0].previous_text == "42" &&
            warm.rows[0].change_age_ms == 3600 - 3300,
        "view: above a threshold, its colour; the value before the change and its age");
  f.set("tiles.i1.r0", "150", 3333);
  const TileItem &hot = f.render(3600);
  check(hot.rows[0].color == Rgb::hex(0xff2020) && hot.rows[0].fraction_permille == 1000,
        "view: the highest threshold below the value; a gauge stops at max");
  // A milestone: 999 999 then 1 000 001 goes past the million.
  const TileItem &views = f.render(600);
  check(views.icon == &kIcon && views.rows[0].text == "1.00" "\xe2\x80\xaf" "M" && !views.rows[0].milestone_crossed,
        "view: the icon by its name; a compact value: " + views.rows[0].text);
  f.set("tiles.i0.r0", "1000001", 33 * 10);
  check(f.render(600).rows[0].milestone_crossed, "view: a change up past a multiple of the milestone");
  f.set("tiles.i0.r0", "1000500", 33 * 11);
  check(!f.render(600).rows[0].milestone_crossed, "view: a change that stays between two multiples");
}

// Options the schema refuses but the test bench could send (free text): nan, inf, a number followed by letters. Read as
// the other options are (params.h): the default, or the threshold left out.
void test_options_not_numbers() {
  Params params = testbed_params();
  params["i1.r0.max"] = "inf";
  params["i1.r0.thresholds"] = "nan\t#00ff00\n70\t#ff9000\n90abc\t#ff2020";
  params["i1.r0.color"] = "#zz0000";
  params["i2.if.above"] = "nan";
  Fixture f(params);
  f.set("tiles.i1.r0", "95", 0);
  const TileItem &usage = f.render(3600);
  check(usage.label == "USAGE" && usage.rows[0].fraction_permille == -1, "not numbers: max inf, no gauge");
  check(usage.rows[0].has_color && usage.rows[0].color == Rgb::hex(0xff9000),
        "not numbers: only the threshold that is a number, the colour that is not one left out");
  f.set("tiles.i2.r0", "printing", 0);
  f.set("tiles.i2.if", "printing", 0);
  bool shown = false;
  for (uint64_t ms = 0; ms < 8000; ms += 500)
    shown = shown || f.mode->shown(ms, f.inputs).item == 2;
  check(shown, "not numbers: a bound that is not a number is no bound");
}

void test_show_on_change() {
  Params params = testbed_params();
  params["show_on_change"] = "true";
  Fixture f(params);
  f.set("tiles.i0.r0", "5", 0);
  f.set("tiles.i1.r1", "16", 0);
  check(f.mode->shown(600, f.inputs).item == 0, "show_on_change: the rotation, nothing changed");
  f.set("tiles.i1.r1", "17", 495);  // step 15: 495 ms
  TilesMode::Shown s = f.mode->shown(600, f.inputs);
  check(s.item == 1 && s.previous < 0 && s.since_ms == 495, "show_on_change: the item whose value changed");
  check(f.mode->shown(495 + 999, f.inputs).item == 1, "show_on_change: for the view's change_ms");
  check(f.mode->shown(495 + 1000, f.inputs).item == 0, "show_on_change: then the rotation again");
}

// count_between: from the value before to the new one, easing out, with the decimals of the more precise.
void test_count_between() {
  check(count_between("1229870", "1230412", 0, 1000) == "1229870", "count: the value before at 0");
  check(count_between("1229870", "1230412", 500, 1000) == "1230276", "count: 3/4 of the way at half the time (ease out): " +
                                                                        count_between("1229870", "1230412", 500, 1000));
  check(count_between("1229870", "1230412", 1000, 1000) == "1230412", "count: the new value at the end");
  check(count_between("1229870", "1230412", 5000, 1000) == "1230412", "count: and after it");
  check(count_between("10", "2.5", 500, 1000) == "4.4", "count: down, on the finer decimals: " +
                                                           count_between("10", "2.5", 500, 1000));
  check(count_between("-1", "1", 500, 1000) == "0", "count: across zero: " + count_between("-1", "1", 500, 1000));
  check(count_between("-0.05", "0", 500, 1000) == "-0.02", "count: below zero, the leading zero: " +
                                                             count_between("-0.05", "0", 500, 1000));
  check(count_between("on", "12", 500, 1000).empty() && count_between("12", "", 500, 1000).empty(),
        "count: not between two numbers");
  check(count_between("1e20", "1e-5", 500, 1000).empty(), "count: too far apart in size");
  check(count_between("1200", "1e3", 500, 1000) == "1050", "count: an exponent: " +
                                                             count_between("1200", "1e3", 500, 1000));
}

// A row whose on_change is count: its text counts while the view's change_ms lasts, written by its format.
void test_count_drawn() {
  Params params = testbed_params();
  params["i1.r1.on_change"] = "count";
  Fixture f(params);
  f.set("tiles.i1.r1", "10", 3000);
  f.set("tiles.i1.r1", "50", 3300);
  check(f.render(3300 + 500).rows[1].text == "40%", "count: the row's text, formatted: " +
                                                        f.render(3300 + 500).rows[1].text);
  check(f.render(3300 + 1000).rows[1].text == "50%", "count: the value after change_ms");
  // The gauge's row: its fraction and its threshold's colour follow the value counted.
  Params gauge = testbed_params();
  gauge["i1.r0.on_change"] = "count";
  Fixture g(gauge);
  g.set("tiles.i1.r0", "20", 3000);
  g.set("tiles.i1.r0", "100", 3300);
  const TileItem &half = g.render(3300 + 250);  // eased to 0.437, truncated: 20 + 34
  check(half.rows[0].text == "54" && half.rows[0].fraction_permille == 540 && !half.rows[0].has_color,
        "count: the gauge follows the value counted: " + half.rows[0].text);
  const TileItem &late = g.render(3300 + 600);  // 20 + 80 x 0.84
  check(late.rows[0].text == "87" && late.rows[0].color == Rgb::hex(0xff9000),
        "count: and the thresholds' colour: " + late.rows[0].text);
  f.set("tiles.i1.r1", "unavailable", 3333);
  f.set("tiles.i1.r1", "60", 3366);
  check(f.render(3366 + 100).rows[1].text == "60%", "count: from unavailable, nothing to count from");
}

// Home Assistant back after it was gone (Controller::set_api_connected): every value "unavailable", then its values
// again, each a change from "unavailable": no roll, flash, count nor milestone, and show_on_change brings no item;
// what is drawn is what a display that never lost Home Assistant would draw.
void test_ha_back() {
  Params params = testbed_params();
  params["show_on_change"] = "true";
  params["i1.r1.on_change"] = "count";
  const char *keys[] = {"tiles.i0.r0", "tiles.i1.r0", "tiles.i1.r1"};
  const char *before[] = {"999999", "42", "16"};
  const char *after[] = {"1000001", "75", "50"};  // past the milestone, above a threshold, counted
  Fixture f(params), never(params);
  for (size_t i = 0; i < 3; i++) {
    f.set(keys[i], before[i], 0);
    f.set(keys[i], "unavailable", 3300);
    f.set(keys[i], after[i], 9900);
    never.set(keys[i], after[i], 0);
  }
  for (uint64_t ms = 9900; ms < 9900 + 7000; ms += 99) {
    const TileItem got = f.render(ms);
    const TileItem expected = never.render(ms);
    check(f.mode->shown(ms, f.inputs).item == never.mode->shown(ms, never.inputs).item,
          "ha back: show_on_change brings no item at " + std::to_string(ms));
    bool same = got.label == expected.label && got.rows.size() == expected.rows.size();
    for (size_t j = 0; same && j < got.rows.size(); j++) {
      const TileRow &row = got.rows[j];
      same = row.text == expected.rows[j].text && row.previous_text.empty() &&
             row.change_age_ms == TileRow::kNoChange && !row.milestone_crossed &&
             row.fraction_permille == expected.rows[j].fraction_permille;
    }
    check(same, "ha back: no change animated at " + std::to_string(ms));
  }
}

void test_transition_drawn() {
  Fixture f;
  f.set("tiles.i0.r0", "5", 0);
  f.set("tiles.i1.r1", "16", 0);
  Canvas canvas{32, 8};
  f.render(6000 + 250, &canvas);
  check(f.drawn.size() == 2 && f.drawn[0].label == "USAGE" && f.drawn[1].label == "VIEWS" &&
            f.drawn[0].shown_ms == 3250 && f.drawn[1].shown_ms == 250,
        "transition: both items drawn, the previous one since it came");
  // slide_left halfway: the left half is the previous item's (index 1), the right half the next one's (index 0).
  check(canvas.get(0, 0).r == 2 && canvas.get(31, 0).r == 1, "transition: the two items composed");
  f.render(6000 + 500, &canvas);
  check(f.drawn.size() == 1 && canvas.get(0, 0).r == 1, "transition: over after transition_ms");
}

void test_inputs() {
  Fixture f;
  const std::vector<InputSpec> specs = f.mode->inputs();
  auto has = [&](const char *key, const char *entity, const char *attribute) {
    for (const InputSpec &spec : specs)
      if (spec.key == key && spec.entity == entity && spec.attribute == attribute)
        return true;
    return false;
  };
  check(specs.size() == 7, "inputs: " + std::to_string(specs.size()));
  check(has("tiles.i0.r0", "sensor.test_views", "") && has("tiles.i1.r0.unit", "sensor.test_session",
                                                            "unit_of_measurement") &&
            has("tiles.i1.r0.detail", "sensor.test_session_reset", "") && has("tiles.i2.if", "sensor.test_state", ""),
        "inputs: the rows' values, the unit read from Home Assistant, the detail, the condition");
}

}  // namespace

int main() {
  test_rotation();
  test_choice();
  test_view_data();
  test_options_not_numbers();
  test_show_on_change();
  test_count_between();
  test_count_drawn();
  test_transition_drawn();
  test_ha_back();
  test_inputs();
  std::printf("tiles: %d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}

#!/usr/bin/env python3
"""Creates the skeleton of a new display project in projects/<name>/: everything the core needs to validate it, build
its simulator and its mirror, and show it in Home Assistant through its simulator, before any real screen is drawn.

    tools/new_display.py <name> --size 64x32 [--title "Mega Zillo"] [--dry-run] [--root <folder>]

Created (nothing is overwritten; the command stops if projects/<name>/ exists):
- esphome/components/<name>_screens/: a placeholder screen type for every slot (<name>_screen: its label, a colour,
  the status line, a dot drawn by the step's generator), a notification screen and a clock view, all for this size
  only; to be replaced by the project's own drawings;
- esphome/components/<name>_effects/: one example effect (gradient), with its own sources and registration function,
  so the device compiles only the effects its YAML names (registry.source_filter), and pen.h, the core's pen of pixel
  art at this size, which the effect draws with;
- esphome/devices/<name>.yaml: the shared YAML (screens, modes clock and effects, the entities of the dashboard);
- esphome/devices/<name>.simulator.json: free ports for the simulator (page, ESPHome API, E1.31) and its own MAC (Home
  Assistant tells its ESPHome devices apart by it), mDNS off;
- CLAUDE.md and README.md of the project.

Not created: the hardware YAML (<name>-<chip>.yaml, which includes the shared one through packages), the Home
Assistant dashboard, the add-on's entry: see the skill new-display.
"""
import argparse
import json
import os
import re
import shutil
import sys
from pathlib import Path

import zstool
from zstool import ROOT

NAME = re.compile(r"^[a-z][a-z0-9_]{1,30}$")
# The name is also a C++ namespace: not one of C++'s keywords (nor an alternative token).
CPP_KEYWORDS = set("""alignas alignof and and_eq asm auto bitand bitor bool break case catch char char8_t char16_t
char32_t class compl concept const consteval constexpr constinit const_cast continue co_await co_return co_yield
decltype default delete do double dynamic_cast else enum explicit export extern false float for friend goto if inline
int long mutable namespace new noexcept not not_eq nullptr operator or or_eq private protected public register
reinterpret_cast requires return short signed sizeof static static_assert static_cast struct switch template this
thread_local throw true try typedef typeid typename union unsigned using virtual void volatile wchar_t while xor
xor_eq std""".split())
# The title goes into YAML strings and Python docstrings as it is: printable, without quotes or backslashes.
TITLE = re.compile(r"""^[^"\\`\x00-\x1f\x7f]{1,40}$""")

SCREENS_INIT = '''"""Screens of @TITLE@ (@W@ x @H@): placeholders made by tools/new_display.py, one type for every slot, a
notification screen and a clock view, registered in the zilloscope registry (screens.h). Replace them with the
project's drawings, one type per slot, with their own options."""
import esphome.config_validation as cv
from esphome.components.zilloscope import registry

CODEOWNERS = []
DEPENDENCIES = ["zilloscope"]

_REGISTER = "@NS@::@NAME@_screens_register"
_SIZE = registry.exactly(@W@, @H@)

# label: the text drawn; color: the background as 0xRRGGBB; duration_ms: how long the splash lasts.
registry.register_screen(
    "@NAME@_screen",
    _REGISTER,
    sizes=_SIZE,
    schema=cv.Schema({
        cv.Optional("label"): cv.string_strict,
        cv.Optional("color"): cv.hex_uint32_t,
        cv.Optional("duration_ms"): cv.positive_int,
    }),
)
registry.register_notification("@NAME@_notification", _REGISTER, sizes=_SIZE)
registry.register_view("clock", "@NAME@_clock", _REGISTER, sizes=_SIZE)

CONFIG_SCHEMA = cv.Schema({})
'''

SCREENS_H = '''#pragma once
// Screens of @TITLE@ (@W@ x @H@), placeholders made by tools/new_display.py: one screen type for every slot (its
// label, its colour, the status line given by the controller, a dot placed by the step's generator), a notification
// screen and a clock view. Stateless: each frame is a function of the step's context, as on every mirror.
#include <cstdint>
#include <string>

#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope/screen.h"
#include "../zilloscope_mode_clock/clock_mode.h"

namespace @NS@ {

class PlaceholderScreen : public zilloscope::Screen {
 public:
  explicit PlaceholderScreen(const zilloscope::Params &params);
  void render(zilloscope::Canvas &canvas, const zilloscope::ScreenContext &ctx) override;
  uint32_t duration_ms() const override { return duration_ms_; }

 private:
  zilloscope::Rgb color_;
  uint32_t duration_ms_;
  std::string label_;
};

class PlaceholderNotification : public zilloscope::NotificationScreen {
 public:
  bool render(zilloscope::Canvas &canvas, const zilloscope::Notification &notification,
              const zilloscope::ScreenContext &ctx) override;
};

class PlaceholderClockView : public zilloscope::ClockView {
 public:
  void render(zilloscope::Canvas &canvas, const zilloscope::WallClock &clock,
              const zilloscope::ViewContext &ctx) override;
};

// Adds the screen, notification and view types of the project to the registry.
void @NAME@_screens_register(zilloscope::Registry &registry);

}  // namespace @NS@
'''

SCREENS_CPP = '''#include "screens.h"

#include <cstdio>
#include <memory>

#include "../zilloscope_fonts/fonts.h"

namespace @NS@ {

using namespace zilloscope;

namespace {

// One or two centred lines of text.
void label(Canvas &canvas, const char *top, const char *bottom) {
  const int y = canvas.height() / 2 - 8;
  canvas.text(canvas.width() / 2, y, fonts::HUD_5, top, Rgb::hex(0xffffff), 1, Align::CENTER);
  if (bottom != nullptr && *bottom)
    canvas.text(canvas.width() / 2, y + 9, fonts::HUD_5, bottom, Rgb::hex(0xc0c0c0), 1, Align::CENTER);
}

}  // namespace

PlaceholderScreen::PlaceholderScreen(const Params &params)
    : color_(Rgb::hex(param_color(params, "color", 0x101010))),
      duration_ms_(uint32_t(param_int(params, "duration_ms", 0))),
      label_(param_text(params, "label", "SCREEN")) {}

void PlaceholderScreen::render(Canvas &canvas, const ScreenContext &ctx) {
  canvas.clear(color_);
  label(canvas, label_.c_str(), ctx.status);
  if (ctx.progress > 0)  // the OTA's progress, along the bottom edge
    canvas.hline(0, canvas.height() - 1, int(ctx.progress * float(canvas.width())), Rgb::hex(0x40ff40));
  canvas.set(int(ctx.rng.next() % uint32_t(canvas.width())), int(ctx.rng.next() % uint32_t(canvas.height())),
             Rgb::hex(0xffffff));
}

bool PlaceholderNotification::render(Canvas &canvas, const Notification &notification, const ScreenContext &ctx) {
  canvas.clear(Rgb::hex(0x000040));
  label(canvas, notification.text.c_str(), "");
  return ctx.elapsed_ms < (notification.timeout_ms ? notification.timeout_ms : 5000);
}

void PlaceholderClockView::render(Canvas &canvas, const WallClock &clock, const ViewContext &ctx) {
  canvas.clear();
  char text[8];
  std::snprintf(text, sizeof(text), "%02d:%02d", int(clock.hour), int(clock.minute));
  label(canvas, clock.valid ? text : "--:--", "");
}

// add<C>: C built from its options when it takes them (C(params)), else with none.
void @NAME@_screens_register(Registry &registry) {
  registry.screens().add<PlaceholderScreen>("@NAME@_screen");
  registry.notifications().add<PlaceholderNotification>("@NAME@_notification");
  registry.views<ClockView>().add<PlaceholderClockView>("@NAME@_clock");
}

}  // namespace @NS@
'''

EFFECTS_INIT = '''"""Effects of @TITLE@ (@W@ x @H@), registered in the zilloscope registry. Each effect has its own files (<type>.cpp,
<type>.h) and registration function (@NS@::register_<type>): the device compiles only the effects its YAML names,
the simulator all of them (its test bench)."""
import esphome.config_validation as cv
from esphome.components.zilloscope import registry

CODEOWNERS = []
DEPENDENCIES = ["zilloscope"]

_SIZE = registry.exactly(@W@, @H@)
# _effect(name, schema, extensions=None); extensions: those the effect uses ({"motion": registry.REQUIRED} or
# registry.OPTIONAL), none by default.
_effect = registry.effects_of("@NS@", _SIZE, __name__)


FILTER_SOURCE_FILES = registry.source_filter(__name__)

# speed: colour turns per minute.
_effect("gradient", cv.Schema({cv.Optional("speed"): cv.float_range(0.1, 60)}))

CONFIG_SCHEMA = cv.Schema({})
'''

PEN_H = '''#pragma once
// The pen of the effects of @TITLE@: the core's pen of pixel art (zilloscope_fx/pen.h: shapes, light, drawings in
// letters, 3 x 5 text), at this display's @W@ x @H@ and under the names of these effects.
#include "../zilloscope_fx/pen.h"

namespace @NS@ {

namespace pen = zilloscope::fx::pen;
using Pen = zilloscope::fx::Pen<@W@, @H@>;

}  // namespace @NS@
'''

GRADIENT_H = '''#pragma once
// Example effect made by tools/new_display.py: a rainbow sliding diagonally. Stateless: each frame is a function of
// the time since the effect started, so a late mirror draws the same pixels.
#include <cstdint>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"

namespace @NS@ {

class GradientEffect : public zilloscope::Effect {
 public:
  explicit GradientEffect(const zilloscope::Params &params);
  const char *type() const override { return "gradient"; }
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  uint32_t period_ms_;  // one turn of the colours
};

// Adds the "gradient" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_gradient(zilloscope::Registry &registry);

}  // namespace @NS@
'''

GRADIENT_CPP = '''#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "gradient.h"

#include <memory>

#include "pen.h"

namespace @NS@ {

using namespace zilloscope;

namespace {

// A colour of the wheel, 0 to 767.
Rgb wheel(uint32_t h) {
  h %= 768;
  const uint8_t v = uint8_t(h % 256);
  if (h < 256) return Rgb(uint8_t(255 - v), v, 0);
  if (h < 512) return Rgb(0, uint8_t(255 - v), v);
  return Rgb(v, 0, uint8_t(255 - v));
}

}  // namespace

GradientEffect::GradientEffect(const Params &params)
    : period_ms_(uint32_t(60000.0f / param_float(params, "speed", 6.0f))) {}

void GradientEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, Rng &rng) {
  const uint32_t shift = uint32_t(uint64_t(elapsed_ms % period_ms_) * 768 / period_ms_);
  Pen pen(canvas.data());  // straight on the canvas's bytes
  const int span = Pen::kWidth + Pen::kHeight;
  for (int y = 0; y < Pen::kHeight; y++) {
    uint8_t *q = pen.row(y);
    for (int x = 0; x < Pen::kWidth; x++, q += 3) Pen::write(q, wheel(uint32_t((x + y) * 768 / span) + shift));
  }
}

void register_gradient(Registry &registry) { registry.effects().add<GradientEffect>("gradient"); }

}  // namespace @NS@
'''

SHARED_YAML = '''# @TITLE@ on the zilloscope core: what the device and its simulator share (screens, modes, effects, names seen by
# Home Assistant). Made by tools/new_display.py; the hardware goes in its own file (e.g. @NAME@-esp32.yaml), which
# includes this one through packages. The screens are placeholders (components/@NAME@_screens).
external_components:
  - source: { type: local, path: ../../../../components }  # the core (root of the repository)
  - source: { type: local, path: ../components }           # @NAME@_screens, @NAME@_effects

zilloscope:
  project: @NAME@
  display_id: matrix
  time_id: ha_time
  width: @W@
  height: @H@
  default_mode: clock
  screens:
    splash: { type: @NAME@_screen, label: "@LABEL@", color: 0x001020, duration_ms: 3000 }
    waiting: { type: @NAME@_screen, label: WAITING, color: 0x100800 }
    notification: @NAME@_notification
    ota: { type: @NAME@_screen, label: OTA, color: 0x000010 }
    stream_waiting: { type: @NAME@_screen, label: E1.31 }
    stream_remote: { type: @NAME@_screen, label: LIVE, color: 0x100000 }
    offline: { type: @NAME@_screen, label: "OFF", color: 0x080808 }
  # Watts at full white, for the power estimate: LED count x 60 mA x 5 V for WS2812 (to be measured).
  full_white_watts: @WATTS@
  display_state_sensor:
    name: Display state
  display_notification_sensor:
    name: Display notification
  mode_sensor:
    name: Mode
  effect_sensor:
    name: Effect
  display_switch:
    name: Display
  brightness_number:
    name: Brightness
  notification_type:
    name: Notification type
  notification_text:
    name: Notification text
  notification_button:
    name: Send notification

zilloscope_mode:
  - platform: zilloscope_mode_clock
    name: clock
    view: @NAME@_clock
  - platform: zilloscope_mode_effects
    name: effects
  - platform: zilloscope_mode_paint
    name: paint  # drawn from the display's web page

# The paint extension: the paint mode above, the Paint tab of the page, its entities and services
# (components/zilloscope_paint/__init__.py).
zilloscope_paint:
  clear_button:
    name: Clear drawing
  image_count_sensor:
    name: Paint images

# The display's own web page (http://<display>/); ESPHome's interface in a tab. On the device, set
# power_save_mode: none in the hardware's wifi: block (the page's latency); the hardware YAML may add
# brightness_light, mirror, gallery and storage (components/zilloscope_web/__init__.py).
zilloscope_web:

zilloscope_effects:
  - gradient: { name: gradient }
'''

CLAUDE_MD = '''# @TITLE@: instructions for Claude

Display project, @W@ × @H@, on the zilloscope core (`CLAUDE.md` at the root of the repository: its rules apply here).
Skeleton made by `tools/new_display.py` (skill `new-display`).

- Screens, views and effects of this size: `esphome/components/@NAME@_screens/` and `@NAME@_effects/`
  (namespace `@NS@`); one `<type>.cpp` / `<type>.h` file and one `register_<type>` function per effect; they draw
  with `@NAME@_effects/pen.h`, the core's pen of pixel art at this size.
- YAML shared by the device and the simulator: `esphome/devices/@NAME@.yaml`; the hardware in a separate file.
- Simulator: skill `simulator` (`tools/simulator.py @NAME@ build`, `run`, `test`); ports in
  `esphome/devices/@NAME@.simulator.json`.
- Effects: skill `new-effect`, and the core's sheet on fast effects, `components/zilloscope_fx/PERFORMANCE.md`, read
  before designing one (what costs on the ESP32, how to make it cheaper, the measurement on the display's chip).
- Language: as the root's `CLAUDE.md` says.
'''

README_MD = '''# @TITLE@

A @W@ × @H@ display on the zilloscope core. Skeleton made by `tools/new_display.py`: the screens are placeholders (one
`@NAME@_screen` type for every slot), a single example effect (`gradient`).

| Folder | Content |
|---|---|
| `esphome/components/@NAME@_screens/` | screens (one per slot), notification, views of the modes |
| `esphome/components/@NAME@_effects/` | effects, a pair of files per effect; `pen.h`, the core's pen at this size |
| `esphome/devices/@NAME@.yaml` | shared YAML: screens, modes, effects, entities seen by Home Assistant |
| `esphome/devices/@NAME@.simulator.json` | ports of the simulator, mDNS, look of the LEDs |

To do: draw the screens, add the effects, write the hardware's YAML, then the Home Assistant dashboard and the add-on's
entry (skill `new-display`).
'''


def used_ports(root: Path = ROOT):
    files = list(root.glob("projects/*/esphome/devices/*.simulator.json")) + list(
        root.glob("tests/esphome/devices/*.simulator.json"))
    ports = {"port": [], "api_port": [], "e131_port": [], "web_port": [], "mac": []}
    for path in files:
        data = json.loads(path.read_text(encoding="utf-8"))
        for key in ("port", "api_port", "e131_port"):
            if key in data:
                ports[key].append(int(data[key]))
        if "port" in data:  # the display's own page: port + 10 unless set (web/simulator/server/main.ts)
            ports["web_port"].append(int(data.get("web_port", int(data["port"]) + 10)))
        # The simulator's MAC identifies it in Home Assistant: 02:5A:53:00:00:01 when absent (sim/port/sim.cpp).
        ports["mac"].append(int(data.get("mac", "02:5A:53:00:00:01").replace(":", ""), 16))
    return ports


def free_page_port(ports: dict) -> int:
    """The simulator page's port: after the others, and its web page's (port + 10) free too"""
    taken = set(ports["port"]) | set(ports["web_port"]) | set(ports["api_port"])
    port = max(ports["port"] or [8770]) + 1
    while port in taken or port + 10 in taken:
        port += 1
    return port


def main():
    zstool.start(sys.argv, host=True)
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("name", help="project name: lower case, digits, underscores (also the ESPHome name)")
    parser.add_argument("--size", required=True, help="WIDTHxHEIGHT in pixels, e.g. 64x32")
    parser.add_argument("--title", help="display name in the documents (default: the name, capitalised)")
    parser.add_argument("--dry-run", action="store_true", help="list the files, write nothing")
    parser.add_argument("--root", type=Path, default=ROOT, help=argparse.SUPPRESS)  # the tests: another repository
    args = parser.parse_args()
    root = args.root.resolve()

    name = args.name
    if not NAME.match(name) or name in ("testbed", "zilloscope") or name.startswith("zilloscope"):
        sys.exit(f"'{name}': expected lower case letters, digits and underscores, not a core name")
    if name in CPP_KEYWORDS:
        sys.exit(f"'{name}': a C++ keyword, and the name is the project's C++ namespace")
    size = re.fullmatch(r"(\d+)x(\d+)", args.size)
    if not size or not all(1 <= int(v) <= 1024 for v in size.groups()):
        sys.exit(f"'{args.size}': expected WIDTHxHEIGHT, e.g. 64x32")
    width, height = (int(v) for v in size.groups())
    title = args.title or name.replace("_", " ").title()
    if not TITLE.match(title):
        sys.exit(f"--title {title!r}: 1 to 40 printable characters, without double quotes, backquotes or backslashes")
    project = root / "projects" / name
    if project.exists():
        sys.exit(f"{project} exists: nothing written")

    ports = used_ports(root)
    simulator = {
        "port": free_page_port(ports),
        "api_port": max(ports["api_port"] or [6054]) + 1,
        "e131_port": max(ports["e131_port"] or [5558]) + 10,
        "mdns": False,
        "mac": ":".join(f"{max(ports['mac'] or [0x025A53000001]) + 1:012X}"[i:i + 2] for i in range(0, 12, 2)),
    }
    values = {
        "@NAME@": name,
        "@NS@": name,
        "@TITLE@": title,
        "@W@": str(width),
        "@H@": str(height),
        "@LABEL@": title.upper()[:12],
        "@WATTS@": str(round(width * height * 0.06 * 5)),
    }

    def fill(template):
        for key, value in values.items():
            template = template.replace(key, value)
        return template

    components = project / "esphome" / "components"
    files = {
        components / f"{name}_screens" / "__init__.py": SCREENS_INIT,
        components / f"{name}_screens" / "screens.h": SCREENS_H,
        components / f"{name}_screens" / "screens.cpp": SCREENS_CPP,
        components / f"{name}_effects" / "__init__.py": EFFECTS_INIT,
        components / f"{name}_effects" / "pen.h": PEN_H,
        components / f"{name}_effects" / "gradient.h": GRADIENT_H,
        components / f"{name}_effects" / "gradient.cpp": GRADIENT_CPP,
        project / "esphome" / "devices" / f"{name}.yaml": SHARED_YAML,
        project / "esphome" / "devices" / f"{name}.simulator.json": json.dumps(simulator, indent=2) + "\n",
        project / "CLAUDE.md": CLAUDE_MD,
        project / "README.md": README_MD,
    }
    # Written into a folder of its own, renamed at the end: a failure halfway leaves no partial project behind
    staging = project.with_name(f".{name}.partial")
    if not args.dry_run:
        shutil.rmtree(staging, ignore_errors=True)
    try:
        for path, template in files.items():
            print(f"{'would write' if args.dry_run else 'write'} {path.relative_to(root)}")
            if not args.dry_run:
                target = staging / path.relative_to(project)
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_text(fill(template), encoding="utf-8", newline="\n")
        if not args.dry_run:
            os.replace(staging, project)
    finally:
        shutil.rmtree(staging, ignore_errors=True)
    print(f"{name}: {width} x {height}, simulator page {simulator['port']}, API {simulator['api_port']}, "
          f"E1.31 {simulator['e131_port']}, MAC {simulator['mac']}, mDNS off")
    if not args.dry_run:
        print(f"next: tools/simulator.py {name} build")


if __name__ == "__main__":
    main()

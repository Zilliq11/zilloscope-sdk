#!/usr/bin/env python3
"""Runs the unit tests of the tools (tests/tools/) and of the core's type registry (tests/registry/, with ESPHome's
Python), then builds and runs the native tests of the shared code in
build/native/: E1.31 packets (tests/e131-packets/packets.txt, written and read byte for byte by the cast, the
simulator, the relay and the display), placement and the arbitration scenarios shared with the relay
(tests/e131-arbitration/);
the controller and its stream mode with the test project (tests/test_project.h), at 35 x 25 and 192 x 64; the
Zillominee's effects (fire against its original, aquarium stateless); the web channel's protocol and its features,
with the messages they share with the page and the relay (tests/web-channel/vectors.txt, and the JSON payloads of
payloads.txt next to it); the paint
operations (tests/paint/vectors.txt); the drawing kit (text decoding, alignment and clipping, colours, sine,
generator, gradient); the brick breaker of the kit (every level cleared in time); its field of rocks (every wave clear
in time, a ship that knows how to fly); its Game of Life
(known patterns, colonies, light); the levels of Megazillo's platform game (every one can be won); the
raids of its shooter (a pilot that knows how to fly, a boss that ends in time); its trains (any of them in any
landscape, a frame drawn alone the same as the one played); the rounds of its bombers (one winner, in time, each colour
as often); its screen savers (each one drawn alone the same as played, their turn, the corner, the way out of the maze);
its marble run (no marble leaves its way nor touches another); its fireworks (a frame drawn alone the same as the one
played, no step with too many sparks, every kind of shell); the stages of its racer (no vehicle ever touches ours, the
grand prix always ends first, a frame drawn alone the same as the one played); the games of its gold runner (every one
won in time, nobody inside a brick, a mirror that joins late shows the same); the rounds of its light bikes (one
winner, in time, nobody through a wall, each colour as often); the runs of its speedster (the gate reached in time,
never under the ground nor stuck, every ring of the pipe and no bomb, a frame drawn alone the same as the one played);
the games of its blocks (one winner, in time, no piece over another, a full line always goes, the grey lines sent are
the ones received, each side as often, a frame drawn alone the same as the one played);
the games of its demons (every map whole, the gate reached in time with every demon dead, nobody in a wall, a frame
drawn alone the same as the one played);
the races of its tiny racers (one winner, in time, nobody off the road nor out of the picture while they lead, nothing
lying on a road, each driver as often, a frame drawn alone the same as the one played);
the levels of its muncher (every maze whole, without a dead end, the same on both sides, every crumb eaten in time with a
life left, or for one level in eight the last life lost with little left to eat, nobody through a wall, whoever is
caught comes home, a frame drawn alone the same as the one played);
its warp (the usual jump as it was, the ludicrous one never backwards, whole tartans, a frame drawn alone the same as
the one played);
the battles of its artillery (one winner, in time, each team as often, nobody inside the ground nor in the air, the
points only go down, no shell without an end, a frame drawn alone the same as the one played);
the rounds of its crossing (every animal home in time, nobody under a vehicle nor in the water, whoever is bumped starts
again, as many animals as asked, a frame drawn alone the same as the one played);
the levels of its dungeon (a way to the stairs with its door, its chest and its two fights, in time, nobody through a
wall nor a shut door, nobody dies, a frame drawn alone the same as the one played);
its storm (lightning in every round, never more flashes than strikes, no two signs that say the same, the three places in
turn, a frame drawn alone the same as the one played);
its vu meter (the needle, the peak, the lamps and the tape each in its time, no level that breaks it, a mirror that
takes its snapshot draws the same frames);
its demo (every chapter of its two styles in turn, a chapter kept alone, any words or none in its scrollers, a frame
drawn alone the same as the one played);
the levels of its rescue (every gnome home in time, nobody inside the rock, in the air nor in the water, a job given
once, every kind of job seen, a frame drawn alone the same as the one played);
the days of its koi pond (nothing jumps from a step to the next, the season changes behind a whole mist, lanterns by
night only, every carp at every meal, a frame drawn alone the same as the one played);
its orrery (every body in turn, the names and the figures those of its art, no jump from a step to the next, no map
painted late, a frame drawn alone the same as the one played);
the jobs of its getaway (the paint shop reached in time, the road block leapt over, the police always behind, nobody
under a vehicle, no jump of the eye, a frame drawn alone the same as the one played);
the songs of its fretboard (the notes in order, none on a string still held, the score only goes up, the power in a
chorus, the neck hides what is behind it, a frame drawn alone the same as the one played);
its war room (every missile leaves from a land and falls on another one, in time and on the display; its film dark at the
cuts and white at the blast; a frame drawn alone the same as the one played, in each style);
its beach (Nessie once a minute, in each of her outfits, never still nor back, every figure with room in its picture, a frame
drawn alone the same as the one played, in each scene);
its ducks (every pose and every costume has room in its picture, every option is seen, a frame drawn alone the same as
the one played, in each style);
its llamas (every visit within its time, no llama that jumps from a step to the next, the baby's three laps around its
mother, a frame drawn alone the same as the one played, in each style);
the core's contracts (tests/contracts_test.cpp: the text of a value by a format,
tests/format/vectors.txt), natively and built to WebAssembly in build/wasm/ (Emscripten, run by Node); the pixel witnesses and the late mirror of each project (--record-witness rewrites the
witnesses after a deliberate change). Then the add-on's Rust tests (cargo test in addon/: the relay, its web channel
client against the same shared messages, the messages it exchanges with the cards and its gallery's list
(tests/relay-card/vectors.txt), the same arbitration scenarios; the cast; then clippy and cargo fmt --check), the
Home Assistant integrations' tests (pytest in integrations/<name>/, with their own venv), and in
web/ the TypeScript tests (npm test:
the page's paint operations and its web channel messages against the same vectors, the card's relay link and the
page's gallery against the relay's) and the type check (npm run check: the card, the page, the simulator).

A suite that cannot run here (no cargo, no web/node_modules) is skipped and listed at the end; with --strict, or the
CI variable set, a skipped suite fails the run.

    tools/run_tests.py [--record-witness] [--strict] [--sanitize]

--sanitize: the native tests built with AddressSanitizer and UndefinedBehaviorSanitizer (CMake's ZS_SANITIZE,
in build/native-sanitize/), slower."""
import json
import os
import shutil
import subprocess
import sys

import zstool
from zstool import ROOT, toolchain
from zstool.locate import WINDOWS, emsdk_environment, ha_test_python, require_esphome_python
from zstool.run import run

USAGE = "usage: run_tests.py [--record-witness] [--strict] [--sanitize]"

# The suites that could not run, with why: listed at the end of the run
skipped: list[str] = []


def skip(suite: str, why: str) -> None:
    skipped.append(suite)
    print(f"{suite}: skipped ({why})", flush=True)


def finish(strict: bool) -> None:
    """The run's last line: the skipped suites, which fail it when strict."""
    if not skipped:
        print("all suites ran", flush=True)
        return
    line = f"skipped: {', '.join(skipped)}"
    if strict:
        raise SystemExit(line + " (--strict or CI: a suite that did not run fails the run)")
    print(line, flush=True)


def unittest_suite(suite: str, python, folder) -> None:
    """A folder of Python unit tests: one line when they pass, their whole output when they fail."""
    result = quiet(suite, [python, "-m", "unittest", "discover", "-q", "-s", folder], ROOT)
    ran = next((line for line in result.stderr.splitlines() if line.startswith("Ran ")), "")
    print(f"{suite}: {ran.removeprefix('Ran ').split(' in ')[0]}, 0 failure(s)", flush=True)


# The pixel witnesses (tests/witness_test.cpp): name, configuration (a YAML of the project), scenario, witness.
WITNESSES = [
    ("megazillo", "projects/megazillo/esphome/devices/megazillo.yaml",
     "projects/megazillo/tests/witness/scenario.txt", "projects/megazillo/tests/witness/megazillo-port.witness"),
    # Its tiles mode (its view megazillo_tiles).
    ("megazillo", "projects/megazillo/esphome/devices/megazillo.yaml",
     "projects/megazillo/tests/witness/tiles.txt", "projects/megazillo/tests/witness/megazillo-tiles.witness"),
    # Its media mode (its view megazillo_media).
    ("megazillo", "projects/megazillo/esphome/devices/megazillo.yaml",
     "projects/megazillo/tests/witness/media.txt", "projects/megazillo/tests/witness/megazillo-media.witness"),
    # Its flights mode (its view megazillo_flights): the radar and the cards together, then each alone.
    ("megazillo", "projects/megazillo/esphome/devices/megazillo.yaml",
     "projects/megazillo/tests/witness/flights.txt", "projects/megazillo/tests/witness/megazillo-flights.witness"),
    ("megazillo_flights_alone", "projects/megazillo/tests/witness/flights-alone/megazillo.yaml",
     "projects/megazillo/tests/witness/flights-alone/flights.txt",
     "projects/megazillo/tests/witness/flights-alone/megazillo.witness"),
    ("zillominee", "projects/zillominee/esphome/devices/zillominee.yaml",
     "projects/zillominee/tests/witness/scenario.txt", "projects/zillominee/tests/witness/zillominee.witness"),
    # The tiles mode (its view zillominee_tiles), which its device leaves out.
    ("zillominee_tiles", "projects/zillominee/tests/witness/tiles/zillominee.yaml",
     "projects/zillominee/tests/witness/tiles.txt", "projects/zillominee/tests/witness/tiles/zillominee.witness"),
    # Its media mode (its view zillominee_media).
    ("zillominee", "projects/zillominee/esphome/devices/zillominee.yaml",
     "projects/zillominee/tests/witness/media.txt", "projects/zillominee/tests/witness/zillominee-media.witness"),
    # Its flights mode (its view zillominee_flights): the radar and its flyover, then the card.
    ("zillominee", "projects/zillominee/esphome/devices/zillominee.yaml",
     "projects/zillominee/tests/witness/flights.txt", "projects/zillominee/tests/witness/zillominee-flights.witness"),
    ("zillominee_flights_card", "projects/zillominee/tests/witness/flights-card/zillominee.yaml",
     "projects/zillominee/tests/witness/flights.txt",
     "projects/zillominee/tests/witness/flights-card/zillominee.witness"),
    *((f"zillominee_{style}", f"projects/zillominee/tests/witness/styles-{style}/zillominee.yaml",
       "projects/zillominee/tests/witness/styles.txt", f"projects/zillominee/tests/witness/styles-{style}/zillominee.witness")
      for style in ("icon", "big")),
    # The core's test display: its effects drawing compiled icons (icons.py, icon.h).
    ("testbed", "tests/esphome/devices/testbed.yaml", "tests/esphome/witness/icons.txt",
     "tests/esphome/witness/testbed-icons.witness"),
    # Its tiles mode (tiles_mode.h): rotation, transitions, change animations.
    ("testbed", "tests/esphome/devices/testbed.yaml", "tests/esphome/witness/tiles.txt",
     "tests/esphome/witness/testbed-tiles.witness"),
    # Its media mode (media_mode.h): the players shown, the position, the volume, the "nothing playing" screen.
    ("testbed", "tests/esphome/devices/testbed.yaml", "tests/esphome/witness/media.txt",
     "tests/esphome/witness/testbed-media.witness"),
    # Its flights mode (flights_mode.h): the states, the aircraft moved and blended, the cards, the radar kit.
    ("testbed", "tests/esphome/devices/testbed.yaml", "tests/esphome/witness/flights.txt",
     "tests/esphome/witness/testbed-flights.witness"),
    # Its cards changed by the dissolve transition, whose pixels come in an order drawn from a seed.
    ("testbed_flights_dissolve", "tests/esphome/witness/flights-dissolve/testbed.yaml",
     "tests/esphome/witness/flights.txt", "tests/esphome/witness/flights-dissolve/testbed.witness"),
]
# A mirror joining each effect late (tests/join_test.cpp), per witness configuration with effects: the effects known
# to diverge, a fault to be fixed (an effect whose state outlives the controller's replay); none for now.
JOINS = [
    ("megazillo", []),
    ("zillominee", []),
]


def quiet(suite: str, args, cwd) -> subprocess.CompletedProcess:
    """Runs a suite's command: its whole output when it fails."""
    result = subprocess.run(args, cwd=cwd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if result.returncode != 0:
        print(result.stdout + result.stderr, file=sys.stderr)
        raise SystemExit(f"{suite}: tests fail")
    return result


def rust_tests() -> None:
    """cargo test in addon/ (the relay, the cast, what they share), then clippy and the format (addon/rustfmt.toml), as
    build_addon.py before a deployment: a warning fails here, not when deploying. One line when they pass; skipped
    without cargo."""
    if shutil.which("cargo") is None:
        skip("rust", "no cargo: the Rust of addon/rust-toolchain.toml, or the toolchain's image")
        return
    result = quiet("rust", ["cargo", "test", "--locked"], ROOT / "addon")
    counts = [line.split()[3] for line in result.stdout.splitlines() if line.startswith("test result: ok.")]
    quiet("rust (clippy)", ["cargo", "clippy", "--quiet", "--locked", "--all-targets", "--", "-D", "warnings"],
          ROOT / "addon")
    quiet("rust (cargo fmt --check: run cargo fmt in addon/)", ["cargo", "fmt", "--check"], ROOT / "addon")
    print(f"rust: {sum(int(count) for count in counts)} tests, 0 failure(s), clippy and format clean", flush=True)


def integration_tests() -> None:
    """pytest in each Home Assistant integration (integrations/<name>/), with the Python of their own venv: one line
    each when they pass; skipped without that venv."""
    python = ha_test_python()
    if python is None:
        skip("integrations", "no venv for them: integrations/zilloscope-flights/requirements_test.txt says how")
        return
    for folder in sorted(path.parent for path in (ROOT / "integrations").glob("*/pyproject.toml")):
        suite = f"integration {folder.name}"
        # Without pytest-sugar's drawing and without a .pytest_cache in the repository.
        result = quiet(suite, [python, "-m", "pytest", "-q", "-p", "no:sugar", "-p", "no:cacheprovider"], folder)
        summary = result.stdout.strip().splitlines()[-1].strip("= ")
        print(f"{suite}: {summary.split(' in ')[0]}", flush=True)


def web_tests() -> None:
    """npm test then npm run check in web/: one line when they pass; skipped without node_modules."""
    if not (ROOT / "web" / "node_modules").is_dir():
        skip("web", "no web/node_modules: npm ci in web/")
        return
    npm = toolchain.tool("npm")
    result = quiet("web", [npm, "test"], ROOT / "web")
    passed = next((line for line in result.stdout.splitlines() if line.startswith("# pass ")), "# pass ?")
    print(f"web: {passed.removeprefix('# pass ')} tests, 0 failure(s)", flush=True)
    quiet("web types", [npm, "run", "check"], ROOT / "web")
    print("web types: tsc, 0 error(s)", flush=True)


def wasm_contracts() -> None:
    """The core's contracts (tests/contracts_test.cpp) built by Emscripten in build/wasm/ (as tools/build_wasm.py
    configures it) and run by Node: skipped without emsdk."""
    try:
        environment = emsdk_environment()
    except SystemExit as error:
        skip("contracts, WebAssembly", str(error))
        return
    emcmake = shutil.which("emcmake", path=environment.get("PATH")) or "emcmake"
    generator = ["-G", "Ninja"] if shutil.which("ninja", path=environment.get("PATH")) else []
    build = toolchain.build_dir(ROOT / "build" / "wasm")
    run([emcmake, "cmake", "-S", ROOT, "-B", build, *generator, "-DCMAKE_BUILD_TYPE=Release"],
        quiet=True, env=environment)
    run(["cmake", "--build", build, "--target", "zs_contracts_test"], quiet=True, env=environment)
    node = environment.get("EMSDK_NODE") or shutil.which("node", path=environment.get("PATH")) or "node"
    result = quiet("contracts, WebAssembly", [node, build / "zs_contracts_test.js", ROOT / "tests"], ROOT)
    print("contracts, WebAssembly: " + result.stdout.strip().splitlines()[-1].removeprefix("contracts: "), flush=True)


def native_tests(build) -> list:
    """The commands of CMakeLists.txt's add_test, in its order (ctest's own listing): run here rather than by ctest,
    for each test's summary line."""
    listing = subprocess.run(["ctest", "--show-only=json-v1"], cwd=build, capture_output=True, text=True,
                             encoding="utf-8", errors="replace")
    if listing.returncode != 0:
        print(listing.stdout + listing.stderr, file=sys.stderr)
        raise SystemExit("ctest cannot list the native tests")
    commands = [test["command"] for test in json.loads(listing.stdout).get("tests", []) if test.get("command")]
    if not commands:
        raise SystemExit("no native test in CMakeLists.txt's add_test")
    return commands


def main(argv) -> None:
    zstool.start(sys.argv)
    if any(arg not in ("--record-witness", "--strict", "--sanitize") for arg in argv):
        raise SystemExit(USAGE)
    strict = "--strict" in argv or bool(os.environ.get("CI"))
    toolchain.prepare()  # in the toolchain's image: web/node_modules as package-lock.json says
    unittest_suite("tools", sys.executable, ROOT / "tests" / "tools")  # the standard library only
    python = require_esphome_python()
    unittest_suite("registry", python, ROOT / "tests" / "registry")  # the core's type registry, with ESPHome
    unittest_suite("icons", python, ROOT / "tests" / "icons")  # the tiles mode's icons, with ESPHome's Pillow
    sanitize = "--sanitize" in argv
    build = toolchain.build_dir(ROOT / "build" / ("native-sanitize" if sanitize else "native"))

    # The configurations the witnesses replay on (build/witness/<name>/<project>/, apart from the simulators').
    for name, yaml, _, _ in WITNESSES:
        run([python, ROOT / "tools" / "gen_config.py", "--out", build.parent / "witness" / name, ROOT / yaml],
            quiet=True)
    generator = ["-G", "Ninja"] if shutil.which("ninja") else []
    run(["cmake", "-S", ROOT, "-B", build, *generator, "-DCMAKE_BUILD_TYPE=Debug",
         f"-DZS_SANITIZE={'ON' if sanitize else 'OFF'}",
         f"-DZS_WERROR={'ON' if toolchain.inside() or strict else 'OFF'}"], quiet=True)
    run(["cmake", "--build", build])

    def test(name, *args):
        run([build / (name + (".exe" if WINDOWS else "")), *args])

    for command in native_tests(build):  # CMakeLists.txt's add_test: the one list
        run(command)
    for name, diverging in JOINS:
        test(f"zs_{name}_join_test", *(["--diverging", ",".join(diverging)] if diverging else []))
    for name, _, scenario, witness in WITNESSES:
        test(f"zs_{name}_witness_test", ROOT / scenario, ROOT / witness,
             *(["--record"] if "--record-witness" in argv else []))
    wasm_contracts()
    rust_tests()
    integration_tests()
    web_tests()
    finish(strict)


if __name__ == "__main__":
    main(sys.argv[1:])

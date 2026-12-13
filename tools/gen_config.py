#!/usr/bin/env python3
"""Generates the configuration of a display for its simulator and its mirrors, from its shared YAML.

    tools/gen_config.py projects/zillominee/esphome/devices/zillominee.yaml   (it runs itself with the tools' venv)

The shared YAML (zilloscope:, zilloscope_mode:, zilloscope_effects:, no hardware) is validated by ESPHome itself,
with the schemas of the core and of the project, wrapped in a stand-in hardware built in memory (nothing is
written next to the YAML). The result goes to build/generated/<project>/:

- zilloscope_config.h: the same calls as the ESPHome binding (set_screen, add_mode, add_effect, the registration
  functions), compiled into the simulator and the mirrors of the project;
- config.json: what the Node server needs (size, names and icons of the entities, fingerprint, the catalog of
  the page's test bench: the compiled types and their options, catalog.catalog; and with zilloscope_web, the
  features of the display's web page).

The fingerprint identifies the configuration and the version of the code that draws it (registry.code_digest): a
mirror built from another YAML or from other sources than the device's can tell.

With --check, ESPHome also generates the device's main.cpp in memory (nothing written): its set_screen, add_mode and
add_effect calls must be the generated header's, and its settings (set_size, set_seed...) those of controller_config(),
else the simulator would not run what the device runs.
"""
import argparse
import json
import logging
import re
import sys
from pathlib import Path

import zstool
from zstool import ROOT

TEMPLATE_NAME = ".zilloscope-gen.yaml"  # never written: the stand-in device lives in memory


def cpp_string(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def cpp_params(params):
    """The Params literal of a configuration call, written as ESPHome writes the device's (registry.params_expression:
    its escapes, octal for a tab or a line break), so that --check compares the same text."""
    from esphome.cpp_generator import cpp_string_escape

    items = ", ".join(f"{{{cpp_string_escape(k)}, {cpp_string_escape(v)}}}" for k, v in sorted(params.items()))
    return f"zilloscope::Params{{{items}}}"


def stand_in_hardware(project, block):
    """The hardware around the shared YAML, only for its validation: an ESP32 and an addressable display of the
    configured size, with the ids the zilloscope: block uses."""
    from esphome.const import CONF_DISPLAY_ID, CONF_HEIGHT, CONF_TIME_ID, CONF_WIDTH

    width, height = int(block[CONF_WIDTH]), int(block[CONF_HEIGHT])
    hardware = {
        "esphome": {"name": f"{project}-gen"},
        "esp32": {"board": "esp32dev", "framework": {"type": "esp-idf"}},
        "wifi": {"ssid": "zilloscope-gen", "password": "zilloscope-gen"},
        "api": {"custom_services": True, "homeassistant_states": True},
        "light": [
            {
                "platform": "esp32_rmt_led_strip",
                "id": "zilloscope_gen_light",
                "pin": "GPIO25",
                "num_leds": width * height,
                "chipset": "WS2812",
                "channel_colors": "GRB",
            }
        ],
        "display": [
            {
                "platform": "addressable_light",
                "id": str(block[CONF_DISPLAY_ID]),
                "addressable_light_id": "zilloscope_gen_light",
                "width": width,
                "height": height,
                "update_interval": "60s",
            }
        ],
    }
    if CONF_TIME_ID in block:
        hardware["time"] = [{"platform": "homeassistant", "id": str(block[CONF_TIME_ID])}]
    return hardware


def validate(shared):
    """The validated configuration of the shared YAML, or exits with ESPHome's errors."""
    from esphome import yaml_util
    from esphome.config import strip_default_ids, validate_config
    from esphome.core import CORE

    CORE.config_path = shared.parent / TEMPLATE_NAME
    config = yaml_util.load_yaml(shared)
    block = config.get("zilloscope")
    if not isinstance(block, dict):
        sys.exit(f"{shared}: no zilloscope: block")
    project = shared.stem
    for key, value in stand_in_hardware(project, block).items():
        config.setdefault(key, value)
    result = validate_config(config, {})
    CORE.config = result
    if result.errors:
        result = strip_default_ids(result)
        for error in result.errors:
            path = " > ".join(str(p) for p in error.path)
            print(f"{shared}: [{path}] {error.msg}", file=sys.stderr)
        sys.exit(1)
    return project, result


CALL = re.compile(r"(set_screen|add_remote_icon|add_mode|add_effect|add_extension)\((.*)\);$")


def esphome_calls():
    """The configuration calls of the device's main.cpp, generated in memory by ESPHome."""
    from esphome.__main__ import generate_cpp_contents
    from esphome.core import CORE

    generate_cpp_contents(CORE.config)
    calls = []
    for line in CORE.cpp_main_section.splitlines():
        match = CALL.search(line.strip())
        if match:
            calls.append(f"{match.group(1)}({match.group(2)});")
    return calls


# The device's setters of the controller's settings, and the settings each one gives (registry.configuration).
SETTERS = {
    "set_size": ("width", "height"),
    "set_default_mode": ("default_mode",),
    "set_splash": ("splash",),
    "set_waiting_min_ms": ("waiting_min_ms",),
    "set_seed": ("seed",),
    "set_e131_universe": ("e131_universe",),
    "set_ha_grace_ms": ("ha_grace_ms",),
    "set_full_white_watts": ("full_white_watts",),
    "set_power_gamma": ("power_gamma",),
    "set_max_watts": ("max_watts",),
    "set_max_brightness": ("max_brightness",),
    "set_capabilities": ("capabilities",),
}
# The settings left out of registry.configuration when they hold their default (so that the fingerprint of a display
# without them stays what it was), and that default.
# ha_grace_ms: registry.HA_GRACE_MS, ControllerConfig::ha_grace_ms (tests/tools/test_core_tables.py).
OPTIONAL_SETTINGS = {"capabilities": 0, "ha_grace_ms": 300000}
# The device's setter of the extensions' settings, one call per setting (registry.extension_settings).
EXTENSION_PARAM = re.compile(r'->set_extension_param\(("(?:[^"\\]|\\.)*"), ("(?:[^"\\]|\\.)*"), ("(?:[^"\\]|\\.)*")\);')


def cpp_value(text):
    """A literal of main.cpp as Python: "time", true, 3000, 158.0f."""
    text = text.strip()
    if text.startswith('"'):
        return json.loads(text)
    if text in ("true", "false"):
        return text == "true"
    return float(text.rstrip("fF")) if any(c in text for c in ".eE") else int(text, 0)


def settings_differences(main, settings):
    """The settings the device's main.cpp sets otherwise than the simulator's, as lines."""
    differences = []
    for setter, keys in SETTERS.items():
        match = re.search(rf"->{setter}\((.*)\);", main)
        if not match:
            differences.append(f"{setter}: not called by the device")
            continue
        values = [cpp_value(v) for v in re.split(r",(?=(?:[^\"]*\"[^\"]*\")*[^\"]*$)", match.group(1))]
        for key, value in zip(keys, values):
            ours = settings.get(key, OPTIONAL_SETTINGS[key]) if key in OPTIONAL_SETTINGS else settings[key]
            same = abs(value - ours) < 1e-6 if isinstance(ours, float) else value == ours
            if not same:
                differences.append(f"{key}: device {value!r}, simulator {ours!r}")
    device = {}
    for match in EXTENSION_PARAM.finditer(main):
        name, key, value = (json.loads(group) for group in match.groups())
        device.setdefault(name, {})[key] = value
    if device != settings.get("extensions", {}):
        differences.append(f"extensions: device {device!r}, simulator {settings.get('extensions', {})!r}")
    return differences


def check(calls, project, fingerprint, settings, icons=""):
    """Exits with the differences if the device's calls are not the generated ones (order included), if it sets
    other settings, if it would publish another project or fingerprint, or compile other icons."""
    ours = [CALL.search(call.removeprefix("controller.")) for call in calls]
    ours = [f"{m.group(1)}({m.group(2)});" for m in ours]
    device = esphome_calls()
    from esphome.core import CORE

    identity = re.search(r'set_identity\("([^"]*)", "([^"]*)"\)', CORE.cpp_main_section)
    if not identity or identity.groups() != (project, fingerprint):
        sys.exit(f"check: the device publishes {identity.groups() if identity else 'no identity'}, "
                 f"not ({project!r}, {fingerprint!r})")
    differences = settings_differences(CORE.cpp_main_section, settings)
    # The icons (icons.source): the same arrays among the device's globals, registered when the simulator does.
    registered = "zilloscope_icons::register_icons(" in CORE.cpp_main_section
    if (icons and icons.strip() not in CORE.cpp_global_section) or registered != bool(icons):
        differences.append("its icons are not the simulator's")
    if differences:
        sys.exit("check: the device's settings differ: " + "; ".join(differences))
    if device == ours:
        print(f"check: the device and the simulator make the same {len(ours)} calls and settings, "
              f"fingerprint {fingerprint}")
        return
    import difflib

    print("check: the device's calls differ from the generated ones", file=sys.stderr)
    for line in difflib.unified_diff(device, ours, "device (main.cpp)", "simulator (zilloscope_config.h)", lineterm=""):
        print(line, file=sys.stderr)
    sys.exit(1)


def generate(shared, out_root, check_device=False):
    stem, config = validate(shared)
    from esphome.components.zilloscope import catalog, registry
    from esphome.components.zilloscope_web import page_tabs

    # The test bench offers every type of the display's components, used or not (catalog.py).
    registry.discover()
    lab = catalog.lab_registers(config, registry.configuration(config))

    # The same calls, registrations and fingerprint as the ESPHome binding (registry.configuration).
    identity = registry.configuration(config)
    project, settings, registers, fingerprint = (identity.project, identity.settings, identity.registers,
                                                 identity.fingerprint)
    # The implementations of the extensions the display compiles (extension.h): on the device each binding registers
    # its capability's; here all of them, the simulator bringing its own hardware. Not in the fingerprint: which
    # extensions a display compiles already is (its capabilities).
    registers = [*registers, *registry.extension_registers(config)]
    if project != stem:
        sys.exit(f"{shared}: project '{project}' must be the file's name ({stem}.yaml)")
    modes = config.get("zilloscope_mode", [])
    effects = config.get("zilloscope_effects", [])
    calls = [f"controller.{method}({cpp_string(name)}, {cpp_string(kind)}, {cpp_params(params)});"
             for method, name, kind, params in identity.calls]
    # The extensions without hardware, added after the screens and the downloaded icons, as the core's binding does
    # (its to_code).
    screens = sum(1 for call in identity.calls if call[0] in ("set_screen", "add_remote_icon"))
    calls[screens:screens] = [f"controller.add_extension({cpp_string(name)});"
                              for name in registry.added_extensions(config)]
    # The LED look of the simulator page and of the card, by default (<project>.simulator.json, "led").
    simulator_file = shared.parent / f"{stem}.simulator.json"
    led = json.loads(simulator_file.read_text(encoding="utf-8")).get("led", {}) if simulator_file.exists() else {}

    out = out_root / project
    out.mkdir(parents=True, exist_ok=True)
    source = shared.resolve().relative_to(ROOT) if shared.resolve().is_relative_to(ROOT) else shared
    if check_device:  # before writing: a failed check leaves the outputs as they were
        check(calls, project, fingerprint, settings,
              registry.icons_module().source(identity.icons) if identity.icons else "")
    write_if_changed(out / "zilloscope_config.h",
                     header(project, source, settings, registers, calls, fingerprint, led, lab,
                            page_tabs(config), registry.icons_module().source(identity.icons) if identity.icons else "")
                     + extension_tables(registry.configured_entities(config), registry.extension_services(config)))
    description = {
        "project": project,
        "source": str(source),
        "fingerprint": fingerprint,
        "code": identity.code,
        "led": led,
        **settings,
        "modes": [mode["name"] for mode in modes],
        "effects": [effect["name"] for effect in effects],
        "catalog": catalog.catalog(config, identity),
        # The display's own web page (zilloscope_web), served by the simulator on its web_port; with the paint feature
        # when the paint extension is compiled (zilloscope_paint), the setup feature when a compiled extension has a
        # setup assistant, as the device adds them.
        **({"web": {"features": (["paint"] if "paint" in registry.added_extensions(config) else []) +
                                (["setup"] if registry.setup_extensions(config) else []),
                    "esphome_ui": bool(config["zilloscope_web"]["esphome_ui"]),
                    **({"gallery": config["zilloscope_web"]["gallery"].rstrip("/")}
                       if "gallery" in config["zilloscope_web"] else {}),
                    **({"storage": config["zilloscope_web"]["storage"]}
                       if "storage" in config["zilloscope_web"] else {})}}
           if "zilloscope_web" in config else {}),
    }
    write_if_changed(out / "config.json", json.dumps(description, indent=2) + "\n")
    return out, fingerprint


def write_if_changed(path: Path, text: str) -> None:
    """Written only when its text changes: a rewrite would make Ninja rebuild what includes it, and restart a
    simulator in --watch."""
    data = text.encode("utf-8")
    if path.is_file() and path.read_bytes() == data:
        return
    path.write_bytes(data)


def extension_tables(entities, services):
    """The extensions' entities the shared YAML declares and their services, as the simulator announces them
    (sim/port/sim.cpp): appended to zilloscope_config.h."""
    from esphome.components.zilloscope import extension as extension_module, registry

    rows = []
    for extension, entity, config in entities:
        name = extension_module.entity_name(config, entity)
        options = ", ".join(cpp_string(str(option)) for option in entity.options)
        unit = str(config.get("unit_of_measurement", entity.unit) or "")
        accuracy = int(config.get("accuracy_decimals", entity.accuracy_decimals))
        rows.append(
            f"      {{{cpp_string(extension)}, {cpp_string(entity.key)}, {registry.ENTITY_PLATFORMS.index(entity.platform)}, "
            f"{cpp_string(name)}, {cpp_string(extension_module.entity_object_id(name))}, "
            f"{cpp_string(str(config.get('icon', '') or ''))}, "
            f"{cpp_string(str(config.get('entity_category') or ''))}, {cpp_string(unit)}, "
            f"{cpp_string(str(config.get('device_class') or ''))}, {float(entity.min)!r}f, {float(entity.max)!r}f, {float(entity.step)!r}f, "
            f"{accuracy}, {{{options}}}, {entity.max_length}, {'true' if entity.setting else 'false'}, "
            f"{cpp_string(registry.setting_initial(entity, config) if entity.setting else '')}, "
            f"0x{registry.setting_version(entity) if entity.setting else 0:08X}u}},")
    service_rows = []
    for extension, service in services:
        args = ", ".join(f"{{{cpp_string(arg)}, zilloscope::ArgType::{kind.upper()}}}" for arg, kind in service.args)
        service_rows.append(f"      {{{cpp_string(extension)}, {{{cpp_string(service.name)}, {{{args}}}}}}},")
    entity_body = "\n".join(rows)
    service_body = "\n".join(service_rows)
    return f"""
namespace zilloscope_config {{

// The extensions' entities the shared YAML declares (registry.configured_entities), by extension then as declared:
// the platform is registry.ENTITY_PLATFORMS's index; the object id is the device's, made by ESPHome's rule from the name
// (extension.entity_object_id). A declared setting (registry.Entity.setting) has its first value and its version
// (settings_store.h).
struct ExtensionEntity {{
  const char *extension, *key;
  int platform;
  const char *name, *object_id, *icon, *category, *unit, *device_class;
  float min, max, step;
  int accuracy_decimals;
  std::vector<const char *> options;
  unsigned max_length;
  bool setting;
  const char *initial;
  uint32_t version;
}};

inline const std::vector<ExtensionEntity> &extension_entities() {{
  static const std::vector<ExtensionEntity> table = {{
{entity_body}
  }};
  return table;
}}

// The services of the compiled extensions (registry.extension_services).
struct ExtensionService {{
  const char *extension;
  zilloscope::ServiceInfo info;
}};

inline const std::vector<ExtensionService> &extension_services() {{
  static const std::vector<ExtensionService> table = {{
{service_body}
  }};
  return table;
}}

}}  // namespace zilloscope_config
"""


def header(project, source, settings, registers, calls, fingerprint, led, lab=(), tabs=(), icons=""):
    declarations = []
    for function in [*registers, *lab]:
        *namespace, name = function.split("::")
        if not all(re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", part) for part in [*namespace, name]):
            sys.exit(f"registration function '{function}' is not a qualified C++ name")
        declarations.append(f"namespace {'::'.join(namespace)} {{\nvoid {name}(zilloscope::Registry &registry);\n}}")
    body = "\n".join(f"  {call}" for call in calls)
    register_body = "\n".join(f"  {function}(registry);" for function in registers)
    if icons:  # the icons the YAML names (components/zilloscope/icons.py), as the device registers them
        register_body += "\n  zilloscope_icons::register_icons(registry);"
    # The extensions' settings (registry.extension_settings), as the device's set_extension_param calls give them.
    extension_params = "".join(f"  config.extension_params[{cpp_string(name)}] = {cpp_params(params)};\n"
                               for name, params in settings.get("extensions", {}).items())
    lab_body = "\n".join(f"  {function}(registry);" for function in lab)
    return f"""#pragma once
// Generated by tools/gen_config.py from {source}. Do not edit.
// The configuration of the display `{project}`, as its ESPHome binding applies it (zilloscope_esphome.cpp).
#include "zilloscope/controller.h"
#include "zilloscope/core.h"
#include "zilloscope_mode_clock/clock_mode.h"
#include "zilloscope_paint/paint_mode.h"
#include "zilloscope_mode_weather/weather_mode.h"

{chr(10).join(declarations)}

{icons + chr(10) if icons else ""}namespace zilloscope_config {{

inline constexpr const char *kProject = {cpp_string(project)};
inline constexpr const char *kFingerprint = {cpp_string(fingerprint)};
// Default LED look of the page and the card (web/common/display.ts), not part of the fingerprint.
inline constexpr const char *kLedLook = {cpp_string(json.dumps(led, sort_keys=True))};
// The tabs of the display's page (zilloscope_web's page_tabs; /zilloscope/info), not part of the
// fingerprint.
inline constexpr const char *kPageTabs = {cpp_string(json.dumps(tabs, ensure_ascii=False))};

inline zilloscope::ControllerConfig controller_config() {{
  zilloscope::ControllerConfig config;
  config.project = kProject;
  config.fingerprint = kFingerprint;
  config.width = {settings['width']};
  config.height = {settings['height']};
  config.default_mode = {cpp_string(settings['default_mode'])};
  config.splash = {'true' if settings['splash'] else 'false'};
  config.waiting_min_ms = {settings['waiting_min_ms']};
  config.seed = 0x{settings['seed']:08X};
  config.max_brightness = {settings['max_brightness']};
  config.full_white_watts = {settings['full_white_watts']!r}f;
  config.power_gamma = {settings['power_gamma']!r}f;
  config.max_watts = {settings['max_watts']!r}f;
  config.e131_universe = {settings['e131_universe']};
  config.ha_grace_ms = {settings.get('ha_grace_ms', OPTIONAL_SETTINGS['ha_grace_ms'])};
  config.capabilities = 0x{settings.get('capabilities', 0):X};
{extension_params}  return config;
}}

inline void register_types(zilloscope::Registry &registry) {{
{register_body}
}}

// The test bench's types that the configuration does not use (catalog.lab_registers): simulator and mirror only.
inline void register_lab_types(zilloscope::Registry &registry) {{
{lab_body}
}}

inline void configure(zilloscope::Controller &controller) {{
{body}
}}

}}  // namespace zilloscope_config
"""


def main():
    zstool.start(sys.argv)
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("yaml", type=Path, help="shared YAML of the display (projects/<name>/esphome/devices/)")
    parser.add_argument("--out", type=Path, default=ROOT / "build/generated", help="output root")
    parser.add_argument("--check", action="store_true", help="compare with the device's main.cpp (in memory)")
    args = parser.parse_args()
    logging.basicConfig(level=logging.WARNING, format="%(message)s")
    out, fingerprint = generate(args.yaml.resolve(), args.out, args.check)
    print(f"{out}: fingerprint {fingerprint}")


if __name__ == "__main__":
    main()

"""The tables written both in the Python of the core's ESPHome component and in its C++ (no ESPHome needed: the
files are read as text):

    python3 -m unittest discover -s tests/tools
"""
import ast
import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CORE = ROOT / "components" / "zilloscope"
sys.path.insert(0, str(ROOT / "tools"))

from gen_config import OPTIONAL_SETTINGS, settings_differences  # noqa: E402


def python_list(name):
    """A top-level list of strings of __init__.py."""
    tree = ast.parse((CORE / "__init__.py").read_text(encoding="utf-8"))
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(getattr(t, "id", None) == name for t in node.targets):
            return ast.literal_eval(node.value)
    raise AssertionError(f"{name} not in __init__.py")


def python_default(option):
    """The default of an option of the schema: cv.Optional(CONF_X, default=...)."""
    text = (CORE / "__init__.py").read_text(encoding="utf-8")
    match = re.search(rf"cv\.Optional\(CONF_{option.upper()}, default=([^)]+)\)", text)
    assert match, option
    return ast.literal_eval(match.group(1))


def declared_extensions():
    """The extensions the core's components declare, read from their __init__.py: capability.declare(name, label=...)
    calls (a capability, its implementation zilloscope::<name>_extension_register)."""
    found = []
    for init in sorted((ROOT / "components").glob("zilloscope*/__init__.py")):
        for node in ast.walk(ast.parse(init.read_text(encoding="utf-8"))):
            if isinstance(node, ast.Call) and getattr(node.func, "attr", None) == "declare" and \
                    getattr(node.func.value, "id", None) == "capability":
                name = ast.literal_eval(node.args[0])
                keywords = {k.arg: k.value for k in node.keywords}
                found.append({"name": name, "capability": True, "label": ast.literal_eval(keywords["label"]),
                              "register": f"zilloscope::{name}_extension_register", "folder": init.parent})
    return found


def registered_extensions():
    """The extensions without hardware the core's components declare with an implementation of their own:
    registry.register_extension(name, register="...", ...) calls (the core's own, without one, left out)."""
    found = []
    for init in sorted((ROOT / "components").glob("zilloscope*/__init__.py")):
        for node in ast.walk(ast.parse(init.read_text(encoding="utf-8"))):
            if isinstance(node, ast.Call) and getattr(node.func, "attr", None) == "register_extension":
                keywords = {k.arg: k.value for k in node.keywords}
                if "register" in keywords and isinstance(node.args[0], ast.Constant):
                    found.append({"name": node.args[0].value, "register": ast.literal_eval(keywords["register"]),
                                  "folder": init.parent})
    return found


def core_services():
    """The core's services as __init__.py declares them (CORE_SERVICES: registry.Service calls), in order: {name: the
    names of its arguments}."""
    for node in ast.parse((CORE / "__init__.py").read_text(encoding="utf-8")).body:
        if isinstance(node, ast.Assign) and any(getattr(t, "id", None) == "CORE_SERVICES" for t in node.targets):
            return {ast.literal_eval(call.args[0]): {arg for arg, _ in ast.literal_eval(call.args[1])}
                    if len(call.args) > 1 else set() for call in node.value.elts}
    raise AssertionError("CORE_SERVICES not in __init__.py")


def cpp_strings(file, name):
    """The strings of a C++ array of const char *."""
    text = (CORE / file).read_text(encoding="utf-8")
    match = re.search(rf"{name}\[\]\s*=\s*\{{([^}}]*)\}}", text)
    assert match, name
    return re.findall(r'"([^"]*)"', match.group(1))


def cpp_default(field):
    """The default of a ControllerConfig field: name{value}."""
    text = (CORE / "types.h").read_text(encoding="utf-8")
    match = re.search(rf"\b{field}\{{([^}}]*)\}}", text)
    assert match, field
    return int(match.group(1), 0)


def balanced(text, start):
    """The text of a call's arguments: from start (after its opening parenthesis) to the one that closes it"""
    depth = 1
    for i in range(start, len(text)):
        depth += {"(": 1, ")": -1}.get(text[i], 0)
        if depth == 0:
            return text[start:i]
    raise AssertionError(f"unclosed call at {start}")


class Tables(unittest.TestCase):
    def test_slots(self):
        self.assertEqual(python_list("SLOTS"), cpp_strings("screen.cpp", "kSlotNames"))

    def test_notification_types(self):
        self.assertEqual(python_list("NOTIFICATION_TYPES"), cpp_strings("types.h", "kNotificationTypeNames"))

    def test_entities(self):
        """The core's extension declares its 17 entities (CORE_ENTITIES), each button <service>_button but the
        notification's calling one of its declared services (button_service); the simulator copies none of them (it
        announces the core as an extension: sim/port/sim.cpp)"""
        init = (CORE / "__init__.py").read_text(encoding="utf-8")
        constants = dict(re.findall(r'^(CONF_\w+) = "(\w+)"', init, re.M))
        entities = []
        for node in ast.parse(init).body:
            if isinstance(node, ast.Assign) and any(getattr(t, "id", None) == "CORE_ENTITIES" for t in node.targets):
                for call in node.value.elts:
                    key = call.args[0]
                    key = constants[key.id] if isinstance(key, ast.Name) else ast.literal_eval(key)
                    entities.append((key, ast.literal_eval(call.args[1])))
        self.assertEqual(len(entities), 17)
        buttons = [key[:-len("_button")] for key, platform in entities if platform == "button"]
        self.assertEqual(set(buttons) - set(core_services()), {"notification"})
        self.assertNotIn("g_entities", (ROOT / "sim" / "port" / "sim.cpp").read_text(encoding="utf-8"))

    def test_notification_types_of_the_web(self):
        """The card's and the simulator panel's list (web/common/notification-types.ts): types.h's names and numbers"""
        text = (ROOT / "web" / "common" / "notification-types.ts").read_text(encoding="utf-8")
        web = re.findall(r"\['(\d+)', '(\w+)', '[^']*'\]", text)
        values = re.search(r"kNotificationTypeValues\[\]\s*=\s*\{([^}]*)\}", (CORE / "types.h").read_text()).group(1)
        cpp = list(zip([v.strip() for v in values.split(",")], cpp_strings("types.h", "kNotificationTypeNames")))
        self.assertEqual(web, cpp)

    def test_service_names(self):
        """Every service called by name in the card, the page, the simulator and the dashboards is one of the core's
        (CORE_SERVICES), with arguments it takes: renamed or removed there, a call would fail only in Home Assistant
        or in the page (CT12)"""
        services = core_services()
        self.assertIn("notify_timed", services)
        files = [ROOT / "web/card/controls.ts", ROOT / "web/simulator/page/panel.ts",
                 ROOT / "web/simulator/tools/record.ts", ROOT / "web/embed/src/elements/home/home-view.ts"]
        calls = []
        for path in files:
            text = path.read_text(encoding="utf-8")
            for match in re.finditer(r"\b(?:call|service)\(", text):
                inside = balanced(text, match.end())
                names = re.findall(r"'(\w+)'", inside.split(",")[0])
                if names:
                    calls.append((path.name, names, set(re.findall(r"\b(\w+): ", inside))))
        text = (ROOT / "tools/zstool/dashboard.py").read_text(encoding="utf-8")
        for match in re.finditer(r'action\(service \+ "(\w+)"', text):
            inside = balanced(text, match.start() + len("action("))
            calls.append(("dashboard.py", [match.group(1)], set(re.findall(r'"(\w+)": ', inside))))
        self.assertGreater(len(calls), 20)
        for where, names, keys in calls:
            for name in names:
                self.assertIn(name, services, f"{where}: {name}")
            self.assertLessEqual(keys, set().union(*(services[n] for n in names)), f"{where}: {names} {keys}")

    def test_capabilities(self):
        """The capabilities their components declare (capability.declare): the names and the order (the mask's bits:
        by name, registry.capabilities) of capabilities.h, and its labels"""
        declared = {d["name"]: d for d in declared_extensions() if d["capability"]}
        names = sorted(declared)
        self.assertEqual(names, cpp_strings("capabilities.h", "kCapabilityNames"))
        self.assertEqual([declared[n]["label"] for n in names], cpp_strings("capabilities.h", "kCapabilityLabels"))

    def test_extension_tables(self):
        """registry.py's ENTITY_PLATFORMS: the order of the device's ExtensionPlatform and of the simulator's API
        Platform; the core's declared services (CORE_SERVICES of __init__.py): the controller's handlers, in the same
        order"""
        tree = ast.parse((CORE / "registry.py").read_text(encoding="utf-8"))

        def constant(name):
            return next(ast.literal_eval(node.value) for node in tree.body if isinstance(node, ast.Assign)
                        and any(getattr(target, "id", None) == name for target in node.targets))

        platforms = [p.upper() for p in constant("ENTITY_PLATFORMS")]
        for path, enum in ((CORE / "zilloscope_esphome.h", "ExtensionPlatform"),
                           (ROOT / "sim" / "api" / "api_server.h", "Platform")):
            body = re.search(rf"enum class {enum} : uint8_t \{{([^}}]*)\}}", path.read_text(encoding="utf-8"))
            self.assertIsNotNone(body, enum)
            self.assertEqual([v.strip() for v in body.group(1).split(",") if v.strip()], platforms, path.name)
        handlers = re.search(r"kServiceHandlers\[\] = \{(.*?)\n\};",
                             (CORE / "controller.cpp").read_text(encoding="utf-8"), re.S).group(1)
        self.assertEqual(list(core_services()), re.findall(r'\{"(\w+)", &Controller::', handlers))

    def test_extensions_have_their_implementation(self):
        """Every declared extension's registration function is defined in its component's C++, and registers the
        implementation under the extension's own name (extension.h)"""
        declared = declared_extensions() + registered_extensions()
        self.assertGreaterEqual(len(declared), 8)
        self.assertIn("paint", [extension["name"] for extension in declared])
        for extension in declared:
            *_, function = extension["register"].split("::")
            sources = "".join(path.read_text(encoding="utf-8") for path in extension["folder"].glob("*.cpp")
                              if "_esphome." not in path.name)
            body = re.search(rf"void {function}\(Registry &registry\) \{{(.*?)\n\}}", sources, re.S)
            self.assertIsNotNone(body, f"{extension['name']}: {function} not in {extension['folder'].name}")
            # By its name, or by a constant of its class that holds it (PaintExtension::kName)
            headers = "".join(path.read_text(encoding="utf-8") for path in extension["folder"].glob("*.h"))
            added = re.search(r'extensions\(\)\.add(?:<[\w:]+>)?\((?:"(\w+)"|\w+::(\w+))', body.group(1))
            self.assertIsNotNone(added, extension["name"])
            name = added.group(1) or re.search(rf'{added.group(2)} = "(\w+)"', headers).group(1)
            self.assertEqual(name, extension["name"])

    def test_defaults(self):
        for option in ("seed", "waiting_min_ms"):
            self.assertEqual(python_default(option), cpp_default(option), option)

    def test_reserved_names(self):
        text = (CORE / "display_state.h").read_text(encoding="utf-8")
        cpp = [re.search(rf'{name}\[\] = "([^"]*)"', text).group(1) for name in ("kStreamMode", "kNoEffect")]
        self.assertEqual(list(python_list("RESERVED_NAMES")), cpp)

    def test_name_length(self):
        python = re.search(r'_NAME = re\.compile\(r"\^\[a-z0-9_\]\{1,(\d+)\}\$"\)',
                           (CORE / "__init__.py").read_text(encoding="utf-8"))
        cpp = re.search(r"kMaxItemName = (\d+);", (CORE / "display_state.h").read_text(encoding="utf-8"))
        self.assertEqual(python.group(1), cpp.group(1))


class Mirror(unittest.TestCase):
    """What the web code copies from the core: the display state's fields, the catch-up limit."""

    def test_display_state_fields(self):
        cpp = (CORE / "display_state.cpp").read_text(encoding="utf-8")
        body = re.search(r"enum Field : size_t \{([^}]*)\}", cpp).group(1)
        names = [re.sub(r"//.*", "", line).strip(" ,") for line in body.splitlines()]
        cpp_fields = [name for name in names if name and name != "COUNT"]
        ts = (ROOT / "web" / "common" / "display-state.ts").read_text(encoding="utf-8")
        body = re.search(r"export const Field = \{([^}]*)\}", ts).group(1)
        ts_fields = {name: int(index) for name, index in re.findall(r"(\w+): (\d+)", body)}
        self.assertEqual(ts_fields, {name: index for index, name in enumerate(cpp_fields)})

    def test_catch_up_limit(self):
        cpp = re.search(r"kMaxCatchUpSteps = (\d+);", (CORE / "controller.h").read_text(encoding="utf-8"))
        ts = re.search(r"const MAX_BUDGET = (\d+);", (ROOT / "web" / "common" / "mirror.ts").read_text(encoding="utf-8"))
        self.assertEqual(cpp.group(1), ts.group(1))


class WebChannel(unittest.TestCase):
    """components/zilloscope_web: the bound of an image message in __init__.py, from protocol.json and
    storage_feature.cpp."""

    WEB = ROOT / "components" / "zilloscope_web"

    def test_image_header(self):
        tree = ast.parse((self.WEB / "__init__.py").read_text(encoding="utf-8"))
        value = next(node.value for node in tree.body if isinstance(node, ast.Assign)
                     and any(getattr(t, "id", None) == "MAX_IMAGE_HEADER" for t in node.targets))
        protocol = json.loads((self.WEB / "protocol.json").read_text(encoding="utf-8"))
        python = eval(compile(ast.Expression(value), "MAX_IMAGE_HEADER", "eval"), {"PROTOCOL": protocol})
        longest_id = re.search(r"id\.size\(\) > (\d+)", (self.WEB / "storage_feature.cpp").read_text(encoding="utf-8"))
        # header, then IMAGE's id: its length u8 and its bytes (CANVAS's size, 4 bytes, is shorter)
        self.assertEqual(python, protocol["header"] + 1 + int(longest_id.group(1)))

    def test_image_name(self):
        """The longest image name: the device's, the page's and the add-on gallery's."""
        device = re.search(r"kMaxName = (\d+);", (self.WEB / "storage_feature.h").read_text(encoding="utf-8"))
        page = re.search(r"export const MAX_NAME = (\d+);",
                         (ROOT / "web" / "embed" / "src" / "paint" / "stores.ts").read_text(encoding="utf-8"))
        gallery = re.search(r"const MAX_NAME: usize = (\d+);",
                            (ROOT / "addon" / "relay" / "src" / "gallery.rs").read_text(encoding="utf-8"))
        self.assertEqual(int(device.group(1)), int(page.group(1)))
        self.assertEqual(int(device.group(1)), int(gallery.group(1)))


class Settings(unittest.TestCase):
    """gen_config --check: the settings the device's main.cpp sets, against the simulator's."""

    MAIN = """
  zilloscope_zilloscope->set_size(35, 25);
  zilloscope_zilloscope->set_default_mode("time");
  zilloscope_zilloscope->set_splash(true);
  zilloscope_zilloscope->set_waiting_min_ms(3000);
  zilloscope_zilloscope->set_seed(1297763407);
  zilloscope_zilloscope->set_e131_universe(1);
  zilloscope_zilloscope->set_ha_grace_ms(300000);
  zilloscope_zilloscope->set_full_white_watts(158.0f);
  zilloscope_zilloscope->set_power_gamma(1.8f);
  zilloscope_zilloscope->set_max_watts(59.0f);
  zilloscope_zilloscope->set_max_brightness(255);
  zilloscope_zilloscope->set_capabilities(0);
"""
    SETTINGS = {"width": 35, "height": 25, "default_mode": "time", "splash": True, "waiting_min_ms": 3000,
                "seed": 0x4D5A4C4F, "e131_universe": 1, "full_white_watts": 158.0, "power_gamma": 1.8,
                "max_watts": 59.0, "max_brightness": 255}

    def test_same(self):
        self.assertEqual(settings_differences(self.MAIN, self.SETTINGS), [])

    def test_different(self):
        self.assertEqual(settings_differences(self.MAIN, {**self.SETTINGS, "seed": 1, "height": 24}),
                         ["height: device 25, simulator 24", "seed: device 1297763407, simulator 1"])

    def test_capabilities(self):
        """Left out of the settings without any (registry.configuration): 0, as the device sets it"""
        main = self.MAIN.replace("set_capabilities(0)", "set_capabilities(20)")
        self.assertEqual(settings_differences(main, {**self.SETTINGS, "capabilities": 20}), [])
        self.assertEqual(settings_differences(main, self.SETTINGS), ["capabilities: device 20, simulator 0"])

    def test_ha_grace(self):
        """Left out of the settings at its default (registry.configuration): 5 min, as the device sets it"""
        main = self.MAIN.replace("set_ha_grace_ms(300000)", "set_ha_grace_ms(60000)")
        self.assertEqual(settings_differences(main, {**self.SETTINGS, "ha_grace_ms": 60000}), [])
        self.assertEqual(settings_differences(main, self.SETTINGS), ["ha_grace_ms: device 60000, simulator 300000"])

    def test_ha_grace_default(self):
        """The same default delay in the YAML schema, the registry, the generator and ControllerConfig"""
        core = ROOT / "components" / "zilloscope"
        schema = re.search(r'CONF_HA_GRACE, default="(\d+)min"', (core / "__init__.py").read_text(encoding="utf-8"))
        registry = re.search(r"^HA_GRACE_MS = (\d+)$", (core / "registry.py").read_text(encoding="utf-8"), re.M)
        config = re.search(r"ha_grace_ms\{(\d+)\}", (core / "types.h").read_text(encoding="utf-8"))
        self.assertEqual(int(schema.group(1)) * 60000, OPTIONAL_SETTINGS["ha_grace_ms"])
        self.assertEqual(int(registry.group(1)), OPTIONAL_SETTINGS["ha_grace_ms"])
        self.assertEqual(int(config.group(1)), OPTIONAL_SETTINGS["ha_grace_ms"])

    def test_extension_params(self):
        """The extensions' settings, one set_extension_param call per setting: the same on both sides"""
        main = self.MAIN + ('  zilloscope_zilloscope->set_extension_param("speaker", "notifications", "5");\n'
                            '  zilloscope_zilloscope->set_extension_param("light", "curve", "0:10;10000;5;0");\n')
        params = {"light": {"curve": "0:10;10000;5;0"}, "speaker": {"notifications": "5"}}
        self.assertEqual(settings_differences(main, {**self.SETTINGS, "extensions": params}), [])
        self.assertEqual(settings_differences(self.MAIN, {**self.SETTINGS, "extensions": params}),
                         [f"extensions: device {{}}, simulator {params!r}"])

    def test_missing(self):
        self.assertEqual(settings_differences(self.MAIN.replace("set_splash(true)", "x()"), self.SETTINGS),
                         ["set_splash: not called by the device"])


if __name__ == "__main__":
    unittest.main()

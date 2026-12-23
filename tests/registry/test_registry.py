"""Unit tests of the core's type registry (components/zilloscope/registry.py), with ESPHome's Python (the registry
validates with esphome.config_validation): sizes, registrations, type choices and their options as text, mode
options, the configuration of a display and its fingerprint. tools/run_tests.py runs them:

    ~/esphome/venv/bin/python -m unittest discover -s tests/registry
"""
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "components" / "zilloscope"))

import esphome.config_validation as cv  # noqa: E402

import catalog  # noqa: E402
import registry  # noqa: E402

PREFIX = "unittest_"

# The capabilities as their components declare them (components/zilloscope_<capability>/__init__.py): those
# components are not imported here (discover() is not run).
for _capability, _label in (("rtc", "RTC"), ("light", "LIGHT"), ("motion", "MOTION"), ("presence", "PRESENCE"),
                            ("sd", "SD CARD"), ("speaker", "SPEAKER"), ("mic", "MIC")):
    registry.register_extension(_capability, capability=True, label=_label, component="unittest",
                                register=f"zilloscope::{_capability}_extension_register")


def name(text):
    return PREFIX + text


class Registered(unittest.TestCase):
    """Registers its types under names of its own, removed afterwards; discover() is not run (no YAML here)."""

    def setUp(self):
        patcher = mock.patch.object(registry, "discover", lambda: None)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.addCleanup(self.forget)

    @staticmethod
    def forget():
        for key in [key for key in registry._TYPES if key[1].startswith(PREFIX)]:
            del registry._TYPES[key]
        for key in [key for key in registry._MODE_PLATFORMS if key.startswith(PREFIX)]:
            del registry._MODE_PLATFORMS[key]
        for key in [key for key in registry._EXTENSIONS if key.startswith(PREFIX)]:
            del registry._EXTENSIONS[key]


class Sizes(unittest.TestCase):
    def test_bounds_included(self):
        sizes = registry.between(10, 5, 40, 30)
        self.assertTrue(sizes.accepts(10, 5) and sizes.accepts(40, 30))
        self.assertFalse(sizes.accepts(9, 5) or sizes.accepts(40, 31))
        self.assertEqual(str(sizes), "10 x 5 to 40 x 30")

    def test_exactly(self):
        sizes = registry.exactly(35, 25)
        self.assertTrue(sizes.accepts(35, 25))
        self.assertFalse(sizes.accepts(35, 26))
        self.assertEqual(str(sizes), "35 x 25")
        self.assertTrue(registry.ANY_SIZE.accepts(1, 65535))


class Registration(Registered):
    def test_same_type_twice(self):
        registry.register_effect(name("glow"), "a::register")
        registry.register_effect(name("glow"), "a::register")  # the same component imported again: fine
        with self.assertRaisesRegex(ValueError, "registered twice"):
            registry.register_effect(name("glow"), "b::register")

    def test_kinds_apart(self):
        registry.register_effect(name("x"), "a::effects")
        registry.register_screen(name("x"), "a::screens")
        registry.register_view("clock", name("x"), "a::views")
        self.assertEqual(registry.get(registry.KIND_EFFECT, name("x")).register, "a::effects")
        self.assertEqual(registry.get(registry.KIND_SCREEN, name("x")).register, "a::screens")
        self.assertEqual(registry.get("view.clock", name("x")).register, "a::views")
        self.assertIn(name("x"), registry.names(registry.KIND_EFFECT))

    def test_component_is_the_caller(self):
        registry.register_effect(name("mine"), "a::register")
        self.assertEqual(registry.get(registry.KIND_EFFECT, name("mine")).component, __name__)


class TypeChoice(Registered):
    def setUp(self):
        super().setUp()
        schema = cv.Schema({
            cv.Optional("speed", default=2): cv.int_,
            cv.Optional("ratio", default=1.0): cv.float_,
            cv.Optional("loop", default=True): cv.boolean,
            cv.Optional("label"): cv.string,
            cv.Optional("colors"): cv.ensure_list(cv.string),
        })
        registry.register_effect(name("wave"), "a::register", schema=schema, sizes=registry.exactly(35, 25))
        registry.register_screen(name("boot"), "a::screens", slots=("splash",))
        self.effect = registry.type_ref(registry.KIND_EFFECT)

    def test_a_name(self):
        self.assertEqual(self.effect(name("wave")), {
            "kind": "effect", "type": name("wave"), "options": {"speed": "2", "ratio": "1", "loop": "true"}})

    def test_options_as_text(self):
        chosen = self.effect({"type": name("wave"), "speed": 5, "ratio": 0.25, "loop": False, "label": "été"})
        self.assertEqual(chosen["options"], {"speed": "5", "ratio": "0.25", "loop": "false", "label": "été"})

    def test_refusals(self):
        with self.assertRaisesRegex(cv.Invalid, "unknown effect type"):
            self.effect(name("nowhere"))
        with self.assertRaisesRegex(cv.Invalid, "mapping with 'type:'"):
            self.effect({"speed": 1})
        with self.assertRaisesRegex(cv.Invalid, "single value"):
            self.effect({"type": name("wave"), "colors": ["red", "blue"]})
        with self.assertRaises(cv.Invalid):
            self.effect({"type": name("wave"), "speed": "fast"})

    def test_slots(self):
        self.assertEqual(registry.type_ref(registry.KIND_SCREEN, slot="splash")(name("boot"))["type"], name("boot"))
        with self.assertRaisesRegex(cv.Invalid, "cannot fill the slot 'ota'"):
            registry.type_ref(registry.KIND_SCREEN, slot="ota")(name("boot"))

    def test_size(self):
        chosen = self.effect(name("wave"))
        registry.check_size(chosen, 35, 25, "effects")
        with self.assertRaisesRegex(cv.Invalid, "drawn for 35 x 25, not for 192 x 64"):
            registry.check_size(chosen, 192, 64, "effects")

    def test_params_expression(self):
        expression = str(registry.params_expression({"b": "say \"hi\"", "a": "1"}))
        # sorted by key; ESPHome escapes a quote in octal
        self.assertEqual(expression, 'zilloscope::Params{{"a", "1"}, {"b", "say \\042hi\\042"}}')


class EffectFiles(Registered):
    """effects_of() and source_filter(): the files of the effects a device's YAML does not use are left out."""

    def unused(self, *used):
        chosen = mock.Mock(registers=[f"unittest::register_{name(effect)}" for effect in used])
        with mock.patch.object(registry, "configuration", return_value=chosen):
            return registry.source_filter("unittest")()

    def test_files(self):
        effect = registry.effects_of("unittest", registry.exactly(35, 25), "unittest")
        effect(name("plain"), cv.Schema({}))
        effect(name("parts"), cv.Schema({}), sources=["part.h", "part_one.cpp", "shared.cpp"])
        effect(name("other"), cv.Schema({}), sources=("shared.cpp",))
        plain, parts, other = ([f"{name(effect)}.cpp", f"{name(effect)}.h"] for effect in ("plain", "parts", "other"))
        self.assertEqual(self.unused("plain", "parts", "other"), [])
        self.assertEqual(self.unused("parts"), sorted(plain + other))  # with shared.cpp, that it uses
        self.assertEqual(self.unused("other"), sorted(plain + parts + ["part.h", "part_one.cpp"]))
        self.assertEqual(self.unused("plain"), sorted(parts + other + ["part.h", "part_one.cpp", "shared.cpp"]))


class Extensions(Registered):
    """Extensions: their declaration, the dependencies between them, the capabilities' options; the effects, views and
    mode platforms that use them (required or optional), the options that need one, and the check against those a
    display compiles."""

    def setUp(self):
        super().setUp()
        schema = cv.Schema({
            cv.Optional("speed", default=1): cv.int_,
            cv.Optional("tilt", default=False): registry.needs("motion", cv.boolean),
        })
        registry.register_effect(name("sand"), "a::register", schema=schema,
                                 extensions={"motion": registry.REQUIRED, "mic": registry.OPTIONAL})
        registry.register_effect(name("rain"), "a::register", schema=schema)
        self.effect = registry.type_ref(registry.KIND_EFFECT)

    def test_declared(self):
        options = cv.Schema({cv.Optional("range", default=3): cv.int_range(1, 9)})
        declared = registry.register_extension(name("radar"), capability=True, options=options, label="RADAR",
                                               register="zilloscope::radar_extension_register")
        self.assertIs(registry.extension(name("radar")), declared)
        self.assertEqual((declared.label, declared.register, declared.component),
                         ("RADAR", "zilloscope::radar_extension_register", __name__))
        self.assertIn(name("radar"), registry.capabilities())
        self.assertEqual(list(registry.capabilities()), sorted(registry.capabilities()))  # the mask's bits: by name
        registry.register_extension(name("store"))  # not a capability
        self.assertNotIn(name("store"), registry.capabilities())
        self.assertEqual(registry.register_extension(name("plain")).label, name("plain").upper())
        self.assertIsNone(registry.extension(name("nowhere")))

    def test_mistakes_in_a_component(self):
        registry.register_extension(name("radar"))
        with self.assertRaisesRegex(ValueError, "declared twice"):
            registry.register_extension(name("radar"), component="elsewhere")
        with self.assertRaisesRegex(ValueError, "lowercase letters"):
            registry.register_extension("Radar")
        with self.assertRaisesRegex(ValueError, "'always', not 'required' or 'optional'"):
            registry.register_effect(name("x"), "a::register", extensions={"sd": "always"})
        with self.assertRaisesRegex(ValueError, "'always', not 'required' or 'optional'"):
            registry.register_extension(name("x"), requires={"sd": "always"})
        with self.assertRaisesRegex(ValueError, "'maybe', not 'required' or 'optional'"):
            registry.register_mode_platform(name("p"), "clock", "a::register", extensions={"sd": "maybe"})

    def test_unknown_extension_used(self):
        # an effect may be registered before the extension it uses: the name is checked when a YAML chooses it
        registry.register_effect(name("x"), "a::register", extensions={name("gps"): registry.REQUIRED})
        with self.assertRaisesRegex(cv.Invalid, rf"effect x: effect type '.*x' uses the unknown extension "
                                                rf"'{name('gps')}'"):
            registry.check_extensions(self.effect(name("x")), {"motion"}, "effect x")

    def test_required(self):
        chosen = self.effect(name("sand"))
        registry.check_extensions(chosen, {"motion"}, "effect sand")  # the optional one may be missing
        with self.assertRaisesRegex(cv.Invalid, r"effect sand: effect type '.*sand' requires the capability motion: "
                                                r"enable it in zilloscope: capabilities:"):
            registry.check_extensions(chosen, {"sd"}, "effect sand")
        registry.register_effect(name("both"), "a::register",
                                 extensions={"motion": registry.REQUIRED, "sd": registry.REQUIRED})
        with self.assertRaisesRegex(cv.Invalid, r"requires the capabilities motion, sd: enable them in zilloscope: "
                                                r"capabilities:"):
            registry.check_extensions(self.effect(name("both")), set(), "effect both")

    def test_required_extension_not_a_capability(self):
        registry.register_extension(name("store"))
        registry.register_effect(name("x"), "a::register", extensions={name("store"): registry.REQUIRED})
        with self.assertRaisesRegex(cv.Invalid, rf"requires the extension {name('store')}: add the component that "
                                                rf"brings it \(test_registry\)"):
            registry.check_extensions(self.effect(name("x")), set(), "effect x")
        registry.check_extensions(self.effect(name("x")), {name("store")}, "effect x")

    def test_view_and_mode_platform(self):
        registry.register_view("clock", name("face"), "a::register", extensions={"rtc": registry.REQUIRED})
        view = registry.type_ref(registry.view_kind("clock"))(name("face"))
        with self.assertRaisesRegex(cv.Invalid, r"mode time: view: view.clock type '.*face' requires the capability "
                                                r"rtc"):
            registry.check_extensions(view, set(), "mode time: view")
        registry.check_extensions(view, {"rtc"}, "mode time: view")
        registry.register_mode_platform(name("p"), "clock", "a::register", extensions={"sd": registry.REQUIRED})
        mode = {"platform": name("p"), "name": "time"}
        with self.assertRaisesRegex(cv.Invalid, rf"mode time: platform {name('p')} requires the capability sd"):
            registry.check_mode_extensions(mode, {"motion"}, "mode time")
        registry.check_mode_extensions(mode, {"sd"}, "mode time")
        registry.check_mode_extensions({"platform": name("unknown"), "name": "x"}, set(), "mode x")

    def test_dependencies(self):
        registry.register_extension(name("web"))
        registry.register_extension(name("paint"), requires={name("web"): registry.REQUIRED, "sd": registry.OPTIONAL})
        registry.check_dependencies({name("paint"), name("web")})  # sd optional: not needed
        with self.assertRaisesRegex(cv.Invalid, rf"extension {name('paint')} requires the extension {name('web')}"):
            registry.check_dependencies({name("paint")})
        with self.assertRaisesRegex(cv.Invalid, rf"unknown extension '{name('nowhere')}'"):
            registry.check_dependencies({name("nowhere")})

    def test_capabilities_schema(self):
        options = cv.Schema({cv.Optional("range", default=3): cv.int_range(1, 9)})
        registry.register_extension(name("radar"), capability=True, options=options)
        registry.register_extension(name("store"))
        self.assertEqual(registry.capabilities_schema({name("radar"): None}), {name("radar"): {"range": 3}})
        self.assertEqual(registry.capabilities_schema({name("radar"): {"range": 5}}), {name("radar"): {"range": 5}})
        self.assertEqual(registry.capabilities_schema(None), {})
        with self.assertRaises(cv.Invalid):
            registry.capabilities_schema({name("radar"): {"range": 12}})
        with self.assertRaisesRegex(cv.Invalid, f"unknown capability '{name('store')}'"):
            registry.capabilities_schema({name("store"): {}})  # an extension, not a capability
        with self.assertRaisesRegex(cv.Invalid, "unknown capability 'gps'"):
            registry.capabilities_schema({"gps": {}})
        with self.assertRaisesRegex(cv.Invalid, "the capability 'sound_level' is now named 'mic'"):
            registry.capabilities_schema({"sound_level": {}})
        with self.assertRaisesRegex(cv.Invalid, "the capability 'clock' is now named 'rtc'.*zilloscope_rtc:"):
            registry.capabilities_schema({"clock": {}})

    def test_extension_registers(self):
        registry.register_extension(name("radar"), capability=True, register="zilloscope::radar_extension_register")
        registry.register_extension(name("quiet"), capability=True)  # nothing to register
        full = {"zilloscope": {"capabilities": {name("radar"): {}, name("quiet"): {}}}}
        self.assertEqual(registry.extension_registers(full), ["zilloscope::radar_extension_register"])
        self.assertEqual(registry.extension_registers({"zilloscope": {"capabilities": {}}}), [])

    def test_registered(self):
        self.assertEqual(registry.get(registry.KIND_EFFECT, name("sand")).extensions,
                         {"motion": "required", "mic": "optional"})
        self.assertEqual(registry.get(registry.KIND_EFFECT, name("rain")).extensions, {})

    def test_option_that_needs_one(self):
        written = self.effect({"type": name("rain"), "tilt": True})
        self.assertEqual(written["needs"], {"tilt": "motion"})
        self.assertEqual(written["options"]["tilt"], "true")  # validated by the wrapped validator
        registry.check_extensions(written, {"motion"}, "effect rain")
        with self.assertRaisesRegex(cv.Invalid, "option 'tilt' of effect type '.*rain' needs the capability motion: "
                                                "enable it in zilloscope: capabilities:, or remove the option"):
            registry.check_extensions(written, set(), "effect rain")
        with self.assertRaises(cv.Invalid):
            self.effect({"type": name("rain"), "tilt": "sideways"})

    def test_a_default_needs_nothing(self):
        # tilt has a default: only an option written in the YAML needs its extension
        chosen = self.effect(name("rain"))
        self.assertNotIn("needs", chosen)
        registry.check_extensions(chosen, set(), "effect rain")

    def test_described_for_the_test_bench(self):
        options = {o["name"]: o for o in catalog.describe_options(registry.get(registry.KIND_EFFECT,
                                                                                name("rain")).schema)}
        self.assertEqual(options["tilt"], {"name": "tilt", "kind": "bool", "needs": "motion", "default": "false"})


class ExtensionEntities(Registered):
    """What an extension brings to Home Assistant: its entities (declared by key, made from its block) and services;
    the extensions without hardware, compiled by their component's block."""

    ECHO = registry.Entity("echo", "text_sensor", icon="mdi:message")
    LEVEL = registry.Entity("level", "number", min=0, max=10)

    def declare(self, name_, **kwargs):
        return registry.register_extension(name(name_), **kwargs)

    def test_declared(self):
        info = self.declare("store", entities=(self.ECHO, self.LEVEL),
                            services=(registry.Service(name("echo"), (("text", "string"),)),))
        self.assertEqual([e.key for e in info.entities], ["echo", "level"])
        self.assertEqual(info.domain, "test_registry")  # the block that compiles it: its component's

    def test_mistakes_in_a_component(self):
        for entities, message in (((registry.Entity("x", "lamp"),), "unknown platform 'lamp'"),
                                  ((self.ECHO, self.ECHO), "used twice"),
                                  ((registry.Entity("pick", "select"),), "needs its options"),
                                  (("echo",), "registry.Entity")):
            with self.assertRaisesRegex(ValueError, message):
                self.declare("bad", entities=entities)
        with self.assertRaisesRegex(ValueError, "argument"):
            self.declare("bad", services=(registry.Service("s", (("text", "bytes"),)),))

    def test_tabs(self):
        # a tab of the display's page, named by its extension: only those the display compiles
        self.declare("tabbed", tab=registry.Tab("Tabbed", "what it is for"))
        self.assertEqual(registry.extension_tabs(self.full()), [])
        self.assertEqual(registry.extension_tabs(self.full(test_registry={})),
                         [{"name": name("tabbed"), "label": "Tabbed", "description": "what it is for"}])
        with self.assertRaisesRegex(ValueError, "a tab is a registry.Tab"):
            self.declare("bad", tab=registry.Tab(""))

    def test_tab_names_and_order(self):
        # a tab named otherwise than its extension (the core's is "home", and comes first: its order is checked on the
        # projects' generated tab lists), the others by extension name
        self.declare("store", tab=registry.Tab("Store"))
        self.declare("alpha", tab=registry.Tab("Alpha", name="first"), component="x.y.alpha_block")
        tabs = registry.extension_tabs(self.full(test_registry={}, alpha_block={}))
        self.assertEqual([tab["name"] for tab in tabs], ["first", name("store")])
        with self.assertRaisesRegex(ValueError, "a tab is a registry.Tab"):
            self.declare("bad_name", tab=registry.Tab("Bad", name="Bad Name"), component="x.y.bad_name")

    def test_settings(self):
        # a declared setting: a writable value platform, in the extension's block, a value within its bounds
        threshold = registry.Entity("threshold", "number", min=0, max=100, step=5, setting=True, initial=20)
        self.declare("kept", entities=(threshold,))
        for entity, message in ((registry.Entity("s", "sensor", setting=True), "must be one of"),
                                (registry.Entity("p", "switch", setting=True, in_binding=True), "must be one of"),
                                (registry.Entity("t", "text", setting=True), "characters at most"),
                                (registry.Entity("n", "number", setting=True, initial=200), "not within")):
            with self.assertRaisesRegex(ValueError, message):
                self.declare("bad", entities=(entity,))
        # its first value as text: the YAML's initial_value, else the declaration's, else the platform's own
        self.assertEqual(registry.setting_initial(threshold, {"initial_value": 25.0}), "25")
        self.assertEqual(registry.setting_initial(threshold, {}), "20")
        self.assertEqual(registry.setting_initial(registry.Entity("on", "switch", setting=True), {}), "false")
        self.assertEqual(registry.setting_initial(registry.Entity("m", "select", setting=True, options=("a", "b")),
                                                  {"initial_value": "b"}), "b")
        with self.assertRaisesRegex(ValueError, "not one of"):
            registry.setting_text(registry.Entity("m", "select", options=("a", "b")), "c")
        # its version: from what its values can be, not from its name, icon or first value
        version = registry.setting_version(threshold)
        self.assertEqual(registry.setting_version(registry.Entity("threshold", "number", icon="mdi:x", min=0, max=100,
                                                                  step=5, setting=True, initial=40)), version)
        self.assertNotEqual(registry.setting_version(registry.Entity("threshold", "number", min=0, max=50, step=5,
                                                                     setting=True)), version)

    def full(self, **blocks):
        return {"zilloscope": {"capabilities": blocks.pop("capabilities", {})}, **blocks}

    def test_compiled_by_its_block(self):
        self.declare("store", entities=(self.ECHO,))
        self.assertEqual(registry.added_extensions(self.full()), [])
        full = self.full(test_registry={"echo": {"name": "Echo"}})
        self.assertIn(name("store"), registry.compiled_extensions(full))
        self.assertEqual(registry.added_extensions(full), [name("store")])
        self.assertEqual(registry.extension_block(full, name("store")), {"echo": {"name": "Echo"}})

    def test_configured_entities(self):
        self.declare("store", entities=(self.ECHO, self.LEVEL))
        full = self.full(test_registry={"level": {"name": "Level"}})  # echo not declared in the YAML
        self.assertEqual(registry.configured_entities(full), [(name("store"), self.LEVEL, {"name": "Level"})])
        # a capability's: in its block; present (in its binding) never there
        registry.register_extension(name("radar"), capability=True, entities=(
            registry.Entity("present", "binary_sensor", in_binding=True), registry.Entity("range", "sensor")))
        full = self.full(capabilities={name("radar"): {"present": {"name": "P"}, "range": {"name": "R"}}})
        self.assertEqual([(n, e.key) for n, e, _ in registry.configured_entities(full)], [(name("radar"), "range")])

    def test_services(self):
        echo = registry.Service(name("echo"), (("text", "string"),))
        self.declare("store", services=(echo,))
        self.declare("other", services=(registry.Service(name("echo")),), component="x.y.other_block")
        full = self.full(test_registry={})
        self.assertEqual(registry.extension_services(full), [(name("store"), echo)])
        with self.assertRaisesRegex(cv.Invalid, "is also"):
            registry.extension_services({**full, "other_block": {}})
        # The core's services are an extension's like any other: one of the same name is refused the same way.
        self.declare("core", services=(registry.Service("notify"),), component="x.y.core_block")
        self.declare("notifier", services=(registry.Service("notify"),), component="x.y.notifier_block")
        with self.assertRaisesRegex(cv.Invalid, "is also \\w*core's"):
            registry.extension_services(self.full(core_block={}, notifier_block={}))


class ModeOptions(Registered):
    def test_platform_then_view(self):
        registry.register_mode_platform(name("clock"), "clock", "a::modes", lambda config: {"format": config["format"]})
        config = {"format": "24h", "view": {"type": "big_clock", "options": {"color": "255"}}}
        self.assertEqual(registry.mode_params(name("clock"), config),
                         {"format": "24h", "color": "255", "view": "big_clock"})

    def test_without_view_or_params(self):
        registry.register_mode_platform(name("paint"), "paint", "a::modes")
        self.assertEqual(registry.mode_params(name("paint"), {}), {})

    def test_clash(self):
        registry.register_mode_platform(name("clock"), "clock", "a::modes", lambda config: {"color": "1"})
        config = {"view": {"type": "big_clock", "options": {"color": "2"}}}
        with self.assertRaisesRegex(cv.Invalid, "both have the option\\(s\\) color"):
            registry.mode_params(name("clock"), config)


class DisplayConfiguration(Registered):
    def setUp(self):
        super().setUp()
        registry.register_screen(name("screen"), "p::screens")
        registry.register_view("clock", name("face"), "p::views")
        registry.register_effect(name("fire"), "p::effects")
        registry.register_mode_platform(name("clock"), "clock", "zilloscope::clock_register")
        digest = mock.patch.object(registry, "code_digest", lambda: "code-1")
        digest.start()
        self.addCleanup(digest.stop)

    def full(self, **block):
        screen = {"kind": "screen", "type": name("screen"), "options": {}}
        settings = {"project": "lab", "width": 35, "height": 25, "splash": True, "waiting_min_ms": 3000, "seed": 7,
                    "max_brightness": 0.5, "full_white_watts": 12.5, "e131_universe": 1,
                    "screens": {"splash": screen, "ota": screen}}
        settings.update(block)
        return {
            "zilloscope": settings,
            "zilloscope_mode": [{"platform": name("clock"), "name": "time",
                                 "view": {"kind": "view.clock", "type": name("face"), "options": {"size": "2"}}}],
            "zilloscope_effects": [{"name": "fire", "effect": {"kind": "effect", "type": name("fire"),
                                                                "options": {"speed": "3"}}}],
        }

    def test_calls_and_registers(self):
        result = registry.configuration(self.full())
        self.assertEqual(result.registers, ["zilloscope::zilloscope_register", "p::screens",
                                            "zilloscope::clock_register", "p::views", "p::effects"])
        self.assertEqual(result.calls, [
            ("set_screen", "splash", name("screen"), {}),
            ("set_screen", "ota", name("screen"), {}),
            ("add_mode", "time", "clock", {"size": "2", "view": name("face")}),
            ("add_effect", "fire", name("fire"), {"speed": "3"}),
        ])

    def test_settings(self):
        settings = registry.configuration(self.full()).settings
        self.assertEqual(settings["max_brightness"], 128)  # 0.5 of 255, rounded
        self.assertEqual(settings["default_mode"], "")
        self.assertEqual(registry.configuration(self.full(max_brightness=0.0)).settings["max_brightness"], 1)

    def test_fingerprint(self):
        first = registry.configuration(self.full())
        self.assertRegex(first.fingerprint, r"^[0-9a-f]{8}$")
        self.assertEqual(first.code, "code-1")
        self.assertEqual(registry.configuration(self.full()).fingerprint, first.fingerprint)
        self.assertNotEqual(registry.configuration(self.full(seed=8)).fingerprint, first.fingerprint)
        with mock.patch.object(registry, "code_digest", lambda: "code-2"):
            self.assertNotEqual(registry.configuration(self.full()).fingerprint, first.fingerprint)
        # an extension without hardware compiled (its block): in the fingerprint; none: as before them
        registry.register_extension(name("store"))
        self.assertEqual(registry.configuration(self.full()).fingerprint, first.fingerprint)
        self.assertNotEqual(registry.configuration({**self.full(), "test_registry": {}}).fingerprint, first.fingerprint)

    def test_capabilities(self):
        # none enabled: neither in the settings nor in the fingerprint, which stays what it was before them
        without = registry.configuration(self.full())
        self.assertNotIn("capabilities", without.settings)
        self.assertEqual(registry.configuration(self.full(capabilities={})).fingerprint, without.fingerprint)
        # enabled: a mask, bit n for capabilities()[n] (light 0, sd 5), whatever the YAML's order
        enabled = registry.configuration(self.full(capabilities={"sd": {}, "light": {}}))
        self.assertEqual(enabled.settings["capabilities"], 0b100001)
        self.assertEqual(registry.capabilities(), ("light", "mic", "motion", "presence", "rtc", "sd", "speaker"))
        self.assertEqual(registry.capability_mask(registry.capabilities()), 0x7F)
        self.assertNotEqual(enabled.fingerprint, without.fingerprint)

    def test_extension_settings(self):
        # an extension's settings (register_extension's settings, a function of its block), as text, by extension:
        # in the settings and the fingerprint; none when the function gives none
        registry.register_extension(name("rule"), capability=True, component="unittest",
                                    settings=lambda block: {"after_ms": block["after"]} if block.get("after") else {})
        self.addCleanup(registry._EXTENSIONS.pop, name("rule"))
        with_rule = registry.configuration(self.full(capabilities={name("rule"): {"after": 600000}}))
        self.assertEqual(with_rule.settings["extensions"], {name("rule"): {"after_ms": "600000"}})
        without = registry.configuration(self.full(capabilities={name("rule"): {}}))
        self.assertNotIn("extensions", without.settings)
        self.assertNotEqual(with_rule.fingerprint, without.fingerprint)
        # a capability not enabled gives none, whatever its block would be
        self.assertNotIn("extensions", registry.configuration(self.full(capabilities={"light": {}})).settings)

    def test_fnv1a(self):
        self.assertEqual(registry.fnv1a(""), 0x811C9DC5)
        self.assertEqual(registry.fnv1a("a"), 0xE40C292C)
        self.assertEqual(registry.fnv1a("é"), registry.fnv1a("é"))  # UTF-8 bytes


if __name__ == "__main__":
    unittest.main()


class Colors(unittest.TestCase):
    """The one form of a colour in a YAML (registry.color, the user's decision of 2026-12-12): "#RRGGBB", in quotes."""

    def test_accepted(self):
        self.assertEqual(registry.color("#FF9000"), "#ff9000")
        self.assertEqual(registry.color("#a271ff"), "#a271ff")
        self.assertEqual(registry.color.zs_option, {"kind": "color"})  # the test bench's colour picker

    def test_refused(self):
        for value, said in ((0xff9000, 'write it "#ff9000"'), ("ff9000", '"#RRGGBB"'), ("0xff9000", '"#RRGGBB"'),
                            ("#fff", '"#RRGGBB"'), ("red", '"#RRGGBB"'), (None, "in quotes"), (True, '"#RRGGBB"')):
            with self.subTest(value=value), self.assertRaises(cv.Invalid) as raised:
                registry.color(value)
            self.assertIn(said, str(raised.exception))


class Discovery(unittest.TestCase):
    """A component that fails to load is named with the type that stays unknown (its error, not only the type)."""

    def test_a_component_that_does_not_load(self):
        import types
        folder = Path(__import__("tempfile").mkdtemp())
        (folder / "unittest_broken").mkdir()
        (folder / "unittest_broken" / "__init__.py").write_text("", encoding="utf-8")
        self.addCleanup(lambda: __import__("shutil").rmtree(folder))
        self.addCleanup(registry._FAILED.clear)

        def get_component(name, exception=False):
            raise SyntaxError("invalid syntax (__init__.py, line 3)")

        with mock.patch("esphome.components.external_components.get_sources",
                        lambda: [types.SimpleNamespace(components_dir=str(folder))]), \
                mock.patch("esphome.loader.get_component", get_component):
            with self.assertRaises(cv.Invalid) as raised:
                registry.type_ref(registry.KIND_EFFECT)(name("nowhere"))
        message = str(raised.exception)
        self.assertIn(f"unknown effect type '{name('nowhere')}'", message)
        self.assertIn("the component unittest_broken failed to load: SyntaxError: invalid syntax", message)

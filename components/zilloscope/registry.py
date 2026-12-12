"""Python side of the type registry (registry.h): every screen, notification screen, mode view and effect type a
device can choose in its YAML.

A component that brings types registers them when it is imported, with:
- the C++ function that adds them to the registry at run time (e.g. "zillominee::zillominee_screens_register"),
  called once by the generated code before the device's configuration;
- the display sizes the type accepts, checked against the zilloscope: width and height (final validation);
- the schema of its options, turned into text for the C++ factory (params.h);
- for an effect, a view or a mode platform, the extensions it uses (required or optional), checked against those the
  display compiles (a capability is an extension: see register_extension).

Such a component is not declared in the YAML: a type it does not know yet makes the registry import the local
external components (discover), and the components that use types load the ones that bring them (auto_load). A
type with its own sources is compiled only when used (source_filter).

In the YAML a type is chosen by name, or by a mapping with `type:` and its options:

    waiting: zillominee_waiting
    waiting: { type: zillominee_waiting, speed: 2 }
"""
from dataclasses import dataclass, field
import functools
import json
from pathlib import Path
import re
import sys

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.core import CORE
from esphome.cpp_generator import RawExpression
from esphome.helpers import cpp_string_escape

KIND_SCREEN = "screen"
KIND_NOTIFICATION = "notification"
KIND_EFFECT = "effect"


def view_kind(mode_type):
    """Kind of the views of a mode type ("view.clock")."""
    return f"view.{mode_type}"


@dataclass(frozen=True)
class Sizes:
    """Display sizes a type accepts, bounds included."""

    min_width: int = 1
    min_height: int = 1
    max_width: int = 65535
    max_height: int = 65535

    def accepts(self, width, height):
        return self.min_width <= width <= self.max_width and self.min_height <= height <= self.max_height

    def __str__(self):
        if (self.min_width, self.min_height) == (self.max_width, self.max_height):
            return f"{self.min_width} x {self.min_height}"
        return f"{self.min_width} x {self.min_height} to {self.max_width} x {self.max_height}"


ANY_SIZE = Sizes()


# ---- extensions: what a component brings to the core besides types (PLAN-EXTENSIONS). An extension is declared once,
# in its component's Python (register_extension); the generated code hands it to the device's C++, tools/gen_config.py
# to the simulator's. Effects, views and mode platforms use extensions and never declare any: one that requires an
# extension the display does not compile is refused by esphome config; one that uses it optionally runs without it.
#
# A capability is an extension bound to hardware: an optional function a display enables at build time in its shared
# YAML (zilloscope: capabilities:), bound by the device to a generic ESPHome component in its hardware YAML
# (zilloscope_<capability>); the simulator brings its own, or reports it absent. An option that needs an extension is
# marked with needs().

REQUIRED = "required"
OPTIONAL = "optional"

# An effect's `speed` option, the pace of its whole scene (1 = as designed): read by fx::Pace (zilloscope_fx/fx.h).
SPEED = cv.float_range(min=0.25, max=4)
_NAME_PATTERN = re.compile(r"^[a-z][a-z0-9_]{0,23}$")
# An entity's key: an option of the YAML (the core's display_notification_sensor is 27 characters long).
_KEY_PATTERN = re.compile(r"^[a-z][a-z0-9_]{0,31}$")


# The platforms of an extension's entities (extension.py makes them on the device, the simulator announces them):
# their order is the C++'s (zilloscope_esphome.h, ExtensionPlatform; sim/api/api_server.h, Platform).
ENTITY_PLATFORMS = ("binary_sensor", "sensor", "text_sensor", "number", "switch", "select", "text", "button", "event")
# The platforms of a declared setting (Entity.setting), and the longest value one keeps (the device's preferences,
# zilloscope_esphome.h, PreferencesSettingsStore::kMaxLength).
SETTING_PLATFORMS = ("number", "switch", "select", "text")
SETTING_MAX_LENGTH = 123
# A setting's option in its entity's block: the value it starts with, until Home Assistant or the page changes it.
CONF_INITIAL_VALUE = "initial_value"
SERVICE_ARG_TYPES = ("bool", "int", "float", "string")  # services.h, ArgType


@dataclass(frozen=True)
class Entity:
    """A Home Assistant entity an extension brings: the option that declares it in the YAML (its key, also the name the
    C++ publishes it by), its platform, and its defaults (the YAML gives its name, and may change the icon...).
    in_binding: declared in the capability's binding (hardware YAML) rather than in the extension's block of the shared
    YAML: an entity that tells the device's hardware (present).
    setting: a declared setting (SETTING_PLATFORMS): its value is kept by the display (settings_store.h) and handed to
    the extension at each start; it starts with `initial`, or the initial_value the YAML gives its entity."""

    key: str
    platform: str
    icon: str = ""
    entity_category: str = ""  # "", "config" or "diagnostic"
    device_class: str = ""
    unit: str = ""  # sensor, number
    accuracy_decimals: int = 0  # sensor
    min: float = 0  # number
    max: float = 100
    step: float = 1
    options: tuple = ()  # select: its options; event: its event types
    max_length: int = 255  # text
    restore_mode: str = ""  # switch: ESPHome's default restore_mode ("" for its own)
    in_binding: bool = False
    setting: bool = False
    initial: object = None  # a setting's: None for the platform's own (min, off, the first option, "")


@dataclass(frozen=True)
class Tab:
    """A tab an extension brings to the display's page (zilloscope_web): its label, what it is for (shown by the page
    when it has no element of its own for the tab: web/embed/src/tabs.ts), and its name, the extension's unless given
    (the core's is "home"): the page's address names it (#<name>)."""

    label: str
    description: str = ""
    name: str = ""


@dataclass(frozen=True)
class Service:
    """A Home Assistant action an extension brings: its name (unique among every service of the display) and its
    arguments, ((name, type), ...) with a type of SERVICE_ARG_TYPES."""

    name: str
    args: tuple = ()


def _check_entities(entities, what):
    keys = set()
    for entity in entities:
        if not isinstance(entity, Entity):
            raise ValueError(f"zilloscope: {what}: an entity is a registry.Entity, not {entity!r}")
        if entity.platform not in ENTITY_PLATFORMS:
            raise ValueError(f"zilloscope: {what}: entity '{entity.key}' has the unknown platform '{entity.platform}'")
        if not _KEY_PATTERN.match(entity.key) or entity.key in keys:
            raise ValueError(f"zilloscope: {what}: entity key '{entity.key}' invalid or used twice")
        if entity.platform == "select" and not entity.options:
            raise ValueError(f"zilloscope: {what}: select '{entity.key}' needs its options")
        if entity.setting and (entity.platform not in SETTING_PLATFORMS or entity.in_binding):
            raise ValueError(f"zilloscope: {what}: setting '{entity.key}' must be one of {', '.join(SETTING_PLATFORMS)}"
                             ", in the extension's block")
        if entity.setting and entity.platform == "text" and entity.max_length > SETTING_MAX_LENGTH:
            raise ValueError(f"zilloscope: {what}: setting '{entity.key}' keeps {SETTING_MAX_LENGTH} characters "
                             "at most")
        if entity.setting and entity.initial is not None:
            setting_text(entity, entity.initial)  # refused if it is not one of its values
        keys.add(entity.key)
    return tuple(entities)


def _check_tab(tab, what):
    if tab is not None and (not isinstance(tab, Tab) or not tab.label or
                            (tab.name and not _NAME_PATTERN.match(tab.name))):
        raise ValueError(f"zilloscope: {what}: a tab is a registry.Tab with a label (and a name of lowercase letters, "
                         f"digits and '_'), not {tab!r}")
    return tab


def _check_services(services, what):
    names = set()
    for service in services:
        if not isinstance(service, Service) or not _NAME_PATTERN.match(service.name) or service.name in names:
            raise ValueError(f"zilloscope: {what}: service {service!r} invalid or declared twice")
        for arg in service.args:
            if len(arg) != 2 or not _NAME_PATTERN.match(arg[0]) or arg[1] not in SERVICE_ARG_TYPES:
                raise ValueError(f"zilloscope: {what}: service '{service.name}': argument {arg!r}, not (name, one of "
                                 f"{', '.join(SERVICE_ARG_TYPES)})")
        names.add(service.name)
    return tuple(services)


@dataclass
class Extension:
    """An extension's declaration (register_extension)."""

    name: str
    component: str  # the module that declares it
    # A capability's: its options in zilloscope: capabilities: <name>: (a schema; {} without any), and its label on
    # the unavailable screen (capabilities.h, kCapabilityLabels).
    capability: bool = False
    options: object = None
    label: str = ""
    # The extensions it uses, {name: REQUIRED or OPTIONAL}: a required one the display does not compile refuses it.
    requires: dict = field(default_factory=dict)
    # The C++ function that adds its implementation to the registry (registry.h, extensions()), e.g.
    # "zilloscope::light_extension_register"; called for a compiled extension, before the controller is created.
    register: str = ""
    entities: tuple = ()  # Entity, each declared by its key in the YAML
    services: tuple = ()  # Service
    # Its settings, from its block (extension_block): a function of the block that returns {key: value}, given to
    # its implementation as Params when the controller creates it (types.h, ControllerConfig::extension_params);
    # None, or {} returned: none.
    settings: object = None
    tab: object = None  # Tab, or None
    # Whether its implementation has a setup assistant (setup.h, Extension::setup): the display's page then has the
    # Setup tab (zilloscope_web's setup feature).
    setup: bool = False

    @property
    def domain(self):
        """Its component's name, the block that compiles an extension without hardware."""
        return self.component.rsplit(".", 1)[-1]


_EXTENSIONS = {}


def _check_uses(uses, what):
    """A {extension: REQUIRED or OPTIONAL} mapping; ValueError for a use that is neither (a mistake in the component
    that registers it, not in a YAML). The names are checked against the declared extensions when a YAML uses them
    (check_extensions): an extension may be declared after the types that use it."""
    checked = {}
    for name, use in dict(uses or {}).items():
        if not isinstance(name, str) or not name:
            raise ValueError(f"zilloscope: {what}: an extension is named by a string, not {name!r}")
        if use not in (REQUIRED, OPTIONAL):
            raise ValueError(f"zilloscope: {what}: extension '{name}' is '{use}', not '{REQUIRED}' or '{OPTIONAL}'")
        checked[name] = use
    return checked


def register_extension(name, *, capability=False, options=None, label="", requires=None, register="", component="",
                       entities=(), services=(), settings=None, tab=None, setup=False):
    """Declares an extension; called by its component when it is imported. capability: an extension bound to
    hardware, enabled in zilloscope: capabilities:, with its options (a schema) and its label; otherwise it is
    compiled by its component's block in the shared YAML. entities, services: what it brings to Home Assistant.
    settings: what its implementation gets of its block (Extension.settings). tab: a Tab of the display's page.
    setup: its implementation has a setup assistant (setup.h)."""
    if not _NAME_PATTERN.match(name):
        raise ValueError(f"zilloscope: extension '{name}': lowercase letters, digits and '_' only")
    what = f"extension '{name}'"
    extension = Extension(name, component or _caller(), bool(capability), options if options is not None else
                          cv.Schema({}), label or name.upper(), _check_uses(requires, what), register,
                          _check_entities(entities, what), _check_services(services, what), settings,
                          _check_tab(tab, what), bool(setup))
    known = _EXTENSIONS.get(name)
    if known is not None and known.component != extension.component:
        raise ValueError(f"zilloscope: extension '{name}' declared twice ({known.component}, {extension.component})")
    _EXTENSIONS[name] = extension
    return extension


def extension(name):
    """An extension's declaration, None if no component declares it (after discover)."""
    if name not in _EXTENSIONS:
        discover()
    return _EXTENSIONS.get(name)


def extensions():
    """Every declared extension, by name (after discover)."""
    discover()
    return dict(sorted(_EXTENSIONS.items()))


def capabilities():
    """The capabilities' names, in the order of their bits (capabilities.h, Capability): by name."""
    return tuple(name for name, info in extensions().items() if info.capability)


def capability_mask(names):
    """The CapabilityMask of capabilities.h for these names: bit n for capabilities()[n]."""
    return sum(1 << index for index, capability in enumerate(capabilities()) if capability in names)


def compiled_extensions(full):
    """The extensions a display compiles, from its validated configuration: its capabilities (zilloscope:
    capabilities:), and the extensions without hardware whose component's block it has."""
    compiled = set(full["zilloscope"].get("capabilities", {}))
    compiled |= {name for name, info in extensions().items() if not info.capability and info.domain in full}
    return compiled


def added_extensions(full):
    """The extensions without hardware a display compiles, by name: the controller adds them (add_extension). Not the
    core's: the controller is its implementation."""
    return sorted(name for name in compiled_extensions(full)
                  if not extension(name).capability and name != CORE_EXTENSION)


def extension_block(full, name):
    """The block that configures a compiled extension: its options and its entities' (zilloscope: capabilities:
    <name>: for a capability, its component's block otherwise); {} if none."""
    info = extension(name)
    block = full["zilloscope"].get("capabilities", {}).get(name) if info.capability else full.get(info.domain)
    return block or {}


def extension_settings(full):
    """The settings of the extensions a display compiles that have some, by name: {name: {key: value as text}}
    (Extension.settings), as the controller hands them to each (types.h, ControllerConfig::extension_params)."""
    compiled = compiled_extensions(full)
    found = {}
    for name, info in extensions().items():
        if name in compiled and info.settings is not None:
            params = {str(key): str(value) for key, value in (info.settings(extension_block(full, name)) or {}).items()}
            if params:
                found[name] = dict(sorted(params.items()))
    return found


def extension_tabs(full):
    """The tabs of the display's page the compiled extensions bring: [{name, label, description}], the core's first
    (its home tab), then by extension name (zilloscope_web's page_tabs adds its own; /zilloscope/info, protocol.h
    WebInfo.tabs)."""
    compiled = compiled_extensions(full)
    found = [(name != CORE_EXTENSION, name, info.tab) for name, info in extensions().items()
             if name in compiled and info.tab is not None]
    return [{"name": tab.name or name, "label": tab.label, "description": tab.description}
            for _, name, tab in sorted(found, key=lambda entry: entry[:2])]


def setup_extensions(full):
    """The compiled extensions that have a setup assistant (Extension.setup), by name: the display's page has the Setup
    tab when there is one (zilloscope_web's setup feature)."""
    compiled = compiled_extensions(full)
    return [name for name, info in extensions().items() if name in compiled and info.setup]


def extension_registers(full):
    """The C++ functions registering the implementations of the extensions a display compiles, by name (extension.h);
    the simulator and the mirrors call them (tools/gen_config.py), the device's bindings each its capability's."""
    compiled = compiled_extensions(full)
    return [info.register for name, info in extensions().items() if name in compiled and info.register]


def extension_services(full):
    """The services of the extensions a display compiles, the core's included: (extension, Service), by extension then
    as declared. cv.Invalid when two have the same name."""
    found, seen = [], {}
    for name in sorted(compiled_extensions(full)):
        for service in extension(name).services:
            if service.name in seen:
                raise cv.Invalid(f"the service '{service.name}' of the extension {name} is also {seen[service.name]}'s")
            seen[service.name] = name
            found.append((name, service))
    return found


def setting_text(entity, value):
    """A setting's value as text, as the extension gets it (extension.h, on_control): a number as the device's number
    gives it ("%g"), a switch "true" or "false", a select's option, a text; ValueError if it is not one of its
    values."""
    if entity.platform == "number":
        number = float(value)
        if not entity.min <= number <= entity.max:
            raise ValueError(f"setting '{entity.key}': {number} is not within [{entity.min:g}, {entity.max:g}]")
        return f"{number:g}"
    if entity.platform == "switch":
        if not isinstance(value, bool):
            raise ValueError(f"setting '{entity.key}': {value!r} is not true or false")
        return "true" if value else "false"
    if entity.platform == "select":
        if str(value) not in entity.options:
            raise ValueError(f"setting '{entity.key}': {value!r} is not one of {', '.join(entity.options)}")
        return str(value)
    text = str(value)
    if len(text) > entity.max_length:
        raise ValueError(f"setting '{entity.key}': longer than {entity.max_length} characters")
    return text


def setting_initial(entity, config):
    """A setting's first value as text: the YAML's initial_value, the declaration's initial, or the platform's own."""
    if CONF_INITIAL_VALUE in config:
        return setting_text(entity, config[CONF_INITIAL_VALUE])
    if entity.initial is not None:
        return setting_text(entity, entity.initial)
    return {"number": f"{float(entity.min):g}", "switch": "false", "select": str(entity.options[0]) if entity.options
            else "", "text": ""}[entity.platform]


def setting_version(entity):
    """The version a setting's value is kept under (settings_store.h): from what its values can be, so that a value kept
    under another declaration (other bounds, options, platform) is not read back."""
    shape = [entity.platform, float(entity.min), float(entity.max), float(entity.step), list(entity.options),
             entity.max_length]
    return fnv1a(json.dumps(shape)) or 1


def configured_entities(full):
    """The entities of the compiled extensions the shared YAML declares (in each extension's block): (extension,
    Entity, its validated configuration), by extension then as declared. Those of a binding are the device's own."""
    found = []
    for name in sorted(compiled_extensions(full)):
        block = extension_block(full, name)
        for entity in extension(name).entities:
            if not entity.in_binding and block.get(entity.key):
                found.append((name, entity, block[entity.key]))
    return found


# The core's own extension (components/zilloscope/__init__.py; extension.h, kCoreExtension): its entities' options are
# in the zilloscope: block, the platform (the ESPHome binding, the simulator) implements them; the controller runs its
# services (Controller::call).
CORE_EXTENSION = "core"


def needs(extension_name, validator):
    """An option's validator, marked as needing an extension: a YAML that sets the option on a display without it is
    refused (check_extensions). The option's value is validated by `validator`."""
    _check_uses({extension_name: REQUIRED}, "needs()")

    def validate(value):
        return validator(value)

    validate.zs_needs = extension_name
    validate.zs_inner = validator
    return validate


def _enable_hint(name):
    """How a display compiles an extension, as the refusals tell it."""
    info = _EXTENSIONS.get(name)
    if info is None:
        failed = "".join(f"; the component {component} failed to load: {why}"
                         for component, why in sorted(_FAILED.items()))
        return f"no component declares the extension {name}{failed}"
    if info.capability:
        return "enable it in zilloscope: capabilities:"
    return f"add the component that brings it ({info.component.rsplit('.', 1)[-1]})"


def _what(name):
    info = _EXTENSIONS.get(name)
    return "capability" if info is None or info.capability else "extension"


def _unknown(uses, what):
    """cv.Invalid for a name in `uses` that no component declares (a mistake in the component that uses it)."""
    for name in sorted(uses):
        if extension(name) is None:
            known = ", ".join(sorted(_EXTENSIONS)) or "none"
            raise cv.Invalid(f"{what} uses the unknown extension '{name}' (known: {known})")


def check_extensions(ref, compiled, where):
    """Raises cv.Invalid if the type chosen by `ref` (a type_ref result) requires an extension the display does not
    compile, or if one of its options needs one."""
    info = get(ref["kind"], ref["type"])
    if info is None:
        return
    _unknown(info.extensions, f"{where}: {ref['kind']} type '{ref['type']}'")
    _unknown(ref.get("needs", {}).values(), f"{where}: {ref['kind']} type '{ref['type']}'")
    _check_required(info.extensions, compiled, f"{where}: {ref['kind']} type '{ref['type']}'")
    for option, name in sorted(ref.get("needs", {}).items()):
        if name not in compiled:
            raise cv.Invalid(f"{where}: option '{option}' of {ref['kind']} type '{ref['type']}' needs the "
                             f"{_what(name)} {name}: {_enable_hint(name)}, or remove the option")


def _check_required(uses, compiled, what):
    missing = [name for name, use in sorted(uses.items()) if use == REQUIRED and name not in compiled]
    if not missing:
        return
    kinds = {_what(name) for name in missing}
    kind = kinds.pop() if len(kinds) == 1 else "extension"
    plural = len(missing) > 1
    noun = (kind[:-1] + "ies" if kind.endswith("y") else kind + "s") if plural else kind
    hints = sorted({_enable_hint(name) for name in missing})
    hint = hints[0].replace(" it ", " them ") if plural and len(hints) == 1 else "; ".join(hints)
    raise cv.Invalid(f"{what} requires the {noun} {', '.join(missing)}: {hint}")


def check_mode_extensions(mode, compiled, where):
    """Raises cv.Invalid if a mode's platform requires an extension the display does not compile."""
    info = mode_platform(mode["platform"])
    if info is None:
        return
    _unknown(info.extensions, f"{where}: platform {mode['platform']}")
    _check_required(info.extensions, compiled, f"{where}: platform {mode['platform']}")


def check_dependencies(compiled):
    """Raises cv.Invalid if a compiled extension requires one the display does not compile."""
    for name in sorted(compiled):
        info = extension(name)
        if info is None:
            raise cv.Invalid(f"unknown extension '{name}': {_enable_hint(name)}")
        _unknown(info.requires, f"extension {name}")
        _check_required(info.requires, compiled, f"extension {name}")


# Capabilities renamed (PLAN-EXTENSIONS, 2026-12-07): the old name is refused with the new one.
RENAMED_CAPABILITIES = {"sound": "speaker", "sound_level": "mic"}


def extension_schema(info):
    """The schema of an extension's block: its options, and an option for each of its entities declared there
    (extension.py builds an entity's schema, with ESPHome's platform)."""
    entities = [entity for entity in info.entities if not entity.in_binding]
    if not entities:
        return info.options
    from esphome.components.zilloscope import extension as entity_schemas  # ESPHome's platforms: only when needed

    return info.options.extend({cv.Optional(entity.key): entity_schemas.entity_schema(entity) for entity in entities})


def capabilities_schema(value):
    """Validator of zilloscope: capabilities:, the capabilities the display enables, each with its options (its
    extension's schema; {} or nothing for one without any)."""
    if value is None:
        value = {}
    if not isinstance(value, dict):
        raise cv.Invalid("expected a mapping of capabilities, e.g. motion: {}")
    result = {}
    for key, options in value.items():
        name = cv.string_strict(key)
        if name in RENAMED_CAPABILITIES:
            raise cv.Invalid(f"the capability '{name}' is now named '{RENAMED_CAPABILITIES[name]}': rename it in "
                             f"zilloscope: capabilities: (and zilloscope_{name}: to zilloscope_{RENAMED_CAPABILITIES[name]}:"
                             f" in the hardware YAML)", [key])
        info = extension(name)
        if info is None or not info.capability:
            known = ", ".join(capabilities())
            raise cv.Invalid(f"unknown capability '{name}' (known: {known})", [key])
        try:
            result[name] = extension_schema(info)({} if options is None else options)
        except cv.Invalid as error:
            error.prepend([key])
            raise
    return result


def exactly(width, height):
    return Sizes(width, height, width, height)


def between(min_width, min_height, max_width, max_height):
    return Sizes(min_width, min_height, max_width, max_height)


@dataclass
class TypeInfo:
    kind: str
    name: str
    register: str  # C++ function taking a zilloscope::Registry &
    sizes: Sizes = ANY_SIZE
    schema: cv.Schema = field(default_factory=lambda: cv.Schema({}))
    slots: tuple = ()  # screens: the slots it can fill (empty: any)
    # Its own source files in its component (by name), and that component's module: the device compiles them only when
    # its YAML uses the type (source_filter); a type without them is always compiled.
    sources: tuple = ()
    component: str = ""
    # Effects and views: the extensions it uses, {name: REQUIRED or OPTIONAL}.
    extensions: dict = field(default_factory=dict)
    # Views: what it declares it can draw, for its mode platform to check (the tiles mode's: tiles_config.py).
    traits: dict = field(default_factory=dict)


_TYPES = {}
_MODE_PLATFORMS = {}


@dataclass
class ModePlatform:
    """A mode platform (zilloscope_mode:): the C++ type it adds, its registration function, and its options from its
    validated configuration (the view's are added by zilloscope_mode)."""

    mode_type: str
    register: str
    params: object = None  # function(config) -> {key: text}, or None
    extensions: dict = field(default_factory=dict)  # the extensions it uses, {name: REQUIRED or OPTIONAL}
    icons: object = None  # function(config) -> [(icon name in the C++ table, size, where[, spec])], or None


def register_mode_platform(platform, mode_type, register, params=None, extensions=None, icons=None):
    """extensions: the ones its modes use, {name: REQUIRED or OPTIONAL}; icons: the icons a mode's options name
    (used_icons)."""
    _MODE_PLATFORMS[platform] = ModePlatform(mode_type, register, params,
                                             _check_uses(extensions, f"mode platform '{platform}'"), icons)


def mode_platform(platform):
    return _MODE_PLATFORMS.get(platform)


def mode_params(platform, config):
    """Options of a mode: its platform's, then its view's (with `view` = the view's type). cv.Invalid when both have
    an option of the same name (zilloscope's final validation calls it, so that esphome config tells it)."""
    info = _MODE_PLATFORMS[platform]
    params = dict(info.params(config) if info.params else {})
    view = config.get("view")
    if view is not None:
        shared = sorted(set(params) & (set(view["options"]) | {"view"}))
        if shared:
            # The controller gets one set of options: a view's would silently replace the platform's.
            raise cv.Invalid(f"mode platform '{platform}' and its view '{view['type']}' both have the option(s) "
                             f"{', '.join(shared)}")
        params.update(view["options"])
        params["view"] = view["type"]
    return params


def _add(info):
    key = (info.kind, info.name)
    if key in _TYPES and _TYPES[key].register != info.register:
        raise ValueError(f"zilloscope: {info.kind} type '{info.name}' registered twice")
    _TYPES[key] = info


def _caller():
    """Module of the component calling register_*: the one that brings the type."""
    return sys._getframe(2).f_globals.get("__name__", "")


def register_screen(name, register, *, sizes=ANY_SIZE, schema=None, slots=(), sources=(), component=""):
    _add(TypeInfo(KIND_SCREEN, name, register, sizes, schema or cv.Schema({}), tuple(slots), tuple(sources), component or _caller()))


def register_notification(name, register, *, sizes=ANY_SIZE, schema=None, sources=(), component=""):
    _add(TypeInfo(KIND_NOTIFICATION, name, register, sizes, schema or cv.Schema({}), (), tuple(sources), component or _caller()))


def register_view(mode_type, name, register, *, sizes=ANY_SIZE, schema=None, sources=(), component="", extensions=None,
                  traits=None):
    """extensions: the ones it uses, {name: REQUIRED or OPTIONAL}; traits: what it declares it can draw, for its
    mode platform (the tiles mode's: components/zilloscope_mode_tiles/tiles_config.py)."""
    _add(TypeInfo(view_kind(mode_type), name, register, sizes, schema or cv.Schema({}), (), tuple(sources),
                  component or _caller(), _check_uses(extensions, f"view type '{name}'"), dict(traits or {})))


def register_effect(name, register, *, sizes=ANY_SIZE, schema=None, sources=(), component="", extensions=None):
    """extensions: the ones it uses, {name: REQUIRED or OPTIONAL} (a capability is an extension)."""
    _add(TypeInfo(KIND_EFFECT, name, register, sizes, schema or cv.Schema({}), (), tuple(sources), component or _caller(),
                  _check_uses(extensions, f"effect type '{name}'")))


def effects_of(namespace, sizes, component):
    """A project's effects, one pair of files each: the type <name> has its <name>.cpp and <name>.h and its registration
    function <namespace>::register_<name>, so that the device compiles only the effects its YAML names (with
    FILTER_SOURCE_FILES = source_filter(component)), the simulator all of them (its test bench). Returns the function
    each effect of the component's __init__.py calls: effect(name, schema, extensions=None)."""

    def effect(name, schema, extensions=None):
        register_effect(name, f"{namespace}::register_{name}", sizes=sizes, schema=schema,
                        sources=(f"{name}.cpp", f"{name}.h"), component=component, extensions=extensions)

    return effect


def source_filter(component):
    """FILTER_SOURCE_FILES of a component bringing types with their own sources: the files of the types the device's
    YAML does not use (ESPHome compiles the declared components whole; their simulator compiles everything, for the
    test bench). A file shared with a used type stays."""

    def unused_sources():
        used = set(configuration(CORE.config).registers)
        mine = [info for info in _TYPES.values() if info.component == component]
        keep = {source for info in mine if info.register in used for source in info.sources}
        return sorted({source for info in mine if info.register not in used for source in info.sources} - keep)

    return unused_sources


def get(kind, name):
    return _TYPES.get((kind, name))


def names(kind):
    return sorted(name for k, name in _TYPES if k == kind)


def _option_text(value):
    """An option as the C++ reads it (params.h): text. Only scalars: a list or a mapping has no such text."""
    if isinstance(value, (list, tuple, dict)):
        raise cv.Invalid(f"an option is a single value, not {type(value).__name__} {value!r}")
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, float) and value.is_integer():
        return str(int(value))
    if isinstance(value, str):
        return value  # as given: an icon's name keeps its file (icons.IconFile)
    return str(value)


def type_ref(kind, *, slot=None):
    """Validator of a type choice: a name, or a mapping with `type:` and options. Result: {kind, type, options},
    options as text."""

    def validate(value):
        if isinstance(value, str):
            value = {"type": value}
        if not isinstance(value, dict) or "type" not in value:
            raise cv.Invalid(f"expected a {kind} type name, or a mapping with 'type:' and its options")
        name = cv.string_strict(value["type"])
        info = get(kind, name)
        if info is None:
            discover()
            info = get(kind, name)
        if info is None:
            known = ", ".join(names(kind)) or "none: load the component that brings them"
            failed = "".join(f"; the component {component} failed to load: {why}"
                             for component, why in sorted(_FAILED.items()))
            raise cv.Invalid(f"unknown {kind} type '{name}' (known: {known}){failed}")
        if slot is not None and info.slots and slot not in info.slots:
            raise cv.Invalid(f"{kind} type '{name}' cannot fill the slot '{slot}' (only {', '.join(info.slots)})")
        given = {k: v for k, v in value.items() if k != "type"}
        options = info.schema(given)
        ref = {"kind": kind, "type": name, "options": {k: _option_text(v) for k, v in options.items()}}
        # The options written in the YAML (not those set by a default) that need an extension (needs()).
        wanted = {str(key): getattr(validator, "zs_needs", None) for key, validator in info.schema.schema.items()
                  if str(key) in given}
        wanted = {option: extension_name for option, extension_name in wanted.items() if extension_name}
        if wanted:
            ref["needs"] = wanted
        return ref

    return validate


def check_size(ref, width, height, where):
    """Raises cv.Invalid if the type chosen by `ref` (a type_ref result) refuses the display size."""
    info = get(ref["kind"], ref["type"])
    if info is not None and not info.sizes.accepts(width, height):
        raise cv.Invalid(
            f"{where}: {ref['kind']} type '{ref['type']}' is drawn for {info.sizes}, not for {width} x {height}"
        )


def params_expression(params):
    """C++ zilloscope::Params literal of a {key: text} mapping."""
    items = ", ".join(f"{{{cpp_string_escape(k)}, {cpp_string_escape(v)}}}" for k, v in sorted(params.items()))
    return RawExpression(f"zilloscope::Params{{{items}}}")


def emit_register(core, kind, type_name):
    """Generated code: the C++ registration of a type's component, once per device."""
    info = get(kind, type_name)
    emit_register_function(core, info.register)


def emit_register_function(core, function):
    done = CORE.data.setdefault("zilloscope", {}).setdefault("registered", set())
    if function in done:
        return
    done.add(function)
    cg.add(RawExpression(f"{function}({core}->registry())"))


# ---- the icons a display compiles in (icons.py): named by the options of its types (icons.icon(size))

def icons_module():
    """icons.py, as ESPHome loads it, or next to this file (the registry's unit tests)."""
    try:
        from esphome.components.zilloscope import icons
    except ImportError:
        import icons
    return icons


def icon(size):
    """Validator of a type's option naming an icon drawn at size x size (icons.icon): `registry.icon(48)` in its
    schema."""
    return icons_module().icon(size)


def _type_refs(full):
    """(where, type_ref) of every type the display's YAML chooses: its screens, its modes' views, its effects."""
    block = full["zilloscope"]
    refs = [(f"screens: {slot}", ref) for slot, ref in block["screens"].items()]
    refs += [(f"mode {mode['name']}: view", mode["view"]) for mode in full.get("zilloscope_mode", []) if "view" in mode]
    refs += [(f"effect {effect['name']}", effect["effect"]) for effect in full.get("zilloscope_effects", [])]
    return refs


@dataclass(frozen=True)
class IconUse:
    """An icon a display's types or modes name, and where it comes from (decision 26 of the tiles mode)."""

    name: str        # its name in the C++ table (icons.table_name): an IconFile for a file, <name>_<size> for a kept one
    size: int
    where: str
    source: str      # "compiled", "url", "storage" or "sd"
    url: str = ""    # where the device and the mirrors fetch it: an http(s) URL, storage:<file> or sd:<file>
    mode: str = ""   # the mode that shows it (entering it reloads it); "" for a type's option
    reload_key: str = ""  # the input that reloads it (the mode's reload_entity_id), "" for none


def icon_uses(full):
    """Every IconUse of the display, in the YAML's order: a compiled icon once, a downloaded one once per mode. A
    platform's icons(config) gives (name, size, where) or (name, size, where, spec), name from icons.table_name, spec a
    dict of "source", "file", "base" (the icon's name as the YAML gives it) and "reload_key"; without a source, the
    display's (zilloscope: icons: source:). A compiled icon is named by its file (youtube_views_48.gif), a downloaded
    one too (base_url + that name) unless file: gives its address, and an icon the display keeps (storage, sd) by
    the name it was sent under from the display's page (file:, by default the icon's), without an extension.
    cv.Invalid for an icon named otherwise, a downloaded icon without an address, or a name both compiled and
    downloaded."""
    block = full["zilloscope"]
    defaults = block.get("icons", {})
    icons = icons_module()
    out, seen = [], {}

    def add(name, size, where, spec, mode=""):
        source = spec.get("source") or defaults.get("source", "compiled")
        base = spec.get("base") or getattr(name, "file", name)
        url = ""
        if source == "compiled" and not icons.is_file(base):
            raise cv.Invalid(f"{where}: icon '{base}' is compiled in: give the name of its file in the icons folder, "
                             f"with its extension ({base}_{size}.gif or .png)")
        if source in ("storage", "sd"):
            kept = spec.get("file") or base
            if icons.is_file(kept):
                raise cv.Invalid(f"{where}: icon '{kept}' is kept on the display (source: {source}): give the name "
                                 "it was sent under from the display's page, without an extension")
            url = f"{source}:{kept}"
        elif source == "url":
            file = spec.get("file") or base
            if not spec.get("file") and not icons.is_file(base):
                raise cv.Invalid(f"{where}: icon '{base}' is downloaded from base_url: give the name of its file, with "
                                 f"its extension ({base}.gif or .png), or its address in file:")
            if "://" in file:
                url = file
            elif defaults.get("base_url"):
                root = defaults["base_url"]
                url = root + ("" if root.endswith("/") else "/") + file
            else:
                raise cv.Invalid(f"{where}: icon '{name}' is downloaded (source: url), give its file as a whole URL, "
                                 f"or zilloscope: icons: base_url:")
        if name in seen and seen[name] != (source, url):
            raise cv.Invalid(f"{where}: icon '{name}' comes from two places ({seen[name][0]} and {source})")
        if any(u.name == name and u.size != size for u in out):
            raise cv.Invalid(f"{where}: icon '{base}' is drawn at two sizes: give each size its own file")
        seen[name] = (source, url)
        use = IconUse(name, size, where, source, url, mode, spec.get("reload_key", ""))
        if source == "compiled" and any(u.name == name for u in out):
            return
        if source != "compiled" and any(u.name == name and u.mode == mode and u.reload_key == use.reload_key
                                        for u in out):
            return
        out.append(use)

    for where, ref in _type_refs(full):
        info = get(ref["kind"], ref["type"])
        if info is None:
            continue
        for key, validator in info.schema.schema.items():
            size = getattr(validator, "zs_icon", None)
            name = ref["options"].get(str(key))
            if size and name:
                add(name, size, f"{where}: {key}", {})
    for mode in full.get("zilloscope_mode", []):
        info = mode_platform(mode["platform"])
        if info is not None and info.icons is not None:
            for found in info.icons(mode):
                name, size, where = found[:3]
                add(name, size, f"mode {mode['name']}: {where}", found[3] if len(found) > 3 else {}, mode["name"])
    return out


def used_icons(full):
    """(icon name, size, where) of every icon the display compiles in, in the YAML's order, each name once."""
    return [(use.name, use.size, use.where) for use in icon_uses(full) if use.source == "compiled"]


def remote_icon_calls(full):
    """The controller's add_remote_icon calls of the icons the display downloads: (method, name, url, params)."""
    calls = []
    for use in icon_uses(full):
        if use.source == "compiled":
            continue
        params = {"size": str(use.size)}
        if use.mode:
            params["mode"] = use.mode
        if use.reload_key:
            params["reload_key"] = use.reload_key
        calls.append(("add_remote_icon", use.name, use.url, params))
    return calls


def check_kept_icons(full):
    """cv.Invalid for an icon kept on the display (source storage or sd, storage_icons.h) on a display without its web
    page (zilloscope_web:), which keeps and serves the files. The page's storage: and the memory card (zilloscope_sd:)
    belong to the hardware's YAML (a partition, a card reader), which a project's shared YAML and its simulator do
    not see: without them the icon is never found, and nothing is drawn in its place."""
    if "zilloscope_web" in full:
        return
    for use in icon_uses(full):
        if use.source in ("storage", "sd"):
            raise cv.Invalid(f"{use.where}: icon {use.name} kept on the display (source: {use.source}): it needs "
                             "zilloscope_web: (with storage:)")


def loaded_icons(full):
    """The IconData of every icon the display uses, read from its icons folder; cv.Invalid naming where one is
    named when its file is missing or refused (the core's final validation calls it first)."""
    used = used_icons(full)
    if not used:
        return []
    icons = icons_module()
    folder = icons.icons_dir(full["zilloscope"], CORE.config_path)
    loaded = []
    for name, size, where in used:
        try:
            loaded.append(icons.load(folder, name, size))
        except cv.Invalid as error:
            raise cv.Invalid(f"{where}: {error.msg}") from error
    return loaded


# ---- the configuration of a display, as the device and its simulator apply it

def fnv1a(text):
    value = 2166136261
    for byte in text.encode():
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return value


@dataclass
class Configuration:
    """What the device's controller is given by its YAML: settings, registration functions (in call order) and the
    configuration calls (method, name, type, params). The fingerprint identifies it, with the version of the code
    (code_digest): the device publishes it in its display state, the simulator and the mirrors have it compiled in
    (tools/gen_config.py)."""

    project: str
    settings: dict
    registers: list
    calls: list
    fingerprint: str
    code: str = ""  # code_digest, part of the fingerprint
    icons: list = field(default_factory=list)  # the IconData compiled in (loaded_icons), their digest in the fingerprint


def configuration(full):
    """The Configuration of a validated configuration (the whole device, or the shared YAML in gen_config)."""
    block = full["zilloscope"]
    registers = ["zilloscope::zilloscope_register"]

    def need(function):
        if function not in registers:
            registers.append(function)

    calls = []
    for slot, ref in block["screens"].items():
        need(get(ref["kind"], ref["type"]).register)
        calls.append(("set_screen", slot, ref["type"], dict(ref["options"])))
    # The icons it downloads (remote_icons.h): declared before the modes, which find them by name.
    calls += remote_icon_calls(full)
    for mode in full.get("zilloscope_mode", []):
        info = mode_platform(mode["platform"])
        need(info.register)
        if "view" in mode:
            need(get(mode["view"]["kind"], mode["view"]["type"]).register)
        calls.append(("add_mode", mode["name"], info.mode_type, mode_params(mode["platform"], mode)))
    for effect in full.get("zilloscope_effects", []):
        ref = effect["effect"]
        need(get(ref["kind"], ref["type"]).register)
        calls.append(("add_effect", effect["name"], ref["type"], dict(ref["options"])))

    settings = {
        "width": int(block["width"]),
        "height": int(block["height"]),
        "default_mode": str(block.get("default_mode", "")),
        "splash": bool(block["splash"]),
        "waiting_min_ms": int(block["waiting_min_ms"]),
        "seed": int(block["seed"]),
        "max_brightness": max(1, round(float(block["max_brightness"]) * 255)),
        "full_white_watts": float(block["full_white_watts"]),
        "power_gamma": float(block.get("power_gamma", 1.0)),
        "max_watts": float(block.get("max_watts", 0)),
        "e131_universe": int(block["e131_universe"]),
    }
    # The enabled capabilities, as the controller takes them: a mask, bit n for capabilities()[n] (capabilities.h);
    # absent without any, so that the fingerprint of a display without them stays what it was.
    capabilities = capability_mask(block.get("capabilities", {}))
    if capabilities:
        settings["capabilities"] = capabilities
    # The extensions' settings (extension_settings): absent without any.
    params = extension_settings(full)
    if params:
        settings["extensions"] = params
    project = str(block["project"])
    code = code_digest()
    fingerprinted = [project, settings, registers, [list(call) for call in calls], code]
    # The extensions without hardware it compiles (added_extensions): absent without any, so that the fingerprint of
    # a display without them stays what it was.
    added = added_extensions(full)
    if added:
        fingerprinted.append(added)
    # The icons compiled in: absent without any, so that the fingerprint of a display without them stays what it was.
    icons = loaded_icons(full)
    if icons:
        fingerprinted.append({"icons": icons_module().digest(icons)})
    text = json.dumps(fingerprinted, sort_keys=True)
    return Configuration(project, settings, registers, calls, f"{fnv1a(text):08x}", code, icons)


LOGIC_SUFFIXES = (".c", ".cpp", ".h")


def code_dirs():
    """The component directories whose code draws the display: the core's (zilloscope*) and those of the components
    that bring types (all of them, after discover)."""
    discover()
    dirs = {path for path in Path(__file__).resolve().parent.parent.glob("zilloscope*") if path.is_dir()}
    for info in _TYPES.values():
        module = sys.modules.get(info.component)
        if module is not None and getattr(module, "__file__", None):
            dirs.add(Path(module.__file__).resolve().parent)
    return sorted(dirs, key=lambda path: path.name)


@functools.lru_cache(maxsize=None)
def code_digest():
    """Version of the code the pixels come from, in the fingerprint: a digest of the shared logic sources of the
    code_dirs (every C and C++ file but the ESPHome bindings, *_esphome.*), by component and file name, line endings
    ignored. The device and the simulator are built from the same files, so a changed screen or effect changes the
    fingerprint even when the YAML does not: the card's module URL (?v=<fingerprint>) changes with it, and a mirror
    built from older code can tell."""
    import hashlib

    digest = hashlib.sha256()
    for directory in code_dirs():
        for path in sorted(directory.iterdir()):
            if path.suffix not in LOGIC_SUFFIXES or "_esphome." in path.name or not path.is_file():
                continue
            digest.update(f"{directory.name}/{path.name}\0".encode())
            digest.update(path.read_bytes().replace(b"\r\n", b"\n"))
            digest.update(b"\0")
    return digest.hexdigest()[:16]


# ---- the catalog of the simulator page's test bench: every type the display's build knows, with its options

def option_kind(kind, **extra):
    """Marks a custom option validator for the test bench (e.g. option_kind("color")): its kind and hints."""

    def mark(validator):
        validator.zs_option = {"kind": kind, **extra}
        return validator

    return mark


_COLOR = re.compile(r"^#[0-9a-fA-F]{6}$")


@option_kind("color")
def color(value):
    """A colour in a YAML, its one form (the user's decision of 2026-12-12): "#RRGGBB", in quotes, since # starts a
    comment in YAML. Given to the C++ as "#rrggbb" (params.h's param_color reads it)."""
    if value is None:
        raise cv.Invalid('colour missing: write it in quotes, "#RRGGBB" (# starts a comment in YAML)')
    if isinstance(value, int) and not isinstance(value, bool) and 0 <= value <= 0xFFFFFF:
        raise cv.Invalid(f'colour {value:#08x}: write it "#{value:06x}", in quotes')
    if not isinstance(value, str) or not _COLOR.match(value):
        raise cv.Invalid(f'colour {value!r}: "#RRGGBB", in quotes')
    return value.lower()


def _describe_validator(validator):
    import voluptuous as vol
    from esphome.schema_extractors import SCHEMA_EXTRACT

    needed = getattr(validator, "zs_needs", None)
    if needed:
        return {**_describe_validator(validator.zs_inner), "needs": needed}
    marked = getattr(validator, "zs_option", None)
    if marked:
        return dict(marked)
    if validator is cv.boolean:
        return {"kind": "bool"}
    if isinstance(validator, vol.All):
        described = {"kind": "text"}
        for inner in validator.validators:
            if inner is cv.int_ or getattr(inner, "type", None) is int:
                described["kind"] = "int"
            elif inner is cv.float_ or getattr(inner, "type", None) is float:
                described["kind"] = "float"
            elif isinstance(inner, vol.Range):
                if inner.min is not None:
                    described["min"] = inner.min
                if inner.max is not None:
                    described["max"] = inner.max
        return described
    if validator is cv.int_:
        return {"kind": "int"}
    if validator is cv.float_:
        return {"kind": "float"}
    if callable(validator) and "one_of" in getattr(validator, "__qualname__", ""):
        try:
            values = validator(SCHEMA_EXTRACT)
        except Exception:  # noqa: BLE001 - not a one_of after all
            values = None
        if isinstance(values, (list, tuple)):
            return {"kind": "choice", "choices": [str(v) for v in values]}
    return {"kind": "text"}


def describe_options(schema):
    """The options of a type's schema: name, kind (bool, int, float, choice, color, text), bounds, choices, default;
    their values travel as text, as params.h reads them."""
    import voluptuous as vol

    options = []
    for key, validator in schema.schema.items():
        option = {"name": str(key), **_describe_validator(validator)}
        default = getattr(key, "default", vol.UNDEFINED)
        if default is not vol.UNDEFINED:
            option["default"] = _option_text(default() if callable(default) else default)
        options.append(option)
    return options


# The components discover() could not load, and why: said with a type that stays unknown (a mistake in a component's
# __init__.py would otherwise read as a wrong type name in the YAML).
_FAILED = {}


def discover():
    """Imports every component of the local external_components (the core's and the project's), so that all their
    types register: a YAML names types, not the components that bring them (auto_load adds those to the build). The
    test bench lists them all."""
    from esphome.components.external_components import get_sources
    from esphome.loader import get_component

    for source in get_sources():
        for init in sorted(Path(source.components_dir).glob("*/__init__.py")):
            component = init.parent.name
            try:
                get_component(component, exception=True)
                _FAILED.pop(component, None)
            except Exception as error:  # noqa: BLE001 - a component that does not load brings no type: kept to say
                _FAILED[component] = f"{type(error).__name__}: {error}"


def _domain(info):
    parts = info.component.split(".")
    return parts[2] if len(parts) == 3 and parts[:2] == ["esphome", "components"] else None


def auto_load(base, refs):
    """AUTO_LOAD of a component that uses types: `base`, plus the components that bring the types its validated
    configuration chooses (`refs(config)`: type_ref results). ESPHome calls it once the schemas are checked."""

    def load(config):
        loads = list(base)
        try:
            chosen = list(refs(config))
        except (KeyError, TypeError, AttributeError):
            return loads
        for ref in chosen:
            info = get(ref["kind"], ref["type"]) if isinstance(ref, dict) else None
            domain = _domain(info) if info else None
            if domain and domain not in loads:
                loads.append(domain)
        return loads

    return load


def _available(full):
    block = full["zilloscope"]
    width, height = int(block["width"]), int(block["height"])
    return {key: info for key, info in sorted(_TYPES.items()) if info.sizes.accepts(width, height)}


def lab_registers(full, identity):
    """Registration functions of the available types (discover) the YAML does not call: the
    simulator and its mirror call them for the test bench only, outside the configuration and its fingerprint."""
    extra = []
    for info in _available(full).values():
        if info.register not in identity.registers and info.register not in extra:
            extra.append(info.register)
    return extra


def catalog(full, identity):
    """The test bench's catalog (tools/gen_config.py, config.json): every available type that accepts the display's
    size (the YAML's and those of its components it does not use: lab_registers), with its options, and what the
    YAML configured."""
    block = full["zilloscope"]
    types = {"effects": {}, "screens": {}, "notifications": {}, "views": {}}
    for (kind, name), info in _available(full).items():
        entry = {"options": describe_options(info.schema)}
        if kind == KIND_EFFECT:
            if info.extensions:
                entry["extensions"] = dict(sorted(info.extensions.items()))
            types["effects"][name] = entry
        elif kind == KIND_SCREEN:
            types["screens"][name] = {**entry, "slots": list(info.slots)}
        elif kind == KIND_NOTIFICATION:
            types["notifications"][name] = entry
        elif kind.startswith("view."):
            types["views"].setdefault(kind[len("view."):], {})[name] = entry
    modes = []
    for mode in full.get("zilloscope_mode", []):
        info = mode_platform(mode["platform"])
        platform_params = dict(info.params(mode) if info.params else {})
        view = mode.get("view")
        modes.append({"name": mode["name"], "type": info.mode_type, "params": platform_params,
                      "view": {"type": view["type"], "options": dict(view["options"])} if view else None})
    configured = {
        "screens": [{"slot": slot, "type": ref["type"], "params": dict(ref["options"])}
                    for slot, ref in block["screens"].items()],
        "modes": modes,
        "effects": [{"name": e["name"], "type": e["effect"]["type"], "params": dict(e["effect"]["options"])}
                    for e in full.get("zilloscope_effects", [])],
    }
    return {**types, "configured": configured}

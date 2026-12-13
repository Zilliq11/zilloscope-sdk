"""Zilloscope core: ESPHome binding of the shared controller (controller.h).

The device's YAML chooses a screen for every slot (all of them: the core has none), its modes (zilloscope_mode:
platforms, zilloscope_mode_*) and its effects (zilloscope_effects:). The types come from the project's components,
registered in registry.py; the same resolved configuration is read by the simulator and the mirrors
(tools/gen_config.py), so that they draw the same pixels.

Its Home Assistant entities and actions are those of the core's extension ("core", CORE_ENTITIES and CORE_SERVICES
below): the entities declared by their options in the zilloscope: block, made like every extension's (extension.py) and
implemented by the binding; the services registered through the generic adapter (service_adapter_esphome.h) and run by
the controller (Controller::call). Home Assistant states are read through CustomAPIDevice, hence the two api: options
required below.

Stream mode: the component receives E1.31 itself (UDP 5568, unicast; do not add ESPHome's e131 component, which
would take the same port). The first universe is e131_universe; a frame of width x height takes one universe per
170 lights.
"""
import logging
import re
import unicodedata

import esphome.codegen as cg
from esphome.components import display, light, time
import esphome.config_validation as cv
from esphome.const import (
    CONF_DISPLAY_ID,
    CONF_HEIGHT,
    CONF_ID,
    CONF_NAME,
    CONF_PLATFORM,
    CONF_TIME_ID,
    CONF_WIDTH,
)
from esphome.core import CORE
from esphome.coroutine import CoroPriority, coroutine_with_priority
import esphome.final_validate as fv

from . import registry

CODEOWNERS = []
DEPENDENCIES = ["api", "display", "network"]
# Plus the components that bring the chosen screens (registry.auto_load).
_TYPES_LOAD = registry.auto_load(
    ["zilloscope_gfx", "zilloscope_fx", "zilloscope_fonts", "socket", "text_sensor", "number", "switch", "text",
     "button", "select"],
    lambda config: config["screens"].values(),
)


def AUTO_LOAD(config):  # noqa: N802 - ESPHome's name
    """The core's components, those of the chosen screens, and the platforms of the entities the capabilities' blocks
    declare (an extension without hardware loads its own)."""
    loads = _TYPES_LOAD(config)
    try:
        blocks = dict(config.get("capabilities", {}))
    except (AttributeError, TypeError):
        return loads
    for name, block in blocks.items():
        info = registry.extension(name)
        for entity in info.entities if info else ():
            if isinstance(block, dict) and block.get(entity.key) and entity.platform not in loads:
                loads.append(entity.platform)
    return loads

CONF_ZILLOSCOPE_ID = "zilloscope_id"
CONF_CAPABILITIES = "capabilities"
CONF_SCREENS = "screens"
CONF_PROJECT = "project"
CONF_DEFAULT_MODE = "default_mode"
CONF_SPLASH = "splash"
CONF_OTA_LIGHT_ID = "ota_light_id"
CONF_WAITING_MIN_MS = "waiting_min_ms"
CONF_SEED = "seed"
CONF_E131_UNIVERSE = "e131_universe"
CONF_HA_GRACE = "ha_grace"
CONF_FULL_WHITE_WATTS = "full_white_watts"
CONF_POWER_GAMMA = "power_gamma"
CONF_MAX_WATTS = "max_watts"
CONF_EFFECT_TIMING = "effect_timing"
CONF_MODE_SENSOR = "mode_sensor"
CONF_EFFECT_SENSOR = "effect_sensor"
CONF_ITEM_SENSOR = "item_sensor"
CONF_ITEM_ROTATION_SWITCH = "item_rotation_switch"
CONF_DISPLAY_STATE_SENSOR = "display_state_sensor"
CONF_DISPLAY_NOTIFICATION_SENSOR = "display_notification_sensor"
CONF_MAX_BRIGHTNESS = "max_brightness"
CONF_BRIGHTNESS_NUMBER = "brightness_number"
CONF_DISPLAY_SWITCH = "display_switch"
CONF_NOTIFICATION_TEXT = "notification_text"
CONF_NOTIFICATION_BUTTON = "notification_button"
CONF_NOTIFICATION_TYPE = "notification_type"
# Same names and order as kNotificationTypeNames (types.h; tests/tools/test_core_tables.py).
NOTIFICATION_TYPES = ["info", "warning", "alert", "text"]

# The core's Home Assistant entities, each declared by its option of the zilloscope: block. The device makes them as
# every extension's (extension.py), the simulator announces them from the generated tables (tools/gen_config.py), and
# both hand Home Assistant's commands to the same platform-free code (core_entities.h; tests/tools/
# test_core_tables.py). A button <service>_button calls the core's service of that name (button_service).
CORE_ENTITIES = (
    registry.Entity(CONF_MODE_SENSOR, "text_sensor", icon="mdi:view-carousel"),
    registry.Entity(CONF_EFFECT_SENSOR, "text_sensor", icon="mdi:auto-fix"),
    registry.Entity(CONF_DISPLAY_STATE_SENSOR, "text_sensor", icon="mdi:monitor-eye", entity_category="diagnostic"),
    registry.Entity(CONF_DISPLAY_NOTIFICATION_SENSOR, "text_sensor", icon="mdi:message-text",
                    entity_category="diagnostic"),
    # 0..100 % of max_brightness, kept across reboots. Only the panels change: the mirrors stay as they are, black at
    # 0 %.
    registry.Entity(CONF_BRIGHTNESS_NUMBER, "number", icon="mdi:brightness-6", unit="%", min=0, max=100, step=1),
    # Display power, for the device, the simulator and the mirrors (black when off).
    registry.Entity(CONF_DISPLAY_SWITCH, "switch", icon="mdi:monitor", restore_mode="RESTORE_DEFAULT_ON"),
    # Text and type of the next notification, sent only by notification_button.
    registry.Entity(CONF_NOTIFICATION_TEXT, "text", icon="mdi:message-text-outline", max_length=255),
    registry.Entity(CONF_NOTIFICATION_TYPE, "select", icon="mdi:message-alert-outline",
                    options=tuple(NOTIFICATION_TYPES)),
    registry.Entity(CONF_NOTIFICATION_BUTTON, "button", icon="mdi:message-arrow-right"),
    # Next or previous mode or effect, as the services of the same names.
    registry.Entity("mode_next_button", "button", icon="mdi:skip-next"),
    registry.Entity("mode_prev_button", "button", icon="mdi:skip-previous"),
    registry.Entity("next_effect_button", "button", icon="mdi:skip-forward"),
    registry.Entity("previous_effect_button", "button", icon="mdi:skip-backward"),
    # A mode shown item by item (the tiles): the item shown, the next or previous one, and the rotation (off: the
    # item shown stays), kept across reboots (decision 5 of the tiles mode).
    registry.Entity(CONF_ITEM_SENSOR, "text_sensor", icon="mdi:view-dashboard-variant"),
    registry.Entity("item_next_button", "button", icon="mdi:chevron-right"),
    registry.Entity("item_prev_button", "button", icon="mdi:chevron-left"),
    registry.Entity(CONF_ITEM_ROTATION_SWITCH, "switch", icon="mdi:rotate-right", restore_mode="RESTORE_DEFAULT_ON"),
)
# The core's Home Assistant actions: the same names and arguments as the Zillominee's first firmware, so that its
# automations carry over. The controller has a handler for each (Controller::kServiceHandlers: tests/tools/
# test_core_tables.py).
CORE_SERVICES = (
    registry.Service("mode", (("name", "string"),)),
    registry.Service("mode_next"),
    registry.Service("mode_prev"),
    registry.Service("start_effect", (("name", "string"),)),
    registry.Service("stop_effect"),
    registry.Service("next_effect"),
    registry.Service("previous_effect"),
    registry.Service("notify", (("type", "int"), ("content", "string"))),
    registry.Service("notify_timed", (("type", "int"), ("content", "string"), ("timeout", "int"))),
    # Hold the stream mode, or leave it and ignore the current stream until it ends (stream mode: controller.h).
    registry.Service("start_stream"),
    registry.Service("stop_stream"),
    # A mode shown item by item: the item of that name (its mode entered), the next or previous one, the rotation.
    registry.Service("item", (("name", "string"),)),
    registry.Service("item_next"),
    registry.Service("item_prev"),
    registry.Service("item_rotation", (("on", "bool"),)),
)
registry.register_extension(registry.CORE_EXTENSION, entities=CORE_ENTITIES, services=CORE_SERVICES,
                            tab=registry.Tab("Home", "The display: mode, effect, brightness, notification", name="home"),
                            component=__name__)


def button_service(key):
    """The core's service a button of CORE_ENTITIES calls (its option without _button), None for the notification
    button (it sends the notification text)."""
    service = key[: -len("_button")] if key.endswith("_button") else ""
    return service if service in {declared.name for declared in CORE_SERVICES} else None

# Same names and order as Slot (screen.h, kSlotNames), and the notification slot (tests/tools/test_core_tables.py).
SLOTS = ["splash", "waiting", "ota", "stream_waiting", "stream_remote", "offline"]
NOTIFICATION_SLOT = "notification"

# Namespace of the binding. Not "zilloscope": the shared code owns ::zilloscope, and main.cpp has
# "using namespace esphome".
zilloscope_ns = cg.esphome_ns.namespace("zilloscope_esphome")
ZilloscopeComponent = zilloscope_ns.class_("ZilloscopeComponent", cg.Component)

# After the names extension.py takes from here.
from . import extension  # noqa: E402

_NAME = re.compile(r"^[a-z0-9_]{1,24}$")
RESERVED_NAMES = ("stream", "none")


def project_name(value):
    """Name of a display (projects/<project>), in the display state and the mirror module's address."""
    value = cv.string_strict(value)
    if not _NAME.match(value):
        raise cv.Invalid(f"'{value}': lowercase letters, digits and '_' only, 24 at most")
    return value


def item_name(value):
    """Name of a mode or an effect, seen by Home Assistant (services, sensors) and in the display state."""
    value = cv.string_strict(value)
    if not _NAME.match(value):
        raise cv.Invalid(f"'{value}': lowercase letters, digits and '_' only, 24 at most")
    if value in RESERVED_NAMES:
        raise cv.Invalid(f"'{value}' is reserved")
    return value


SCREENS_SCHEMA = cv.Schema(
    {
        **{cv.Required(slot): registry.type_ref(registry.KIND_SCREEN, slot=slot) for slot in SLOTS},
        cv.Required(NOTIFICATION_SLOT): registry.type_ref(registry.KIND_NOTIFICATION),
    }
)

CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(ZilloscopeComponent),
            # The display's name, shared by its devices, its simulator and its mirror module (/local/zilloscope/
            # <project>.js): published in the display state, with the fingerprint of the configuration.
            cv.Required(CONF_PROJECT): project_name,
            cv.Required(CONF_DISPLAY_ID): cv.use_id(display.Display),
            # The display size the screens and effects are drawn for, checked against their types.
            cv.Required(CONF_WIDTH): cv.int_range(min=1, max=1024),
            cv.Required(CONF_HEIGHT): cv.int_range(min=1, max=1024),
            cv.Optional(CONF_TIME_ID): cv.use_id(time.RealTimeClock),
            # Every slot, all required: a missing screen refuses the configuration.
            cv.Required(CONF_SCREENS): SCREENS_SCHEMA,
            # Optional hardware functions, enabled at build time, each with its options (declared by its extension,
            # zilloscope_<capability>; registry.capabilities_schema): an effect that requires one, or an option that
            # needs one, is refused without it. Shared with the simulator and the mirrors (in the fingerprint); the
            # device binds each one to its hardware in its own YAML.
            cv.Optional(CONF_CAPABILITIES, default={}): registry.capabilities_schema,
            # Omitted: the first mode.
            cv.Optional(CONF_DEFAULT_MODE): item_name,
            # At power-on the splash plays whole, then the waiting screen while the time is missing (Wi-Fi or
            # Home Assistant not ready). false: no splash (its screen is still declared).
            cv.Optional(CONF_SPLASH, default=True): cv.boolean,
            # The addressable light behind the display (ESP32): during an OTA, the OTA screen is pushed to it from a
            # task on the other core, the progress smoothed; without it, the screen is drawn at each progress callback
            # (about once per second). Sets CONFIG_RMT_TX_ISR_CACHE_SAFE: frames sent while the flash is written
            # would otherwise come out garbled.
            cv.Optional(CONF_OTA_LIGHT_ID): cv.All(cv.only_on_esp32, cv.use_id(light.AddressableLightState)),
            # Without a splash: the waiting screen's shortest time.
            cv.Optional(CONF_WAITING_MIN_MS, default=3000): cv.positive_int,
            # Without a client of the API (Home Assistant) for this long, every value Home Assistant gave becomes
            # "unavailable" (Controller::set_api_connected); 0s: never.
            cv.Optional(CONF_HA_GRACE, default="5min"): cv.positive_time_period_milliseconds,
            # With the start step of each scene, fixes every random draw: shared with the mirrors.
            cv.Optional(CONF_SEED, default=0x4D5A4C4F): cv.hex_uint32_t,
            # The folder of the icons its types name (icons.py), relative to the YAML's folder: by default the
            # project's assets/icons/.
            cv.Optional("icons_dir"): cv.string_strict,
            # Where an icon comes from when its option does not say (icons.py, the tiles mode's decision 26):
            # compiled (its file in icons_dir, into the firmware and the mirrors), url (downloaded from base_url + its
            # file, the icon's name by default, by the device and by each mirror), storage or sd (a file the
            # display keeps, sent from its page: zilloscope_web storage:, the sd capability; the mirrors ask the
            # add-on's relay for it).
            cv.Optional("icons", default={}): cv.Schema(
                {
                    cv.Optional("source", default="compiled"): cv.one_of("compiled", "url", "storage", "sd", lower=True),
                    cv.Optional("base_url"): cv.url,
                }
            ),
            # Home Assistant's address, for a picture it serves (a media player's cover, entity_picture relative to it):
            # by default http://<the address of the API client named "Home Assistant">:8123; this one for https,
            # another port or a proxy.
            cv.Optional("homeassistant_url"): cv.url,
            # Stream mode: first E1.31 universe, as the senders and the relay use it.
            cv.Optional(CONF_E131_UNIVERSE, default=1): cv.int_range(min=1, max=63999),
            # Estimated power of a full white frame at full brightness (0: no estimate).
            cv.Optional(CONF_FULL_WHITE_WATTS, default=0): cv.positive_float,
            # For that estimate, what the LED driver does to a frame: its gamma (1: none), and the most it lets the
            # display draw, in watts (a current cap; 0: none).
            cv.Optional(CONF_POWER_GAMMA, default=1.0): cv.float_range(min=0.1, max=5.0),
            cv.Optional(CONF_MAX_WATTS, default=0): cv.positive_float,
            # A measurement build: the running effect's render times in the log every 10 s (tools/measure_effects.py).
            # The device only: not a setting the mirrors share, so the fingerprint does not change.
            cv.Optional(CONF_EFFECT_TIMING, default=False): cv.boolean,
            # Panel brightness at 100 % in Home Assistant (100 % = 255, the driver's maximum).
            cv.Optional(CONF_MAX_BRIGHTNESS, default="100%"): cv.All(cv.percentage, cv.Range(min=0.01)),
            # The core's entities (CORE_ENTITIES), each by its option.
            **{cv.Optional(entity.key): extension.entity_schema(entity) for entity in CORE_ENTITIES},
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.has_none_or_all_keys(CONF_NOTIFICATION_TEXT, CONF_NOTIFICATION_TYPE, CONF_NOTIFICATION_BUTTON),
)


_LOGGER = logging.getLogger(__name__)

# The Home Assistant card finds a display's sensors by the end of their entity ids, made from these sensors' names:
# <device>_display_state and <device>_display_notification (web/card/entities.ts). It also knows the state sensor by
# what it holds while the device is online, and the notification sensor by its default icon; a card can be given
# both (entity, notification_entity).
SENSOR_NAMES = {
    CONF_DISPLAY_STATE_SENSOR: ("Display state", "display_state", "entity"),
    CONF_DISPLAY_NOTIFICATION_SENSOR: ("Display notification", "display_notification", "notification_entity"),
}


def entity_slug(name):
    """The end of an entity id Home Assistant makes from a name: accents dropped, lowercase, '_' between words."""
    text = "".join(c for c in unicodedata.normalize("NFD", str(name)) if not unicodedata.combining(c))
    return re.sub(r"[^a-z0-9]+", "_", text.lower()).strip("_")


def sensor_name_warnings(config):
    """What to tell about the display's sensors named otherwise than the card expects."""
    warnings = []
    for key, (default, wanted, option) in SENSOR_NAMES.items():
        name = config.get(key, {}).get(CONF_NAME)
        if name and entity_slug(name) != wanted:
            warnings.append(
                f"{key}: named '{name}', its entity id ends in _{entity_slug(name)}, not _{wanted}: the card may not "
                f"find it (name it '{default}', or give the card its entity id with the option {option})"
            )
    return warnings


def _final_validate(config):
    full = fv.full_config.get()
    api = full.get("api", {})
    missing = [key for key in ("custom_services", "homeassistant_states") if not api.get(key)]
    if missing:
        raise cv.Invalid(f"zilloscope needs 'api:' with {', '.join(k + ': true' for k in missing)}")

    width, height = config[CONF_WIDTH], config[CONF_HEIGHT]
    size = _display_size(full, config[CONF_DISPLAY_ID])
    if size is not None and size != (width, height):
        raise cv.Invalid(f"width x height is {width} x {height}, the display is {size[0]} x {size[1]}")
    for slot, ref in config[CONF_SCREENS].items():
        registry.check_size(ref, width, height, f"screens: {slot}")
    registry.loaded_icons(full)  # every icon named: its file there, at its type's size, within the limits
    registry.check_kept_icons(full)  # an icon kept on the display: a storage that keeps it

    compiled = registry.compiled_extensions(full)
    registry.check_dependencies(compiled)
    registry.extension_services(full)  # no two services of the same name

    modes = full.get("zilloscope_mode", [])
    if not modes:
        raise cv.Invalid("zilloscope needs at least one mode (zilloscope_mode:)")
    names = [mode["name"] for mode in modes]
    for mode in modes:
        if names.count(mode["name"]) > 1:
            raise cv.Invalid(f"mode name '{mode['name']}' used twice")
        registry.check_mode_extensions(mode, compiled, f"mode {mode['name']}")
        if "view" in mode:
            registry.check_size(mode["view"], width, height, f"mode {mode['name']}: view")
            registry.check_extensions(mode["view"], compiled, f"mode {mode['name']}: view")
        if registry.mode_platform(mode[CONF_PLATFORM]) is not None:
            try:
                registry.mode_params(mode[CONF_PLATFORM], mode)
            except cv.Invalid as error:
                raise cv.Invalid(f"mode {mode['name']}: {error.msg}") from error
    if CONF_DEFAULT_MODE in config and config[CONF_DEFAULT_MODE] not in names:
        raise cv.Invalid(f"default_mode '{config[CONF_DEFAULT_MODE]}' is not a mode ({', '.join(names)})")

    effects = full.get("zilloscope_effects", [])
    effect_names = [effect["name"] for effect in effects]
    for effect in effects:
        if effect_names.count(effect["name"]) > 1:
            raise cv.Invalid(f"effect name '{effect['name']}' used twice")
        registry.check_size(effect["effect"], width, height, f"effect {effect['name']}")
        registry.check_extensions(effect["effect"], compiled, f"effect {effect['name']}")
    if effects and not any(mode[CONF_PLATFORM] == "zilloscope_mode_effects" for mode in modes):
        raise cv.Invalid("effects are declared but no mode shows them (platform: zilloscope_mode_effects)")
    for warning in sensor_name_warnings(config):
        _LOGGER.warning(warning)
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


@coroutine_with_priority(CoroPriority.LATE)
async def _blocks_in_psram():
    """With PSRAM (psram: in the YAML), blocks of 16 KB and more from malloc and new go there: the core's frames (a
    canvas of 192 x 64 is 36 KB), the larger effects, the frame's copy for the panels. ESPHome's psram component lets
    only what asks for PSRAM use it; the internal RAM, shared with the drivers, Wi-Fi and audio, then runs out (an
    effect of ~20 KB failed to start on Megazillo's board). The small blocks stay internal, 32 KB of it kept for DMA
    and the drivers. After psram's own options (CoroPriority.LATE), which it replaces."""
    from esphome.components.esp32 import add_idf_sdkconfig_option

    add_idf_sdkconfig_option("CONFIG_SPIRAM_USE_CAPS_ALLOC", False)
    add_idf_sdkconfig_option("CONFIG_SPIRAM_USE_MALLOC", True)
    add_idf_sdkconfig_option("CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL", 16384)
    add_idf_sdkconfig_option("CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL", 32768)


async def to_code(config):
    if "psram" in CORE.config:
        CORE.add_job(_blocks_in_psram)
    # No fused multiply-add: the ESP32's FPU has one, WebAssembly not; without it the device computes the effects'
    # floats bit for bit like its simulator and mirrors (which are built with the same flag, CMakeLists.txt). A C++
    # flag: the native ESP-IDF build drops general build flags other than -D, -W and -Wl, (all this code is C++).
    cg.add_cxx_build_flag("-ffp-contract=off")
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    # The settings as the simulator and the mirrors get them (registry.configuration, tools/gen_config.py): one
    # source for the device and them.
    identity = registry.configuration(CORE.config)
    settings = identity.settings
    cg.add(var.set_size(settings["width"], settings["height"]))
    cg.add(var.set_default_mode(settings["default_mode"]))
    cg.add(var.set_splash(settings["splash"]))
    cg.add(var.set_waiting_min_ms(settings["waiting_min_ms"]))
    cg.add(var.set_seed(settings["seed"]))
    cg.add(var.set_e131_universe(settings["e131_universe"]))
    cg.add(var.set_ha_grace_ms(settings.get("ha_grace_ms", registry.HA_GRACE_MS)))
    cg.add(var.set_full_white_watts(settings["full_white_watts"]))
    cg.add(var.set_power_gamma(settings["power_gamma"]))
    cg.add(var.set_max_watts(settings["max_watts"]))
    cg.add(var.set_max_brightness(settings["max_brightness"]))
    cg.add(var.set_capabilities(settings.get("capabilities", 0)))
    for name, params in settings.get("extensions", {}).items():
        for key, value in params.items():
            cg.add(var.set_extension_param(name, key, value))
    cg.add(var.set_identity(identity.project, identity.fingerprint))
    if config[CONF_EFFECT_TIMING]:
        cg.add(var.set_effect_timing(True))
    if "ota" in CORE.loaded_integrations:
        from esphome.components import ota

        ota.request_ota_state_listeners()  # the OTA screen (zilloscope_esphome.h)
    if CONF_OTA_LIGHT_ID in config:
        cg.add_define("USE_ZILLOSCOPE_OTA_LIGHT")
        cg.add(var.set_ota_light(await cg.get_variable(config[CONF_OTA_LIGHT_ID])))
        if CORE.is_esp32:
            from esphome.components.esp32 import add_idf_sdkconfig_option

            add_idf_sdkconfig_option("CONFIG_RMT_TX_ISR_CACHE_SAFE", True)
    registry.emit_register_function(var, "zilloscope::zilloscope_register")
    # The icons the YAML names (icons.py): their arrays, registered before any type is made.
    if identity.icons:
        cg.add_global(cg.RawStatement(registry.icons_module().source(identity.icons)))
        cg.add(cg.RawExpression(f"zilloscope_icons::register_icons({var}->registry())"))
    for slot, ref in config[CONF_SCREENS].items():
        registry.emit_register(var, ref["kind"], ref["type"])
        cg.add(var.set_screen(slot, ref["type"], registry.params_expression(ref["options"])))
    # The icons it downloads (remote_icons.h), declared before the modes that show them; then the downloader
    # (icon_downloader_esphome.h), with ESP-IDF's HTTP client and the certificate bundle (https). A mode's pictures
    # (the media mode's covers, cover: true) go through it too.
    remote = [call for call in identity.calls if call[0] == "add_remote_icon"]
    for _, name, url, params in remote:
        cg.add(var.add_remote_icon(name, url, registry.params_expression(params)))
    covers = any(call[0] == "add_mode" and call[3].get("cover") == "true" for call in identity.calls)
    if "homeassistant_url" in config:
        cg.add(var.set_homeassistant_url(config["homeassistant_url"].rstrip("/")))
    if (remote or covers) and CORE.is_esp32:
        from esphome.components import esp32

        cg.add_define("USE_ZILLOSCOPE_REMOTE_ICONS")
        esp32.request_http_client()
        esp32.require_certificate_bundle()
    elif remote or covers:
        _LOGGER.warning("zilloscope: downloaded icons and covers are fetched on the ESP32 only, none will show on this "
                        "platform")
    # The extensions without hardware the shared YAML compiles (their component's block): registered and added; then
    # the entities the YAML declares for every compiled extension, the core's included, and their services
    # (extension.py).
    for name in registry.added_extensions(CORE.config):
        registry.emit_register_function(var, registry.extension(name).register)
        cg.add(var.add_extension(name))
    await extension.to_code(var, CORE.config)

    cg.add(var.set_display(await cg.get_variable(config[CONF_DISPLAY_ID])))
    if CONF_TIME_ID in config:
        cg.add(var.set_time(await cg.get_variable(config[CONF_TIME_ID])))
    if _display_platform(config[CONF_DISPLAY_ID]) == "hub75":
        matrix = await cg.get_variable(config[CONF_DISPLAY_ID])
        cg.add(var.set_brightness_writer(cg.RawExpression(f"[](uint8_t b) {{ {matrix}->set_brightness(b); }}")))


def _display_entry(full, display_id):
    for entry in full.get("display", []):
        if entry.get(CONF_ID) is not None and entry[CONF_ID].id == display_id.id:
            return entry
    return None


def _display_size(full, display_id):
    """Size of the display when its platform states it plainly (addressable_light: width, height)."""
    entry = _display_entry(full, display_id)
    if entry is not None and entry.get(CONF_PLATFORM) == "addressable_light":
        return entry[CONF_WIDTH], entry[CONF_HEIGHT]
    return None


def _display_platform(display_id):
    entry = _display_entry(CORE.config, display_id)
    return entry.get(CONF_PLATFORM) if entry is not None else None

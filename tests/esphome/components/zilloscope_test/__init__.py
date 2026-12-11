"""Test project of the zilloscope core (test_project.h): screens, views and effects valid at any size, for the
native tests and the test display tests/esphome/devices/testbed.yaml."""
import esphome.config_validation as cv
from esphome.components.zilloscope import registry

CODEOWNERS = []
DEPENDENCIES = ["zilloscope"]

_REGISTER = "zilloscope_test::test_project_register"
_SCREEN_OPTIONS = cv.Schema(
    {
        cv.Optional("color"): cv.hex_uint32_t,
        cv.Optional("duration_ms"): cv.positive_int,
        cv.Optional("label"): cv.string_strict,
    }
)

registry.register_screen("test_screen", _REGISTER, schema=_SCREEN_OPTIONS)
registry.register_notification("test_notification", _REGISTER)
registry.register_view("clock", "test_clock", _REGISTER)
registry.register_view("weather", "test_weather", _REGISTER)
# What the tiles view draws (components/zilloscope_mode_tiles/tiles_config.py): TestTilesView.
registry.register_view("tiles", "test_tiles", _REGISTER, traits={
    "icon_size": 16, "rows": 2, "styles": ("value", "gauge"), "on_change": ("none", "roll", "flash"),
    "change_ms": 1000})
# The media view (components/zilloscope_mode_media/media_mode.h): TestMediaView.
registry.register_view("media", "test_media", _REGISTER)
# The flights view (components/zilloscope_mode_flights/flights_mode.h): TestFlightsView.
registry.register_view("flights", "test_flights", _REGISTER)
registry.register_effect("sparks", _REGISTER)
registry.register_effect("fill", _REGISTER, schema=cv.Schema({cv.Optional("color"): cv.hex_uint32_t}))
registry.register_effect("tilt", _REGISTER, extensions={"motion": registry.REQUIRED, "light": registry.OPTIONAL})
registry.register_effect("glow", _REGISTER, extensions={"sd": registry.OPTIONAL})
registry.register_effect("roll", _REGISTER, extensions={"motion": registry.REQUIRED})
# A compiled icon (icons.py), 16 x 16, from tests/esphome/assets/icons/.
registry.register_effect("icon", _REGISTER, schema=cv.Schema({cv.Required("icon"): registry.icon(16)}))

CONFIG_SCHEMA = cv.Schema({})

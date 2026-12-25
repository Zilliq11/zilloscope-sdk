"""Screens of Zilloscope (32 x 8): placeholders made by tools/new_display.py, one type for every slot, a
notification screen and a clock view, registered in the zilloscope registry (screens.h). Replace them with the
project's drawings, one type per slot, with their own options."""
import esphome.config_validation as cv
from esphome.components.zilloscope import registry

CODEOWNERS = []
DEPENDENCIES = ["zilloscope"]

_REGISTER = "zillo::zillo_screens_register"
_SIZE = registry.exactly(32, 8)

# label: the text drawn; color: the background as 0xRRGGBB; duration_ms: how long the splash lasts.
registry.register_screen(
    "zillo_screen",
    _REGISTER,
    sizes=_SIZE,
    schema=cv.Schema({
        cv.Optional("label"): cv.string_strict,
        cv.Optional("color"): cv.hex_uint32_t,
        cv.Optional("duration_ms"): cv.positive_int,
    }),
)
registry.register_notification("zillo_notification", _REGISTER, sizes=_SIZE)
registry.register_view("clock", "zillo_clock", _REGISTER, sizes=_SIZE)

CONFIG_SCHEMA = cv.Schema({})

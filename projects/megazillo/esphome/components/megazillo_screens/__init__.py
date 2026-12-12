"""Screens of Megazillo (192 x 64), ported from its own firmware: one per slot, the notification screen and the views of
its clock, weather, tiles, media and flights modes, registered in the zilloscope registry (screens.h, screens.cpp). Splash: the falling title; waiting: the radar."""
import esphome.config_validation as cv
from esphome.components.zilloscope import registry

CODEOWNERS = []
DEPENDENCIES = ["zilloscope"]
AUTO_LOAD = ["megazillo_effects"]  # palette.h, shared with the effects

_REGISTER = "megazillo::megazillo_screens_register"
_SIZE = registry.exactly(192, 64)

for _slot in ("splash", "waiting", "ota", "stream_waiting", "stream_remote", "offline"):
    registry.register_screen(f"megazillo_{_slot}", _REGISTER, sizes=_SIZE, slots=(_slot,))
registry.register_notification("megazillo_notification", _REGISTER, sizes=_SIZE)
registry.register_view("clock", "megazillo_clock", _REGISTER, sizes=_SIZE)
registry.register_view("weather", "megazillo_weather", _REGISTER, sizes=_SIZE)
# The tiles mode's view (tiles_view.h): its sources compiled only when the YAML has a tiles mode (tiles_mode.h then
# compiled); what it draws (components/zilloscope_mode_tiles/tiles_config.py).
registry.register_view("tiles", "megazillo_tiles", "megazillo::register_tiles_view", sizes=_SIZE,
                       sources=("tiles_view.cpp", "tiles_view.h"), component=__name__, traits={
                           "icon_size": 48, "rows": 2, "styles": ("value", "gauge"),
                           "on_change": ("none", "roll", "count", "flash", "bounce", "celebrate"), "change_ms": 1800})
# The media mode's view (media_view.h): its sources compiled only when the YAML has a media mode. `clock: true`: the
# time on the "nothing playing" screen.
registry.register_view("media", "megazillo_media", "megazillo::register_media_view", sizes=_SIZE,
                       sources=("media_view.cpp", "media_view.h"), component=__name__,
                       schema=cv.Schema({cv.Optional("clock"): cv.boolean}))


class _FlightsOptions(cv.Schema):
    """The flights view's options, `radar` and `card` (both by default): refused when both are off."""

    def __call__(self, data):
        data = super().__call__(data)
        if not data["radar"] and not data["card"]:
            raise cv.Invalid("megazillo_flights draws the radar, the card or both: 'radar' and 'card' cannot both be "
                             "false")
        return data


# The flights mode's view (flights_view.h): its sources compiled only when the YAML has a flights mode. `radar` and
# `card` combine: both, the radar 64 x 64 and the cards (R1); the radar alone on the whole width; the card alone as a
# departure board.
registry.register_view("flights", "megazillo_flights", "megazillo::register_flights_view", sizes=_SIZE,
                       sources=("flights_view.cpp", "flights_view.h"), component=__name__,
                       schema=_FlightsOptions({cv.Optional("radar", default=True): cv.boolean,
                                               cv.Optional("card", default=True): cv.boolean}))

FILTER_SOURCE_FILES = registry.source_filter(__name__)
CONFIG_SCHEMA = cv.Schema({})

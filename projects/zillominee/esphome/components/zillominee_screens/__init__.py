"""Screens of the Zillominee (35 x 25): one per slot and the views of its clock, weather, tiles, media and flights
modes, registered in the zilloscope registry (screens.h)."""
import esphome.config_validation as cv
from esphome.components.zilloscope import registry

CODEOWNERS = []
DEPENDENCIES = ["zilloscope"]
AUTO_LOAD = ["zillominee_effects"]  # its drawing kit (kit.h), shared with the effects

_REGISTER = "zillominee::zillominee_screens_register"
_SIZE = registry.exactly(35, 25)

for _slot in ("splash", "waiting", "ota", "stream_waiting", "stream_remote"):
    registry.register_screen(f"zillominee_{_slot}", _REGISTER, sizes=_SIZE, slots=(_slot,))
# Notifications (notification.h): banner (Megazillo's), icon or big; the colour line.
# Offline (offline.h, mirrors only): mast (Megazillo's), unplugged or no_signal; the unlit colour line.
registry.register_screen(
    "zillominee_offline",
    _REGISTER,
    sizes=_SIZE,
    slots=("offline",),
    schema=cv.Schema({
        cv.Optional("style"): cv.one_of("mast", "unplugged", "no_signal", lower=True),
        cv.Optional("scroller"): cv.boolean,
    }),
)
registry.register_notification(
    "zillominee_notification",
    _REGISTER,
    sizes=_SIZE,
    schema=cv.Schema({
        cv.Optional("style"): cv.one_of("banner", "icon", "big", lower=True),
        cv.Optional("scroller"): cv.boolean,
    }),
)


# The clock view (clock_view.h): digital (Megazillo's clock) or analog (a dial), its colours, the colour line.
registry.register_view(
    "clock",
    "zillominee_clock",
    _REGISTER,
    sizes=_SIZE,
    schema=cv.Schema({
        cv.Optional("style"): cv.one_of("digital", "analog", lower=True),
        cv.Optional("hour_color"): registry.color,
        cv.Optional("min_color"): registry.color,
        cv.Optional("date_color"): registry.color,
        cv.Optional("second_color"): registry.color,
        cv.Optional("scroller"): cv.boolean,
    }),
)


@registry.option_kind("text", hint="below:#rrggbb;...;:#rrggbb (ascending, the last one without below)")
def _temp_colors(value):
    """The temperature's colours by steps: a list of {below: °C, color}, ascending, the last one without `below`
    (the warmest). Given to the C++ view as "below:#rrggbb;...;:#rrggbb"."""
    steps = cv.ensure_list(cv.Schema({cv.Optional("below"): cv.float_, cv.Required("color"): registry.color}))(value)
    if len(steps) < 2:
        raise cv.Invalid("temp_colors needs at least two steps")
    for i, step in enumerate(steps):
        last = i == len(steps) - 1
        if last == ("below" in step):
            raise cv.Invalid("every step of temp_colors but the last needs 'below:'; the last one has none")
        if 0 < i < len(steps) - 1 and step["below"] <= steps[i - 1]["below"]:
            raise cv.Invalid("the 'below:' thresholds of temp_colors must rise")
    return ";".join(f"{registry._option_text(s['below']) if 'below' in s else ''}:{s['color']}" for s in steps)


# Weather (screens.cpp): the icons' pace (1 = Megazillo's, default 2) and the temperature's colours by steps.
registry.register_view(
    "weather",
    "zillominee_meteo",
    _REGISTER,
    sizes=_SIZE,
    schema=cv.Schema({
        cv.Optional("speed"): registry.SPEED,
        cv.Optional("temp_colors"): _temp_colors,
    }),
)

# The tiles mode's view (tiles_view.h): its sources compiled only when the YAML has a tiles mode (tiles_mode.h then
# compiled); what it draws (components/zilloscope_mode_tiles/tiles_config.py). One value at a time: an item of two
# rows shows them in turn.
registry.register_view("tiles", "zillominee_tiles", "zillominee::register_tiles_view", sizes=_SIZE,
                       sources=("tiles_view.cpp", "tiles_view.h"), component=__name__, traits={
                           "icon_size": 8, "rows": 2, "styles": ("value", "gauge"),
                           "on_change": ("none", "roll", "count", "flash"), "change_ms": 900})
# The media mode's view (media_view.h): its sources compiled only when the YAML has a media mode. `clock: true`: the
# time on the "nothing playing" screen.
registry.register_view("media", "zillominee_media", "zillominee::register_media_view", sizes=_SIZE,
                       sources=("media_view.cpp", "media_view.h"), component=__name__,
                       schema=cv.Schema({cv.Optional("clock"): cv.boolean}))


class _FlightsOptions(cv.Schema):
    """The flights view's options: the card (by default) or the radar, never both (no room for both in 35 x 25)."""

    def __call__(self, data):
        data = super().__call__(data)
        radar, card = data.get("radar"), data.get("card")
        if radar and card:
            raise cv.Invalid("zillominee_flights draws the card or the radar, not both: 'radar' and 'card' cannot both "
                             "be true")
        if radar is False and card is False:
            raise cv.Invalid("zillominee_flights draws the card or the radar: 'radar' and 'card' cannot both be false")
        radar = bool(radar) or card is False
        return {**data, "radar": radar, "card": not radar}


# The flights mode's view (flights_view.h): its sources compiled only when the YAML has a flights mode. The card (the
# default: a small departure board) or the radar (`radar: true`: the scope, and the flyover of an aircraft passing
# over the home).
registry.register_view("flights", "zillominee_flights", "zillominee::register_flights_view", sizes=_SIZE,
                       sources=("flights_view.cpp", "flights_view.h"), component=__name__,
                       schema=_FlightsOptions({cv.Optional("radar"): cv.boolean, cv.Optional("card"): cv.boolean}))

FILTER_SOURCE_FILES = registry.source_filter(__name__)
CONFIG_SCHEMA = cv.Schema({})

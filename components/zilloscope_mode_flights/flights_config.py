"""The configuration of a flights mode (flights_mode.h): where the contract comes from, the cards, and the options
the C++ reads (one flat table of text, params.h). Imported by the platform (zilloscope_mode.py), and on its own by
tests/registry/test_flights_config.py.

    zilloscope_mode:
      - platform: zilloscope_mode_flights
        name: flights
        view: megazillo_flights
        entity_id: sensor.zilloscope_flights_display_feed  # the integration's Display Feed sensor (the default)
        cards: 3                     # the aircraft that get a card: the tracked one, then the closest (1 to 16)
        dwell: 6s                    # each card's time on screen
        transition: slide_up         # cut, slide_left, slide_up, fade, wipe, dissolve
        transition_ms: 400ms
        blend: 1s                    # from the previous reading's positions to the new ones (0s: none)

The aircraft come from the zilloscope_flights integration (integrations/zilloscope-flights/): its sensor's contract
attribute, the flights contract v1 (flights_contract.h). The view decides what it draws (a radar, the cards, both).
"""
import esphome.config_validation as cv
from esphome.const import CONF_ENTITY_ID

try:
    from esphome.components.zilloscope import item_rotation as _rotation
except ImportError:  # the tests import this module on its own, with components/zilloscope on the path
    import item_rotation as _rotation

DEFAULT_ENTITY = "sensor.zilloscope_flights_display_feed"
MAX_CARDS = 16  # the contract's aircraft at most

CONF_CARDS = "cards"
CONF_BLEND = "blend"


MODE_OPTIONS = {
    cv.Optional(CONF_ENTITY_ID, default=DEFAULT_ENTITY): cv.entity_id,
    cv.Optional(CONF_CARDS, default=3): cv.int_range(min=1, max=MAX_CARDS),
    cv.Optional(_rotation.CONF_DWELL, default="6s"): _rotation.milliseconds,
    cv.Optional(_rotation.CONF_TRANSITION, default="slide_up"): cv.one_of(*_rotation.TRANSITIONS, lower=True),
    cv.Optional(_rotation.CONF_TRANSITION_MS, default="400ms"): _rotation.milliseconds,
    cv.Optional(CONF_BLEND, default="1s"): _rotation.milliseconds,
}


def check(config):
    """cv.Invalid when a card's transition lasts as long as its dwell."""
    if config[CONF_CARDS] > 1 and config[_rotation.CONF_TRANSITION_MS] >= config[_rotation.CONF_DWELL]:
        raise cv.Invalid(f"transition_ms ({config[_rotation.CONF_TRANSITION_MS]} ms) must be shorter than dwell "
                         f"({config[_rotation.CONF_DWELL]} ms)")


def params(config):
    """The mode's options as text (params.h)."""
    return {
        "entity": config[CONF_ENTITY_ID],
        "cards": str(config[CONF_CARDS]),
        "dwell_ms": str(config[_rotation.CONF_DWELL]),
        "transition": config[_rotation.CONF_TRANSITION],
        "transition_ms": str(config[_rotation.CONF_TRANSITION_MS]),
        "blend_ms": str(config[CONF_BLEND]),
    }

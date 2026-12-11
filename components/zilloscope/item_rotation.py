"""The YAML options of a mode shown item by item (item_rotation.h: the tiles mode, the media mode), and the text the
C++ reads (params.h). A mode adds MODE_OPTIONS to its schema and ITEM_OPTIONS to its items', calls check() and
writes params() with its own options:

    dwell: 8s                    # each item's time on screen (an item may have its own)
    transition: slide_left       # cut, slide_left, slide_up, fade, wipe, dissolve (an item may have its own)
    transition_ms: 400ms
    items:                       # or the mode's own word (players:)
      - name: views              # what Home Assistant chooses it by (the core's item service), else the mode's
        dwell: 12s
        transition: fade

Imported by the modes' configurations, and on its own by their tests (components/zilloscope on the path).
"""
import esphome.config_validation as cv

TRANSITIONS = ("cut", "slide_left", "slide_up", "fade", "wipe", "dissolve")
DEFAULT_TRANSITION = "slide_left"  # the tiles study's decision 25
MAX_ITEM_NAME = 32

CONF_ITEM_NAME = "name"
CONF_DWELL = "dwell"
CONF_TRANSITION = "transition"
CONF_TRANSITION_MS = "transition_ms"


def milliseconds(value):
    return int(cv.positive_time_period_milliseconds(value).total_milliseconds)


MODE_OPTIONS = {
    cv.Optional(CONF_DWELL, default="8s"): milliseconds,
    cv.Optional(CONF_TRANSITION, default=DEFAULT_TRANSITION): cv.one_of(*TRANSITIONS, lower=True),
    cv.Optional(CONF_TRANSITION_MS, default="400ms"): milliseconds,
}

ITEM_OPTIONS = {
    cv.Optional(CONF_ITEM_NAME): cv.All(cv.string_strict, cv.Length(min=1, max=MAX_ITEM_NAME)),
    cv.Optional(CONF_DWELL): milliseconds,
    cv.Optional(CONF_TRANSITION): cv.one_of(*TRANSITIONS, lower=True),
}


def item_name(item, index, fallback=None):
    """The name Home Assistant chooses an item by (the core's item service, its Current Item sensor): its name, or
    `fallback` (the mode's: the tiles' label), or "item <its number from 1>"."""
    return str(item.get(CONF_ITEM_NAME) or fallback or f"item {index + 1}")[:MAX_ITEM_NAME]


def check(config, items, names, word="items"):
    """cv.Invalid when two items share a name, or a transition lasts as long as an item's dwell. `items`: the mode's
    list, `names`: their names (item_name), `word`: the list's key, for the messages."""
    for index, name in enumerate(names):
        if names.index(name) != index:
            raise cv.Invalid(f"{word}[{index}]: the name '{name}' is another item's too (give one of them name:)")
    transition_ms = config[CONF_TRANSITION_MS]
    for index, item in enumerate(items):
        dwell = item.get(CONF_DWELL, config[CONF_DWELL])
        if len(items) > 1 and transition_ms >= dwell:
            raise cv.Invalid(f"{word}[{index}]: transition_ms ({transition_ms} ms) must be shorter than its dwell "
                             f"({dwell} ms)")


def mode_params(config):
    """The rotation's own options as text: dwell_ms, transition, transition_ms."""
    return {
        "dwell_ms": str(config[CONF_DWELL]),
        "transition": config[CONF_TRANSITION],
        "transition_ms": str(config[CONF_TRANSITION_MS]),
    }


def item_params(out, index, item, name):
    """An item's rotation options as text, under i<index>.: its name, its own dwell and transition."""
    at = f"i{index}."
    out[at + "name"] = name
    if CONF_DWELL in item:
        out[at + "dwell_ms"] = str(item[CONF_DWELL])
    if CONF_TRANSITION in item:
        out[at + "transition"] = item[CONF_TRANSITION]

"""The configuration of a tiles mode (tiles_mode.h): its items, checked against what its view declares it can draw,
and the options the C++ reads (one flat table of text, params.h). Imported by the platform (zilloscope_mode.py), and
on its own by tests/registry/test_tiles_config.py.

    zilloscope_mode:
      - platform: zilloscope_mode_tiles
        name: social
        view: megazillo_tiles
        dwell: 8s                    # each item's time on screen (an item may have its own)
        transition: slide_left       # cut, slide_left, slide_up, fade, wipe, dissolve (an item may have its own)
        transition_ms: 400ms
        show_on_change: false        # true: a value that changes brings its item on screen while it animates
        items:
          - label: YouTube                         # an item of one row: the row's options at the item's level
            entity_id: sensor.my_channel_views
            icon: youtube_views_48.gif             # its file in assets/icons/, at the view's icon size
            unit: views                            # or auto: the entity's unit_of_measurement
            format: { compact: true, decimals: 2, locale: fr }
            on_change: celebrate                   # among the view's animations
            milestone: 1000000                     # celebrate: when the value goes up past a multiple of it
          - label: Claude
            icon: claude_usage_48.gif
            rows:                                  # several rows, as many as the view shows at most
              - label: Session
                entity_id: sensor.claude_usage_session
                style: gauge                       # among the view's styles; gauge and bar need min and max
                min: 0
                max: 100
                thresholds: [ { above: 70, color: "#ff9000" }, { above: 90, color: "#ff2020" } ]
                detail: { entity_id: sensor.claude_reset_session, format: { countdown: true, duration: units } }
            show_if: { entity_id: binary_sensor.claude_active, state: "on" }

A view declares what it can draw (registry.register_view("tiles", name, register, traits={...})):

    icon_size   the size of its icons (0: none)        rows       the rows of an item it shows at most
    styles      its styles, "value" among them         on_change  its change animations, "none" among them
    change_ms   how long its change animations last at most (show_on_change brings an item on screen for that
                long; "count" counts for that long)

The animations' names (a view plays those it declares): none, roll (the characters that change roll), count (the
value counts from the one before, computed by the mode), flash, bounce (the icon jumps), celebrate (with a
milestone: sparkles when the value goes up past a multiple of it).
"""
import re

import esphome.config_validation as cv
from esphome.const import CONF_ENTITY_ID

try:
    from esphome.components.zilloscope import icons as _icons
except ImportError:  # the tests import this module on its own, with components/zilloscope on the path
    import icons as _icons

TRANSITIONS = ("cut", "slide_left", "slide_up", "fade", "wipe", "dissolve")
DEFAULT_TRANSITION = "slide_left"  # the tiles study's decision 25
DEFAULT_ON_CHANGE = "roll"         # decision 25, when the view has it ("none" otherwise)
MAX_ITEMS = 16
MAX_ROWS = 8
TRAITS = ("icon_size", "rows", "styles", "on_change", "change_ms")

CONF_ATTRIBUTE = "attribute"
CONF_LABEL = "label"
CONF_ITEM_NAME = "name"  # an item's name, which Home Assistant chooses it by (the core's item service)
MAX_ITEM_NAME = 32
CONF_ICON = "icon"
CONF_RELOAD_ENTITY_ID = "reload_entity_id"
CONF_FORMAT = "format"
CONF_STATES = "states"
CONF_UNIT = "unit"
CONF_COLOR = "color"
CONF_THRESHOLDS = "thresholds"
CONF_ABOVE = "above"
CONF_BELOW = "below"
CONF_STYLE = "style"
CONF_MIN = "min"
CONF_MAX = "max"
CONF_ON_CHANGE = "on_change"
CONF_MILESTONE = "milestone"
CONF_DETAIL = "detail"
CONF_ROWS = "rows"
CONF_ITEMS = "items"
CONF_DWELL = "dwell"
CONF_TRANSITION = "transition"
CONF_TRANSITION_MS = "transition_ms"
CONF_SHOW_ON_CHANGE = "show_on_change"
CONF_SHOW_IF = "show_if"
CONF_STATE = "state"

_DECIMAL = re.compile(r"^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$")
_COLOR = re.compile(r"^#[0-9a-fA-F]{6}$")


def number_text(value):
    """A number as the C++ reads it (strtof, parse_decimal): an integer without its ".0"."""
    value = float(value)
    return str(int(value)) if value.is_integer() else repr(value)


def decimal_text(value):
    """A scale, as value_format.h's parse_decimal reads it: a number in the YAML, or a text such as "1e-3"."""
    text = number_text(value) if isinstance(value, (int, float)) and not isinstance(value, bool) else str(value).strip()
    if not _DECIMAL.match(text):
        raise cv.Invalid(f"'{value}' is not a decimal number")
    return text


def color(value):
    """A colour as 0xRRGGBB (a number in the YAML) or "#RRGGBB", given to the C++ as "#rrggbb"."""
    if isinstance(value, int) and not isinstance(value, bool):
        if not 0 <= value <= 0xFFFFFF:
            raise cv.Invalid(f"colour {value:#x} beyond 0xffffff")
        return f"#{value:06x}"
    text = cv.string_strict(value)
    if not _COLOR.match(text):
        raise cv.Invalid(f"colour '{text}': 0xRRGGBB or \"#RRGGBB\"")
    return text.lower()


def icon_name(value):
    """An icon by the name of its file (youtube_views_48.gif), or of an icon the display keeps (wifi_signal): checked
    against its source by the core (registry.icon_uses), its name in the C++ table from icons.table_name."""
    return _icons.icon_name(value)


ICON_SOURCES = ("compiled", "url", "storage", "sd")


def icon(value):
    """An item's icon: its name, or {name:, source:, file:} (decision 26): source compiled, url, storage or sd (by
    default the display's, zilloscope: icons: source:); name the name of its file (compiled: in the icons folder,
    url: under zilloscope: icons: base_url:), or for storage and sd the name it was sent under from the display's
    page; file the image to fetch instead (url: a whole URL, or a file under base_url; storage, sd: a name the
    display keeps). Always {"name": ...} and the keys given."""
    if isinstance(value, dict):
        return cv.Schema(
            {
                cv.Required("name"): icon_name,
                cv.Optional("source"): cv.one_of(*ICON_SOURCES, lower=True),
                cv.Optional("file"): cv.string_strict,
            }
        )(value)
    return {"name": icon_name(value)}


def _milliseconds(value):
    return int(cv.positive_time_period_milliseconds(value).total_milliseconds)


FORMAT_SCHEMA = cv.Schema(
    {
        cv.Optional("locale"): cv.one_of("en", "fr", lower=True),
        cv.Optional("decimals"): cv.int_range(0, 6),
        cv.Optional("scale"): decimal_text,
        cv.Optional("compact"): cv.boolean,
        cv.Optional("thousands"): cv.boolean,
        cv.Optional("duration"): cv.one_of("units", "clock", lower=True),
        cv.Optional("countdown"): cv.boolean,
        cv.Optional("prefix"): cv.string,
        cv.Optional("suffix"): cv.string,
    }
)

STATES_SCHEMA = cv.Schema({cv.string: cv.string})

# A value: an entity's state or attribute, written by a format.
VALUE_OPTIONS = {
    cv.Required(CONF_ENTITY_ID): cv.entity_id,
    cv.Optional(CONF_ATTRIBUTE): cv.string_strict,
    cv.Optional(CONF_FORMAT): FORMAT_SCHEMA,
    cv.Optional(CONF_STATES): STATES_SCHEMA,
}

THRESHOLD_SCHEMA = cv.Schema({cv.Required(CONF_ABOVE): cv.float_, cv.Required(CONF_COLOR): color})

# A row: its value, and how it is shown.
ROW_OPTIONS = {
    cv.Optional(CONF_LABEL): cv.string,
    cv.Optional(CONF_UNIT): cv.string,
    cv.Optional(CONF_COLOR): color,
    cv.Optional(CONF_THRESHOLDS): cv.All(cv.ensure_list(THRESHOLD_SCHEMA), cv.Length(min=1)),
    cv.Optional(CONF_STYLE): cv.string_strict,
    cv.Optional(CONF_MIN): cv.float_,
    cv.Optional(CONF_MAX): cv.float_,
    cv.Optional(CONF_ON_CHANGE): cv.string_strict,
    cv.Optional(CONF_MILESTONE): cv.positive_float,
    cv.Optional(CONF_DETAIL): cv.Schema(VALUE_OPTIONS),
}


def _row(value):
    row = cv.Schema({**VALUE_OPTIONS, **ROW_OPTIONS})(value)
    style = row.get(CONF_STYLE, "value")
    if style in ("gauge", "bar"):
        if CONF_MIN not in row or CONF_MAX not in row:
            raise cv.Invalid(f"style {style} needs min and max")
    if CONF_MIN in row and CONF_MAX in row and row[CONF_MAX] <= row[CONF_MIN]:
        raise cv.Invalid(f"max ({row[CONF_MAX]}) must be above min ({row[CONF_MIN]})")
    return row


def _show_if(value):
    condition = cv.Schema(
        {
            cv.Required(CONF_ENTITY_ID): cv.entity_id,
            cv.Optional(CONF_ATTRIBUTE): cv.string_strict,
            cv.Optional(CONF_STATE): cv.string,
            cv.Optional(CONF_STATES): cv.All(cv.ensure_list(cv.string), cv.Length(min=1)),
            cv.Optional(CONF_ABOVE): cv.float_,
            cv.Optional(CONF_BELOW): cv.float_,
        }
    )(value)
    texts = [key for key in (CONF_STATE, CONF_STATES) if key in condition]
    numbers = [key for key in (CONF_ABOVE, CONF_BELOW) if key in condition]
    if len(texts) + (1 if numbers else 0) != 1:
        raise cv.Invalid("show_if: one of state, states, or above and/or below")
    return condition


_ITEM_OWN = {
    cv.Optional(CONF_ITEM_NAME): cv.All(cv.string_strict, cv.Length(min=1, max=MAX_ITEM_NAME)),
    cv.Optional(CONF_LABEL): cv.string,
    cv.Optional(CONF_ICON): icon,
    cv.Optional(CONF_DWELL): _milliseconds,
    cv.Optional(CONF_TRANSITION): cv.one_of(*TRANSITIONS, lower=True),
    cv.Optional(CONF_SHOW_IF): _show_if,
    cv.Optional(CONF_ROWS): cv.All(cv.ensure_list(_row), cv.Length(min=1, max=MAX_ROWS)),
}
_ROW_KEYS = {str(key) for key in {**VALUE_OPTIONS, **ROW_OPTIONS}}


def _item(value):
    """An item: several rows, or one, its options written at the item's level (rows: [that row])."""
    if not isinstance(value, dict):
        raise cv.Invalid("an item is a mapping")
    own = {key: v for key, v in value.items() if str(key) not in _ROW_KEYS or str(key) == CONF_LABEL}
    row = {key: v for key, v in value.items() if str(key) in _ROW_KEYS and str(key) != CONF_LABEL}
    item = cv.Schema(_ITEM_OWN)(own)
    if CONF_ROWS in item:
        if row:
            raise cv.Invalid(f"an item with rows has its values in them, not {', '.join(sorted(map(str, row)))}")
        return item
    if CONF_ENTITY_ID not in row:
        raise cv.Invalid("an item needs entity_id, or rows")
    item[CONF_ROWS] = [_row(row)]
    item["single"] = True  # its label is the item's, not the row's
    return item


MODE_OPTIONS = {
    cv.Optional(CONF_DWELL, default="8s"): _milliseconds,
    cv.Optional(CONF_TRANSITION, default=DEFAULT_TRANSITION): cv.one_of(*TRANSITIONS, lower=True),
    cv.Optional(CONF_TRANSITION_MS, default="400ms"): _milliseconds,
    cv.Optional(CONF_SHOW_ON_CHANGE, default=False): cv.boolean,
    # Its downloaded icons are downloaded again when this entity changes (decision 27; also at the start and when
    # the mode is entered).
    cv.Optional(CONF_RELOAD_ENTITY_ID): cv.entity_id,
    cv.Required(CONF_ITEMS): cv.All(cv.ensure_list(_item), cv.Length(min=1, max=MAX_ITEMS)),
}


def check_traits(traits, view):
    """The traits a tiles view declares (module docstring), or cv.Invalid."""
    missing = [key for key in TRAITS if key not in (traits or {})]
    if missing:
        raise cv.Invalid(f"view '{view}' does not declare its {', '.join(missing)} (register_view(..., traits=))")
    if "value" not in traits["styles"] or "none" not in traits["on_change"]:
        raise cv.Invalid(f"view '{view}': its styles have 'value' and its on_change 'none'")
    return traits


def item_name(item, index):
    """The name Home Assistant chooses an item by (the core's item service, its Current Item sensor): its name, or its
    label, or "item <its number from 1>"."""
    return str(item.get(CONF_ITEM_NAME) or item.get(CONF_LABEL) or f"item {index + 1}")[:MAX_ITEM_NAME]


def check(config, traits, view):
    """cv.Invalid when the mode asks its view for more than it declares."""
    check_traits(traits, view)
    names = [item_name(item, index) for index, item in enumerate(config[CONF_ITEMS])]
    for index, name in enumerate(names):
        if names.index(name) != index:
            raise cv.Invalid(f"items[{index}]: the name '{name}' is another item's too (give one of them name:)")
    for index, item in enumerate(config[CONF_ITEMS]):
        where = f"items[{index}]"
        if len(item[CONF_ROWS]) > traits["rows"]:
            raise cv.Invalid(f"{where}: {len(item[CONF_ROWS])} rows, view '{view}' shows {traits['rows']} at most")
        if CONF_ICON in item and not traits["icon_size"]:
            raise cv.Invalid(f"{where}: an icon, view '{view}' draws none")
        dwell = item.get(CONF_DWELL, config[CONF_DWELL])
        transition_ms = config[CONF_TRANSITION_MS]
        if len(config[CONF_ITEMS]) > 1 and transition_ms >= dwell:
            raise cv.Invalid(f"{where}: transition_ms ({transition_ms} ms) must be shorter than its dwell ({dwell} ms)")
        for number, row in enumerate(item[CONF_ROWS]):
            at = where if item.get("single") else f"{where}.rows[{number}]"
            style = row.get(CONF_STYLE, "value")
            if style not in traits["styles"]:
                raise cv.Invalid(f"{at}: style {style}, view '{view}' draws {', '.join(traits['styles'])}")
            on_change = row.get(CONF_ON_CHANGE)
            if on_change is not None and on_change not in traits["on_change"]:
                raise cv.Invalid(f"{at}: on_change {on_change}, view '{view}' plays "
                                 f"{', '.join(traits['on_change'])}")
            if on_change == "celebrate" and CONF_MILESTONE not in row:
                raise cv.Invalid(f"{at}: on_change celebrate needs a milestone (the multiples it celebrates)")


def used_icons(config, traits):
    """(icon name in the C++ table, size, where, spec) of the items' icons; spec: their source and file if given, their
    name as the YAML gives it, and the input that reloads them (registry.icon_uses)."""
    size = (traits or {}).get("icon_size") or 0
    if not size:
        return []
    out = []
    for index, item in enumerate(config[CONF_ITEMS]):
        if CONF_ICON not in item:
            continue
        spec = {key: item[CONF_ICON][key] for key in ("source", "file") if key in item[CONF_ICON]}
        spec["base"] = item[CONF_ICON]["name"]
        if CONF_RELOAD_ENTITY_ID in config:
            spec["reload_key"] = f"{config.get('name', '')}.reload"
        out.append((_icons.table_name(item[CONF_ICON]["name"], size), size, f"items[{index}]: icon", spec))
    return out


def _value_params(out, prefix, value):
    out[prefix + "entity"] = value[CONF_ENTITY_ID]
    if CONF_ATTRIBUTE in value:
        out[prefix + "attribute"] = value[CONF_ATTRIBUTE]
    for key, option in value.get(CONF_FORMAT, {}).items():
        out[f"{prefix}format.{key}"] = ("true" if option else "false") if isinstance(option, bool) else str(option)
    if value.get(CONF_STATES):
        out[prefix + "states"] = "\n".join(f"{state}\t{text}" for state, text in value[CONF_STATES].items())


def params(config, traits):
    """The mode's options as text (params.h): flat keys, i<item>. and i<item>.r<row>. before each."""
    out = {
        "dwell_ms": str(config[CONF_DWELL]),
        "transition": config[CONF_TRANSITION],
        "transition_ms": str(config[CONF_TRANSITION_MS]),
        "show_on_change": "true" if config[CONF_SHOW_ON_CHANGE] else "false",
        "change_ms": str(int(traits["change_ms"])),
        "items": str(len(config[CONF_ITEMS])),
    }
    if CONF_RELOAD_ENTITY_ID in config:
        out["reload.entity"] = config[CONF_RELOAD_ENTITY_ID]
    on_change_default = DEFAULT_ON_CHANGE if DEFAULT_ON_CHANGE in traits["on_change"] else "none"
    for index, item in enumerate(config[CONF_ITEMS]):
        at = f"i{index}."
        out[at + "name"] = item_name(item, index)
        if CONF_LABEL in item:
            out[at + "label"] = item[CONF_LABEL]
        if CONF_ICON in item:
            out[at + "icon"] = str(_icons.table_name(item[CONF_ICON]["name"], traits["icon_size"]))
        if CONF_DWELL in item:
            out[at + "dwell_ms"] = str(item[CONF_DWELL])
        if CONF_TRANSITION in item:
            out[at + "transition"] = item[CONF_TRANSITION]
        condition = item.get(CONF_SHOW_IF)
        if condition:
            out[at + "if.entity"] = condition[CONF_ENTITY_ID]
            if CONF_ATTRIBUTE in condition:
                out[at + "if.attribute"] = condition[CONF_ATTRIBUTE]
            states = [condition[CONF_STATE]] if CONF_STATE in condition else condition.get(CONF_STATES, [])
            if states:
                out[at + "if.states"] = "\n".join(states)
            for key in (CONF_ABOVE, CONF_BELOW):
                if key in condition:
                    out[f"{at}if.{key}"] = number_text(condition[key])
        out[at + "rows"] = str(len(item[CONF_ROWS]))
        for number, row in enumerate(item[CONF_ROWS]):
            prefix = f"{at}r{number}."
            _value_params(out, prefix, row)
            if CONF_LABEL in row and not item.get("single"):
                out[prefix + "label"] = row[CONF_LABEL]
            for key in (CONF_UNIT, CONF_COLOR):
                if key in row:
                    out[prefix + key] = row[key]
            if CONF_THRESHOLDS in row:
                ordered = sorted(row[CONF_THRESHOLDS], key=lambda threshold: threshold[CONF_ABOVE])
                out[prefix + "thresholds"] = "\n".join(f"{number_text(t[CONF_ABOVE])}\t{t[CONF_COLOR]}"
                                                       for t in ordered)
            out[prefix + "style"] = row.get(CONF_STYLE, "value")
            for key in (CONF_MIN, CONF_MAX, CONF_MILESTONE):
                if key in row:
                    out[prefix + key] = number_text(row[key])
            out[prefix + "on_change"] = row.get(CONF_ON_CHANGE, on_change_default)
            if CONF_DETAIL in row:
                _value_params(out, prefix + "detail.", row[CONF_DETAIL])
    return out

"""The configuration of a media mode (media_mode.h): its players, and the options the C++ reads (one flat table of
text, params.h). Imported by the platform (zilloscope_mode.py), and on its own by tests/registry/test_media_config.py.

    zilloscope_mode:
      - platform: zilloscope_mode_media
        name: media
        view: megazillo_media
        dwell: 10s                   # each player's time on screen, when several play (a player may have its own)
        transition: slide_left       # cut, slide_left, slide_up, fade, wipe, dissolve
        transition_ms: 400ms
        show_volume: true            # a gauge for 2 s when the volume changes (the view draws it)
        cover: true                  # the player's cover (entity_picture), downloaded at the view's size
        players:
          - entity_id: media_player.living_room
          - entity_id: media_player.everywhere
            name: Everywhere         # shown, and chosen from Home Assistant by it; else its friendly_name is shown

The players that play (or buffer) are shown in turn, else those paused, else the view's "nothing playing" screen.
The cover is fetched by the device from Home Assistant (a relative entity_picture completed with its address: the
API client named "Home Assistant", or zilloscope: homeassistant_url:), by the mirrors from where they run.
The rotation's options are the core's (components/zilloscope/item_rotation.py), shared with the tiles mode.
"""
import esphome.config_validation as cv
from esphome.const import CONF_ENTITY_ID

try:
    from esphome.components.zilloscope import item_rotation as _rotation
except ImportError:  # the tests import this module on its own, with components/zilloscope on the path
    import item_rotation as _rotation

MAX_PLAYERS = 8

CONF_PLAYERS = "players"
CONF_SHOW_VOLUME = "show_volume"
CONF_COVER = "cover"


def media_player(value):
    """A media_player entity."""
    value = cv.entity_id(value)
    if not value.startswith("media_player."):
        raise cv.Invalid(f"'{value}' is not a media_player")
    return value


PLAYER_SCHEMA = cv.Schema({cv.Required(CONF_ENTITY_ID): media_player, **_rotation.ITEM_OPTIONS})

MODE_OPTIONS = {
    **_rotation.MODE_OPTIONS,
    cv.Optional(CONF_SHOW_VOLUME, default=True): cv.boolean,
    cv.Optional(CONF_COVER, default=False): cv.boolean,
    cv.Required(CONF_PLAYERS): cv.All(cv.ensure_list(PLAYER_SCHEMA), cv.Length(min=1, max=MAX_PLAYERS)),
}


def player_name(player, index):
    """The name Home Assistant chooses a player by (the core's item service): its name, else its entity id."""
    return _rotation.item_name(player, index, player[CONF_ENTITY_ID])


def check(config):
    """cv.Invalid when two players share a name (the same entity twice), or a transition lasts as long as a dwell."""
    players = config[CONF_PLAYERS]
    _rotation.check(config, players, [player_name(player, index) for index, player in enumerate(players)],
                    CONF_PLAYERS)


def params(config):
    """The mode's options as text (params.h): i<player>. before each player's."""
    out = {
        **_rotation.mode_params(config),
        "show_volume": "true" if config[CONF_SHOW_VOLUME] else "false",
        "players": str(len(config[CONF_PLAYERS])),
    }
    if config[CONF_COVER]:
        out["cover"] = "true"
    for index, player in enumerate(config[CONF_PLAYERS]):
        _rotation.item_params(out, index, player, player_name(player, index))
        out[f"i{index}.entity"] = player[CONF_ENTITY_ID]
        if _rotation.CONF_ITEM_NAME in player:
            out[f"i{index}.label"] = player[_rotation.CONF_ITEM_NAME]
    return out

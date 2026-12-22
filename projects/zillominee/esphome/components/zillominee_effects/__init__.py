"""Effects of the Zillominee (35 x 25), ported from its original firmware and registered in the zilloscope registry:
fire, aquarium (in place of the bubbles), sapin, snow, aliens, aurora,
matrix, plasma, warp, sunset, bricks and life."""
import esphome.config_validation as cv
from esphome.components.zilloscope import registry

CODEOWNERS = []
DEPENDENCIES = ["zilloscope"]

_SIZE = registry.exactly(35, 25)
_effect = registry.effects_of("zillominee", _SIZE, __name__)


FILTER_SOURCE_FILES = registry.source_filter(__name__)

# fire: the original Zillominee fire, Liemmerle's fire effect algorithm (fire.h).
_effect("fire", cv.Schema({cv.Optional("speed"): cv.int_range(1, 100)}))
# speed: pace of the whole scene, 1 = the mock-up (camera at 2 px/s, a lap of the world in 75 s).
_effect("aquarium", cv.Schema({cv.Optional("speed"): registry.SPEED}))
# speed: pace of the whole scene, 1 = the mock-up.
_effect("sapin", cv.Schema({cv.Optional("speed"): registry.SPEED}))
_effect("snow", cv.Schema({cv.Optional("speed"): registry.SPEED}))
_effect("aliens", cv.Schema({cv.Optional("speed"): registry.SPEED}))
_effect("aurora", cv.Schema({cv.Optional("speed"): registry.SPEED}))
# style: rain (Megazillo's rain, one LED per character), glyphs (its 3 x 4 glyphs) or origin (the original effect).
_effect(
    "matrix",
    cv.Schema({
        cv.Optional("style"): cv.one_of("rain", "glyphs", "origin", lower=True),
        cv.Optional("speed"): registry.SPEED,
    }),
)

# style: megazillo (Megazillo's plasma, as it is), rainbow (the classic plasma, softer), lava (a lava lamp) or neon (the
# plasma's contour lines).
_effect(
    "plasma",
    cv.Schema({
        cv.Optional("style"): cv.one_of("megazillo", "rainbow", "lava", "neon", lower=True),
        cv.Optional("speed"): registry.SPEED,
    }),
)

# hud: Megazillo's HUD (on by default); tunnel: rings during the jump; colors: rainbow streaks during the jump. They
# combine freely.
_effect(
    "warp",
    cv.Schema({
        cv.Optional("hud"): cv.boolean,
        cv.Optional("tunnel"): cv.boolean,
        cv.Optional("colors"): cv.boolean,
        cv.Optional("speed"): registry.SPEED,
    }),
)

# cycle: the sun sets and rises over 90 s; background: mountains or city; foreground: grid or sea. They combine freely.
_effect(
    "sunset",
    cv.Schema({
        cv.Optional("cycle"): cv.boolean,
        cv.Optional("background"): cv.one_of("mountains", "city", lower=True),
        cv.Optional("foreground"): cv.one_of("grid", "sea", lower=True),
        cv.Optional("speed"): registry.SPEED,
    }),
)

# bricks: a brick breaker that plays by itself, a new wall every 45 s. style: classic (a paddle at the bottom, the
# default), duel (two paddles at the sides, the wall between them) or pictures (the wall is a picture).
_effect(
    "bricks",
    cv.Schema({
        cv.Optional("style"): cv.one_of("classic", "duel", "pictures", lower=True),
        cv.Optional("speed"): registry.SPEED,
    }),
)

# life: Conway's Game of Life, a new board every 15 s. style: colonies (three colours that take land from each other, the
# default), mandala (a rosette) or machines (the famous patterns, four scenes in turn).
_effect(
    "life",
    cv.Schema({
        cv.Optional("style"): cv.one_of("colonies", "mandala", "machines", lower=True),
        cv.Optional("speed"): registry.SPEED,
    }),
)

CONFIG_SCHEMA = cv.Schema({})

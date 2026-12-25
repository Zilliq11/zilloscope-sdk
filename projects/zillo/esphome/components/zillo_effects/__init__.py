"""Effects of Zilloscope (32 x 8), registered in the zilloscope registry. Each effect has its own files (<type>.cpp,
<type>.h) and registration function (zillo::register_<type>): the device compiles only the effects its YAML names,
the simulator all of them (its test bench)."""
import esphome.config_validation as cv
from esphome.components.zilloscope import registry

CODEOWNERS = []
DEPENDENCIES = ["zilloscope"]

_SIZE = registry.exactly(32, 8)
# _effect(name, schema, extensions=None); extensions: those the effect uses ({"motion": registry.REQUIRED} or
# registry.OPTIONAL), none by default.
_effect = registry.effects_of("zillo", _SIZE, __name__)


FILTER_SOURCE_FILES = registry.source_filter(__name__)

# speed: colour turns per minute.
_effect("gradient", cv.Schema({cv.Optional("speed"): cv.float_range(0.1, 60)}))

CONFIG_SCHEMA = cv.Schema({})

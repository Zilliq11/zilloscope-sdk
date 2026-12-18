"""Binding of the motion capability (zilloscope: capabilities: motion): ESPHome's motion component (an IMU: QMI8658,
BMI270, LSM6DS...), its axes mapped to the display's by its own axis_map. The acceleration of each reading goes to the
effects that use it; a tap on the frame is counted here (a jolt off the mean gravity, above tap_threshold), and the
shared YAML says what it does (on_tap:). The motion component's update_interval sets how often it is read: a tap is
seen if a reading falls in it (50 ms or less). Device only: in the hardware YAML.

    zilloscope_motion:
      motion_id: imu
      tap_threshold: 0.5g
      speaker_id: board_speaker   # optional: no tap while this speaker plays (its sound shakes the frame)

Its setup assistant (motion_setup.h, the display page's Setup tab) measures a rotation (the IMU's axes to the
display's, a board mounted askew or upside down) and the tap threshold; calibration: keeps them in the YAML, as the
page gives the line (they then survive an erase of the flash), and setup_state: says where they come from:

      calibration: { rotation: "1.00000,0.00000,0.00000,0.00000,1.00000,0.00000,0.00000,0.00000,1.00000",
                     tap_threshold: 0.42 }
      setup_state:
        name: Motion setup
"""
import esphome.codegen as cg
from esphome.components import motion, speaker
from esphome.components.zilloscope import capability, zilloscope_ns
import esphome.config_validation as cv

CODEOWNERS = []
DEPENDENCIES = ["zilloscope", "motion"]

CONF_MOTION_ID = "motion_id"
CONF_TAP_THRESHOLD = "tap_threshold"
CONF_SPEAKER_ID = "speaker_id"


def _acceleration(value):
    """An acceleration in g: 0.5g, or 0.5."""
    if isinstance(value, str) and value.strip().lower().endswith("g"):
        value = value.strip()[:-1]
    return cv.float_range(min=0.05, max=8)(cv.float_(value))


CONF_ON_TAP = "on_tap"

TAP_ACTIONS = ("next_effect",)  # motion_extension.h

# The capability's options in the shared YAML: its action on a tap on the frame (its extension's rule,
# motion_extension.h, at the step it is seen), next_effect in the effects mode. The tap itself is the binding's to
# sense (tap_threshold, below).
OPTIONS = cv.Schema({cv.Optional(CONF_ON_TAP): cv.one_of(*TAP_ACTIONS, lower=True)})


def settings(motion):
    """The extension's settings (motion_extension.h): its action on a tap, none without one."""
    return {"on_tap": motion[CONF_ON_TAP]} if motion.get(CONF_ON_TAP) else {}


capability.declare("motion", label="MOTION", options=OPTIONS, settings=settings, setup=True, component=__name__)


def _rotation(value):
    """The setup assistant's rotation, as it keeps it (motion_setup.h, rotation_text): nine numbers, rows first,
    separated by commas, a rotation (rows of length 1 at right angles, within 2 %)."""
    value = cv.string_strict(value)
    try:
        numbers = [float(part) for part in value.split(",")]
    except ValueError:
        raise cv.Invalid("rotation: nine numbers separated by commas") from None
    if len(numbers) != 9:
        raise cv.Invalid(f"rotation: nine numbers, not {len(numbers)}")
    rows = [numbers[0:3], numbers[3:6], numbers[6:9]]
    for i in range(3):
        for j in range(i, 3):
            product = sum(a * b for a, b in zip(rows[i], rows[j]))
            if abs(product - (1 if i == j else 0)) > 0.02:
                raise cv.Invalid("rotation: not a rotation (its rows must be of length 1, at right angles)")
    return value

MotionBinding = zilloscope_ns.class_("MotionBinding", capability.CapabilityBinding)

CONFIG_SCHEMA = capability.binding_schema(
    MotionBinding,
    {
        cv.Required(CONF_MOTION_ID): cv.use_id(motion.MotionComponent),
        cv.Optional(CONF_TAP_THRESHOLD, default=0.5): _acceleration,
        cv.Optional(CONF_SPEAKER_ID): cv.use_id(speaker.Speaker),
    },
    calibration={"rotation": _rotation, CONF_TAP_THRESHOLD: _acceleration},
)
FINAL_VALIDATE_SCHEMA = capability.final_validate("motion")


async def to_code(config):
    var = await capability.register_binding(config, "motion")
    cg.add(var.set_motion(await cg.get_variable(config[CONF_MOTION_ID])))
    cg.add(var.set_tap_threshold(config[CONF_TAP_THRESHOLD]))
    if CONF_SPEAKER_ID in config:
        cg.add(var.set_speaker(await cg.get_variable(config[CONF_SPEAKER_ID])))

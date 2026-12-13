"""Binding of the rtc capability (zilloscope: capabilities: rtc): a real-time clock that keeps the time without the
network, any ESPHome time source of a chip (pcf85063, pcf8563, ds1307...). Present once it has given the system a valid
time: not with a halted oscillator (no battery, or a dead one), which ESPHome's drivers refuse to read. The display
itself needs nothing more: the time source sets the system clock, which its time_id (Home Assistant's) reads too.
Device only: in the hardware YAML.

    zilloscope_rtc:
      time_id: rtc_time

Its setup assistant (rtc_setup.h, the display page's Setup tab) checks the chip: running or stopped (its battery),
its offset from the system's time, and writes the network's time into it, for the platforms whose driver can
(WRITABLE). A check: nothing kept, so no calibration:.
"""
import esphome.codegen as cg
from esphome.components import time
from esphome.components.zilloscope import capability, zilloscope_ns
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_PLATFORM, CONF_TIME_ID
from esphome.core import CORE

CODEOWNERS = []
DEPENDENCIES = ["zilloscope"]
AUTO_LOAD = capability.auto_load

capability.declare("rtc", label="RTC", setup=True, component=__name__)

# The RTC platforms of ESPHome whose component has write_time(): the assistant writes the time with it
WRITABLE = ("bm8563", "ds1307", "pcf85063", "pcf8563", "rx8130")


def _platform(time_id):
    """The platform of the time source `time_id`, from the whole configuration; None if not found."""
    for source in CORE.config.get("time", []) if CORE.config else []:
        if str(source.get(CONF_ID)) == str(time_id):
            return source.get(CONF_PLATFORM)
    return None

RtcBinding = zilloscope_ns.class_("RtcBinding", capability.CapabilityBinding)

CONFIG_SCHEMA = capability.binding_schema(RtcBinding, {cv.Required(CONF_TIME_ID): cv.use_id(time.RealTimeClock)})
FINAL_VALIDATE_SCHEMA = capability.final_validate("rtc")


async def to_code(config):
    var = await capability.register_binding(config, "rtc")
    source = await cg.get_variable(config[CONF_TIME_ID])
    cg.add(var.set_time(source))
    if _platform(config[CONF_TIME_ID]) in WRITABLE:
        cg.add(var.set_writer(cg.RawExpression(f"[]() {{ {source}->write_time(); }}")))

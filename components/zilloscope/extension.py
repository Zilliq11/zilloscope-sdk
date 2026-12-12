"""The device's side of the extensions' entities and services (registry.Entity, registry.Service; extension.h): the
schema of an entity's option, made from its declaration with ESPHome's own platform, and the generated code that
makes it and links it to its extension by (extension, key). One generic class per writable platform
(zilloscope_esphome.h: ExtensionNumber, ExtensionSwitch...) hands Home Assistant's value to the extension; the read-only
ones are ESPHome's own classes, which the extension publishes to through the display component.

The simulator announces the same entities from the same declarations (tools/gen_config.py, sim/port/sim.cpp).
"""
import esphome.codegen as cg
from esphome.components import binary_sensor, button, event, number, select, sensor, switch, text, text_sensor
from esphome.const import CONF_NAME

import esphome.config_validation as cv

from . import ZilloscopeComponent, registry, zilloscope_ns

ExtensionNumber = zilloscope_ns.class_("ExtensionNumber", number.Number)
ExtensionSwitch = zilloscope_ns.class_("ExtensionSwitch", switch.Switch)
ExtensionSelect = zilloscope_ns.class_("ExtensionSelect", select.Select)
ExtensionText = zilloscope_ns.class_("ExtensionText", text.Text)
ExtensionButton = zilloscope_ns.class_("ExtensionButton", button.Button)

assert ZilloscopeComponent  # the parent of every entity made here


def _defaults(entity, *keys):
    """The schema function's keyword arguments for the declaration's defaults that are set."""
    values = {
        "icon": entity.icon,
        "entity_category": entity.entity_category,
        "device_class": entity.device_class,
        "unit_of_measurement": entity.unit,
    }
    return {key: values[key] for key in keys if values[key]}


def _initial_value(entity):
    """The validator of a setting's initial_value: one of its values (registry.setting_text)."""

    def validate(value):
        if entity.platform == "switch":
            value = cv.boolean(value)
        try:
            registry.setting_text(entity, value)
        except ValueError as error:
            raise cv.Invalid(str(error)) from error
        return value

    return validate


def entity_schema(entity):
    """The schema of an entity's option (its name and what ESPHome lets a YAML change), by its platform; a setting's
    also takes its initial_value."""
    schema = _platform_schema(entity)
    if entity.setting:
        schema = schema.extend({cv.Optional(registry.CONF_INITIAL_VALUE): _initial_value(entity)})
    return schema


def _platform_schema(entity):
    platform = entity.platform
    if platform == "binary_sensor":
        return binary_sensor.binary_sensor_schema(**_defaults(entity, "icon", "entity_category", "device_class"))
    if platform == "sensor":
        return sensor.sensor_schema(accuracy_decimals=entity.accuracy_decimals,
                                    **_defaults(entity, "icon", "entity_category", "device_class",
                                                "unit_of_measurement"))
    if platform == "text_sensor":
        return text_sensor.text_sensor_schema(**_defaults(entity, "icon", "entity_category", "device_class"))
    if platform == "number":
        return number.number_schema(ExtensionNumber, **_defaults(entity, "icon", "entity_category", "device_class",
                                                                  "unit_of_measurement"))
    if platform == "switch":
        restore = {"default_restore_mode": entity.restore_mode} if entity.restore_mode else {}
        return switch.switch_schema(ExtensionSwitch, **restore,
                                    **_defaults(entity, "icon", "entity_category", "device_class"))
    if platform == "select":
        return select.select_schema(ExtensionSelect, **_defaults(entity, "icon", "entity_category"))
    if platform == "text":
        return text.text_schema(ExtensionText, mode="TEXT", **_defaults(entity, "icon", "entity_category"))
    if platform == "button":
        return button.button_schema(ExtensionButton, **_defaults(entity, "icon", "entity_category", "device_class"))
    if platform == "event":
        return event.event_schema(**_defaults(entity, "icon", "entity_category", "device_class"))
    raise ValueError(f"no schema for the platform {platform}")


async def new_entity(parent, extension_name, entity, config):
    """Makes an entity from its validated option, links it to its extension and returns it (generated code)."""
    platform = entity.platform
    if platform == "binary_sensor":
        var = await binary_sensor.new_binary_sensor(config)
    elif platform == "sensor":
        var = await sensor.new_sensor(config)
    elif platform == "text_sensor":
        var = await text_sensor.new_text_sensor(config)
    elif platform == "number":
        var = await number.new_number(config, min_value=entity.min, max_value=entity.max, step=entity.step)
    elif platform == "switch":
        var = await switch.new_switch(config)
    elif platform == "select":
        var = await select.new_select(config, options=list(entity.options))
    elif platform == "text":
        var = await text.new_text(config, max_length=entity.max_length)
    elif platform == "button":
        var = await button.new_button(config)
    else:
        var = await event.new_event(config, event_types=list(entity.options))
    if platform in ("number", "switch", "select", "text", "button"):
        cg.add(var.link(parent, extension_name, entity.key))
    cg.add(parent.add_extension_entity(extension_name, entity.key, registry.ENTITY_PLATFORMS.index(platform), var))
    if entity.setting:
        cg.add(parent.add_extension_setting(extension_name, entity.key, registry.setting_initial(entity, config),
                                            registry.setting_version(entity)))
    return var


async def to_code(parent, full):
    """The entities the shared YAML declares for the compiled extensions, and their services (generated code)."""
    for name, entity, config in registry.configured_entities(full):
        await new_entity(parent, name, entity, config)
    for name, service in registry.extension_services(full):
        args = ", ".join(f'{{"{arg}", zilloscope::ArgType::{kind.upper()}}}' for arg, kind in service.args)
        cg.add(parent.add_extension_service(name, cg.RawExpression(f'zilloscope::ServiceInfo{{"{service.name}", {{{args}}}}}')))


def entity_name(config, entity):
    """An entity's name as the YAML gives it, else its key: the simulator announces it (tools/gen_config.py), and makes
    its object id from it (entity_object_id)."""
    return str(config.get(CONF_NAME, entity.key))


def entity_object_id(name):
    """The object id the device gives an entity of this name (ESPHome's own rule: snake case, then every character
    outside [a-zA-Z0-9-_] as "_"), for the simulator, which announces the same entities (tools/gen_config.py)."""
    from esphome.core.entity_helpers import get_base_entity_object_id

    return get_base_entity_object_id(name, None)

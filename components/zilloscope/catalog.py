"""The catalog of the simulator page's test bench (tools/gen_config.py, config.json): every type the display's build
knows that accepts its size, with its options as the bench offers them, and what the YAML configured; and the
registration functions of the types the YAML does not use, that the simulator and its mirror call for the bench only.
Apart from registry.py, which ESPHome imports for every configuration and build: only the simulator's tools read it.
The registry's types (registry.discover first) and its option marks (registry.option_kind, registry.needs)."""
import esphome.config_validation as cv

try:
    from esphome.components.zilloscope import registry
except ImportError:  # the tests import this module on its own, with components/zilloscope on the path
    import registry


def _describe_validator(validator):
    import voluptuous as vol
    from esphome.schema_extractors import SCHEMA_EXTRACT

    needed = getattr(validator, "zs_needs", None)
    if needed:
        return {**_describe_validator(validator.zs_inner), "needs": needed}
    marked = getattr(validator, "zs_option", None)
    if marked:
        return dict(marked)
    if validator is cv.boolean:
        return {"kind": "bool"}
    if isinstance(validator, vol.All):
        described = {"kind": "text"}
        for inner in validator.validators:
            if inner is cv.int_ or getattr(inner, "type", None) is int:
                described["kind"] = "int"
            elif inner is cv.float_ or getattr(inner, "type", None) is float:
                described["kind"] = "float"
            elif isinstance(inner, vol.Range):
                if inner.min is not None:
                    described["min"] = inner.min
                if inner.max is not None:
                    described["max"] = inner.max
        return described
    if validator is cv.int_:
        return {"kind": "int"}
    if validator is cv.float_:
        return {"kind": "float"}
    if callable(validator) and "one_of" in getattr(validator, "__qualname__", ""):
        try:
            values = validator(SCHEMA_EXTRACT)
        except Exception:  # noqa: BLE001 - not a one_of after all
            values = None
        if isinstance(values, (list, tuple)):
            return {"kind": "choice", "choices": [str(v) for v in values]}
    return {"kind": "text"}


def describe_options(schema):
    """The options of a type's schema: name, kind (bool, int, float, choice, color, text), bounds, choices, default;
    their values travel as text, as params.h reads them."""
    import voluptuous as vol

    options = []
    for key, validator in schema.schema.items():
        option = {"name": str(key), **_describe_validator(validator)}
        default = getattr(key, "default", vol.UNDEFINED)
        if default is not vol.UNDEFINED:
            option["default"] = registry._option_text(default() if callable(default) else default)
        options.append(option)
    return options


def _available(full):
    block = full["zilloscope"]
    width, height = int(block["width"]), int(block["height"])
    return {key: info for key, info in sorted(registry._TYPES.items()) if info.sizes.accepts(width, height)}


def lab_registers(full, identity):
    """Registration functions of the available types (discover) the YAML does not call: the
    simulator and its mirror call them for the test bench only, outside the configuration and its fingerprint."""
    extra = []
    for info in _available(full).values():
        if info.register not in identity.registers and info.register not in extra:
            extra.append(info.register)
    return extra


def catalog(full, identity):
    """The test bench's catalog (tools/gen_config.py, config.json): every available type that accepts the display's
    size (the YAML's and those of its components it does not use: lab_registers), with its options, and what the
    YAML configured."""
    block = full["zilloscope"]
    types = {"effects": {}, "screens": {}, "notifications": {}, "views": {}}
    for (kind, name), info in _available(full).items():
        entry = {"options": describe_options(info.schema)}
        if kind == registry.KIND_EFFECT:
            if info.extensions:
                entry["extensions"] = dict(sorted(info.extensions.items()))
            types["effects"][name] = entry
        elif kind == registry.KIND_SCREEN:
            types["screens"][name] = {**entry, "slots": list(info.slots)}
        elif kind == registry.KIND_NOTIFICATION:
            types["notifications"][name] = entry
        elif kind.startswith("view."):
            types["views"].setdefault(kind[len("view."):], {})[name] = entry
    modes = []
    for mode in full.get("zilloscope_mode", []):
        info = registry.mode_platform(mode["platform"])
        platform_params = dict(info.params(mode) if info.params else {})
        view = mode.get("view")
        modes.append({"name": mode["name"], "type": info.mode_type, "params": platform_params,
                      "view": {"type": view["type"], "options": dict(view["options"])} if view else None})
    configured = {
        "screens": [{"slot": slot, "type": ref["type"], "params": dict(ref["options"])}
                    for slot, ref in block["screens"].items()],
        "modes": modes,
        "effects": [{"name": e["name"], "type": e["effect"]["type"], "params": dict(e["effect"]["options"])}
                    for e in full.get("zilloscope_effects", [])],
    }
    return {**types, "configured": configured}

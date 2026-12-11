"""Web page of a display (PLAN-WEB), served by the display itself: our page at /, its web channel (protocol.h) over a
WebSocket on a second ESP-IDF HTTP server, an HTTP fallback, and ESPHome's own interface in a tab of the page.

    zilloscope_web:
      esphome_ui: true    # ESPHome's interface (entities, logs) in a tab, for a display used without Home Assistant
      ws_port: 81         # the WebSocket of the web channel
      brightness_light:   # the light whose brightness is the display's (else the core's brightness number)
      mirror: false       # the display live in the home tab: embeds the mirror module (built with Emscripten);
                          # in the device's YAML only (the simulator serves its own), never in the shared one
      gallery:            # the add-on's gallery of this display (http://<ha>:8771/gallery/<display>), for the page
      storage:            # images kept on the display: a LittleFS partition of that size (512KB...), taken from
                          # the two app partitions; a new partition table, flashed over USB once

Built on ESPHome's web_server_base, without forking it: our handler is added before web_server's, so / is ours.
With esphome_ui, web_server is loaded for its C++ only (states over /events, REST of the entities, logs); the script
of its v3 interface is taken at compile time from the installed ESPHome's embedded page and served by us, so that
the tab creates <esp-app> in our page. Measured on the Zillominee (PLAN-WEB, W1 and W2): Nagle off on every socket,
ESPHome's loop woken up for each message.
"""
import gzip
import json
import os
from pathlib import Path
import re
import subprocess
import sys

import esphome.codegen as cg
from esphome.components import light, socket, web_server_base
from esphome.components.esp32 import add_idf_component, add_idf_sdkconfig_option, add_partition
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_INTERNAL, CONF_NAME
from esphome.core import CORE
import esphome.final_validate as fv

from .. import zilloscope
from ..zilloscope import registry

CODEOWNERS = []
DEPENDENCIES = ["zilloscope", "network"]


CONF_WEB_SERVER_BASE_ID = "web_server_base_id"
CONF_FEATURES = "features"
CONF_ESPHOME_UI = "esphome_ui"
CONF_WS_PORT = "ws_port"
CONF_BRIGHTNESS_LIGHT = "brightness_light"
CONF_MIRROR = "mirror"
CONF_GALLERY = "gallery"
CONF_STORAGE = "storage"
STORAGE_PARTITION = "zsimages"  # mounted by image_store_esphome.cpp


def _storage_size(value):
    """A partition size: bytes, or with KB or MB; a multiple of 4 KB, 64 KB at least."""
    match = re.fullmatch(r"\s*(\d+)\s*(KB|MB|B)?\s*", str(value), re.IGNORECASE)
    if not match:
        raise cv.Invalid(f"{value}: a size such as 512KB or 1MB")
    size = int(match.group(1)) * {None: 1, "B": 1, "KB": 1024, "MB": 1024 * 1024}[
        match.group(2).upper() if match.group(2) else None]
    if size % 4096 or size < 64 * 1024:
        raise cv.Invalid(f"{value}: a multiple of 4KB, 64KB at least")
    return size
ROOT = Path(__file__).resolve().parents[2]  # the repository: components/zilloscope_web/__init__.py
# WebSocket clients at once: a page each (two browsers, a phone), the add-on's relay (the card's paint mode, a client
# like the pages, which receives every STATE and ITEMS too), plus one to spare (8 at most:
# ZilloscopeWebComponent::kMaxWsClients).
WS_CLIENTS = 5
# The web channel's numbers (protocol.json, the source of protocol_types.h and of the page's and the relay's).
PROTOCOL = json.loads((Path(__file__).parent / "protocol.json").read_text(encoding="utf-8"))
# The bytes of an image message besides its pixels: header (kWebHeader, protocol.h), then IMAGE's id (a text: its
# length u8, 16 bytes at most) or CANVAS's size (storage_feature.h, paint_feature.h).
MAX_IMAGE_HEADER = PROTOCOL["header"] + 1 + 16
# The Setup tab, when a compiled extension has a setup assistant (setup_feature.h).
SETUP_TAB = {"name": "setup", "label": "Setup", "description": "The extensions' setup assistants"}


def page_tabs(full):
    """The tabs of the display's page, in their order, as /zilloscope/info gives them (protocol.h WebInfo.tabs; the page
    shows those and no other: web/embed/src/tabs.ts): those of the compiled extensions, the core's home tab first
    (registry.extension_tabs: paint's, the others'), then Setup when an extension has an assistant. A display without
    zilloscope_web has them too: its simulator serves the page (tools/gen_config.py)."""
    return registry.extension_tabs(full) + ([dict(SETUP_TAB)] if registry.setup_extensions(full) else [])


def AUTO_LOAD(config):
    loads = ["web_server_base", "socket"]
    if isinstance(config, dict) and config.get(CONF_ESPHOME_UI, True):
        loads.append("web_server")
    return loads


zilloscope_web_ns = cg.esphome_ns.namespace("zilloscope_web_esphome")
ZilloscopeWebComponent = zilloscope_web_ns.class_("ZilloscopeWebComponent", cg.Component)


def _consume_ws_sockets(config):
    socket.consume_sockets(1, "zilloscope_web", socket.SocketType.TCP_LISTEN)(config)
    socket.consume_sockets(2, "zilloscope_web", socket.SocketType.UDP)(config)  # the HTTP server's control
    socket.consume_sockets(WS_CLIENTS, "zilloscope_web")(config)
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(ZilloscopeWebComponent),
            cv.GenerateID(zilloscope.CONF_ZILLOSCOPE_ID): cv.use_id(zilloscope.ZilloscopeComponent),
            cv.GenerateID(CONF_WEB_SERVER_BASE_ID): cv.use_id(web_server_base.WebServerBase),
            cv.Optional(CONF_FEATURES): cv.invalid("features: is gone: paint is an extension, compiled by its "
                                                   "block zilloscope_paint: (components/zilloscope_paint)"),
            cv.Optional(CONF_ESPHOME_UI, default=True): cv.boolean,
            cv.Optional(CONF_WS_PORT, default=81): cv.port,
            cv.Optional(CONF_BRIGHTNESS_LIGHT): cv.use_id(light.LightState),
            cv.Optional(CONF_MIRROR, default=False): cv.boolean,
            cv.Optional(CONF_GALLERY): cv.url,
            cv.Optional(CONF_STORAGE): _storage_size,
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_on_esp32,
    _consume_ws_sockets,
)


def _final_validate(config):
    full = fv.full_config.get()
    web_server = full.get("web_server")
    # Our page's server (web_server_base) listens on web_server's port, 80 without web_server.
    http_port = web_server.get("port", 80) if web_server is not None else 80
    if config[CONF_WS_PORT] == http_port:
        raise cv.Invalid(f"ws_port {config[CONF_WS_PORT]} is the page's HTTP port")
    if web_server is not None:
        if web_server.get("local") and config[CONF_ESPHOME_UI]:
            raise cv.Invalid("web_server local: true embeds ESPHome's page a second time: remove it, "
                             "zilloscope_web serves the interface (esphome_ui)")
    # The HTTP fallback frames each answer with a u16 length: a whole image (paint's CANVAS, storage's IMAGE) must fit.
    if "zilloscope_paint" in full or CONF_STORAGE in config:
        core = full.get("zilloscope", {})
        width, height = core.get("width", 0), core.get("height", 0)
        if width * height * 3 + MAX_IMAGE_HEADER > 0xFFFF:
            raise cv.Invalid(f"a {width} x {height} display's image does not fit a message of the page's HTTP fallback "
                             f"(64 KB): paint and storage are for displays of {(0xFFFF - MAX_IMAGE_HEADER) // 3} "
                             "pixels at most")
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


def _progmem(name: str, data: bytes) -> None:
    """A byte array in main.cpp, read by zilloscope_web_esphome.cpp (another translation unit: extern)."""
    body = ",".join(str(b) for b in data)
    cg.add_global(cg.RawStatement(f"extern const uint8_t {name}[] = {{{body}}};"))
    cg.add_global(cg.RawStatement(f"extern const size_t {name}_SIZE = {len(data)};"))


def _esphome_v3_script() -> bytes:
    """The <script type=module> of the installed ESPHome's embedded v3 page (INDEX_GZ of server_index_v3.h)."""
    import esphome.components.web_server as web_server

    path = Path(web_server.__file__).parent / "server_index_v3.h"
    match = re.search(r"constexpr uint8_t INDEX_GZ\[\] PROGMEM = \{(.*?)\};", path.read_text(encoding="utf-8"), re.S)
    if match is None:
        raise cv.Invalid(f"{path} changed: no INDEX_GZ array (esphome_ui: false to build without the interface)")
    page = gzip.decompress(bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", match.group(1))))
    scripts = re.findall(rb"<script type=module[^>]*>(.*?)</script>", page, re.S)
    if len(scripts) != 1:
        raise cv.Invalid(f"{path} changed: {len(scripts)} module scripts in its page, 1 expected "
                         "(esphome_ui: false to build without the interface)")
    return scripts[0]


# Set while a mirror module builds: a validation under it must not build one again
_BUILDING_MIRROR = "ZS_BUILDING_MIRROR"
_SHARED_MIRROR = "mirror: true belongs in the device's YAML, not in the YAML shared with the simulator"


def _mirror_module(project: str) -> bytes:
    """The project's mirror module (build/wasm/<project>_web.mjs), built now from the project's shared YAML, as the
    Home Assistant card's: the same pixels as the device, its fingerprint the device's. Building it validates the
    shared YAML: with mirror: true there, each build would start another one, without end (the marker stops it)."""
    if os.environ.get(_BUILDING_MIRROR):
        raise cv.Invalid(f"{_SHARED_MIRROR}: building the mirror module of {project} validates that file, which would "
                         "build it again")
    build = [sys.executable, str(ROOT / "tools" / "build_wasm.py"), project, "web"]
    result = subprocess.run(build, cwd=ROOT, capture_output=True, text=True, check=False,
                            env={**os.environ, _BUILDING_MIRROR: project})
    module = ROOT / "build" / "wasm" / f"{project}_web.mjs"
    if result.returncode != 0 or not module.is_file():
        if _SHARED_MIRROR in result.stdout + result.stderr:
            raise cv.Invalid(f"{_SHARED_MIRROR}: building the mirror module of {project} validates that file, which "
                             "would build it again")
        tail = "\n".join((result.stdout + result.stderr).strip().splitlines()[-8:])
        raise cv.Invalid(f"mirror: the mirror module of {project} was not built ({' '.join(build[1:])}), it needs "
                         f"Emscripten (mirror: false to build without it):\n{tail}")
    return module.read_bytes()


# The core's entities the home tab drives (all of them), by option: their domain in ESPHome's web_server, their platform
_HOME_ENTITIES = {entity.key: entity.platform for entity in zilloscope.CORE_ENTITIES}


def home_entities(core: dict) -> list:
    """The core's entities that the home tab already drives, as web_server's events name them (domain/name): the
    page's ESPHome tab tags them, and can leave them out. The brightness light is not one: its colour is not in the
    home tab."""
    names = []
    for key, domain in _HOME_ENTITIES.items():
        name = core.get(key, {}).get(CONF_NAME)
        if name and not core[key].get(CONF_INTERNAL, False):
            names.append(f"{domain}/{name}")
    return names


async def to_code(config):
    base = await cg.get_variable(config[CONF_WEB_SERVER_BASE_ID])
    var = cg.new_Pvariable(config[CONF_ID], base)
    await cg.register_component(var, config)
    parent = await cg.get_variable(config[zilloscope.CONF_ZILLOSCOPE_ID])
    cg.add(var.set_parent(parent))
    core = CORE.config["zilloscope"]
    cg.add(var.set_size(core["width"], core["height"]))
    cg.add(var.set_ws_port(config[CONF_WS_PORT]))
    cg.add(var.set_ws_clients(WS_CLIENTS))
    cg.add(var.set_project(core["project"]))
    cg.add(var.set_home_entities(json.dumps(home_entities(core), ensure_ascii=False)))
    cg.add(var.set_tabs(json.dumps(page_tabs(CORE.config), ensure_ascii=False)))
    # The Setup tab, when a compiled extension has a setup assistant (setup_feature.h)
    if registry.setup_extensions(CORE.config):
        cg.add_define("USE_ZILLOSCOPE_WEB_SETUP")
    if CONF_GALLERY in config:
        cg.add(var.set_gallery(config[CONF_GALLERY].rstrip("/")))
    if CONF_STORAGE in config:
        cg.add_define("USE_ZILLOSCOPE_WEB_STORAGE")
        add_partition(STORAGE_PARTITION, "data", "littlefs", config[CONF_STORAGE])
        add_idf_component(name="joltwallet/littlefs", ref="1.23.3")
        # The store lists its images at the mount (opendir, readdir): off by default in ESPHome's sdkconfig, where
        # they link to stubs that always fail.
        add_idf_sdkconfig_option("CONFIG_VFS_SUPPORT_DIR", True)
    if CONF_BRIGHTNESS_LIGHT in config:
        cg.add_define("USE_ZILLOSCOPE_WEB_BRIGHTNESS_LIGHT")
        cg.add(var.set_brightness_light(await cg.get_variable(config[CONF_BRIGHTNESS_LIGHT])))
    add_idf_sdkconfig_option("CONFIG_HTTPD_WS_SUPPORT", True)
    # Origin and token checked before the handshake (zilloscope_web_esphome.cpp, ws_pre_handshake_)
    add_idf_sdkconfig_option("CONFIG_HTTPD_WS_PRE_HANDSHAKE_CB_SUPPORT", True)

    page = (Path(__file__).parent / "page.html").read_bytes()
    _progmem("ZILLOSCOPE_WEB_PAGE_GZ", gzip.compress(page, 9, mtime=0))
    if config[CONF_ESPHOME_UI]:
        cg.add_define("USE_ZILLOSCOPE_WEB_ESPHOME_UI")
        _progmem("ZILLOSCOPE_WEB_ESPHOME_JS_GZ", gzip.compress(_esphome_v3_script(), 9, mtime=0))
    if config[CONF_MIRROR]:
        cg.add_define("USE_ZILLOSCOPE_WEB_MIRROR")
        cg.add(var.set_mirror(True))
        _progmem("ZILLOSCOPE_WEB_MIRROR_GZ", gzip.compress(_mirror_module(core["project"]), 9, mtime=0))

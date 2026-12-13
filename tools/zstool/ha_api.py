"""Home Assistant's API with a long-lived access token (ZS_HA_TOKEN in .env, only if the user accepted it in /setup):
the version of the card's dashboard resource, and the Zilloscope Cast add-on (information, options, restart,
rebuild, update, log). Standard library only: the WebSocket API by zstool.websocket, the REST API by urllib.
Without a token, the tools say what to do by hand in Home Assistant (see the documentation).

Every call that changes something in Home Assistant is visible there: the tools make one only when asked to."""
import json
import ssl
import urllib.parse
import urllib.request

from . import env
from .websocket import WebSocket

PORT = 8123
ADDON = "local_zilloscope_cast"
CARD_RESOURCE = "/local/zilloscope/zilloscope-card.js"


class NoToken(SystemExit):
    pass


def base_url(required: bool = True) -> str | None:
    """Home Assistant's address: ZS_HA_URL (scheme, host and port; https for a Home Assistant behind TLS, where the
    token does not pass in clear), else http on port 8123 of ZS_HA_HOST. None when neither is set and not required."""
    url = env.get("ZS_HA_URL")
    if url:
        url = url.rstrip("/")
        parts = urllib.parse.urlsplit(url)
        if parts.scheme not in ("http", "https") or not parts.hostname or parts.path:
            raise SystemExit(f"ZS_HA_URL={url}: expected http://host:port or https://host[:port] (see .env.example)")
        return url
    host = env.require("ZS_HA_HOST") if required else env.get("ZS_HA_HOST")
    return f"http://{host}:{PORT}" if host else None


def origin_parts(url: str) -> tuple:
    """(host, port) of an address of base_url, the scheme's port when it names none."""
    parts = urllib.parse.urlsplit(url)
    return parts.hostname, parts.port or (443 if parts.scheme == "https" else 80)


def tls(url: str) -> ssl.SSLContext | None:
    """For https: the certificate checked against the system's authorities, or those of ZS_HA_CA (a file, for a
    local authority). None for http."""
    if not url.startswith("https:"):
        return None
    return ssl.create_default_context(cafile=env.get("ZS_HA_CA") or None)


def token() -> str:
    value = env.get("ZS_HA_TOKEN")
    if not value:
        raise NoToken("ZS_HA_TOKEN is not set: no Home Assistant API (see .env.example); do it by hand in Home "
                      "Assistant, as the documentation describes")
    return value


def rest(path: str, method: str = "GET", data=None, timeout: float = 30) -> bytes:
    """A call of the REST API; its body."""
    body = json.dumps(data).encode() if data is not None else None
    url = base_url()
    request = urllib.request.Request(url + path, data=body, method=method,
                                     headers={"Authorization": f"Bearer {token()}",
                                              "Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=timeout, context=tls(url)) as response:
        return response.read()


class Session:
    """Home Assistant's WebSocket API, authenticated with the token."""

    def __init__(self, timeout: float = 30):
        url = base_url()
        self.ws = WebSocket(url.replace("http", "ws", 1) + "/api/websocket", timeout, tls(url))
        self.ws.receive()  # auth_required
        self.ws.send({"type": "auth", "access_token": token()})
        answer = self.ws.receive()
        if answer.get("type") != "auth_ok":
            raise SystemExit(f"Home Assistant refused the token (ZS_HA_TOKEN): {answer.get('message', answer)}")
        self.id = 0

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.ws.close()

    def call(self, message: dict):
        self.id += 1
        self.ws.send({"id": self.id, **message})
        while True:
            answer = self.ws.receive()
            if answer.get("id") == self.id and answer.get("type") == "result":
                if not answer.get("success"):
                    error = answer.get("error", {})
                    raise SystemExit(f"Home Assistant: {message['type']}: {error.get('message', error)}")
                return answer.get("result")

    def supervisor(self, endpoint: str, method: str = "get", data=None, timeout: int | None = None):
        message = {"type": "supervisor/api", "endpoint": endpoint, "method": method}
        if data is not None:
            message["data"] = data
        if timeout is not None:
            message["timeout"] = timeout
        return self.call(message)


def supervisor_arch() -> str | None:
    """The processor of Home Assistant as its Supervisor names it (amd64, aarch64...: /info), or None without a
    Supervisor, a token or an answer. Read only."""
    try:
        with Session(timeout=15) as session:
            return session.supervisor("/info").get("arch")
    except (SystemExit, OSError, ValueError, AttributeError):
        return None


# ---- the card's resource


def card_resource(session: Session) -> dict | None:
    """The dashboard resource of the card (/local/zilloscope/zilloscope-card.js?v=<n>), or None."""
    for resource in session.call({"type": "lovelace/resources"}):
        if resource["url"].split("?")[0] == CARD_RESOURCE:
            return resource
    return None


def resource_version(url: str) -> int:
    query = urllib.parse.parse_qs(urllib.parse.urlsplit(url).query)
    try:
        return int(query.get("v", ["0"])[0])
    except ValueError:
        return 0


def bump_card_resource(session: Session) -> str:
    """Raises the version of the card's resource; its new URL."""
    resource = card_resource(session)
    if resource is None:
        raise SystemExit(f"no dashboard resource {CARD_RESOURCE}: add it once by hand (see the documentation)")
    url = f"{CARD_RESOURCE}?v={resource_version(resource['url']) + 1}"
    session.call({"type": "lovelace/resources/update", "resource_id": resource["id"], "res_type": resource["type"],
                  "url": url})
    return url


# ---- the add-on


def addon_logs(lines: int = 15) -> list:
    text = rest(f"/api/hassio/addons/{ADDON}/logs").decode("utf-8", errors="replace")
    return text.strip().splitlines()[-lines:]


def update_entity() -> str | None:
    """The add-on's update entity (its name follows Home Assistant's language)."""
    for state in json.loads(rest("/api/states")):
        if state["entity_id"].startswith("update.") and "zilloscope_cast" in state["entity_id"]:
            return state["entity_id"]
    return None

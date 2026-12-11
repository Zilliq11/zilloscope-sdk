"""Constants for Zilloscope Flights integration."""

import json
from pathlib import Path

DOMAIN = "zilloscope_flights"


def _load_manifest_version() -> str:
    """Read integration version from manifest.json."""
    try:
        manifest_path = Path(__file__).parent / "manifest.json"
        with open(manifest_path, encoding="utf-8") as manifest_file:
            manifest = json.load(manifest_file)
        return manifest.get("version", "unknown")
    except Exception:
        return "unknown"

INTEGRATION_VERSION = _load_manifest_version()

# Configuration keys
CONF_SOURCE_TYPE = "source_type"
CONF_HOST = "host"
CONF_PORT = "port"
CONF_SCHEME = "scheme"
CONF_PATH = "path"
CONF_RADIUS = "radius"
CONF_UPDATE_INTERVAL = "update_interval"
CONF_VERIFY_SSL = "verify_ssl"
CONF_API_KEY = "api_key"
CONF_ENABLE_ROUTES = "enable_routes"
CONF_MIN_ALTITUDE = "min_altitude"
CONF_FACING = "facing"
# The additional online sources read in turn with the main one (sources.KEYLESS).
CONF_EXTRA_SOURCES = "extra_sources"
# The position the perimeter is around; Home Assistant's home without it.
CONF_LATITUDE = "latitude"
CONF_LONGITUDE = "longitude"

# Source types
SOURCE_TYPE_LOCAL = "local"
SOURCE_TYPE_ADSB_LOL = "adsb_lol"
SOURCE_TYPE_ADSB_FI = "adsb_fi"
SOURCE_TYPE_AIRPLANES_LIVE = "airplanes_live"
SOURCE_TYPE_ADSBEXCHANGE = "adsbexchange"

# Sensor types
SENSOR_CLOSEST_AIRCRAFT = "closest_aircraft"
SENSOR_AIRCRAFT_COUNT = "aircraft_count"
SENSOR_NEAREST_AIRCRAFT = "nearest_aircraft"
# The flights contract for the Zilloscope displays (contract.py), as an attribute out of the recorder.
SENSOR_DISPLAY_FEED = "display_feed"
ATTR_CONTRACT = "contract"
SWITCH_READING = "reading"

# Default values
DEFAULT_SOURCE_TYPE = SOURCE_TYPE_ADSB_LOL
DEFAULT_SCHEME = "http"
DEFAULT_PORT = 80
DEFAULT_PATH = "/data/aircraft.json"
DEFAULT_RADIUS = 50
DEFAULT_UPDATE_INTERVAL = 10
DEFAULT_VERIFY_SSL = True
DEFAULT_TIMEOUT = 30
DEFAULT_ENABLE_ROUTES = True
DEFAULT_MIN_ALTITUDE = 0
# The window the tracked aircraft is looked for first (flights.FACING_DIRECTIONS); none: all around.
DEFAULT_FACING = "none"

# User-Agent of every request: the integration and its version only, nothing about the installation
DEFAULT_USER_AGENT = f"zilloscope-flights/{INTEGRATION_VERSION}"

# Route API (adsbdb single callsign + adsb.im bulk fallback)
ROUTE_API_URL = "https://api.adsbdb.com/v0/callsign/{callsign}"
ROUTE_BULK_API_URL = "http://adsb.im/api/0/routeset"
ROUTE_CACHE_TTL = 21600  # 6 hours in seconds
ROUTE_UNKNOWN_CACHE_TTL = 3600  # 1 hour in seconds for unknown callsigns
ROUTE_MAX_CONCURRENT = 5
ROUTE_BULK_MIN_INTERVAL = 30  # seconds between adsb.im bulk lookups
ROUTE_BULK_BACKOFF = 3600  # seconds to back off adsb.im after a 403
# Stay safely under adsbdb's rate limits (>512/60s => block 60s; >1024/300s => block 300s)
ROUTE_ADSBDB_LIMIT_60 = 480
ROUTE_ADSBDB_LIMIT_300 = 1000
ROUTE_ADSBDB_BLOCKED_BACKOFF = 60  # fallback backoff after a 429

# Retry settings
MAX_RETRIES = 2
RETRY_BACKOFF = [5, 15]  # seconds between retries

# adsb.lol API
ADSB_LOL_API_HOST = "api.adsb.lol"
ADSB_LOL_API_SCHEME = "https"
ADSB_LOL_API_PORT = 443
ADSB_LOL_API_PATH_TEMPLATE = "/v2/lat/{lat}/lon/{lon}/dist/{dist}"

# adsb.fi Open Data API
ADSB_FI_API_HOST = "opendata.adsb.fi"
ADSB_FI_API_SCHEME = "https"
ADSB_FI_API_PORT = 443
ADSB_FI_API_PATH_TEMPLATE = "/api/v3/lat/{lat}/lon/{lon}/dist/{dist}"

# airplanes.live API
AIRPLANES_LIVE_API_HOST = "api.airplanes.live"
AIRPLANES_LIVE_API_SCHEME = "https"
AIRPLANES_LIVE_API_PORT = 443
AIRPLANES_LIVE_API_PATH_TEMPLATE = "/v2/point/{lat}/{lon}/{dist}"

# ADS-B Exchange API
ADSBEXCHANGE_API_HOST = "adsbexchange.com"
ADSBEXCHANGE_API_SCHEME = "https"
ADSBEXCHANGE_API_PORT = 443
ADSBEXCHANGE_API_PATH_TEMPLATE = "/api/aircraft/json/lat/{lat}/lon/{lon}/dist/{dist}/"

# Conversion constants
NM_TO_KM = 1.852
NM_TO_MI = 1.15078

# Open aircraft databases (public, no auth required)
# Operators DB: { "ICAO_CODE": ["Operator Name", "Country", "Callsign"] }
# Types DB: { "TYPE_CODE": ["Description", "EngineCode", "WeightClass"] }
OPERATORS_DB_URL = (
    "https://raw.githubusercontent.com/Mictronics/readsb-protobuf/"
    "dev/webapp/src/db/operators.json"
)
TYPES_DB_URL = (
    "https://raw.githubusercontent.com/Mictronics/readsb-protobuf/"
    "dev/webapp/src/db/types.json"
)

# Weight class mapping from ICAO WTC codes
WEIGHT_CLASS_MAP = {
    "L": "Light",
    "M": "Medium",
    "H": "Heavy",
    "J": "Super",
}

# Home Assistant integration: Zilloscope Flights

The aircraft flying around the home, read from several ADS-B sources: their number, the closest, the ten closest.
It is useful without a display; the Zilloscope displays will show it in their `flights` mode.

Forked on 2026-12-11 from [ADSB Nearby Aircraft](https://github.com/matthewgall/homeassistant-nearbyaircraft) by
Matthew Gall (v1.7.4, commit `2b0ef13`, MIT: `LICENSE` keeps his notice). Renamed `zilloscope_flights`, as every
Home Assistant integration of this repository is named `zilloscope_<name>`. What changed so far:

- the domain and the names; the User-Agent of the requests (`zilloscope-flights/<version>`, nothing about the
  installation);
- written for the latest release of Home Assistant (2026.12): the coordinator in the entry's runtime data, the entry
  reloaded when its options change, the tests on Home Assistant's own test package (`pytest-homeassistant`);
- one `device_tracker` per aircraft in the perimeter (`device_tracker.zilloscope_flights_<hex>`), **removed from the
  registry as soon as its aircraft leaves it**, and at setup for those left from before a restart;
- **the flights contract** for the Zilloscope displays: the `Display Feed` sensor carries in its `contract` attribute
  (kept out of the recorder) the text the displays' `flights` mode reads (`contract.py`; the format and what the
  displays compute from it: the core's `components/zilloscope_mode_flights/flights_contract.h`). Positions relative to
  the home, moved to the reading's time; the 16 closest aircraft; the **tracked aircraft** (the closest airborne,
  kept until another is clearly closer: by 1 km and by 20 %), looked for first within 60° of the **Window** option;
  checked against the repository's shared vectors (`tests/flights/vectors.txt`);
- the routes (origin and destination) looked up by default.
- **several sources at once** (`sources.py`): a local receiver read at every update, the online sources in turn
  within their limits (adsb.lol: 500 requests a day without a key), the next one when one fails, set aside after a
  failure or a 429 (Retry-After), their aircraft merged by ICAO address; the contract says `error` or `limit`;
- the online sources asked for the position **rounded to about 1 km**, the perimeter kept against the exact one; no
  position in the device's name nor in any attribute; the position itself an option (Home Assistant's home by
  default);
- a **Reading** switch, on by default and kept across restarts: off, no request at all, and the contract says `off`;
- the entities named under the device (`sensor.zilloscope_flights_display_feed`...), stable for the displays' YAML.

The user's page, in the documentation site: *The Zilloscope Flights integration* (`user/home-assistant/flights-integration`).

| Path | Content |
|---|---|
| `custom_components/zilloscope_flights/contract.py` | the flights contract, written and read as the displays read it (standard library only) |
| `custom_components/zilloscope_flights/sources.py` | the sources: their addresses and limits, which one at each update, the merging |
| `custom_components/zilloscope_flights/flights.py` | the coordinator's aircraft turned into a reading of the contract, the tracked aircraft |
| `custom_components/zilloscope_flights/` | **the integration as Home Assistant reads it**: the only folder that goes to Home Assistant (`config/custom_components/`) |
| `tests/` | its tests (pytest, `pytest-homeassistant`, the version of the Home Assistant they run on) |
| `requirements_test.txt` | the tests' packages, in a venv of their own; how to make it is in its header |
| `pyproject.toml` | pytest's settings |

## Tests

`tools/run_tests.py` runs them with the others. Alone, from this folder:

```bash
~/.cache/zilloscope/venv-ha-test/bin/python -m pytest -q
```

## Installation

Copy `custom_components/zilloscope_flights/` into Home Assistant's `config/custom_components/`, restart Home
Assistant, then add the integration: **Settings** → **Devices & services** → **Add integration** → "Zilloscope
Flights", and select a data source.

## Configuration

### Source: adsb.lol (default)

| Option | Description | Example |
|--------|-------------|---------|
| **Radius** | Maximum distance from your home location | `50` (miles or km based on HA settings) |
| **Update Interval** | How often to refresh data (seconds) | `10` |

No host, port, or API key required. The integration automatically queries the adsb.lol API using your Home Assistant home location coordinates. This is the fastest way to get started.

### Source: adsb.fi

| Option | Description | Example |
|--------|-------------|---------|
| **Radius** | Maximum distance from your home location | `50` (miles or km based on HA settings) |
| **Update Interval** | How often to refresh data (seconds) | `10` |

No host, port, or API key required. The integration uses the [adsb.fi Open Data API](https://opendata.adsb.fi/) and your Home Assistant home location coordinates.

> **Rate limits:** adsb.fi Open Data public endpoints are rate limited to **1 request per second**. The default update interval of 10 seconds keeps the integration well within this limit. Excessive invalid requests may result in a temporary IP address restriction.

### Source: airplanes.live

| Option | Description | Example |
|--------|-------------|---------|
| **Radius** | Maximum distance from your home location | `50` (miles or km based on HA settings) |
| **Update Interval** | How often to refresh data (seconds) | `10` |

No host, port, or API key required. The integration uses the [airplanes.live API](https://api.airplanes.live/) and your Home Assistant home location coordinates. Radius is sent to the API in nautical miles.

### Source: Local dump1090 / tar1090

| Option | Description | Example |
|--------|-------------|---------|
| **Host** | IP address or hostname of your ADSB feeder | `192.168.0.6` |
| **Protocol** | HTTP or HTTPS | `HTTP` |
| **Port** | Port number your feeder listens on | `80` |
| **Path** | Path to the `aircraft.json` endpoint | `/tar1090/data/aircraft.json` |
| **Radius** | Maximum distance from your home location | `50` (miles or km based on HA settings) |
| **Update Interval** | How often to refresh data (seconds) | `10` |
| **Verify SSL** | Enable/disable SSL certificate verification | `true` |

### Source: ADS-B Exchange

| Option | Description | Example |
|--------|-------------|---------|
| **API Key** | Your ADS-B Exchange API key | `your-api-key-here` |
| **Radius** | Maximum distance from your home location | `50` (miles or km based on HA settings) |
| **Update Interval** | How often to refresh data (seconds) | `10` |

Requires an API key from ADS-B Exchange. Obtain one from their [Developer Hub](https://www.adsbexchange.com/api/).

### Common Local Configurations

| Feeder | Host | Protocol | Port | Path |
|--------|------|----------|------|------|
| tar1090 (default) | `192.168.0.6` | HTTP | `80` | `/data/aircraft.json` |
| tar1090 (subpath) | `192.168.0.6` | HTTP | `80` | `/tar1090/data/aircraft.json` |
| dump1090 | `192.168.0.6` | HTTP | `8080` | `/data/aircraft.json` |
| Readsb | `adsb.example.com` | HTTPS | `443` | `/data/aircraft.json` |

## Sensors

The integration creates the following sensors:

- **Closest Aircraft**: The nearest aircraft to your home location, with detailed attributes
- **Aircraft in Range**: Total number of aircraft within the configured radius
- **Nearest Aircraft**: List of up to 10 nearest aircraft with full details in attributes
- **Display Feed**: the number of aircraft given to the Zilloscope displays; its `contract` attribute, the flights
  contract's text (out of the recorder). It stays available while the source fails: the contract then says `error`,
  with the last aircraft and their measurement's time.

The options common to every source also have **Window** (`facing`): the direction (north, north-east...) in which the
tracked aircraft is looked for first, for a display that faces a window; *All around* by default.

## Aircraft JSON Format

### Local Source (dump1090 / tar1090)

The integration expects data in the standard dump1090/tar1090 `aircraft.json` format:

```json
{
  "now": 1779134579.1,
  "messages": 3911783,
  "aircraft": [
    {
      "hex": "440005",
      "flight": "EJU92XV",
      "alt_baro": 11050,
      "gs": 320.7,
      "track": 108.5,
      "lat": 50.794510,
      "lon": -1.161878,
      "rssi": -23.1
    }
  ]
}
```

### adsb.lol / adsb.fi / airplanes.live / ADS-B Exchange

These online APIs return pre-filtered aircraft data with distance and direction already calculated from your home location.

## Requirements

- Home Assistant 2026.12 or newer
- For **local**: a dump1090, tar1090, or readsb instance accessible from your Home Assistant server
- For **adsb.lol**: no additional requirements (free, public API)
- For **adsb.fi**: no additional requirements (free, public API; respect the 1 req/s rate limit)
- For **airplanes.live**: no additional requirements (free, public API)
- For **ADS-B Exchange**: an active API key from ADS-B Exchange

## Troubleshooting

- **Connection refused** (local): Verify the host and port, and ensure the ADSB feeder is running and accessible
- **Timeout**: Check network connectivity between Home Assistant and the data source
- **SSL errors** (local): If using HTTPS with a self-signed certificate, disable SSL verification
- **No aircraft** (local): Verify the path to `aircraft.json` is correct and the URL returns valid JSON with an `aircraft` array
- **No aircraft in range**: Increase the radius or verify your Home Assistant home location is set correctly
- **Invalid API key** (ADS-B Exchange): Verify your key is correct and your subscription is active

---
name: integration-deploy
description: Deploy the repository's Home Assistant integrations (integrations/zilloscope-<name>/, the first zilloscope-flights) to the user's Home Assistant — copy of the changed files into custom_components/, restart of Home Assistant with the user's agreement, first configuration, check of the entries, entities and the flights contract. Load it before copying an integration to Home Assistant, after a change of integrations/, or when an integration's entities are missing or unavailable.
---
<!-- Produced by /setup on {{date}} from .claude/setup/templates/integration-deploy/: run /setup again rather than editing this file. -->

# Deploy an integration

The repository's Home Assistant integrations are named `zilloscope-<name>` (domain `zilloscope_<name>`); the
folder Home Assistant reads is `integrations/<name>/custom_components/<domain>/`, and it goes to
`/config/custom_components/<domain>/`. The first one, **zilloscope-flights**, gives the aircraft around the home
and the flights mode's input (`sensor.zilloscope_flights_display_feed`, its `contract` attribute). The user's page:
Home Assistant: The Zilloscope Flights integration (`user/home-assistant/flights-integration`).

The user's Home Assistant: {{ha.url}} ({{ha.kind.label}}).

## 1. Test, then copy

```bash
cd {{paths.root}}
{{python}} tools/run_tests.py                              # the integrations' tests among the others
{{python}} tools/deploy_integration.py --dry-run           # compares with Home Assistant (SHA-256), copies nothing
{{python}} tools/deploy_integration.py                     # every integration; or one: zilloscope-flights
```

Only the files whose content differs are copied, never `__pycache__`. A file on Home Assistant that the repository
no longer has is listed (`on Home Assistant only`), not removed: remove it only if the user agrees.

<!-- if ha.copy == "smb" -->
Copy method `smb` (`ZS_HA_COPY` in `.env`): the Samba share `config` (`ZS_HA_SAMBA`), with the user and password of
`ZS_HA_SMB_USER` and `ZS_HA_SMB_PASSWORD`.
<!-- elif ha.copy == "unc" -->
Copy method `unc` (`ZS_HA_COPY` in `.env`): the Samba share `config` by its UNC path (`ZS_HA_SAMBA`), with the
credentials Windows keeps.
<!-- elif ha.copy == "ssh" -->
Copy method `ssh` (`ZS_HA_COPY` in `.env`): the SSH add-on (`ZS_HA_SSH`), with the user's key.
<!-- elif ha.copy == "mount" -->
Copy method `mount` (`ZS_HA_COPY` in `.env`): the folder `config/` of `ZS_HA_MOUNT`, mounted by the system.
<!-- else -->
Copy method `manual` (`ZS_HA_COPY` in `.env`): the script copies nothing and says which folder goes where. Give that
to the user, who copies the folder into `/config/custom_components/` as the documentation says, and wait until they
say it is done.
<!-- end -->

## 2. Restart Home Assistant

Home Assistant loads an integration's code when it starts. **A restart cuts every automation and dashboard for a
minute or two: ask the user first, every time.**
<!-- if ha.token -->

```bash
{{python}} tools/ha_api.py restart       # restarts, then waits until the API answers again
```
<!-- else -->
Without a token: the user restarts it (Settings, System, the power menu at the top right, Restart Home Assistant), or
the Home Assistant MCP server of this session when there is one (`homeassistant.restart`). Wait until it answers.
<!-- end -->

## 3. First configuration (once)

The user adds it: Settings, Devices & services, Add integration, **Zilloscope Flights**; the main source (adsb.lol
by default), then the radius, the interval, the additional sources, the window. Never type their home's position
into a file, a log or a message: the integration takes Home Assistant's by itself. Later changes: the integration's
**Configure**; it reloads by itself, no restart.

## 4. Check
<!-- if ha.token -->

```bash
{{python}} tools/ha_api.py integration zilloscope_flights
```

Expected: `entry …: loaded`, the entities `sensor.zilloscope_flights_*`, `binary_sensor…`, `switch.zilloscope_flights_reading`
`on`, `device_tracker.zilloscope_flights_<hex>` for the aircraft in the perimeter, and the display feed's contract:
`v1;<time>;<radius>;ok;;<tracked>` with its size and its aircraft. Run it again a minute later: the time moves on.
<!-- else -->
Ask the user to open Settings, Devices & services, Zilloscope Flights: the entry loaded, the device "Zilloscope
Flights" and its entities; in Developer tools, States, `sensor.zilloscope_flights_display_feed`: its `contract`
attribute starts with `v1;`.
<!-- end -->

Changes visible in Home Assistant (copies, restart, the configuration):
<!-- if ha.changes == "tasks" -->
only within a task the user asked for (deploying an integration), the restart always after their agreement.
<!-- else -->
only when they asked for that change explicitly, the restart always after their agreement.
<!-- end -->

## Pitfalls

- **Entry `setup_error` or `setup_retry`**: Home Assistant's log (Settings, System, Logs, filter `zilloscope`); a
  Python error after an update of Home Assistant: the integration is written for its latest release, its tests run
  on `pytest-homeassistant` of that version (`integrations/<name>/requirements_test.txt`).
- **The contract says `error`**: every source failed at the last update; `limit`: every source refuses (429) until
  the time given; `off`: the Reading switch is off. The `sources` attribute of
  `sensor.zilloscope_flights_aircraft_in_range` gives each source's state.
- **The entities have other names** (`sensor.closest_aircraft`): an entry made by an older version; remove the entry
  and add it again (the displays' YAML expects `sensor.zilloscope_flights_display_feed`).
<!-- if ha.copy != "manual" -->
- A copy that fails (connection refused, share or folder not found): Home Assistant, or the way to it
  (`ZS_HA_COPY`), does not answer; `{{python}} tools/doctor.py` checks it.
<!-- end -->
- Never touch the other folders of `/config/custom_components/`, never read `secrets.yaml`.

#!/usr/bin/env python3
"""Home Assistant's API, with the long-lived token of ZS_HA_TOKEN (see zstool.ha_api).

    tools/ha_api.py card-resource [--bump]         the card's dashboard resource; --bump raises its ?v=
    tools/ha_api.py addon info                     version, state, displays of the Zilloscope Cast add-on
    tools/ha_api.py addon logs [lines]             the end of its log (default 15 lines)
    tools/ha_api.py addon options [--write FILE]   its options, as JSON; --write replaces them all with FILE's
    tools/ha_api.py addon restart | rebuild        restarts it; rebuilds its image (same version)
    tools/ha_api.py addon update                   asks the Supervisor to reload, then installs the new version
    tools/ha_api.py restart                        restarts Home Assistant, then waits until its API answers again
    tools/ha_api.py integration DOMAIN             an integration's entries, its entities and their states (a
                                                   `contract` attribute: its header, its size, its aircraft)

Reading changes nothing. --bump, --write, restart, rebuild and update change Home Assistant, visibly: only when the
user asked for it; restarting Home Assistant only with their agreement."""
import json
import sys
import time
from pathlib import Path

import zstool
from zstool import ha_api

USAGE = __doc__.split("\n\n")[1]


def card_resource(argv) -> None:
    if argv not in ([], ["--bump"]):
        raise SystemExit(USAGE)
    with ha_api.Session() as session:
        if argv:
            print(f"card resource: {ha_api.bump_card_resource(session)} (reload the dashboards' tabs)")
            return
        resource = ha_api.card_resource(session)
        print(f"card resource: {resource['url']}" if resource else f"no dashboard resource {ha_api.CARD_RESOURCE}")


def addon(argv) -> None:
    command, rest = (argv[0], argv[1:]) if argv else ("", [])
    slug = ha_api.ADDON
    if command == "logs":
        if rest and not rest[0].isdigit():
            raise SystemExit(f"addon logs {rest[0]}: a number of lines")
        for line in ha_api.addon_logs(int(rest[0]) if rest else 15):
            print(line)
        return
    if command == "update":
        update()
        return
    with ha_api.Session(timeout=600) as session:
        if command == "info" and not rest:
            info = session.supervisor(f"/addons/{slug}/info")
            displays = ", ".join(display.get("name", "?") for display in info.get("options", {}).get("displays", []))
            print(f"{info['name']} {info['version']} (latest {info.get('version_latest')}): {info['state']}; "
                  f"displays: {displays or 'none'}")
        elif command == "options" and not rest:
            print(json.dumps(session.supervisor(f"/addons/{slug}/info")["options"], indent=2, ensure_ascii=False))
        elif command == "options" and len(rest) == 2 and rest[0] == "--write":
            options = json.loads(Path(rest[1]).read_text(encoding="utf-8"))
            session.supervisor(f"/addons/{slug}/options", "post", {"options": options})
            print("options written: restart the add-on for them to apply (tools/ha_api.py addon restart)")
        elif command == "restart" and not rest:
            session.supervisor(f"/addons/{slug}/restart", "post", timeout=120)
            print("restarted")
        elif command == "rebuild" and not rest:
            session.supervisor(f"/addons/{slug}/rebuild", "post", timeout=600)
            print("rebuilt")
        else:
            raise SystemExit(USAGE)


def update() -> None:
    entity = ha_api.update_entity()
    if entity is None:
        raise SystemExit("no update entity for zilloscope_cast: is the add-on installed?")
    ha_api.rest("/api/services/homeassistant/update_entity", "POST", {"entity_id": entity})
    for _ in range(30):
        attributes = json.loads(ha_api.rest(f"/api/states/{entity}"))["attributes"]
        installed, latest = attributes.get("installed_version"), attributes.get("latest_version")
        if installed != latest:
            break
        time.sleep(1)
    else:
        print(f"{entity}: {installed}, nothing newer (raise the version in config.yaml: tools/build_addon.py --bump)")
        return
    print(f"{entity}: {installed} -> {latest}, installing")
    ha_api.rest("/api/services/update/install", "POST", {"entity_id": entity, "backup": False}, timeout=600)
    print(f"{entity}: installed {json.loads(ha_api.rest(f'/api/states/{entity}'))['attributes'].get('installed_version')}")


def restart(argv) -> None:
    if argv:
        raise SystemExit(USAGE)
    started = time.time()
    try:
        ha_api.rest("/api/services/homeassistant/restart", "POST", {}, timeout=30)
    except OSError:
        pass  # Home Assistant may close the connection as it stops
    print("restarting Home Assistant", flush=True)
    time.sleep(10)
    while time.time() - started < 600:
        try:
            if b"API running" in ha_api.rest("/api/", timeout=5):
                print(f"Home Assistant answers again after {time.time() - started:.0f} s")
                return
        except OSError:
            pass
        time.sleep(5)
    raise SystemExit("Home Assistant does not answer 10 minutes after its restart")


def integration(argv) -> None:
    if len(argv) != 1:
        raise SystemExit(USAGE)
    domain = argv[0]
    with ha_api.Session() as session:
        entries = session.call({"type": "config_entries/get", "domain": domain})
        if not entries:
            print(f"{domain}: no entry (installed? Settings -> Devices & services -> Add integration)")
        for entry in entries:
            reason = f" ({entry['reason']})" if entry.get("reason") else ""
            print(f"entry {entry['title']}: {entry['state']}{reason}")
        registry = session.call({"type": "config/entity_registry/list"})
        ids = sorted(e["entity_id"] for e in registry if e.get("platform") == domain)
        states = {s["entity_id"]: s for s in session.call({"type": "get_states"})}
    for entity_id in ids:
        state = states.get(entity_id)
        if state is None:
            print(f"  {entity_id}: no state")
            continue
        print(f"  {entity_id}: {state['state']}")
        contract = state["attributes"].get("contract")
        if isinstance(contract, str):
            lines = contract.split("\n")
            print(f"    contract: {lines[0]} ({len(contract.encode())} bytes, {len(lines) - 1} aircraft)")


def main(argv) -> None:
    zstool.start(sys.argv, host=True)
    if argv[:1] == ["card-resource"]:
        card_resource(argv[1:])
    elif argv[:1] == ["addon"]:
        addon(argv[1:])
    elif argv[:1] == ["restart"]:
        restart(argv[1:])
    elif argv[:1] == ["integration"]:
        integration(argv[1:])
    else:
        raise SystemExit(USAGE)


if __name__ == "__main__":
    main(sys.argv[1:])

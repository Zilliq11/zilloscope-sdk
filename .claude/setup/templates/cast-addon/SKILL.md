---
name: cast-addon
description: Rebuild the zilloscope core's E1.31 relay and DLNA cast service (addon/relay, addon/cast) and redeploy the Home Assistant add-on "Zilloscope Cast" (several displays) to the user's Home Assistant — static musl Rust binaries built here, copy to the share addons, version raised then the update installed, a display added to its options, checks. Load it before updating, rebuilding, reinstalling, setting or troubleshooting the add-on, or after a change of addon/ to try on Home Assistant.
---
<!-- Produced by /setup on {{date}} from .claude/setup/templates/cast-addon/: run /setup again rather than editing this file. -->

# Redeploy the Zilloscope Cast add-on

The add-on (`addon/zilloscope_cast/`, slug `local_zilloscope_cast`) runs two binaries in a container: the relay
`zilloscope-relay` and the service `zilloscope-cast`, for **every display** of its list `displays`. The binaries are
**built here**<!-- if docker --> (in the repository's Docker image)<!-- end -->, never on Home Assistant; the
Supervisor only stacks the Alpine image, its ffmpeg and the binaries. Options and network:
`addon/zilloscope_cast/DOCS.md`; folders: `addon/README.md`.

The user's Home Assistant: {{ha.url}} ({{ha.kind.label}}; `ZS_HA_HOST` in `.env`, keys described in
`.env.example`). The add-on goes to `/addons/zilloscope_cast/`.
<!-- if ha.token -->
Its state, version and displays: `{{python}} tools/ha_api.py addon info`.
<!-- end -->
<!-- if mcp.home_assistant -->
Its update entity, `update.zilloscope_cast_…` (its name follows Home Assistant's language), written `<update>` below:
found by `homeassistant__render_template` (MCP `{{mcp.home_assistant.server}}`):
`{{ states.update | selectattr('entity_id', 'search', 'zilloscope_cast') | map(attribute='entity_id') | list }}`.
<!-- end -->

The displays it serves, their universes and targets: its options (section 5) or the relay's `/status` (section 4).
Standard ports: E1.31 5568, cards 8771, DLNA players from 8772 on, in the order of `displays`.

## 1. Build, raising the version

```bash
cd {{paths.root}}
{{python}} tools/build_addon.py --bump           # tests + clippy -D warnings, version +1 (0.1.0 -> 0.1.1), static musl, the add-on gathered in build/addon/zilloscope_cast/
{{python}} tools/build_addon.py --quick --bump   # without tests or clippy (repeated tries)
```

**Always `--bump` for a deployment**: Home Assistant reinstalls only an add-on whose version changes, and reads
`config.yaml` again (default options, schema, ports) only then. For a new option, raise the minor by hand in
`config.yaml` (`0.1.4` -> `0.2.0`). The programs are built for the processor of Home Assistant only, `ZS_HA_ARCH`
(`amd64`, or `aarch64` for a Raspberry Pi or a Home Assistant Green), in `bin/<arch>/`; the add-on's Dockerfile takes
the ones of its machine. The musl target is installed<!-- if docker --> in the image<!-- end --><!-- if not docker --> by
`build_addon.py` the first time (`rustup target add`)<!-- end -->; the Rust version is `addon/rust-toolchain.toml`'s.

## 2. Copy to Home Assistant

```bash
{{python}} tools/deploy_addon.py                 # checks that everything is there, copies the files that changed (binaries first, config.yaml last), lists the folder
```

<!-- if ha.copy == "smb" -->
Copy method `smb` (`ZS_HA_COPY`): the Samba share `addons` (`ZS_HA_SAMBA`), with `ZS_HA_SMB_USER` and
`ZS_HA_SMB_PASSWORD`.
<!-- elif ha.copy == "unc" -->
Copy method `unc` (`ZS_HA_COPY`): the Samba share `addons` by its UNC path (`ZS_HA_SAMBA`), with the credentials
Windows keeps.
<!-- elif ha.copy == "ssh" -->
Copy method `ssh` (`ZS_HA_COPY`): the SSH add-on (`ZS_HA_SSH`), with the user's key.
<!-- elif ha.copy == "mount" -->
Copy method `mount` (`ZS_HA_COPY`): the folder `addons/` next to `config/` in `ZS_HA_MOUNT`.
<!-- else -->
Copy method `manual` (`ZS_HA_COPY`): the script copies nothing and lists which files go where. Give that list to the
user, who copies `build/addon/zilloscope_cast/` (gathered by `tools/build_addon.py`, with the binaries in `bin/`;
`addon/zilloscope_cast/` has none) into the share `addons` as the documentation says (Home Assistant: The
Cast add-on, `user/home-assistant/cast-addon`), and wait until they say it is done.
<!-- end -->

Never touch the other folders of the share (the user's).
<!-- if ha.copy != "manual" -->
A copy that fails (connection refused, share not found): Home Assistant, or the way to it, does not answer;
`{{python}} tools/doctor.py` checks it.
<!-- end -->

## 3. Install the update

<!-- if ha.token -->
```bash
{{python}} tools/ha_api.py addon update          # asks the Supervisor to reload the add-ons, then installs the new version
```

The image is rebuilt in a few seconds, the add-on restarts.
<!-- if mcp.home_assistant -->

Or through the MCP of Home Assistant:
<!-- end -->
<!-- end -->
<!-- if mcp.home_assistant -->

1. `homeassistant.update_entity`, target `<update>` (the Supervisor reads the add-ons again).
   Read until the new version shows, 30 s at most, with `homeassistant__render_template`:
   `{{ state_attr('<update>','installed_version') }} -> {{ state_attr('<update>','latest_version') }}`
2. `update.install`, same target, `data: {"backup": false}`. The image is rebuilt in a few seconds, the add-on
   restarts.
<!-- end -->
<!-- if not ha.token and not mcp.home_assistant -->
Without a token or the MCP of Home Assistant, the user does it: in Home Assistant, Settings, Add-ons, Add-on store,
menu ⋮, "Check for updates", then the add-on's "Update" (the documentation: Home Assistant: The Cast add-on,
`user/home-assistant/cast-addon`; the first time, "Install"). Ask them, and wait until they say it is done.
<!-- end -->

Do not count on the Supervisor's own update (every 16 h, a day's wait, a backup each time). Updating the add-on is
visible in Home Assistant:
<!-- if ha.changes == "tasks" -->
only within a task the user asked for (deploying the add-on).
<!-- else -->
only when the user asked for it explicitly.
<!-- end -->

## 4. Check

<!-- if mcp.home_assistant -->
- **Supervisor**: `hassio__get_logs`, source `supervisor`, `contains: "zilloscope"`. Expected: `Build … done`,
  `App 'local_zilloscope_cast' successfully updated`, `Starting Docker app … with version …`. Look also for
  `contains: "zilloscope_cast/"`: an unreadable YAML (translations included) is only a warning there.
<!-- end -->
- **Relay** (no token): `/status` lists every display, its universe range and its sources.
<!-- if windows -->
  ```bash
  {{python}} -c "import urllib.request as u; print(u.urlopen('http://{{ha.host}}:8771/status', timeout=3).read()[:400].decode())"
  {{python}} -c "import urllib.request as u, re; print(re.findall('<(?:friendlyName|UDN)>[^<]*', u.urlopen('http://{{ha.host}}:8772/description.xml', timeout=3).read().decode()))"
  ```
<!-- else -->
  ```bash
  curl -s --max-time 3 http://{{ha.host}}:8771/status | head -c 400
  curl -s --max-time 3 http://{{ha.host}}:8772/description.xml | grep -o '<friendlyName>[^<]*</friendlyName>\|<UDN>[^<]*</UDN>'
  ```
<!-- end -->
  One DLNA player per display: 8772 for the first of the list, 8773 for the next… Each one's UDN stays the same
  from one version to the next: nothing to redo in Home Assistant.
- **The add-on's log**: two displays whose universe ranges overlap, or of the same name: the add-on refuses to
  start and says so there.
<!-- if ha.token -->
  - `{{python}} tools/ha_api.py addon logs [lines]`;
<!-- end -->
<!-- if mcp.home_assistant -->
  - source `app:local_zilloscope_cast` of `hassio__get_logs`, if the MCP offers it (its list is fixed when the MCP
    connects);
<!-- end -->
<!-- if mcp.browser -->
  - through the browser (section 6);
<!-- end -->
<!-- if not ha.token and not mcp.home_assistant and not mcp.browser -->
  - the user reads it (the add-on's page, tab "Log").
<!-- end -->
<!-- if mcp.home_assistant -->
- **Player**: `media_player.<display>` (e.g. `media_player.zillominee`) at `idle`. Try: `media_player.play_media` on
  it; the display it targets switches to mode `stream`, `/status` shows the cast source at its priority (150).
<!-- else -->
- **Player**: `media_player.<display>` (e.g. `media_player.zillominee`) at `idle` in Home Assistant; casting a media
  to it switches the display to mode `stream`, and `/status` shows the cast source at its priority (150).
<!-- end -->
- **Card**: `relay: ws://{{ha.host}}:8771/ws/<name in lower case>`; it shows the relayed frames during a stream,
  and the paint mode's drawing, which the relay fetches from the device's web page while a card shows that mode
  (`/status`: `paint.watchers`, `paint.live`).

## 5. Add or set a display

The options live in Home Assistant, not in `config.yaml` (which only gives the values of the first start). Read then
write **all** the options at once, then restart the add-on:

<!-- if ha.token -->
```bash
{{python}} tools/ha_api.py addon options > options.json     # its options, as JSON; edit displays in it
{{python}} tools/ha_api.py addon options --write options.json
{{python}} tools/ha_api.py addon restart
```

A display: `{"name": "Megazillo", "target": "megazillo.local:5568", "width": 192, "height": 64, "universe": 1}`.
Remove `options.json` afterwards.
<!-- end -->
<!-- if mcp.browser -->
<!-- if ha.token -->

Or through the browser (section 6):
<!-- else -->
Through the browser (section 6):
<!-- end -->

```js
const info = await api(`/addons/${slug}/info`);
const displays = [...info.options.displays,
  {name: 'Megazillo', target: 'megazillo.local:5568', width: 192, height: 64, universe: 1}];
await api(`/addons/${slug}/options`, 'post', {options: {...info.options, displays}});
await api(`/addons/${slug}/restart`, 'post');
```
<!-- end -->
<!-- if not ha.token and not mcp.browser -->
The user does it, in the add-on's page, tab "Configuration" (the documentation: Home Assistant: The Cast add-on,
`user/home-assistant/cast-addon`), then restarts it. Give them the entry to add, e.g.
`{name: Megazillo, target: "megazillo.local:5568", width: 192, height: 64, universe: 1}`.
<!-- end -->

The entries of the projects, from their own files (size, `e131_universe`, the simulators' ports, the gallery):
`python3 tools/addon_options.py [project...]` (JSON, a device and a simulator entry each, free universe ranges);
`python3 tools/addon_options.py check` compares the add-on's options with them (needs `ZS_HA_TOKEN`), to run after
any change of a display's YAML or of the add-on's options. An unknown key in an entry: the relay refuses to start.

Input universe range: `ceil(width × height / 170)` universes from `universe`, without overlap (35 × 25: 6
universes). A new display without a DLNA player in Home Assistant: add it through the DLNA integration (it is
offered in the list); for it to take an entity name already taken, first remove the old DLNA entry. A `.local` target
that does not resolve delays the relay's start by a few seconds (harmless). `device_universe` = the `e131_universe`
of the device's YAML. An empty `target`: the relay sends nothing on (a display not in service yet). `web`: the
device's web page (`host[:port]`, default the target's host, port 80; for a simulator, its `web_port`), where the
relay fetches the paint mode's drawing. `gallery: true`: the add-on keeps images for the device's page
(`/gallery/<name>`, in the add-on's data), given to the device by `zilloscope_web: gallery:`. Changing the
options is visible in Home Assistant: only at the user's request.
<!-- if mcp.browser -->

## 6. Through the browser, only if needed

Log, options, rebuild without changing the version. The driven browser (MCP `{{mcp.browser.server}}`), open
`{{ha.url}}/config/app/local_zilloscope_cast/info`, then in that tab (`evaluate_script`):

```js
async () => {
  const hass = document.querySelector('home-assistant').hass;
  const api = (endpoint, method = 'get', data, timeout) =>
    hass.callWS({type: 'supervisor/api', endpoint, method, ...(data ? {data} : {}), ...(timeout ? {timeout} : {})});
  const slug = 'local_zilloscope_cast';
  // await api(`/addons/${slug}/rebuild`, 'post', null, 600);                  // same version
  const logs = await fetch(`/api/hassio/addons/${slug}/logs`, {
    headers: {Authorization: `Bearer ${hass.auth.data.access_token}`},
  }).then(r => r.text());
  return logs.trim().split('\n').slice(-15);
}
```

Go back to the simulator's tab afterwards if a demonstration is going on.
<!-- end -->

## Pitfalls

<!-- if docker -->
- **No DLNA renderer started on the PC at the same time** (`build/rust/.../zilloscope-cast`, a Linux program: run by
  hand, it runs in a container of the image): two players of the same name on the network. `docker ps` shows it;
  stop it with `docker stop <container>`.
<!-- else -->
- **No DLNA renderer started on the PC at the same time** (`build/rust/.../zilloscope-cast`): two players of the
  same name on the network. `pgrep -x zilloscope-cast`; stop it with `pkill -x` (never `pkill -f`).
<!-- end -->
- **No restart of Home Assistant** without the user's agreement; an update of the add-on does not need one.
- **The translations' YAML**: values in quotes; an unquoted value with ": " in it (French typography) breaks the
  file.
<!-- if ha.token or mcp.home_assistant -->
- **Restart without changing anything**:
<!-- if ha.token -->
  `{{python}} tools/ha_api.py addon restart` (rebuild the image at the same version: `addon rebuild`);
<!-- end -->
<!-- if mcp.home_assistant -->
  `hassio.app_restart` through the MCP, `data: {"app": "local_zilloscope_cast"}`.
<!-- end -->
<!-- end -->
- **Never read `secrets.yaml`.**<!-- if mcp.browser --> The Home Assistant page's token serves only in the tab, never
  in a shell or a file.<!-- end --><!-- if ha.token --> The token of `.env` is never shown.<!-- end -->

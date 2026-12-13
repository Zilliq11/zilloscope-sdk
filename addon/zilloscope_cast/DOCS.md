# Zilloscope Cast

Add-on of the Zilloscope displays (Megazillo, Zillominee…) for Home Assistant, for **several displays at once**. It
brings together two programs, which read the same options:

- **the E1.31 relay**: it receives the sACN senders (the casting service, xLights, pixel-cast…) on a single port,
  sorts the packets by display from their universe, picks for each display the source shown by priority, forwards
  it to the display and serves its frames to the dashboard cards;
- **the casting service**: one DLNA media player per display, which Home Assistant discovers by itself (the "DLNA
  Digital Media Renderer" integration); "Play on Zillominee" from the media browser, `media_player.play_media` or a
  phone app, for a video, a picture, a GIF, a camera stream or the cover of a song. ffmpeg brings the media down to
  the display's size and sends it over E1.31 to the relay.

A display switches to stream mode by itself when a source sends, and goes back to its previous mode at the end.

It runs on Home Assistant OS or Supervised, on an **amd64** processor (a PC, a virtual machine) or an **aarch64** one
(Raspberry Pi 4 or 5, Home Assistant Green or Yellow), not on a 32-bit system. The aarch64 version is built and its
programs started on ARM machines, but it is **not tested yet on a real Raspberry Pi or Home Assistant Green**.

## Displays

One entry per display in `displays`:

```yaml
displays:
  - name: Megazillo          # name of the DLNA player; card: relay: ws://<ha>:8771/ws/megazillo
    target: megazillo.local  # the display (host or host:port); several, separated by commas
    width: 192
    height: 64
    universe: 1              # universes 1 to 73 on the relay's input
  - name: Zillominee
    target: zillominee.local
    width: 35
    height: 25
    universe: 101            # universes 101 to 106 on the relay's input
    device_universe: 1       # the device listens from universe 1
    fit: fill                # and its own casting settings
```

| Option of a display | Default | Role |
|---|---|---|
| `name` | — | name of the player in Home Assistant and the apps; in lower case, the path of its WebSocket (`/ws/<name>`) |
| `target` | none | where the relay forwards the source shown (`host[:port]`, port 5568 by default; an IPv6 address within `[ ]` before a port) |
| `width`, `height` | — | size of the display in pixels |
| `universe` | — | first universe **on the relay's input**; each display has its own range (170 pixels per universe), without overlap |
| `device_universe` | `universe` | first universe of the forwarded packets: the device's `e131_universe` |
| `web` | `target`'s host, port 80 | the device's web page (`host[:port]`, not a URL: no `http://`, `zilloscope_web`): while a card shows the paint mode, the relay fetches the drawing there and shows it in the card; while a card shows a live effect (one that draws what the display senses, Megazillo's `marbles`), it passes on the effect's state and the values sensed at each step, from which the card draws the display's pixels |
| `gallery` | no | keep images for the device's web page: its paint tab saves and shows them, from any browser (`http://<ha>:8771/gallery/<name>`, given to the device by `zilloscope_web: gallery:`); kept in the add-on's data, so in Home Assistant's backups |
| `cast` | yes | a DLNA player for this display |
| `priority`, `fps`, `fit` | those below | casting settings of this display |

Two ranges of universes that overlap, or two displays with the same name: the add-on refuses to start and says so in
its log.

## Shared options

| Option | Default | Role |
|---|---|---|
| `listen_port` | 5568 | relay: UDP input port of the senders (the standard E1.31 port) |
| `multicast` | no | relay: also join the multicast groups of the universes |
| `ws_port` | 8771 | relay: WebSocket of the cards (`/ws/<name>`) and `GET /status` |
| `max_fps` | 30 | relay: frames per second to the cards |
| `allowed_sources` | empty | addresses or CIDR blocks of the machines that may send E1.31 and change things over HTTP; empty, the whole network (see Security) |
| `host_names` | empty | other names of Home Assistant's machine used to reach the add-on (`ha.lan`): its addresses, `localhost` and the `.local` names are always known (see Security) |
| `cast` | yes | run the DLNA players; off, the add-on is only the relay |
| `priority` | 150 | sACN priority of the casting (the standard's default: 100) |
| `fps` | 30 | frames per second of the casting |
| `fit` | `fit` | framing: `fit` (black bars), `fill` (cropped), `stretch` (distorted) |
| `http_port` | 8772 | TCP port of the first DLNA player; the next ones take 8773, 8774… in the order of the list |

## Network

Host network: UDP `listen_port` (E1.31), TCP `ws_port` (cards), TCP `http_port` and the next ones, UDP 1900 (DLNA).
Each player announces itself at start, then every 10 minutes.
A player's port may not be `ws_port` nor `listen_port`, and a display's universes must end by 63999 (E1.31's last):
the add-on refuses to start otherwise, and says why in its log. The ports are 1024 or above: the programs run
without root.

## Security

The add-on trusts the local network, as E1.31 and DLNA do: none of its ports asks for a password. Without
`allowed_sources`, any machine of the network can:

- send E1.31 to `listen_port`: at a priority above the casting's (150), it takes a display; with the CID of the
  source shown (in `/status`), it can end its stream;
- read `/status` (sources, their addresses and CIDs, targets) and follow a display's frames on `ws_port` (`/ws`);
- cast a web media to a DLNA player (`http_port` and the next ones), and pause or stop it;
- read the galleries, and change them without a browser.

`allowed_sources` narrows this to the machines it lists (addresses or CIDR blocks, such as `192.168.1.0/24`): the
others' E1.31 packets are dropped (counted in `/status` as `refused`, logged at most once a minute), and their HTTP
requests that change something (galleries, DLNA commands and subscriptions) are refused (403); they can still read.
Home Assistant's own machine is always allowed: the casting service sends to the relay there, and Home Assistant
sends its DLNA commands from it.

A web page of another site, open in a browser of the network, cannot follow the frames (`/ws`: a page of this
machine, under any of its names or its address, or of a display, may), read `/status`, change a gallery or play a
file of the add-on. Nor can it send DLNA commands or subscribe to the players' events: a request that carries the
`Origin` header a browser adds is refused (403), and a command without the `SOAPACTION` header UPnP requires is
refused too (a page cannot send it without asking the server first, which it does not answer). And a site cannot
make its own name point at Home Assistant's machine to pass for it (DNS rebinding): the add-on answers only for its
addresses, `localhost`, the names in `.local` and those of `host_names` (421 for another, said in the log); a card or
a page that reaches it by another name needs that name in `host_names`. Keep the add-on on a network you trust; leave `cast` off if you do not use the DLNA players.

Inside its container, root serves only at start (the options, readable by root alone): the relay then runs as
`zs-relay`, the casting service and its ffmpeg as `zs-cast`, and none of them can write in `/data` but the relay in
its gallery. The profile in `apparmor.txt` confines them further, ffmpeg and ffprobe most (no `/data` at all).

## Restarts

A program that stops by itself (the relay, the casting service, or one display's player) is started again, alone:
the others go on. After 5 stops of the relay or of the casting service in 10 minutes, the add-on stops. Turn on
**Watchdog** in the add-on's page to have Home Assistant start it again then, and whenever the relay's `/status`
stops answering (it checks port 8771: keep `ws_port` at 8771 with the watchdog on).

## Build

The binaries are built on the PC (`tools/build_addon.py --bump`, Rust, static musl, version +1) and gathered with the
add-on's files in `build/addon/zilloscope_cast/`, copied into Home Assistant's `/addons/` folder
(`tools/deploy_addon.py`); the image adds ffmpeg (Alpine 3.22, pinned by its digest; ffmpeg is the branch's at the
build). The log says the add-on's version (the relay's first lines; the DLNA players announce it too) and the
image's ffmpeg, at each start. The accounts the programs run as: see Security.

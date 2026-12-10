/* The card's link to the relay of the add-on (option `relay:`): a WebSocket that brings the frames of a stream (E1.31:
   no mirror can compute them) and, while the card shows the paint mode on screen, the device's drawing. The relay
   says `{"t":"relay","name","width","height","active"}` at the connection and at each start or end of a stream,
   `{"t":"paint","live","problem"}` when it has the drawing or no longer has it (and why); the card says
   `{"t":"watch","paint"}` when it starts or stops showing the paint mode, `{"t":"watch","live"}` a live effect (one
   that draws what the display senses: its mirror follows it from the device's live feature, which the relay passes
   on). The card asks for typed frames (`{"t":"frames","tagged":true}`): each comes after a byte, 0 for the stream, 1
   for the drawing, 2 for a message of the live feature (components/zilloscope_web/live_feature.h); a relay older than
   that sends the frames alone, told apart by what the card watches, and nothing of the live feature. Tested with a
   fake WebSocket (relay.test.ts). */

export interface RelayHello {
  name?: string;
  width?: number;
  height?: number;
}

export interface RelayEvents {
  /* Something the card shows changed: the hello, the connection refused, the paint state */
  changed(): void;
  /* The size of the card's display (its mirror's), once known: frames of another size are another display's */
  size(): number | undefined;
  /* A message of the device's live feature, for the mirror (Mirror.live) */
  live(message: Uint8Array): void;
}

/* Where the relay serves the icons a display keeps (sources storage and sd: addon/relay/src/icons.rs), from the
   card's relay option (ws://<relay>:8771/ws or /ws/<display>): http://<relay>:8771/icon/<display>?url=<storage:name>,
   or /icon?url= (the relay's display, as /ws) without a name (the option's path, or the relay's hello). undefined
   for an option that is not an address. */
export function relayIconUrl(relay: string, display: string | undefined, url: string): string | undefined {
  let address: URL;
  try {
    address = new URL(relay);
  } catch {
    return undefined;
  }
  const named = /^\/ws\/([^/]+)/.exec(address.pathname)?.[1];
  const name = named ? decodeURIComponent(named) : display;
  const scheme = address.protocol === 'wss:' ? 'https:' : 'http:';
  return `${scheme}//${address.host}/icon${name ? `/${encodeURIComponent(name)}` : ''}?url=${encodeURIComponent(url)}`;
}

const RETRY_MS = 3000;
const FRESH_MS = 2000;
const STREAM_FRAME = 0;
const PAINT_FRAME = 1;
const LIVE_MESSAGE = 2;

/* The frames of a stream (E1.31) to draw instead of the mirror's placeholder: from the relay, or from a simulator's
   page (a built-in source of its bench reaches no relay) */
export class StreamFrames {
  /* A stream is shown (the relay says so, or a frame came) */
  active = false;
  private frame?: Uint8Array;
  private at = -Infinity;

  constructor(private readonly now = () => performance.now()) {}

  push(frame: Uint8Array): void {
    this.frame = frame;
    this.at = this.now();
    this.active = true;
  }

  /* A frame came lately (at least one a second comes while a stream lasts) */
  get live(): boolean {
    return this.active && this.now() - this.at < FRESH_MS;
  }

  /* The frame not drawn yet */
  take(): Uint8Array | undefined {
    const frame = this.frame;
    this.frame = undefined;
    return frame;
  }
}

export class RelayLink {
  hello?: RelayHello;
  /* Refused twice in a row (the browser does not tell a 404 from a relay down): said, tried again all the same */
  refused = '';
  /* The paint mode's drawing: the relay has it (live), and its last frame */
  paintLive = false;
  paintFrame?: Uint8Array;
  /* A new drawing since the card last took it */
  paintNew = false;
  /* Why the relay has no drawing (the device and the add-on of different versions…), or '' */
  paintProblem = '';

  private socket?: WebSocket;
  private retry?: ReturnType<typeof setTimeout>;
  private failures = 0;
  private watching = false;
  private wanted = false;
  /* The same for a live effect */
  private watchingLive = false;
  private wantedLive = false;

  constructor(readonly url: string, private readonly events: RelayEvents, readonly stream = new StreamFrames()) {}

  /* Connects (again) if it is not */
  open(): void {
    if (this.socket) return;
    clearTimeout(this.retry);
    const socket = this.socket = new WebSocket(this.url);
    socket.binaryType = 'arraybuffer';
    let opened = false;
    socket.onopen = () => {
      opened = true;
      this.failures = 0;
      this.refused = '';
      this.watching = this.watchingLive = false;
      socket.send(JSON.stringify({ t: 'frames', tagged: true }));
      this.sendWatch();
      this.events.changed();
    };
    socket.onmessage = (event) => this.receive(event.data);
    socket.onclose = () => {
      if (this.socket !== socket) return;
      this.socket = undefined;
      this.watching = this.watchingLive = false;
      this.dropPaint();
      if (!opened && ++this.failures === 2) {
        this.refused = `relay: ${this.url} does not answer: no such display at the relay (its name in lower case ` +
          `after /ws/), or the add-on is not running`;
        this.events.changed();
      }
      this.retry = setTimeout(() => this.open(), RETRY_MS);
    };
  }

  /* Closed for good (the card left the page, or was configured again): no retry */
  close(): void {
    clearTimeout(this.retry);
    this.retry = undefined;
    const socket = this.socket;
    this.socket = undefined;
    socket?.close();
    this.watching = this.watchingLive = false;
    this.dropPaint();
  }

  /* The card shows the paint mode on screen, or no longer does: the relay connects to the device only meanwhile */
  watch(wanted: boolean): void {
    this.wanted = wanted;
    this.sendWatch();
  }

  /* The card shows a live effect on screen, or no longer does: the relay follows it from the device meanwhile */
  watchLive(wanted: boolean): void {
    this.wantedLive = wanted;
    this.sendWatch();
  }

  private sendWatch(): void {
    const socket = this.socket;
    if (!socket || socket.readyState !== WebSocket.OPEN) return;
    if (this.wanted !== this.watching) {
      socket.send(JSON.stringify({ t: 'watch', paint: this.wanted }));
      this.watching = this.wanted;
      if (!this.wanted) this.dropPaint();
    }
    if (this.wantedLive !== this.watchingLive) {
      socket.send(JSON.stringify({ t: 'watch', live: this.wantedLive }));
      this.watchingLive = this.wantedLive;
    }
  }

  private dropPaint(): void {
    this.paintLive = false;
    this.paintFrame = undefined;
    this.paintProblem = '';
  }

  private receive(data: unknown): void {
    if (!(data instanceof ArrayBuffer)) {
      let message: { t?: unknown; active?: unknown; live?: unknown; problem?: unknown; name?: unknown; width?: unknown;
        height?: unknown };
      try {
        message = JSON.parse(String(data));
      } catch {
        return;  // not a relay message
      }
      if (message?.t === 'relay') {
        this.stream.active = message.active === true;
        this.hello = {
          name: typeof message.name === 'string' ? message.name : undefined,
          width: typeof message.width === 'number' ? message.width : undefined,
          height: typeof message.height === 'number' ? message.height : undefined,
        };
        this.events.changed();
      } else if (message?.t === 'paint') {
        this.paintLive = message.live === true;
        this.paintProblem = typeof message.problem === 'string' ? message.problem : '';
        if (!this.paintLive) this.paintFrame = undefined;
        this.events.changed();
      }
      return;
    }
    // Its kind: its first byte (one more than the display's size), or, from an older relay, what the card watches. A
    // frame of another size is another display's (a relay of several, /ws without a name): not drawn.
    const size = this.events.size();
    if (size === undefined) return;
    // A message of the live feature: any length but a frame's (an older relay's untagged frame may start with 2)
    if (data.byteLength > 1 && data.byteLength !== size && new Uint8Array(data, 0, 1)[0] === LIVE_MESSAGE) {
      if (this.watchingLive) this.events.live(new Uint8Array(data, 1));
      return;
    }
    let kind: number, frame: Uint8Array;
    if (data.byteLength === size + 1) {
      [kind, frame] = [new Uint8Array(data, 0, 1)[0], new Uint8Array(data, 1)];
    } else if (data.byteLength === size) {
      [kind, frame] = [this.watching && this.paintLive ? PAINT_FRAME : STREAM_FRAME, new Uint8Array(data)];
    } else {
      return;
    }
    if (kind === PAINT_FRAME) {
      if (!this.watching || !this.paintLive) return;  // asked before the card stopped watching
      this.paintFrame = frame;
      this.paintNew = true;
    } else if (kind === STREAM_FRAME) {
      this.stream.push(frame);
    }
  }
}

/* The relay's display must be the card's: the same size (else its frames would be drawn shifted). The message to
   show, or '' */
export function relayMismatch(url: string, hello: RelayHello | undefined, width: number, height: number): string {
  if (hello?.width === undefined || (hello.width === width && hello.height === height)) return '';
  return `relay: ${url} serves a display of ${hello.width} × ${hello.height}${hello.name ? ` (${hello.name})` : ''}, ` +
    `not this ${width} × ${height} one: its frames are not shown`;
}

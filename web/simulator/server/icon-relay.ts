/* /zilloscope/icon: the icons and pictures the simulated device downloaded (remote_icons.h), fetched again for the
   page's mirror through this server (a server of icons may refuse another origin: CORS), and no other address; an
   icon the device keeps, read from its storage as the add-on's relay reads it. */
import type { IncomingMessage, ServerResponse } from 'node:http';

import { fetchKeptIcon, keptIconPlace } from '../../common/kept-icons.js';
import { relativeToHomeAssistant } from '../../common/remote-icons.js';
import type { Firmware } from './firmware.js';

export class IconRelay {
  /* The addresses the device asked for (Firmware.serveIcons) */
  readonly urls = new Set<string>();

  /* homeAssistant: its address, for a picture it serves (a cover's relative entity_picture) */
  constructor(private readonly firmware: () => Firmware, private readonly homeAssistant: () => string | undefined) {}

  serve(req: IncomingMessage, res: ServerResponse): void {
    const url = new URL(req.url ?? '', 'http://localhost').searchParams.get('url') ?? '';
    const header = req.headers['if-none-match'];
    const etag = Array.isArray(header) ? header[0] : header;
    if (keptIconPlace(url)) {
      void fetchKeptIcon(this.firmware().storageAsk(), url, etag ?? '').then((fetched) => {
        if (fetched.status === 'ok') res.writeHead(200, { etag: fetched.etag, 'cache-control': 'no-store' }).end(Buffer.from(fetched.bytes));
        else if (fetched.status === 'unchanged') res.writeHead(304).end();
        else res.writeHead(404, { 'content-type': 'text/plain' }).end(fetched.reason);
      });
      return;
    }
    if (!this.urls.has(url)) {
      res.writeHead(403, { 'content-type': 'text/plain' }).end('not an icon of this display');
      return;
    }
    void this.relay(url, etag, res);
  }

  private async relay(url: string, etag: string | undefined, res: ServerResponse): Promise<void> {
    try {
      if (relativeToHomeAssistant(url)) {
        const base = this.homeAssistant();
        if (!base) {
          res.writeHead(503, { 'content-type': 'text/plain' }).end('Home Assistant not connected');
          return;
        }
        url = base + url;
      }
      const response = await fetch(url, etag ? { headers: { 'If-None-Match': etag } } : undefined);
      const headers: Record<string, string> = { 'cache-control': 'no-store' };
      const tag = response.headers.get('ETag');
      if (tag) headers.etag = tag;
      res.writeHead(response.status, headers).end(Buffer.from(await response.arrayBuffer()));
    } catch (error) {
      res.writeHead(502, { 'content-type': 'text/plain' }).end(String(error));
    }
  }
}

/* Transport of the ESPHome native API: TCP sockets and the mDNS announcement, as lwIP and the mdns component do
   on the device. The protocol itself runs in the firmware (sim/api), which only sees bytes. */
import { createServer, type Socket } from 'node:net';
import Bonjour from 'bonjour-service';

import type { Firmware } from './firmware.js';

export interface ApiOptions {
  port: number;
  host: string;
  mdns: boolean;
  /* Host name announced over mDNS: the device name, as Home Assistant expects */
  name: string;
  log: (line: string) => void;
}

interface Connection {
  socket: Socket;
  id: number;
  firmware: Firmware;
  ending: boolean;
}

export async function startApi(options: ApiOptions, firmware: () => Firmware) {
  const connections = new Set<Connection>();

  const flushOne = (c: Connection) => {
    if (c.ending || c.firmware !== firmware()) return;
    const bytes = c.firmware.apiTakeOutput(c.id);
    if (bytes.length > 0) c.socket.write(bytes);
    if (c.firmware.apiFinished(c.id)) {
      c.ending = true;
      c.socket.end();
      setTimeout(() => c.socket.destroy(), 2000).unref();
    }
  };

  const server = createServer((socket) => {
    const fw = firmware();
    const id = fw.apiOpen();
    if (id < 0) {
      socket.destroy();
      return;
    }
    const c: Connection = { socket, id, firmware: fw, ending: false };
    connections.add(c);
    socket.setNoDelay(true);
    socket.on('data', (data: Buffer) => {
      if (c.firmware !== firmware()) return;
      c.firmware.apiReceive(c.id, data);
      flushOne(c);
    });
    socket.on('error', () => {});
    socket.on('close', () => {
      connections.delete(c);
      if (c.firmware === firmware()) c.firmware.apiClosed(c.id);
    });
  });

  await new Promise<void>((ready, fail) => {
    server.once('error', fail);
    server.listen(options.port, options.host, () => { server.off('error', fail); ready(); });
  });
  options.log(`api: listening on ${options.host}:${options.port}`);

  let service: ReturnType<Bonjour['publish']> | undefined;
  let announced = '';
  if (options.mdns) {
    const txt = firmware().apiTxt();
    announced = JSON.stringify(txt);
    const name = options.name;
    const bonjour = new Bonjour();
    /* The host name must be the device name: Home Assistant takes one for the other */
    service = bonjour.publish({
      name, type: 'esphomelib', protocol: 'tcp', port: options.port, host: `${name}.local`, txt, disableIPv6: true,
    });
    service.on('up', () => options.log(`mDNS: ${name}._esphomelib._tcp.local, port ${options.port}`));
    service.on('error', (e: Error) => options.log(`mDNS: ${e.message}`));
  }

  /* The records change when Home Assistant sets or clears the key: withdraw, then announce again */
  const updateMdns = () => {
    if (!service?.published) return;
    const txt = firmware().apiTxt();
    const text = JSON.stringify(txt);
    if (text === announced) return;
    announced = text;
    const s = service;
    s.stop(() => {
      s.txt = txt;
      s.start({ probe: false });
      options.log('mDNS: records updated');
    });
  };

  return {
    flush() {
      for (const c of connections) flushOne(c);
      updateMdns();
    },
    reset() {
      for (const c of connections) c.socket.destroy();
    },
    /* The address of the client named "Home Assistant" (as the device finds it, zilloscope_esphome.cpp), undefined
       while none is connected */
    homeAssistantHost(): string | undefined {
      for (const c of connections) {
        if (c.firmware !== firmware() || !c.firmware.apiClientName(c.id).startsWith('Home Assistant')) continue;
        const address = (c.socket.remoteAddress ?? '').replace(/^::ffff:/, '');
        if (address) return address.includes(':') ? `[${address}]` : address;
      }
      return undefined;
    },
  };
}

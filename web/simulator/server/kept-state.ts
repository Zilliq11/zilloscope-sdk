/* What the simulated device keeps in its flash, kept by the server in its state folder (STATE_DIR) across restarts:
   the brightness percentage and the display's power, and the encryption key Home Assistant set (never shown). */
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

export class KeptState {
  private readonly displayFile: string;
  private readonly keyFile: string;
  private displayWritten = '';
  /* Read once, then kept with what the server writes: the status (every 250 ms) no longer reads the disk */
  private keyKept: string;

  constructor(folder: string) {
    this.displayFile = join(folder, 'display.json');
    this.keyFile = join(folder, 'api_key');
    this.keyKept = existsSync(this.keyFile) ? readFileSync(this.keyFile, 'utf8').trim() : '';
  }

  /* The kept display, as settings of the device (sim.cpp, zs_config) */
  display(): Record<string, string> {
    try {
      const kept = JSON.parse(readFileSync(this.displayFile, 'utf8')) as { brightness_percent?: number; display_on?: boolean };
      const out: Record<string, string> = {};
      if (typeof kept.brightness_percent === 'number') out.brightness_percent = String(kept.brightness_percent);
      if (typeof kept.display_on === 'boolean') out.display_on = String(kept.display_on);
      return out;
    } catch {
      return {};
    }
  }

  /* Written when it changes; after a restart (forgetWritten), once again */
  keepDisplay(status: { brightness_percent: number; display_on: boolean }): void {
    const text = JSON.stringify({ brightness_percent: status.brightness_percent, display_on: status.display_on });
    if (text === this.displayWritten) return;
    this.displayWritten = text;
    mkdirSync(join(this.displayFile, '..'), { recursive: true });
    writeFileSync(this.displayFile, text + '\n');
  }

  forgetWritten(): void {
    this.displayWritten = '';
  }

  get key(): string {
    return this.keyKept;
  }

  /* What the device says of its key (Firmware.apiTakeKey): "set:<base64>", "clear:", or nothing */
  takeKey(change: string): void {
    if (change.startsWith('set:')) {
      mkdirSync(join(this.keyFile, '..'), { recursive: true });
      writeFileSync(this.keyFile, change.slice(4) + '\n', { mode: 0o600 });
      this.keyKept = change.slice(4).trim();
    } else if (change === 'clear:') {
      rmSync(this.keyFile, { force: true });
      this.keyKept = '';
    }
  }
}

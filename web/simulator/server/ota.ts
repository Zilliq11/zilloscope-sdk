/* A simulated OTA (the page, the Device card): the progress as the device smooths it, then the outcome shown, then a
   reboot (success) or the mode again (error). Its timeline only, without timers: the server (main.ts) runs it on its
   loop's clock, the illustrations (tools/record.ts) on their virtual time. The device publishes nothing meanwhile: the
   pages get its frames, as in the stream mode. */

export const OTA_MS = 8000;         // an upload of about 1 MB, as on the Zillo Devkit
export const OTA_ERROR_AT = 0.6;    // an error stops it there
export const OTA_REBOOT_MS = 1500;  // OK shown, then the reboot
export const OTA_RESUME_MS = 3000;  // ERR shown, then back to the mode (zilloscope_esphome.cpp)

export type OtaOutcome = 'success' | 'error';

/* What the timeline tells the simulated device (firmware.ts) */
export interface OtaDevice {
  otaStart(): void;
  otaProgress(fraction: number): void;
  otaEnd(success: boolean): void;
  otaResume(): void;
}

/* After a tick: still going or showing its outcome; a success shown (the caller restarts the device); an error shown
   and the mode back */
export type OtaNext = 'running' | 'reboot' | 'over';

export class SimulatedOta {
  private endedAt: number | undefined;

  constructor(device: OtaDevice, readonly outcome: OtaOutcome, private readonly startedAt: number,
    private readonly log: (line: string) => void = () => undefined) {
    device.otaStart();
    log(`ota: started (simulated, ${outcome})`);
  }

  /* At `now` (ms, on the clock of startedAt) */
  tick(now: number, device: OtaDevice): OtaNext {
    if (this.endedAt !== undefined) {
      const success = this.outcome === 'success';
      if (now - this.endedAt < (success ? OTA_REBOOT_MS : OTA_RESUME_MS)) return 'running';
      if (success) {
        this.log('ota: rebooting');
        return 'reboot';
      }
      device.otaResume();
      this.log('ota: back to the mode');
      return 'over';
    }
    const fraction = Math.min(1, (now - this.startedAt) / OTA_MS);
    if (this.outcome === 'error' && fraction >= OTA_ERROR_AT) {
      device.otaEnd(false);
      this.endedAt = now;
      this.log('ota: error');
    } else if (fraction >= 1) {
      device.otaProgress(1);
      device.otaEnd(true);
      this.endedAt = now;
      this.log('ota: done');
    } else {
      device.otaProgress(fraction);
    }
    return 'running';
  }
}

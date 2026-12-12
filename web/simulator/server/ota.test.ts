/* The simulated OTA's timeline (ota.ts), as the server (main.ts) and the illustrations (tools/record.ts) run it: what
   the device is told at each moment, and what the caller must do after */
import assert from 'node:assert/strict';
import { test } from 'node:test';

import { OTA_ERROR_AT, OTA_MS, OTA_REBOOT_MS, OTA_RESUME_MS, SimulatedOta, type OtaDevice } from './ota';

function device(): OtaDevice & { calls: string[] } {
  const calls: string[] = [];
  return {
    calls,
    otaStart: () => calls.push('start'),
    otaProgress: (fraction) => calls.push(`progress ${fraction}`),
    otaEnd: (success) => calls.push(`end ${success}`),
    otaResume: () => calls.push('resume'),
  };
}

test('a success: the progress, then OK shown, then a reboot', () => {
  const d = device();
  const log: string[] = [];
  const ota = new SimulatedOta(d, 'success', 1000, (line) => log.push(line));
  assert.deepEqual(d.calls, ['start']);
  assert.equal(ota.tick(1000, d), 'running');
  assert.equal(ota.tick(1000 + OTA_MS / 2, d), 'running');
  assert.deepEqual(d.calls.slice(1), ['progress 0', 'progress 0.5']);
  assert.equal(ota.tick(1000 + OTA_MS + 10, d), 'running');  // done: OK shown
  assert.deepEqual(d.calls.slice(3), ['progress 1', 'end true']);
  assert.equal(ota.tick(1000 + OTA_MS + 10 + OTA_REBOOT_MS - 1, d), 'running');
  assert.equal(ota.tick(1000 + OTA_MS + 10 + OTA_REBOOT_MS, d), 'reboot');  // the caller restarts the device
  assert.deepEqual(d.calls.slice(5), []);
  assert.deepEqual(log, ['ota: started (simulated, success)', 'ota: done', 'ota: rebooting']);
});

test('an error: stopped at its fraction, ERR shown, then the mode again', () => {
  const d = device();
  const log: string[] = [];
  const ota = new SimulatedOta(d, 'error', 0, (line) => log.push(line));
  assert.equal(ota.tick(OTA_MS * OTA_ERROR_AT - 1, d), 'running');
  assert.equal(ota.tick(OTA_MS * OTA_ERROR_AT, d), 'running');
  assert.deepEqual(d.calls, ['start', `progress ${(OTA_MS * OTA_ERROR_AT - 1) / OTA_MS}`, 'end false']);
  assert.equal(ota.tick(OTA_MS * OTA_ERROR_AT + OTA_RESUME_MS - 1, d), 'running');
  assert.equal(ota.tick(OTA_MS * OTA_ERROR_AT + OTA_RESUME_MS, d), 'over');
  assert.deepEqual(d.calls.slice(3), ['resume']);
  assert.deepEqual(log, ['ota: started (simulated, error)', 'ota: error', 'ota: back to the mode']);
});

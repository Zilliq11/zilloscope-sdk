/* The names and values given to the simulated device and to the mirrors: the text that tests/contracts_test.cpp reads
   back (sim/arguments.h). */
import assert from 'node:assert/strict';
import { test } from 'node:test';

import { argumentLines } from '../shared/messages.js';

test('a value arrives whole: its line breaks and its backslashes escaped', () => {
  assert.equal(argumentLines({ thresholds: '70\t#ff9000\n90\t#ff2020', path: 'C:\\new', text: 'a=b\r\nc', empty: '' }),
    'thresholds=70\t#ff9000\\n90\t#ff2020\npath=C:\\\\new\ntext=a=b\\r\\nc\nempty=');
});

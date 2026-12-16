/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 *
 * @format
 */

'use strict';

const fs = require('fs');
const path = require('path');

const OUTPUT_FILE = path.resolve(
  __dirname,
  '../hermes-parser/dist/HermesParserWASM.js',
);

const HEADER = `/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

'use strict';
`;

// Emscripten 4.0.12+ declares the MODULARIZE factory `async`, so it returns a
// promise even with `WASM_ASYNC_COMPILATION=0`. This build instantiates
// synchronously and never awaits, so drop `async` to keep parsing synchronous.
const wasmParserContents = fs
  .readFileSync(process.argv[2])
  .toString()
  .replace(
    /^async function hermes_parser_wasm\(/,
    'function hermes_parser_wasm(',
  );
// Add header and sign file before writing back to disk
const fileContents = HEADER + wasmParserContents;

fs.writeFileSync(OUTPUT_FILE, fileContents);

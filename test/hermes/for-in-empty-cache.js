/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -emit-binary -out %t.hbc %s && %hermes %t.hbc | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

function list(obj) {
  let keys = '';
  for (const k in obj) keys += k;
  return keys;
}
const proto = {p: 1};
const obj = Object.create(proto);
const empty = {};
const bare = Object.create(null);
for (let i = 0; i < 32; ++i) {
  if (list(empty) !== '' || list(bare) !== '') throw Error('empty');
  if (list(obj) !== 'p') throw Error('inherited');
  proto.q = 2;
  gc();
  if (list(obj) !== 'pq') throw Error('prototype added');
  obj.p = 3;
  if (list(obj) !== 'pq') throw Error('shadowed');
  delete obj.p;
  delete proto.q;
  if (list(obj) !== 'p') throw Error('deleted');
}
print('ok');
// CHECK: ok

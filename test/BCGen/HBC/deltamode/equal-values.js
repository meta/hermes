/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -emit-binary -out %t-base.hbc %S/Inputs/equal-values-base.js.in
// RUN: %hermes -O -emit-binary -base-bytecode %t-base.hbc -out %t-update.hbc %s && %hermes %t-update.hbc | %FileCheck --match-full-lines %s
// REQUIRES: direct_bcgen

// The value buffer of the base bytecode contains two equal arrays.

print(['same'], ['new']);
// CHECK: same new

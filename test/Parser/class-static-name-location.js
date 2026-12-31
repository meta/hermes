/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: printf 'class A { @d static() {} }' | %hermesc -dump-ast -pretty=0 -dump-source-location=range - | %FileCheck %s

// CHECK: "key":{"type":"Identifier","name":"static","range":[13,19]}

/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast -pretty=0 %s 2>&1) | %FileCheck %s

// The parser reads a return type in the middle of `? :` twice if it is invalid.
// A type can contain an expression. This must not take exponential time.
// CHECK: error: ']' expected at end of computed property key

c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[
c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[
c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[
c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[
c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[
c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[
c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[
c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[
c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[
c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[
c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[
c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[c ? (x): {[A !

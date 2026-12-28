/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: %hermes -O -Xes6-block-scoping -print-stats %s > %t.out 2> %t.stats
// RUN: %FileCheck --match-full-lines --check-prefix=OUT %s < %t.out
// RUN: awk '/NumRegexRequiredLiteralRejects/ {print $1}' %t.stats | %FileCheck --match-full-lines --check-prefix=STATS %s

// NumRegexRequiredLiteralRejects counts the searches the required-literal
// prefilter rejects. /abc[0-9]/ has the literal abc (the bracket ends the
// run), and the subject lacks it, so each of the N = 50 searches of `plain`
// is one reject: 50. The sticky and the ^-anchored regexps have the same
// literal but try one position, so the prefilter does not run for them: 0
// more, for 50 in all. Nothing else in this file searches.
// STATS: 50
// STATS-NOT: {{.}}

function main(plain, sticky, anchored, subject) {
  const N = 50;
  let found = 0;
  for (let i = 0; i < N; ++i) {
    if (plain.test(subject)) ++found;
    if (sticky.test(subject)) ++found;
    if (anchored.test(subject)) ++found;
  }
  return found;
}

// No search matches: stdout (without the statistics, which go to stderr)
// is exactly this line.
print('found', main(/abc[0-9]/, /abc[0-9]/y, /^abc[0-9]/, 'xxxxxxxx'));
// OUT: found 0
// OUT-NOT: {{.}}

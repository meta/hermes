/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: TZ=GMT %hermes -O -target=HBC %s | %FileCheck --match-full-lines %s
// RUN: TZ=GMT %shermes -O -exec %s | %FileCheck --match-full-lines %s
// REQUIRES: intl && apple

function printNumberFormat(locale, options) {
  var nf = new Intl.NumberFormat(locale, options);
  var resolved = nf.resolvedOptions();
  print(resolved.locale, resolved.numberingSystem, nf.format(12));
}

function printDateTimeFormat(locale, options) {
  var dtf = new Intl.DateTimeFormat(
    locale,
    Object.assign({timeZone: 'UTC', day: 'numeric'}, options),
  );
  var resolved = dtf.resolvedOptions();
  print(
    resolved.locale,
    resolved.numberingSystem,
    resolved.calendar,
    dtf.format(Date.UTC(2020, 0, 2)),
  );
}

print('NumberFormat');
// CHECK-LABEL: NumberFormat

printNumberFormat('ar-SA-u-nu-latn');
// CHECK-NEXT: ar-SA-u-nu-latn latn 12
printNumberFormat('ar-SA', {numberingSystem: 'latn'});
// CHECK-NEXT: ar-SA latn 12
printNumberFormat('en-US', {numberingSystem: 'arab'});
// CHECK-NEXT: en-US arab ١٢
printNumberFormat('en-US-u-nu-latn');
// CHECK-NEXT: en-US-u-nu-latn latn 12
printNumberFormat('en-US', {
  style: 'currency',
  currency: 'USD',
  numberingSystem: 'thai',
});
// CHECK-NEXT: en-US thai $๑๒.๐๐
print((12).toLocaleString('en-US-u-nu-arab'));
// CHECK-NEXT: ١٢

// Numbering systems without simple digit mappings are ignored.
printNumberFormat('en-US-u-nu-roman');
// CHECK-NEXT: en-US undefined 12
printNumberFormat('en-US', {numberingSystem: 'foo'});
// CHECK-NEXT: en-US undefined 12
printNumberFormat('en-US-u-nu-latn', {numberingSystem: 'foo'});
// CHECK-NEXT: en-US-u-nu-latn latn 12

print('DateTimeFormat');
// CHECK-LABEL: DateTimeFormat

printDateTimeFormat('en-US-u-nu-arab');
// CHECK-NEXT: en-US-u-nu-arab arab gregory ٢
printDateTimeFormat('en-US', {numberingSystem: 'arab'});
// CHECK-NEXT: en-US arab gregory ٢
printDateTimeFormat('en-US-u-nu-latn');
// CHECK-NEXT: en-US-u-nu-latn latn gregory 2
printDateTimeFormat('ar-SA-u-ca-gregory-nu-latn');
// CHECK-NEXT: ar-SA-u-ca-gregory-nu-latn latn gregory 2
printDateTimeFormat('ar-SA', {calendar: 'gregory', numberingSystem: 'latn'});
// CHECK-NEXT: ar-SA latn gregory 2
printDateTimeFormat('en-US-u-nu-foo');
// CHECK-NEXT: en-US undefined gregory 2
print(
  new Date(Date.UTC(2020, 0, 2)).toLocaleDateString('en-US-u-nu-arab', {
    timeZone: 'UTC',
    day: 'numeric',
  }),
);
// CHECK-NEXT: ٢

var hourCycle = new Intl.DateTimeFormat('en-US-u-hc-h23', {
  timeZone: 'UTC',
  hour: 'numeric',
  minute: 'numeric',
  numberingSystem: 'arab',
});
print(
  hourCycle.resolvedOptions().hourCycle,
  hourCycle.format(Date.UTC(2020, 0, 2)),
);
// CHECK-NEXT: h23 ٠٠:٠٠

try {
  new Intl.DateTimeFormat('en-US', {numberingSystem: 'a'});
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: RangeError

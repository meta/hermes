/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */


// RUN: TZ=GMT %hermes -O -target=HBC %s | %FileCheck --match-full-lines %s
// RUN: TZ=GMT %shermes -O -exec %s | %FileCheck --match-full-lines %s
// REQUIRES: intl

print("get date time format test");
// CHECK-LABEL: get date time format test

const date = new Date(Date.UTC(2020, 0, 2, 3, 45, 00, 30));
const oldDate = new Date(Date.UTC(1952, 0, 9, 8, 04, 03, 05));

print(new Intl.DateTimeFormat('en-US').format(date));
// CHECK-NEXT: 1/2/2020

print(new Intl.DateTimeFormat('en-GB').format(date));
// CHECK-NEXT: 02/01/2020

print(new Intl.DateTimeFormat('de-DE').format(date));
// CHECK-NEXT: 2.1.2020

print(new Intl.DateTimeFormat('en-US').format(oldDate));
// CHECK-NEXT: 1/9/1952

print(new Intl.DateTimeFormat('en-GB').format(oldDate));
// CHECK-NEXT: 09/01/1952

print(new Intl.DateTimeFormat('de-DE').format(oldDate));
// CHECK-NEXT: 9.1.1952

print(new Intl.DateTimeFormat('en-US', { timeStyle: 'long', timeZone: 'PST'}).format(date));
// CHECK-NEXT: 7:45:00{{.+}}PM PST

print(new Intl.DateTimeFormat('en-US', { timeStyle: 'long', timeZone: 'EET'}).format(date));
// CHECK-NEXT: 5:45:00{{.+}}AM GMT+2

print(new Intl.DateTimeFormat("en-US", { timeZone: "US/Eastern", timeZoneName: "short" }).resolvedOptions().timeZone);
// CHECK-NEXT: US/Eastern

try {
  print(new Intl.DateTimeFormat('en-US', { timeStyle: 'long', timeZone: 'XXX'}).format(date));
    print("Succeeded");
  } catch (e) {
    print("Caught", e.name, e.message);
  }
// CHECK-NEXT: Caught{{.*}}

print(new Intl.DateTimeFormat('en-GB', { dateStyle: 'full', timeStyle: 'long' }).format(date));
// CHECK-NEXT: Thursday{{.+}}2 January 2020 at 03:45:00 GMT

print(new Intl.DateTimeFormat('ko-KR', { dateStyle: 'medium', timeStyle: 'medium' }).format(date));
// CHECK-NEXT: 2020. 1. 2. 오전 3:45:00

print(new Intl.DateTimeFormat('en-US', { dateStyle: 'short', timeStyle: 'medium' }).format(oldDate));
// CHECK-NEXT: 1/9/52, 8:04:03{{.+}}AM

print(new Intl.DateTimeFormat('de-DE', { dateStyle: 'full', timeStyle: 'long' }).format(oldDate));
// CHECK-NEXT: Mittwoch, 9. Januar 1952 um 08:04:03 GMT{{([+]0)?}}

print(new Intl.DateTimeFormat('it-IT', { dateStyle: 'long', timeStyle: 'short' }).format(oldDate))
// CHECK-NEXT: 9 gennaio 1952{{.+}}08:04

const lengthOptions = ['narrow', 'short', 'long'];
const numericOptions = ['numeric', '2-digit'];

lengthOptions.forEach(element => print(new Intl.DateTimeFormat('en-GB', {weekday: element}).format(date)));
// CHECK-NEXT: T
// CHECK-NEXT: Thu
// CHECK-NEXT: Thursday

lengthOptions.forEach(element => print(new Intl.DateTimeFormat('hi-IN', {weekday: element}).format(date)));
// CHECK-NEXT: गु
// CHECK-NEXT: गुरु
// CHECK-NEXT: गुरुवार

lengthOptions.forEach(element => print(new Intl.DateTimeFormat('en-US', {era: element}).format(date)));
// CHECK-NEXT: 1/2/2020 A
// CHECK-NEXT: 1/2/2020 AD
// CHECK-NEXT: 1/2/2020 Anno Domini

numericOptions.forEach(element => print(new Intl.DateTimeFormat('de-DE', {year: element}).format(date)));
// CHECK-NEXT: 2020
// CHECK-NEXT: 20

numericOptions.forEach(element => print(new Intl.DateTimeFormat('ja-JP', {day: element}).format(date)));
// CHECK-NEXT: 2日
// CHECK-NEXT: 02日

numericOptions.forEach(element => print(new Intl.DateTimeFormat('en-US', {minute: element}).format(date)));
// CHECK-NEXT: 45
// CHECK-NEXT: 45

numericOptions.forEach(element => print(new Intl.DateTimeFormat('en-US', {minute: element, second: element}).format(oldDate)));
// CHECK-NEXT: 04:03
// CHECK-NEXT: 04:03

numericOptions.forEach(element => print(new Intl.DateTimeFormat('en-GB', {second: element}).format(oldDate)));
// CHECK-NEXT: 3
// CHECK-NEXT: 3

numericOptions.forEach(element => print(new Intl.DateTimeFormat('de-DE', {hour: element, minute: element}).format(date)));
// CHECK-NEXT: 03:45
// CHECK-NEXT: 03:45

lengthOptions.concat(numericOptions).forEach(element => print(new Intl.DateTimeFormat('en-GB', {month: element}).format(date)));
// CHECK-NEXT: J
// CHECK-NEXT: Jan
// CHECK-NEXT: January
// CHECK-NEXT: 1
// CHECK-NEXT: 01

numericOptions.forEach(element => print(new Intl.DateTimeFormat('ja-JP', {hour: element, minute: element}).format(date)));
// CHECK-NEXT: 3:45
// CHECK-NEXT: 03:45

numericOptions.forEach(element => print(new Intl.DateTimeFormat('ja-JP', {hour: element, minute: element, hourCycle: "h12"}).format(date)));
// CHECK-NEXT: 午前3:45
// CHECK-NEXT: 午前03:45

// The requested hour cycle wins over the locale's hour letter, and 2-digit
// hours keep their leading zero.
const midnight = new Date(Date.UTC(2020, 0, 2, 0, 5));
print(new Intl.DateTimeFormat('ja-JP', {hour: 'numeric', minute: 'numeric', hourCycle: 'h12'}).format(midnight));
// CHECK-NEXT: 午前12:05
print(new Intl.DateTimeFormat('ja-JP-u-hc-h12', {hour: 'numeric', minute: 'numeric'}).format(midnight));
// CHECK-NEXT: 午前12:05
print(new Intl.DateTimeFormat('en-US', {hour: 'numeric', minute: '2-digit', hourCycle: 'h11'}).format(midnight));
// CHECK-NEXT: 0:05{{.+}}AM
print(new Intl.DateTimeFormat('en-US', {hour: 'numeric', minute: '2-digit', hourCycle: 'h24'}).format(midnight));
// CHECK-NEXT: 24:05
print(new Intl.DateTimeFormat('ja-JP', {hour: 'numeric', minute: 'numeric', hourCycle: 'h24'}).format(midnight));
// CHECK-NEXT: 24:05
print(new Intl.DateTimeFormat('en-US', {hour: 'numeric', minute: '2-digit', hour12: false}).format(midnight));
// CHECK-NEXT: 00:05
// Quoted literal text in the pattern is left alone.
print(new Intl.DateTimeFormat('de-DE', {hour: '2-digit'}).format(date));
// CHECK-NEXT: 03 Uhr
numericOptions.forEach(element => print(new Intl.DateTimeFormat('en-US', {hour: element}).format(date)));
// CHECK-NEXT: 3{{.+}}AM
// CHECK-NEXT: 03{{.+}}AM

var timeZoneNameOptions = [
  'short',
  'shortOffset',
  'shortGeneric',
  'long',
  'longOffset',
  'longGeneric',
];

for(var tzn of timeZoneNameOptions) {
  print(new Intl.DateTimeFormat("en-US", {timeZone: "PST", timeZoneName: tzn}).format(date));
}
// CHECK-NEXT: 1/1/2020, PST
// CHECK-NEXT: 1/1/2020, GMT-8
// CHECK-NEXT: 1/1/2020, PT
// CHECK-NEXT: 1/1/2020, Pacific Standard Time
// CHECK-NEXT: 1/1/2020, GMT-08:00
// CHECK-NEXT: 1/1/2020, Pacific Time

print(new Intl.DateTimeFormat('en-US').resolvedOptions().locale);
// CHECK-NEXT: en-US

print(new Intl.DateTimeFormat('zh-CN').resolvedOptions().locale);
// CHECK-NEXT: zh

print(new Intl.DateTimeFormat('en-US').resolvedOptions().numberingSystem);
// CHECK-NEXT: undefined

print(new Intl.DateTimeFormat('en-US', { timeZone: 'SGT'}).resolvedOptions().timeZone);
// CHECK-NEXT: SGT

print(JSON.stringify(new Intl.DateTimeFormat('en-US').formatToParts(date)));
// CHECK-NEXT: [{"value":"1","type":"month"},{"value":"/","type":"literal"},{"value":"2","type":"day"},{"value":"/","type":"literal"},{"value":"2020","type":"year"}]

print(JSON.stringify(new Intl.DateTimeFormat('en-GB').formatToParts(date)));
// CHECK-NEXT: [{"value":"02","type":"day"},{"value":"/","type":"literal"},{"value":"01","type":"month"},{"value":"/","type":"literal"},{"value":"2020","type":"year"}]

print(JSON.stringify(new Intl.DateTimeFormat('en-US', {weekday: 'long',
  year: 'numeric',
  month: 'numeric',
  day: 'numeric',
  hour: 'numeric',
  minute: 'numeric',
  second: 'numeric',
  fractionalSecondDigits: 3,
  hour12: true,
  timeZone: 'UTC'
}).formatToParts(new Date(Date.UTC(2020, 0, 2, 3, 45, 00, 30)))));
// CHECK-NEXT: [{"value":"Thursday","type":"weekday"},{"value":", ","type":"literal"},{"value":"1","type":"month"},{"value":"/","type":"literal"},{"value":"2","type":"day"},{"value":"/","type":"literal"},{"value":"2020","type":"year"},{"value":", ","type":"literal"},{"value":"3","type":"hour"},{"value":":","type":"literal"},{"value":"45","type":"minute"},{"value":":","type":"literal"},{"value":"00","type":"second"},{"value":".","type":"literal"},{"value":"030","type":"fractionalSecond"},{"value":" ","type":"literal"},{"value":"AM","type":"dayPeriod"}]

// A field's value can contain punctuation, and literal text between two
// fields is one part.
print(JSON.stringify(new Intl.DateTimeFormat('en-US', {
  timeZone: 'Asia/Tokyo',
  hour12: false,
  year: 'numeric',
  month: '2-digit',
  day: '2-digit',
  hour: '2-digit',
  minute: '2-digit',
  second: '2-digit',
  timeZoneName: 'short'
}).formatToParts(date)));
// CHECK-NEXT: [{"value":"01","type":"month"},{"value":"/","type":"literal"},{"value":"02","type":"day"},{"value":"/","type":"literal"},{"value":"2020","type":"year"},{"value":", ","type":"literal"},{"value":"12","type":"hour"},{"value":":","type":"literal"},{"value":"45","type":"minute"},{"value":":","type":"literal"},{"value":"00","type":"second"},{"value":" ","type":"literal"},{"value":"GMT+9","type":"timeZoneName"}]
print(JSON.stringify(new Intl.DateTimeFormat('en-US', {
  timeZone: 'America/St_Johns',
  hour: 'numeric',
  timeZoneName: 'short'
}).formatToParts(date)));
// CHECK-NEXT: [{"value":"12","type":"hour"},{"value":" ","type":"literal"},{"value":"AM","type":"dayPeriod"},{"value":" ","type":"literal"},{"value":"GMT-3:30","type":"timeZoneName"}]
print(JSON.stringify(new Intl.DateTimeFormat('en-US', {
  timeZone: 'UTC',
  dateStyle: 'full',
  timeStyle: 'short'
}).formatToParts(date)));
// CHECK-NEXT: [{"value":"Thursday","type":"weekday"},{"value":", ","type":"literal"},{"value":"January","type":"month"},{"value":" ","type":"literal"},{"value":"2","type":"day"},{"value":", ","type":"literal"},{"value":"2020","type":"year"},{"value":" at ","type":"literal"},{"value":"3","type":"hour"},{"value":":","type":"literal"},{"value":"45","type":"minute"},{"value":" ","type":"literal"},{"value":"AM","type":"dayPeriod"}]
print(JSON.stringify(new Intl.DateTimeFormat('es', {
  timeZone: 'UTC',
  hour: 'numeric',
  minute: 'numeric',
  hour12: true
}).formatToParts(date)));
// CHECK-NEXT: [{"value":"3","type":"hour"},{"value":":","type":"literal"},{"value":"45","type":"minute"},{"value":" ","type":"literal"},{"value":"a. m.","type":"dayPeriod"}]

// Fields with no literal text between them are told apart, and the Chinese
// calendar's related year and year name have their own types.
const date2030 = new Date(Date.UTC(2030, 0, 2, 11, 5));
print(JSON.stringify(new Intl.DateTimeFormat('ja-JP', {
  timeZone: 'UTC',
  hour: 'numeric',
  minute: '2-digit',
  hour12: true
}).formatToParts(date2030)));
// CHECK-NEXT: [{"value":"午前","type":"dayPeriod"},{"value":"11","type":"hour"},{"value":":","type":"literal"},{"value":"05","type":"minute"}]
print(JSON.stringify(new Intl.DateTimeFormat('ja-JP-u-ca-japanese', {
  timeZone: 'UTC',
  era: 'long',
  year: 'numeric'
}).formatToParts(date2030)));
// CHECK-NEXT: [{"value":"令和","type":"era"},{"value":"12","type":"year"},{"value":"年","type":"literal"}]
print(JSON.stringify(new Intl.DateTimeFormat('en-u-ca-chinese', {
  timeZone: 'UTC',
  year: 'numeric',
  month: 'long',
  day: 'numeric'
}).formatToParts(date2030)));
// CHECK-NEXT: [{"value":"Eleventh Month","type":"month"},{"value":" ","type":"literal"},{"value":"29","type":"day"},{"value":", ","type":"literal"},{"value":"2029","type":"relatedYear"},{"value":"(","type":"literal"},{"value":"ji-you","type":"yearName"},{"value":")","type":"literal"}]

// A field's value can contain the text that separates fields, and a number
// can be written without decimal digits.
print(JSON.stringify(new Intl.DateTimeFormat('en-US', {
  timeZone: 'America/St_Johns',
  hour: 'numeric',
  timeZoneName: 'long'
}).formatToParts(date)));
// CHECK-NEXT: [{"value":"12","type":"hour"},{"value":" ","type":"literal"},{"value":"AM","type":"dayPeriod"},{"value":" ","type":"literal"},{"value":"Newfoundland Standard Time","type":"timeZoneName"}]
print(JSON.stringify(new Intl.DateTimeFormat('en-US', {
  timeZone: 'UTC',
  timeStyle: 'full'
}).formatToParts(date)));
// CHECK-NEXT: [{"value":"3","type":"hour"},{"value":":","type":"literal"},{"value":"45","type":"minute"},{"value":":","type":"literal"},{"value":"00","type":"second"},{"value":" ","type":"literal"},{"value":"AM","type":"dayPeriod"},{"value":" ","type":"literal"},{"value":"Greenwich Mean Time","type":"timeZoneName"}]
print(JSON.stringify(new Intl.DateTimeFormat('en', {
  timeZone: 'UTC',
  era: 'long',
  year: 'numeric',
  month: 'long'
}).formatToParts(date)));
// CHECK-NEXT: [{"value":"January","type":"month"},{"value":" ","type":"literal"},{"value":"2020","type":"year"},{"value":" ","type":"literal"},{"value":"Anno Domini","type":"era"}]
print(JSON.stringify(new Intl.DateTimeFormat('zh-u-ca-chinese', {
  timeZone: 'UTC',
  year: 'numeric',
  month: 'long',
  day: 'numeric'
}).formatToParts(date2030)));
// macOS 26 formats this day as 29; macOS 27 formats it as 廿九.
// CHECK-NEXT: [{"value":"2029","type":"relatedYear"},{"value":"己酉","type":"yearName"},{"value":"年","type":"literal"},{"value":"冬月","type":"month"},{"value":"{{29|廿九}}","type":"day"}]

// The first year of a Japanese era is written 元 inside the full pattern but
// 1 alone, so the year is found without its own text.
print(JSON.stringify(new Intl.DateTimeFormat('ja-JP-u-ca-japanese', {
  timeZone: 'UTC',
  era: 'long',
  year: 'numeric'
}).formatToParts(new Date(Date.UTC(2019, 6, 1)))));
// CHECK-NEXT: [{"value":"令和","type":"era"},{"value":"元","type":"year"},{"value":"年","type":"literal"}]

print(new Date(Date.UTC(2020, 0, 2)).toLocaleString("en-US", {weekday: "short", timeZone: "UTC"}))
// CHECK-NEXT: Thu

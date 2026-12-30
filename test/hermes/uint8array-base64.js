/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck %s
// RUN: %shermes -exec %s | %FileCheck %s

// Tests for the TC39 "Uint8Array to/from Base64 and Hex" proposal.

'use strict';

// === toHex ===
print("toHex");
// CHECK-LABEL: toHex
print("[" + new Uint8Array([]).toHex() + "]");
// CHECK-NEXT: []
print(new Uint8Array([72, 101, 108, 108, 111]).toHex());
// CHECK-NEXT: 48656c6c6f
print(new Uint8Array([0, 1, 254, 255]).toHex());
// CHECK-NEXT: 0001feff

// === toBase64 ===
print("toBase64");
// CHECK-LABEL: toBase64
print("[" + new Uint8Array([]).toBase64() + "]");
// CHECK-NEXT: []
print(new Uint8Array([72, 101, 108, 108, 111]).toBase64());
// CHECK-NEXT: SGVsbG8=
print(new Uint8Array([1, 2, 3]).toBase64());
// CHECK-NEXT: AQID
print(new Uint8Array([1, 2]).toBase64());
// CHECK-NEXT: AQI=
print(new Uint8Array([1]).toBase64());
// CHECK-NEXT: AQ==

// toBase64 with omitPadding
print("toBase64 omitPadding");
// CHECK-LABEL: toBase64 omitPadding
print(new Uint8Array([1]).toBase64({omitPadding: true}));
// CHECK-NEXT: AQ
print(new Uint8Array([1, 2]).toBase64({omitPadding: true}));
// CHECK-NEXT: AQI

// toBase64 with base64url alphabet
print("toBase64 base64url");
// CHECK-LABEL: toBase64 base64url
print(new Uint8Array([251, 255, 254]).toBase64());
// CHECK-NEXT: +//+
print(new Uint8Array([251, 255, 254]).toBase64({alphabet: "base64url"}));
// CHECK-NEXT: -__-

// === fromHex ===
print("fromHex");
// CHECK-LABEL: fromHex
var r = Uint8Array.fromHex("48656c6c6f");
print(r.length, r[0], r[1], r[2], r[3], r[4]);
// CHECK-NEXT: 5 72 101 108 108 111
r = Uint8Array.fromHex("");
print(r.length);
// CHECK-NEXT: 0
r = Uint8Array.fromHex("0001feff");
print(r.length, r[0], r[1], r[2], r[3]);
// CHECK-NEXT: 4 0 1 254 255

// fromHex case insensitive
r = Uint8Array.fromHex("ABCDEF");
print(r[0], r[1], r[2]);
// CHECK-NEXT: 171 205 239

// fromHex error cases
print("fromHex errors");
// CHECK-LABEL: fromHex errors
try { Uint8Array.fromHex("abc"); } catch (e) { print(e.constructor.name); }
// CHECK-NEXT: SyntaxError
try { Uint8Array.fromHex("gg"); } catch (e) { print(e.constructor.name); }
// CHECK-NEXT: SyntaxError
try { Uint8Array.fromHex(123); } catch (e) { print(e.constructor.name); }
// CHECK-NEXT: TypeError

// === fromBase64 ===
print("fromBase64");
// CHECK-LABEL: fromBase64
r = Uint8Array.fromBase64("SGVsbG8=");
print(r.length, r[0], r[1], r[2], r[3], r[4]);
// CHECK-NEXT: 5 72 101 108 108 111
r = Uint8Array.fromBase64("");
print(r.length);
// CHECK-NEXT: 0
r = Uint8Array.fromBase64("AQID");
print(r.length, r[0], r[1], r[2]);
// CHECK-NEXT: 3 1 2 3

// fromBase64 with whitespace
r = Uint8Array.fromBase64("S G Vs b G 8 =");
print(r.length, r[0], r[1], r[2], r[3], r[4]);
// CHECK-NEXT: 5 72 101 108 108 111

// fromBase64 with base64url
r = Uint8Array.fromBase64("-__-", {alphabet: "base64url"});
print(r.length, r[0], r[1], r[2]);
// CHECK-NEXT: 3 251 255 254

// fromBase64 lastChunkHandling: "loose" (default)
r = Uint8Array.fromBase64("AQ");
print(r.length, r[0]);
// CHECK-NEXT: 1 1
r = Uint8Array.fromBase64("AQI");
print(r.length, r[0], r[1]);
// CHECK-NEXT: 2 1 2

// fromBase64 lastChunkHandling: "strict"
print("fromBase64 strict");
// CHECK-LABEL: fromBase64 strict
try { Uint8Array.fromBase64("AQ", {lastChunkHandling: "strict"}); } catch (e) { print(e.constructor.name); }
// CHECK-NEXT: SyntaxError
r = Uint8Array.fromBase64("AQ==", {lastChunkHandling: "strict"});
print(r.length, r[0]);
// CHECK-NEXT: 1 1

// fromBase64 lastChunkHandling: "stop-before-partial"
print("fromBase64 stop-before-partial");
// CHECK-LABEL: fromBase64 stop-before-partial
r = Uint8Array.fromBase64("AQIDBA", {lastChunkHandling: "stop-before-partial"});
print(r.length, r[0], r[1], r[2]);
// CHECK-NEXT: 3 1 2 3

// fromBase64 error cases
print("fromBase64 errors");
// CHECK-LABEL: fromBase64 errors
try { Uint8Array.fromBase64(123); } catch (e) { print(e.constructor.name); }
// CHECK-NEXT: TypeError
try { Uint8Array.fromBase64("!!!"); } catch (e) { print(e.constructor.name); }
// CHECK-NEXT: SyntaxError

// === setFromHex ===
print("setFromHex");
// CHECK-LABEL: setFromHex
var arr = new Uint8Array(5);
var result = arr.setFromHex("48656c6c6f");
print(result.read, result.written, arr[0], arr[1], arr[2], arr[3], arr[4]);
// CHECK-NEXT: 10 5 72 101 108 108 111

// setFromHex partial (target too small)
arr = new Uint8Array(2);
result = arr.setFromHex("48656c6c6f");
print(result.read, result.written, arr[0], arr[1]);
// CHECK-NEXT: 4 2 72 101

// setFromHex error cases
print("setFromHex errors");
// CHECK-LABEL: setFromHex errors
try { arr.setFromHex("abc"); } catch (e) { print(e.constructor.name); }
// CHECK-NEXT: SyntaxError
try { Uint8Array.prototype.setFromHex.call([], "ab"); } catch (e) { print(e.constructor.name); }
// CHECK-NEXT: TypeError

// === setFromBase64 ===
print("setFromBase64");
// CHECK-LABEL: setFromBase64
arr = new Uint8Array(5);
result = arr.setFromBase64("SGVsbG8=");
print(result.read, result.written, arr[0], arr[1], arr[2], arr[3], arr[4]);
// CHECK-NEXT: 8 5 72 101 108 108 111

// setFromBase64 partial: target has 3 bytes, decodes one full chunk.
arr = new Uint8Array(3);
result = arr.setFromBase64("SGVsbG8=");
print(result.read, result.written, arr[0], arr[1], arr[2]);
// CHECK-NEXT: 4 3 72 101 108

// setFromBase64 maxLength boundary: target has 2 byte capacity,
// spec stops before accumulating 4th char since remaining=2 < 3.
arr = new Uint8Array(2);
result = arr.setFromBase64("AQID");
print(result.read, result.written, arr[0], arr[1]);
// CHECK-NEXT: 0 0 0 0

// setFromBase64 maxLength boundary: target has 1 byte capacity,
// spec stops before accumulating 3rd char since remaining=1 < 2.
arr = new Uint8Array(1);
result = arr.setFromBase64("AQID");
print(result.read, result.written, arr[0]);
// CHECK-NEXT: 0 0 0

// setFromBase64 error cases
print("setFromBase64 errors");
// CHECK-LABEL: setFromBase64 errors
try { Uint8Array.prototype.setFromBase64.call([], "AQ=="); } catch (e) { print(e.constructor.name); }
// CHECK-NEXT: TypeError
try { arr.setFromBase64(123); } catch (e) { print(e.constructor.name); }
// CHECK-NEXT: TypeError

// Method length properties
print("lengths");
// CHECK-LABEL: lengths
print(Uint8Array.prototype.toBase64.length);
// CHECK-NEXT: 0
print(Uint8Array.prototype.toHex.length);
// CHECK-NEXT: 0
print(Uint8Array.fromBase64.length);
// CHECK-NEXT: 1
print(Uint8Array.fromHex.length);
// CHECK-NEXT: 1
print(Uint8Array.prototype.setFromBase64.length);
// CHECK-NEXT: 1
print(Uint8Array.prototype.setFromHex.length);
// CHECK-NEXT: 1

// Methods should not exist on other TypedArray prototypes
print("not on Int8Array");
// CHECK-LABEL: not on Int8Array
print(typeof Int8Array.prototype.toBase64);
// CHECK-NEXT: undefined
print(typeof Int8Array.prototype.toHex);
// CHECK-NEXT: undefined
print(typeof Int8Array.fromBase64);
// CHECK-NEXT: undefined

// Non-zero padding bits: loose ignores, strict rejects
print("non-zero padding bits");
// CHECK-LABEL: non-zero padding bits
r = Uint8Array.fromBase64("ZXhhZh==");
print(r[0], r[1], r[2], r[3]);
// CHECK-NEXT: 101 120 97 102
r = Uint8Array.fromBase64("ZXhhZh==", {lastChunkHandling: "loose"});
print(r[0], r[1], r[2], r[3]);
// CHECK-NEXT: 101 120 97 102
try { Uint8Array.fromBase64("ZXhhZh==", {lastChunkHandling: "strict"}); } catch(e) { print(e.constructor.name); }
// CHECK-NEXT: SyntaxError

// Partial padding with stop-before-partial returns earlier bytes
print("partial padding sbp");
// CHECK-LABEL: partial padding sbp
r = Uint8Array.fromBase64("ZXhhZg=", {lastChunkHandling: "stop-before-partial"});
print(r.length, r[0], r[1], r[2]);
// CHECK-NEXT: 3 101 120 97

// Excess padding always errors
try { Uint8Array.fromBase64("ZXhhZg==="); } catch(e) { print(e.constructor.name); }
// CHECK-NEXT: SyntaxError
try { Uint8Array.fromBase64("ZXhhZg===", {lastChunkHandling: "stop-before-partial"}); } catch(e) { print(e.constructor.name); }
// CHECK-NEXT: SyntaxError

// GetOptionsObject: non-object, non-undefined options should throw TypeError
print("options validation");
// CHECK-LABEL: options validation
try { new Uint8Array([1]).toBase64("base64url"); } catch (e) { print(e.constructor.name); }
// CHECK-NEXT: TypeError
try { Uint8Array.fromBase64("AQ==", 42); } catch (e) { print(e.constructor.name); }
// CHECK-NEXT: TypeError

// setFromBase64 writes partial bytes before throwing on error
print("write before error");
// CHECK-LABEL: write before error
arr = new Uint8Array(4);
try { arr.setFromBase64("AQID!!!"); } catch (e) { print(e.constructor.name, arr[0], arr[1], arr[2]); }
// CHECK-NEXT: SyntaxError 1 2 3

// setFromBase64 counts trailing whitespace in `read`
print("trailing whitespace read");
// CHECK-LABEL: trailing whitespace read
arr = new Uint8Array(10);
result = arr.setFromBase64("AQID   ");
print(result.read, result.written);
// CHECK-NEXT: 7 3
result = arr.setFromBase64("   ");
print(result.read, result.written);
// CHECK-NEXT: 3 0

// Options property isolation: toBase64 ignores lastChunkHandling;
// fromBase64 / setFromBase64 ignore omitPadding.
print("options isolation");
// CHECK-LABEL: options isolation
var lchAccessed = false;
print(new Uint8Array([1]).toBase64({
  get lastChunkHandling() { lchAccessed = true; return 123; }
}));
// CHECK-NEXT: AQ==
print(lchAccessed);
// CHECK-NEXT: false
var omitAccessed = false;
var omitGetter = {
  get omitPadding() { omitAccessed = true; return true; }
};
print(Uint8Array.fromBase64("AQ==", omitGetter).length, omitAccessed);
// CHECK-NEXT: 1 false
print(new Uint8Array(2).setFromBase64("AQ==", omitGetter).read, omitAccessed);
// CHECK-NEXT: 4 false

/// Print the error that \p f throws.
function printError(f) {
  try { f(); print("no error"); } catch (e) { print(e.constructor.name + ": " + e.message); }
}

// stop-before-partial rejects any character except '=' after the first '='
print("sbp invalid after pad");
// CHECK-LABEL: sbp invalid after pad
["AQ=!", "AQ=A"].forEach(function (s) {
  printError(function () { Uint8Array.fromBase64(s, {lastChunkHandling: "stop-before-partial"}); });
});
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 3
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 3

print("invalid strings");
// CHECK-LABEL: invalid strings
["A", "=", "A===", "AQ=", "AQI==", "AQ==A", "AQIDA", "AQID=", "AQID!QID", "AQIDA QI!"].forEach(function (s) {
  printError(function () { Uint8Array.fromBase64(s); });
});
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 1
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 0
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 1
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 3
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 4
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 4
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 5
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 4
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 4
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 8

// The low byte of the UTF-16 characters is an 'A' or a '0'.
print("invalid characters");
// CHECK-LABEL: invalid characters
["AQID\u0141QID", "AQIDA QI\u0141"].forEach(function (s) {
  printError(function () { Uint8Array.fromBase64(s); });
});
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 4
// CHECK-NEXT: SyntaxError: Invalid character in base64 string at index 8
["00\u01300", "000g", "00g0"].forEach(function (s) {
  printError(function () { Uint8Array.fromHex(s); });
});
// CHECK-NEXT: SyntaxError: Invalid character in hex string
// CHECK-NEXT: SyntaxError: Invalid character in hex string
// CHECK-NEXT: SyntaxError: Invalid character in hex string

// setFromBase64 to targets of all lengths. Do not write outside of the target.
print("target size");
// CHECK-LABEL: target size
for (var len = 0; len <= 6; len++) {
  arr = new Uint8Array(8).fill(9);
  result = arr.subarray(1, 1 + len).setFromBase64("AQIDBAU=");
  print(result.read, result.written, arr.join());
}
// CHECK-NEXT: 0 0 9,9,9,9,9,9,9,9
// CHECK-NEXT: 0 0 9,9,9,9,9,9,9,9
// CHECK-NEXT: 0 0 9,9,9,9,9,9,9,9
// CHECK-NEXT: 4 3 9,1,2,3,9,9,9,9
// CHECK-NEXT: 4 3 9,1,2,3,9,9,9,9
// CHECK-NEXT: 8 5 9,1,2,3,4,5,9,9
// CHECK-NEXT: 8 5 9,1,2,3,4,5,9,9
// The characters after the last chunk that fits are not checked.
print(new Uint8Array(3).setFromBase64("AQID!").read);
// CHECK-NEXT: 4

// setFromHex writes partial bytes before throwing on error
print("hex write before error");
// CHECK-LABEL: hex write before error
arr = new Uint8Array(4);
try { arr.setFromHex("0102zz04"); } catch (e) { print(e.constructor.name, arr.toHex()); }
// CHECK-NEXT: SyntaxError 01020000

// Round trips of all lengths up to 300, with ASCII and UTF-16 strings, and with
// whitespace at a place that depends on the length.
print("round trips");
// CHECK-LABEL: round trips
/// \return a UTF-16 string with the ASCII characters of \p s.
function toUTF16(s) { return (s + "\u0100").slice(0, s.length); }
var big = new Uint8Array(300);
for (var i = 0; i < big.length; i++) big[i] = i * 73 + (i >> 8);
var failed = [];
for (var n = 0; n <= big.length; n++) {
  var bytes = big.subarray(0, n), joined = bytes.join();
  var hex = bytes.toHex(), b64 = bytes.toBase64();
  var pos = n * 7 % (b64.length + 1);
  [Uint8Array.fromHex(hex),
   Uint8Array.fromHex(toUTF16(hex)),
   Uint8Array.fromBase64(b64),
   Uint8Array.fromBase64(toUTF16(b64)),
   Uint8Array.fromBase64(bytes.toBase64({omitPadding: true})),
   Uint8Array.fromBase64(b64.slice(0, pos) + "\n" + b64.slice(pos))
  ].forEach(function (res, i) { if (res.join() !== joined) failed.push(n + ":" + i); });
}
print("[" + failed + "]");
// CHECK-NEXT: []

// The result of setFromBase64 and setFromHex has its own properties, also if
// Object.prototype has a setter or a read-only property with the same name.
print("result properties");
// CHECK-LABEL: result properties
Object.defineProperty(Object.prototype, "read", {
  set() { print("setter called"); }, configurable: true
});
Object.defineProperty(Object.prototype, "written", {value: 7, configurable: true});
print(JSON.stringify(new Uint8Array(1).setFromBase64("AQ==")));
// CHECK-NEXT: {"read":4,"written":1}
print(JSON.stringify(new Uint8Array(1).setFromHex("01")));
// CHECK-NEXT: {"read":2,"written":1}
delete Object.prototype.read;
delete Object.prototype.written;

print("DONE");
// CHECK-LABEL: DONE

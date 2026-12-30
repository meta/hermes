/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: LC_ALL=en_US.UTF-8 %hermes -O -target=HBC %s | %FileCheck --match-full-lines %s
"use strict";

print('encodeURI');
// CHECK-LABEL: encodeURI
print(encodeURI('https://.com/#sec-15.1.3.3'));
// CHECK-NEXT: https://.com/#sec-15.1.3.3
print(encodeURI('a b'));
// CHECK-NEXT: a%20b
print(encodeURI('ϱ'));
// CHECK-NEXT: %CF%B1
print(encodeURI('^\ud83d\udcd3$'));
// CHECK-NEXT: %5E%F0%9F%93%93$
try { print(encodeURI('\udc23')); } catch (e) { print('caught', e) }
// CHECK-NEXT: caught URIError: {{.*}}
try { print(encodeURI('\ud8d3\ud000')); } catch (e) { print('caught', e) }
// CHECK-NEXT: caught URIError: {{.*}}

print('encodeURIComponent');
// CHECK-LABEL: encodeURIComponent
print(encodeURIComponent('https://.com/#sec-15.1.3.3'));
// CHECK-NEXT: https%3A%2F%2F.com%2F%23sec-15.1.3.3
print(encodeURIComponent('a b'));
// CHECK-NEXT: a%20b
print(encodeURIComponent('ϱ'));
// CHECK-NEXT: %CF%B1
print(encodeURIComponent('^\ud83d\udcd3$'));
// CHECK-NEXT: %5E%F0%9F%93%93%24
try { print(encodeURIComponent('\udc23')); } catch (e) { print('caught', e) }
// CHECK-NEXT: caught URIError: {{.*}}
try {print(encodeURIComponent('\ud8d3\ud000'));} catch (e) {print('caught', e)}
// CHECK-NEXT: caught URIError: {{.*}}

print('decodeURI');
// CHECK-LABEL: decodeURI
print(decodeURI('https://.com/#sec-15.1.3.3?'));
// CHECK-NEXT: https://.com/#sec-15.1.3.3?
print(decodeURI('https://.com/%23sec-15.1.3.3%3f'));
// CHECK-NEXT: https://.com/%23sec-15.1.3.3%3f
print(decodeURI('a%20b'));
// CHECK-NEXT: a b
print(decodeURI('%CF%B1'));
// CHECK-NEXT: ϱ
print(decodeURI('%00').charCodeAt(0));
// CHECK-NEXT: 0
var x = decodeURI('%5E%F0%9F%93%93$');
print(x);
// CHECK-NEXT: ^📓$
print(x.length);
// CHECK-NEXT: 4
print(x.charCodeAt(0), x.charCodeAt(1), x.charCodeAt(2), x.charCodeAt(3));
// CHECK-NEXT: 94 55357 56531 36
try { print(decodeURI('%NO')); } catch (e) { print('caught', e.name) }
// CHECK-NEXT: caught URIError
try { print(decodeURI('%fa')); } catch (e) { print('caught', e.name) }
// CHECK-NEXT: caught URIError
try { print(decodeURI('%c3%f0')); } catch (e) { print('caught', e.name) }
// CHECK-NEXT: caught URIError
try { print(decodeURI('%c3%NO')); } catch (e) { print('caught', e.name) }
// CHECK-NEXT: caught URIError
try { print(decodeURI('%'+String.fromCharCode(23)+'1')); }
catch (e) { print('caught', e.name) }
// CHECK-NEXT: caught URIError

print('decodeURIComponent');
// CHECK-LABEL: decodeURIComponent
print(decodeURIComponent('https://.com/%23sec-15.1.3.3'));
// CHECK-NEXT: https://.com/#sec-15.1.3.3
print(decodeURIComponent('https://.com/%23sec-15.1.3.3%3f'));
// CHECK-NEXT: https://.com/#sec-15.1.3.3?
print(decodeURIComponent('a%20b'));
// CHECK-NEXT: a b
print(decodeURIComponent('%CF%B1'));
// CHECK-NEXT: ϱ
var x = decodeURIComponent('%5E%F0%9F%93%93%24');
print(x);
// CHECK-NEXT: ^📓$
print(x.length);
// CHECK-NEXT: 4
print(x.charCodeAt(0), x.charCodeAt(1), x.charCodeAt(2), x.charCodeAt(3));
// CHECK-NEXT: 94 55357 56531 36
try { print(decodeURIComponent('%NO')); } catch (e) { print('caught', e) }
// CHECK-NEXT: caught URIError: {{.*}}
try { print(decodeURIComponent('%fa')); } catch (e) { print('caught', e) }
// CHECK-NEXT: caught URIError: {{.*}}
try { print(decodeURIComponent('%c3%f0')); } catch (e) { print('caught', e) }
// CHECK-NEXT: caught URIError: {{.*}}
try { print(decodeURIComponent('%c3%NO')); } catch (e) { print('caught', e) }
// CHECK-NEXT: caught URIError: {{.*}}

print('ASCII characters');
// CHECK-LABEL: ASCII characters
var ascii = '';
for (var i = 0; i < 128; ++i) ascii += String.fromCharCode(i);
print(encodeURI(ascii));
// CHECK-NEXT: %00%01%02%03%04%05%06%07%08%09%0A%0B%0C%0D%0E%0F%10%11%12%13%14%15%16%17%18%19%1A%1B%1C%1D%1E%1F%20!%22#$%25&'()*+,-./0123456789:;%3C=%3E?@ABCDEFGHIJKLMNOPQRSTUVWXYZ%5B%5C%5D%5E_%60abcdefghijklmnopqrstuvwxyz%7B%7C%7D~%7F
print(encodeURIComponent(ascii));
// CHECK-NEXT: %00%01%02%03%04%05%06%07%08%09%0A%0B%0C%0D%0E%0F%10%11%12%13%14%15%16%17%18%19%1A%1B%1C%1D%1E%1F%20!%22%23%24%25%26'()*%2B%2C-.%2F0123456789%3A%3B%3C%3D%3E%3F%40ABCDEFGHIJKLMNOPQRSTUVWXYZ%5B%5C%5D%5E_%60abcdefghijklmnopqrstuvwxyz%7B%7C%7D~%7F
// All characters that decodeURI does not unescape, and two others.
print(decodeURI('%3B%2F%3F%3A%40%26%3D%2B%24%2C%23%41%2D'));
// CHECK-NEXT: %3B%2F%3F%3A%40%26%3D%2B%24%2C%23A-

print('positions of escapes');
// CHECK-LABEL: positions of escapes
print('[' + encodeURIComponent('') + ']');
// CHECK-NEXT: []
print(encodeURIComponent('no-escapes'));
// CHECK-NEXT: no-escapes
print(encodeURIComponent('a '));
// CHECK-NEXT: a%20
print(encodeURIComponent(' a  b '));
// CHECK-NEXT: %20a%20%20b%20
// The slices are ASCII, but stored as UTF-16.
print('[' + encodeURIComponent('\u0100'.slice(1)) + ']');
// CHECK-NEXT: []
print(encodeURIComponent('\u0100no-escapes'.slice(1)));
// CHECK-NEXT: no-escapes
print(encodeURIComponent('\u0100 a  b '.slice(1)));
// CHECK-NEXT: %20a%20%20b%20
// The result does not fit in the buffer on the stack.
print(encodeURI('abc '.repeat(40)) === 'abc%20'.repeat(40));
// CHECK-NEXT: true
// The characters of the result are outside of the GC heap.
print(encodeURI(' '.repeat(100000)) === '%20'.repeat(100000));
// CHECK-NEXT: true

print('UTF-8');
// CHECK-LABEL: UTF-8
// The first and the last code point of every length, and those next to the
// surrogates.
print(encodeURI('\u007f\u0080\u07ff\u0800\ud7ff\ue000\uffff'));
// CHECK-NEXT: %7F%C2%80%DF%BF%E0%A0%80%ED%9F%BF%EE%80%80%EF%BF%BF
print(encodeURI('\ud800\udc00\udbff\udfff'));
// CHECK-NEXT: %F0%90%80%80%F4%8F%BF%BF
// Surrogates without a partner, after something that is valid.
try { print(encodeURI('a b\ud800')); } catch (e) { print('caught', e.name) }
// CHECK-NEXT: caught URIError
try { print(encodeURI('a b\ud800\ud800')); } catch (e) { print('caught', e.name) }
// CHECK-NEXT: caught URIError
try { print(encodeURI('\ud83d\udcd3\udcd3')); } catch (e) { print('caught', e.name) }
// CHECK-NEXT: caught URIError
// An overlong encoding of '#' is an error.
try { print(decodeURI('%C0%A3')); } catch (e) { print('caught', e.name) }
// CHECK-NEXT: caught URIError

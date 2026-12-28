/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s

// JSON.parse of texts whose keys repeat, change or move between records, as
// key prediction sees them: a key is predicted from the previous key at the
// same depth and position in the same parse. Each case parses a JSON text
// joined at run time and compares the result with a value the test builds
// itself: own property names in order, prototypes, then values, recursively.
// Texts with a non-ASCII character are parsed from UTF-16. Prediction runs
// only on inputs of at least 256 code units, so every text is padded to that
// length with leading whitespace (leading, so that truncated texts still end
// inside their last key).

function main() {
  let bad = 0;
  let done = 0;

  /// \return whether a and b have the same structure and values.
  function same(a, b) {
    if (typeof a !== typeof b) return false;
    if (a === null || typeof a !== "object") return Object.is(a, b);
    if (Array.isArray(a) !== Array.isArray(b)) return false;
    if (Object.getPrototypeOf(a) !== Object.getPrototypeOf(b)) return false;
    const ka = Object.getOwnPropertyNames(a);
    const kb = Object.getOwnPropertyNames(b);
    if (ka.length !== kb.length) return false;
    for (let i = 0; i < ka.length; i++) {
      if (ka[i] !== kb[i]) return false;
      const da = Object.getOwnPropertyDescriptor(a, ka[i]);
      const db = Object.getOwnPropertyDescriptor(b, kb[i]);
      if (!("value" in da) || !("value" in db)) return false;
      if (!same(da.value, db.value)) return false;
    }
    return true;
  }

  /// \return an object with the own data properties [key, value] of pairs,
  /// defined in order; a repeated key keeps its first place, last value.
  function obj(pairs) {
    const o = {};
    for (const [k, v] of pairs) {
      Object.defineProperty(o, k, {
        value: v,
        writable: true,
        enumerable: true,
        configurable: true,
      });
    }
    return o;
  }

  /// \return text with leading spaces up to 256 code units.
  function pad(text) {
    return text.length >= 256 ? text : " ".repeat(256 - text.length) + text;
  }

  /// Parse the text joined from parts, padded (with reviver, if given), and
  /// compare the result with expected.
  function check(name, parts, expected, reviver) {
    ++done;
    const text = pad(parts.join(""));
    const got = reviver ? JSON.parse(text, reviver) : JSON.parse(text);
    if (!same(got, expected)) {
      ++bad;
      print("mismatch " + name + ": " + JSON.stringify(got));
    }
  }

  // Each case starts with two records of one shape (the second closes
  // through the parser's hidden-class cache and makes prediction eligible),
  // then a record that records the keys under test, then the records the
  // case is about.

  /// \return the text and the value of the warm-up and recording records
  /// for a case whose records have the keys and values of recText/recValue:
  /// recText three times.
  function warm(recText, recValue) {
    return {text: [recText, recText, recText].join(",") + ",",
            values: [recValue, recValue, recValue]};
  }

  // 1. Records with the same keys: records 1 and 2 warm up, record 3
  // records, record 4 hits.
  check(
    "same",
    ['[{"id":1,"name":"x","ok":true},{"id":2,"name":"y","ok":false},',
     '{"id":3,"name":"z","ok":null},{"id":4,"name":"w","ok":true}]'],
    [obj([["id", 1], ["name", "x"], ["ok", true]]),
     obj([["id", 2], ["name", "y"], ["ok", false]]),
     obj([["id", 3], ["name", "z"], ["ok", null]]),
     obj([["id", 4], ["name", "w"], ["ok", true]])]);

  // 2. Equal-length keys in a different order between records.
  {
    const w = warm('{"ab":1,"cd":2}', obj([["ab", 1], ["cd", 2]]));
    check(
      "reordered",
      ["[", w.text,
       '{"cd":3,"ab":4},{"ab":5,"cd":6},{"cd":7,"ab":8},',
       '{"ac":9,"ab":10},{"ab":11,"ac":12}]'],
      w.values.concat([
        obj([["cd", 3], ["ab", 4]]), obj([["ab", 5], ["cd", 6]]),
        obj([["cd", 7], ["ab", 8]]), obj([["ac", 9], ["ab", 10]]),
        obj([["ab", 11], ["ac", 12]])]));
  }

  // 3. Fewer and more keys.
  {
    const w = warm('{"a":1,"b":2,"c":3}', obj([["a", 1], ["b", 2], ["c", 3]]));
    check(
      "fewer-more",
      ["[", w.text,
       '{"a":4},{"a":5,"b":6,"c":7,"d":8},',
       '{"a":9,"b":10,"c":11,"d":12},{"a":13,"b":14}]'],
      w.values.concat([
        obj([["a", 4]]), obj([["a", 5], ["b", 6], ["c", 7], ["d", 8]]),
        obj([["a", 9], ["b", 10], ["c", 11], ["d", 12]]),
        obj([["a", 13], ["b", 14]])]));
  }

  // 4. A key that extends the recorded key, or is a prefix of it.
  {
    const w = warm('{"ab":1}', obj([["ab", 1]]));
    check(
      "prefix-extension",
      ["[", w.text, '{"abc":3},{"ab":4},{"a":5},{"ab":6},{"ab":7}]'],
      w.values.concat([
        obj([["abc", 3]]), obj([["ab", 4]]), obj([["a", 5]]),
        obj([["ab", 6]]), obj([["ab", 7]])]));
  }

  // 5. Duplicate keys in one object: the last value wins, in the first
  // place. An object with a duplicate key never closes through the cache,
  // so the warm-up has another shape; the first duplicate-key record
  // records a, b, a at positions 0 to 2, the others repeat it.
  check(
    "duplicates",
    ['[{"a":0,"b":0},{"a":0,"b":0},',
     '{"a":1,"b":2,"a":3},{"a":4,"b":5,"a":6},{"a":7,"b":8,"a":9}]'],
    [obj([["a", 0], ["b", 0]]), obj([["a", 0], ["b", 0]]),
     obj([["a", 3], ["b", 2]]), obj([["a", 6], ["b", 5]]),
     obj([["a", 9], ["b", 8]])]);

  // 6. Escaped and raw `a`, both ways, at one slot once prediction is
  // eligible: after the warm-up {"x":0} twice, raw a records, escaped a
  // misses, raw a hits; and escaped a misses (not recorded), raw a records,
  // raw a hits.
  check(
    "raw-escaped-raw",
    ['[{"x":0},{"x":0},{"a":1},{"\\u0061":2},{"a":3}]'],
    [obj([["x", 0]]), obj([["x", 0]]), obj([["a", 1]]), obj([["a", 2]]),
     obj([["a", 3]])]);
  check(
    "escaped-raw-raw",
    ['[{"x":0},{"x":0},{"\\u0061":1},{"a":2},{"a":3}]'],
    [obj([["x", 0]]), obj([["x", 0]]), obj([["a", 1]]), obj([["a", 2]]),
     obj([["a", 3]])]);

  // 7. `__proto__` as a key: an own data property; the prototype is
  // unchanged. Record 3 records `__proto__`, record 4 hits it.
  check(
    "proto",
    ['[{"__proto__":1,"b":2},{"__proto__":3,"b":4},{"__proto__":5,"b":6},',
     '{"__proto__":7,"b":8}]'],
    [obj([["__proto__", 1], ["b", 2]]), obj([["__proto__", 3], ["b", 4]]),
     obj([["__proto__", 5], ["b", 6]]), obj([["__proto__", 7], ["b", 8]])]);

  // 8. Whitespace around keys, in the recording record and those after it.
  check(
    "whitespace",
    ['[{"a":0,"b":0},{"a":0,"b":0},',
     ' { "a" : 1 , "b":2 } ,{"a":3,  "b"  :4},\n{\t"a"\r:5,\n"b" \t:6},',
     '{"a":7,"b":8}]'],
    [obj([["a", 0], ["b", 0]]), obj([["a", 0], ["b", 0]]),
     obj([["a", 1], ["b", 2]]), obj([["a", 3], ["b", 4]]),
     obj([["a", 5], ["b", 6]]), obj([["a", 7], ["b", 8]])]);

  // 9. Keys inside arrays nested in records: the array adds to the depth.
  // Record 2's inner {"k":0} closes through the cache, so record 2 records
  // n and record 3 hits it; record 3 records tags, k and j.
  check(
    "array-in-record",
    ['[{"tags":[{"k":0}],"n":0},{"tags":[{"k":0}],"n":0},',
     '{"tags":[{"k":1},{"j":2}],"n":1},{"tags":[{"j":3},{"k":4}],"n":2},',
     '{"tags":[{"k":5}],"n":3},{"n":4,"tags":[{"k":6,"j":7}]}]'],
    [obj([["tags", [obj([["k", 0]])]], ["n", 0]]),
     obj([["tags", [obj([["k", 0]])]], ["n", 0]]),
     obj([["tags", [obj([["k", 1]]), obj([["j", 2]])]], ["n", 1]]),
     obj([["tags", [obj([["j", 3]]), obj([["k", 4]])]], ["n", 2]]),
     obj([["tags", [obj([["k", 5]])]], ["n", 3]]),
     obj([["n", 4], ["tags", [obj([["k", 6], ["j", 7]])]]])]);

  // 10. UTF-16 input with non-ASCII keys, including equal-length ones in a
  // different order.
  {
    const w = warm('{"é":1,"a":2}', obj([["é", 1], ["a", 2]]));
    check(
      "utf16",
      ["[", w.text, '{"ü":5,"a":6},',
       '{"a":7,"é":8},{"été":9,"a":10},{"été":11}]'],
      w.values.concat([
        obj([["ü", 5], ["a", 6]]), obj([["a", 7], ["é", 8]]),
        obj([["été", 9], ["a", 10]]),
        obj([["été", 11]])]));
  }

  // 10b. Keys holding a surrogate pair and a lone surrogate, repeated over
  // records (the JS escapes put the raw code units in the JSON text):
  // records 1 and 2 warm up, record 3 records, the next records hit or
  // change the key.
  check(
    "surrogate-pair",
    ['[{"\uD83D\uDE00":1,"b":2},{"\uD83D\uDE00":3,"b":4},',
     '{"\uD83D\uDE00":5,"b":6},{"\uD83D\uDE00":7,"b":8},',
     '{"\uD83D\uDE01":9,"b":10}]'],
    [obj([["\uD83D\uDE00", 1], ["b", 2]]),
     obj([["\uD83D\uDE00", 3], ["b", 4]]),
     obj([["\uD83D\uDE00", 5], ["b", 6]]),
     obj([["\uD83D\uDE00", 7], ["b", 8]]),
     obj([["\uD83D\uDE01", 9], ["b", 10]])]);
  check(
    "lone-surrogate",
    ['[{"\uD800":1,"b":2},{"\uD800":3,"b":4},{"\uD800":5,"b":6},',
     '{"\uD800":7,"b":8},{"\uDC00":9,"b":10},{"\uDC00":11,"b":12}]'],
    [obj([["\uD800", 1], ["b", 2]]), obj([["\uD800", 3], ["b", 4]]),
     obj([["\uD800", 5], ["b", 6]]), obj([["\uD800", 7], ["b", 8]]),
     obj([["\uDC00", 9], ["b", 10]]), obj([["\uDC00", 11], ["b", 12]])]);

  // 11. Records deeper than 16 (inside 15 to 20 arrays, so the first key of
  // each record is at depth 16 to 21) and records of more than 32 keys:
  // records 1 and 2 warm up, record 3 records, record 4 changes key 5 to an
  // equal-length key and key 39 (past the slots) to another.
  for (let arrays = 15; arrays <= 20; arrays++) {
    const recs = [];
    const texts = [];
    for (let r = 0; r < 4; r++) {
      const pairs = [];
      const keyTexts = [];
      for (let i = 0; i < 40; i++) {
        const k = r === 3 && i === 5 ? "kez5" :
            r === 3 && i === 39 ? "last" : "key" + i;
        pairs.push([k, r * 100 + i]);
        keyTexts.push('"' + k + '":' + (r * 100 + i));
      }
      recs.push(obj(pairs));
      texts.push("{" + keyTexts.join(",") + "}");
    }
    let expected = recs;
    let text = "[" + texts.join(",") + "]";
    for (let a = 1; a < arrays; a++) {
      expected = [expected];
      text = "[" + text + "]";
    }
    check("deep-wide-" + arrays, [text], expected);
  }

  // 12. Objects nested in objects, 20 levels, three times: the second copy's
  // innermost object closes through the cache, and the rest of the second
  // copy records its w keys; the third copy misses and records the n and v
  // keys and hits only the w keys (counting keys at depth 16 or less).
  {
    let inner = obj([["v", 1]]);
    let innerText = '{"v":1}';
    for (let d = 0; d < 20; d++) {
      inner = obj([["n" + (d % 3), inner], ["w", d]]);
      innerText = '{"n' + (d % 3) + '":' + innerText + ',"w":' + d + "}";
    }
    check(
      "nested-objects",
      ["[", innerText, ",", innerText, ",", innerText, "]"],
      [inner, inner, inner]);
  }

  // 13. A reviver: it sees every key, and its results replace the values.
  // Records 1 and 2 warm up, record 3 records a and b, record 4 hits both,
  // record 5 has them in the other order and misses both. The reviver
  // doubles every number. It walks each record's keys in order, then the
  // record's index, then the root's key "": a,b,0, a,b,1, a,b,2, a,b,3,
  // b,a,4, "".
  {
    const seen = [];
    const reviver = function (k, v) {
      seen.push(k);
      return typeof v === "number" ? v * 2 : v;
    };
    check(
      "reviver",
      ['[{"a":1,"b":2},{"a":3,"b":4},{"a":5,"b":6},{"a":7,"b":8},',
       '{"b":9,"a":10}]'],
      [obj([["a", 2], ["b", 4]]), obj([["a", 6], ["b", 8]]),
       obj([["a", 10], ["b", 12]]), obj([["a", 14], ["b", 16]]),
       obj([["b", 18], ["a", 20]])],
      reviver);
    ++done;
    const want = "a,b,0,a,b,1,a,b,2,a,b,3,b,a,4,";
    if (seen.join(",") !== want) {
      ++bad;
      print("mismatch reviver keys: " + seen.join(","));
    }
  }

  print("bad " + bad + " done " + done);

  // 14. Once the third record has recorded `abc` at the slot, input that
  // ends inside a key matching it so far (`"abc`, `"ab`), and input that
  // ends right after a key equal to it (`"abc"`, a hit): today's errors.
  const recorded = '[{"abc":1},{"abc":2},{"abc":3},';
  for (const tail of ['{"abc', '{"ab', '{"abc"']) {
    try {
      JSON.parse(pad(recorded + tail));
      print("no error");
    } catch (e) {
      print(e.name + ": " + e.message);
    }
  }
}

// Cases 1-10 check 11 texts (case 6 has two); case 10b checks 2; case 11
// checks 6 (15 to 20 arrays); case 12 checks 1; case 13 checks the result
// and the keys the reviver saw, 2. Total 11 + 2 + 6 + 1 + 2 = 22.
// CHECK: bad 0 done 22
// CHECK-NEXT: SyntaxError: JSON Parse error: Unexpected end of input
// CHECK-NEXT: SyntaxError: JSON Parse error: Unexpected end of input
// CHECK-NEXT: SyntaxError: JSON Parse error: Expect ':' after the key in JSON object

main();

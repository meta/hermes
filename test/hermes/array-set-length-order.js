/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// Checks ES2025 ArraySetLength's order: the new value of an array's `length` is
// converted before anything else, and the update is validated against the
// `length` descriptor as it is after the conversion.

// Whether `a.length` is writable.
function w(a) {
  return Object.getOwnPropertyDescriptor(a, "length").writable;
}
// The result of `f()` as a string, or the name of the error it throws.
function t(f) {
  try {
    return String(f());
  } catch (e) {
    return e.name;
  }
}
// An object converting to `v`, whose conversion freezes `a` first.
function frz(a, v) {
  return {
    valueOf() {
      Object.freeze(a);
      return v;
    },
  };
}

var a = [1, 2, 3];
print(
  "A",
  t(() => Object.defineProperty(a, "length", {value: 1.5, writable: false})),
  a.length,
  w(a),
);
// CHECK: A RangeError 3 true

var c = [1];
print(
  "define-freeze",
  t(
    () =>
      Object.defineProperty(c, "length", {
        value: {
          valueOf() {
            Object.freeze(c);
            return 2;
          },
        },
      }) === c,
  ),
  c.length,
);
// CHECK-NEXT: define-freeze TypeError 1

var c2 = [1];
print(
  "reflect-freeze",
  t(() =>
    Reflect.defineProperty(c2, "length", {
      value: {
        valueOf() {
          Object.freeze(c2);
          return 2;
        },
      },
    }),
  ),
  c2.length,
);
// CHECK-NEXT: reflect-freeze false 1

var n = 0;
var d = Object.freeze([1, 2]);
print(
  "frozen-same",
  t(
    () =>
      Object.defineProperty(d, "length", {
        value: {
          valueOf() {
            n++;
            return 2;
          },
        },
      }) === d,
  ),
  n,
);
// CHECK-NEXT: frozen-same true 2

var e = Object.freeze([1, 2]);
print(
  "frozen-string",
  t(() => Object.defineProperty(e, "length", {value: "2"}) === e),
);
// CHECK-NEXT: frozen-string true

// The value and all attributes are the same as the current ones.
print(
  "frozen-all-same",
  t(
    () =>
      Object.defineProperty(e, "length", {
        value: 2,
        writable: false,
        enumerable: false,
        configurable: false,
      }) === e,
  ),
);
// CHECK-NEXT: frozen-all-same true

print(
  "frozen-writable",
  t(() => Object.defineProperty(e, "length", {value: 2, writable: true})),
  w(e),
);
// CHECK-NEXT: frozen-writable TypeError false

var g = [1, 2];
print(
  "throws",
  t(() =>
    Object.defineProperty(g, "length", {
      value: {
        valueOf() {
          throw new SyntaxError();
        },
      },
      writable: false,
    }),
  ),
  g.length,
  w(g),
);
// CHECK-NEXT: throws SyntaxError 2 true

var a1 = [1, 2, 3];
print(
  "value-enum",
  t(() => Object.defineProperty(a1, "length", {value: 1.5, enumerable: true})),
  a1.length,
);
// CHECK-NEXT: value-enum RangeError 3

var a2 = [1, 2, 3];
print(
  "value-conf",
  t(() =>
    Object.defineProperty(a2, "length", {value: 1.5, configurable: true}),
  ),
  a2.length,
);
// CHECK-NEXT: value-conf RangeError 3

var tgt = [1];
var p = new Proxy(tgt, {});
print(
  "proxy-freeze",
  t(function () {
    "use strict";
    p.length = {
      valueOf() {
        Object.freeze(tgt);
        return 2;
      },
    };
  }),
  tgt.length,
);
// CHECK-NEXT: proxy-freeze TypeError 1

var h = [1, 2, 3, 4];
print(
  "shrink-in-valueOf",
  t(() =>
    Object.defineProperty(h, "length", {
      value: {
        valueOf() {
          Object.defineProperty(h, 2, {value: 3, configurable: false});
          return 1;
        },
      },
    }),
  ),
  h.length,
  h[2],
  h.hasOwnProperty(3),
);
// CHECK-NEXT: shrink-in-valueOf TypeError 3 3 false

var s = [1];
print(
  "append-in-valueOf",
  t(
    () =>
      Object.defineProperty(s, "length", {
        value: {
          valueOf() {
            s[1] = 2;
            return 1;
          },
        },
      }) === s,
  ),
  s.length,
  s.hasOwnProperty(1),
);
// CHECK-NEXT: append-in-valueOf true 1 false

// The same with an attribute, on an array which the conversion takes out of the
// usual class of arrays.
var s2 = [1];
print(
  "append-writable",
  t(
    () =>
      Object.defineProperty(s2, "length", {
        value: {
          valueOf() {
            s2[1] = 2;
            s2.x = 3;
            return 1;
          },
        },
        writable: true,
      }) === s2,
  ),
  s2.length,
  s2.hasOwnProperty(1),
);
// CHECK-NEXT: append-writable true 1 false

// The first conversion is out of the uint32 range, and ToUint32 of it equals
// the second one.
var q = [1, 2, 3];
var qc = 0;
print(
  "wrap",
  t(
    () =>
      Object.defineProperty(q, "length", {
        value: {
          valueOf() {
            return qc++ ? 2048 : 2 ** 63 + 2048;
          },
        },
      }) === q,
  ),
  q.length,
  qc,
);
// CHECK-NEXT: wrap true 2048 2

var r = [1, 2, 3];
var rc = 0;
print(
  "mismatch",
  t(() =>
    Object.defineProperty(r, "length", {
      value: {
        valueOf() {
          return ++rc;
        },
      },
    }),
  ),
  r.length,
  rc,
);
// CHECK-NEXT: mismatch RangeError 3 2

var g2 = [1, 2, 3];
print(
  "getter",
  t(() => Object.defineProperty(g2, "length", {get() {}})),
  g2.length,
);
// CHECK-NEXT: getter TypeError 3

var g3 = [1, 2, 3];
print(
  "writable-only",
  t(() => Object.defineProperty(g3, "length", {writable: false}) === g3),
  g3.length,
  w(g3),
);
// CHECK-NEXT: writable-only true 3 false

var f = [1, 2, 3];
print(
  "shrink-wf",
  Object.defineProperty(f, "length", {value: 1, writable: false}) === f,
  f.length,
  w(f),
);
// CHECK-NEXT: shrink-wf true 1 false

var b = [1, 2, 3];
Object.defineProperty(b, 1, {configurable: false});
print(
  "blocked-wf",
  t(() => Object.defineProperty(b, "length", {value: 0, writable: false})),
  b.length,
  w(b),
);
// CHECK-NEXT: blocked-wf TypeError 2 false

var m = [1, 2, 3];
print(
  "enum",
  t(() => Object.defineProperty(m, "length", {value: 1, enumerable: true})),
  m.length,
);
// CHECK-NEXT: enum TypeError 3

var mc = [1, 2, 3];
print(
  "conf",
  t(() => Object.defineProperty(mc, "length", {value: 1, configurable: true})),
  mc.length,
);
// CHECK-NEXT: conf TypeError 3

// Converting a string runs no JS, but it can allocate, and a GC can drop the
// property map of the array's class. That happens only in a build with
// -DHERMESVM_GCKIND=MALLOC -DHERMESVM_SANITIZE_HANDLES=ON, when it runs with
// -gc-sanitize-handles=1.
var sw = [1, 2, 3];
print(
  "string-wf",
  t(
    () =>
      Object.defineProperty(sw, "length", {value: "2", writable: false}) ===
      sw,
  ),
  sw.length,
  w(sw),
);
// CHECK-NEXT: string-wf true 2 false

var gw = [1];
print(
  "grow-wf",
  t(
    () =>
      Object.defineProperty(gw, "length", {value: 5, writable: false}) === gw,
  ),
  gw.length,
  w(gw),
);
// CHECK-NEXT: grow-wf true 5 false

var rb = [1, 2, 3];
Object.defineProperty(rb, 1, {configurable: false});
print(
  "reflect-blocked",
  t(() => Reflect.defineProperty(rb, "length", {value: 0})),
  rb.length,
);
// CHECK-NEXT: reflect-blocked false 2

var b = [1];
(function () {
  b.length = {
    valueOf() {
      Object.freeze(b);
      return 2;
    },
  };
})();
print("put-freeze", b.length);
// CHECK-NEXT: put-freeze 1

var b2 = [1];
print(
  "put-freeze-strict",
  t(function () {
    "use strict";
    b2.length = {
      valueOf() {
        Object.freeze(b2);
        return 2;
      },
    };
  }),
  b2.length,
);
// CHECK-NEXT: put-freeze-strict TypeError 1

var k = [1, 2, 3];
var m = 0;
k.length = {
  valueOf() {
    m++;
    return 1;
  },
};
print("put-twice", k.length, m);
// CHECK-NEXT: put-twice 1 2

var z = Object.freeze([1, 2]);
var zc = 0;
print(
  "frozen-put",
  t(function () {
    "use strict";
    z.length = {
      valueOf() {
        zc++;
        return 2;
      },
    };
  }),
  z.length,
  zc,
);
// CHECK-NEXT: frozen-put TypeError 2 0

var a3 = [1, 2, 3];
print(
  "put-readonly-shrink",
  t(function () {
    "use strict";
    a3.length = {
      valueOf() {
        Object.defineProperty(a3, "length", {writable: false});
        return 1;
      },
    };
  }),
  a3.length,
  a3[2],
);
// CHECK-NEXT: put-readonly-shrink TypeError 3 3

// After two deletions the array has a class which is updated in place, so the
// conversion makes `length` read-only without changing the class.
var a4 = [1, 2, 3];
a4.x = a4.y = a4.z = 0;
delete a4.x;
delete a4.y;
print(
  "put-readonly-dictionary",
  t(function () {
    "use strict";
    a4.length = {
      valueOf() {
        Object.defineProperty(a4, "length", {writable: false});
        return 1;
      },
    };
  }),
  a4.length,
  a4[2],
);
// CHECK-NEXT: put-readonly-dictionary TypeError 3 3

// The conversion makes `length` read-only, but the new value is the same.
var a5 = [1, 2, 3];
print(
  "put-readonly-same",
  t(function () {
    "use strict";
    a5.length = {
      valueOf() {
        Object.freeze(a5);
        return 3;
      },
    };
  }),
  a5.length,
);
// CHECK-NEXT: put-readonly-same undefined 3

var s3 = [1];
s3.length = {
  valueOf() {
    s3[1] = 2;
    s3.x = 3;
    return 1;
  },
};
print("put-append", s3.length, s3.hasOwnProperty(1));
// CHECK-NEXT: put-append 1 false

// A key known to be "length" only at run time.
var key = ["len", "gth"].join("");

var b3 = [1];
print(
  "computed",
  t(function () {
    "use strict";
    b3[key] = frz(b3, 2);
  }),
  b3.length,
);
// CHECK-NEXT: computed TypeError 1

// The receiver's `length` is writable when checked; defining it on the
// receiver converts twice, then rejects the new value.
var d3 = [1];
var dn = 0;
print(
  "receiver",
  t(() =>
    Reflect.set(
      [9, 9],
      "length",
      {
        valueOf() {
          dn++;
          Object.freeze(d3);
          return 3;
        },
      },
      d3,
    ),
  ),
  d3.length,
  dn,
);
// CHECK-NEXT: receiver false 1 2

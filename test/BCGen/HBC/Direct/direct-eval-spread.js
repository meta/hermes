/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -dump-bytecode %s | %FileCheck --check-prefix=WIDE %s

// Direct eval with spread arguments across DirectBCGen, IR, and Direct->IR
// fallback (generators / new Function).

// 1. Empty spread returns undefined without consulting Object.prototype[0].
Object.prototype[0] = "999";
print("empty:", eval(...[]));
// CHECK: empty: undefined
delete Object.prototype[0];

// 2. Side effects in later spread elements run exactly once.
var sideEffectCount = 0;
function sideEffect() {
  ++sideEffectCount;
  return 999;
}
print("sideEffect:", eval(...["1 + 2", sideEffect()]), sideEffectCount);
// CHECK-NEXT: sideEffect: 3 1

// 3. Leading non-spread argument followed by empty spread.
print("leading:", eval("1 + 2", ...[]));
// CHECK-NEXT: leading: 3

// 4. Shadowed eval receives all spread arguments normally.
function shadowedEval() {
  const eval = (...a) => a.join(",");
  return eval(...["a", "b"]);
}
print("shadowed:", shadowedEval());
// CHECK-NEXT: shadowed: a,b

// 5. Non-string first spread element is returned unchanged.
print("nonString:", eval(...[123]));
// CHECK-NEXT: nonString: 123

// 6. Direct eval inherits strict mode while indirect eval forms do not.
function strictAndIndirect() {
  "use strict";
  var obj = { eval: eval };
  var rDirect = eval(...["(function() { return this === undefined; })()"]);
  var rComma = (0, eval)(...["(function() { return this === globalThis; })()"]);
  var rMember = obj.eval(...["(function() { return this === globalThis; })()"]);
  var rOpt = eval?.(...["(function() { return this === globalThis; })()"]);
  var syntaxErr = false;
  try {
    eval(...["010"]);
  } catch (e) {
    syntaxErr = e instanceof SyntaxError;
  }
  return [rDirect, rComma, rMember, rOpt, syntaxErr].join(",");
}
print("strictIndirect:", strictAndIndirect());
// CHECK-NEXT: strictIndirect: true,true,true,true,true

// 7. Mutating a local eval binding during spread evaluation calls the original.
function mutateDuringSpread() {
  let eval = (...a) => "old:" + a.join(",");
  return eval(...((eval = () => "new"), ["x", "y"]));
}
print("mutate:", mutateDuringSpread());
// CHECK-NEXT: mutate: old:x,y

// 8. Generator (IR fallback under DirectBCGen) supports direct eval with spread.
function* genEval() {
  "use strict";
  yield eval(...["40 + 2"]);
  yield eval(...[]);
  yield eval(...["(function() { return this === undefined; })()"]);
}
var it = genEval();
print("gen:", it.next().value, it.next().value, it.next().value);
// CHECK-NEXT: gen: 42 undefined true

// 9. Wide-mode (> 256 registers) via dynamic Function (IR) and static function.
var body = "";
for (var i = 0; i < 270; ++i) {
  body += "var v" + i + " = " + i + ";\n";
}
body += 'var r = eval(...["10 + 32"]);\n';
body += "return r + v0 + v269;";
print("wideDynamic:", new Function(body)());
// CHECK-NEXT: wideDynamic: 311

function sum() {
  var s = 0;
  for (var i = 0; i < arguments.length; ++i) {
    s += arguments[i];
  }
  return s;
}
function wideStatic(p) {
  return sum(
    p(0), p(1), p(2), p(3), p(4), p(5), p(6), p(7), p(8), p(9),
    p(10), p(11), p(12), p(13), p(14), p(15), p(16), p(17), p(18), p(19),
    p(20), p(21), p(22), p(23), p(24), p(25), p(26), p(27), p(28), p(29),
    p(30), p(31), p(32), p(33), p(34), p(35), p(36), p(37), p(38), p(39),
    p(40), p(41), p(42), p(43), p(44), p(45), p(46), p(47), p(48), p(49),
    p(50), p(51), p(52), p(53), p(54), p(55), p(56), p(57), p(58), p(59),
    p(60), p(61), p(62), p(63), p(64), p(65), p(66), p(67), p(68), p(69),
    p(70), p(71), p(72), p(73), p(74), p(75), p(76), p(77), p(78), p(79),
    p(80), p(81), p(82), p(83), p(84), p(85), p(86), p(87), p(88), p(89),
    p(90), p(91), p(92), p(93), p(94), p(95), p(96), p(97), p(98), p(99),
    p(100), p(101), p(102), p(103), p(104), p(105), p(106), p(107), p(108), p(109),
    p(110), p(111), p(112), p(113), p(114), p(115), p(116), p(117), p(118), p(119),
    p(120), p(121), p(122), p(123), p(124), p(125), p(126), p(127), p(128), p(129),
    p(130), p(131), p(132), p(133), p(134), p(135), p(136), p(137), p(138), p(139),
    p(140), p(141), p(142), p(143), p(144), p(145), p(146), p(147), p(148), p(149),
    p(150), p(151), p(152), p(153), p(154), p(155), p(156), p(157), p(158), p(159),
    p(160), p(161), p(162), p(163), p(164), p(165), p(166), p(167), p(168), p(169),
    p(170), p(171), p(172), p(173), p(174), p(175), p(176), p(177), p(178), p(179),
    p(180), p(181), p(182), p(183), p(184), p(185), p(186), p(187), p(188), p(189),
    p(190), p(191), p(192), p(193), p(194), p(195), p(196), p(197), p(198), p(199),
    p(200), p(201), p(202), p(203), p(204), p(205), p(206), p(207), p(208), p(209),
    p(210), p(211), p(212), p(213), p(214), p(215), p(216), p(217), p(218), p(219),
    p(220), p(221), p(222), p(223), p(224), p(225), p(226), p(227), p(228), p(229),
    p(230), p(231), p(232), p(233), p(234), p(235), p(236), p(237), p(238), p(239),
    p(240), p(241), p(242), p(243), p(244), p(245), p(246), p(247), p(248), p(249),
    p(250), p(251), p(252), p(253), p(254), p(255), p(256), p(257), p(258), p(259),
    p(260), p(261), p(262), p(263), p(264),
    eval(...["10 + 32"])
  );
}
// WIDE-LABEL: Function<wideStatic>(
// WIDE: MovLong
// WIDE: DirectEval
print("wideStatic:", wideStatic(function() { return 1; }));
// CHECK-NEXT: wideStatic: 307

/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz -test262 -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck --check-prefix=CHKOUT %s
// RUN: %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz -test262 %s 2>&1 | %FileCheck --check-prefix=CHKWARN %s

function add3(a, b, c) {
  return a + b * 10 + c * 100;
}

// 1. Wide function with 280+ live locals exercising:
//    - for-in on primitive string "ab" (GetPNameList base InOut spill),
//    - array destructuring (IteratorBegin write-only iter Out spill, NO reload;
//      IteratorClose reloads both the iterator and the source),
//    - Call4 downgraded to Call (3 explicit args => argCount = 4).
function wideOps() {
  var v0 = 0, v1 = 1, v2 = 2, v3 = 3, v4 = 4, v5 = 5, v6 = 6, v7 = 7, v8 = 8, v9 = 9;
  var v10 = 10, v11 = 11, v12 = 12, v13 = 13, v14 = 14, v15 = 15, v16 = 16, v17 = 17, v18 = 18, v19 = 19;
  var v20 = 20, v21 = 21, v22 = 22, v23 = 23, v24 = 24, v25 = 25, v26 = 26, v27 = 27, v28 = 28, v29 = 29;
  var v30 = 30, v31 = 31, v32 = 32, v33 = 33, v34 = 34, v35 = 35, v36 = 36, v37 = 37, v38 = 38, v39 = 39;
  var v40 = 40, v41 = 41, v42 = 42, v43 = 43, v44 = 44, v45 = 45, v46 = 46, v47 = 47, v48 = 48, v49 = 49;
  var v50 = 50, v51 = 51, v52 = 52, v53 = 53, v54 = 54, v55 = 55, v56 = 56, v57 = 57, v58 = 58, v59 = 59;
  var v60 = 60, v61 = 61, v62 = 62, v63 = 63, v64 = 64, v65 = 65, v66 = 66, v67 = 67, v68 = 68, v69 = 69;
  var v70 = 70, v71 = 71, v72 = 72, v73 = 73, v74 = 74, v75 = 75, v76 = 76, v77 = 77, v78 = 78, v79 = 79;
  var v80 = 80, v81 = 81, v82 = 82, v83 = 83, v84 = 84, v85 = 85, v86 = 86, v87 = 87, v88 = 88, v89 = 89;
  var v90 = 90, v91 = 91, v92 = 92, v93 = 93, v94 = 94, v95 = 95, v96 = 96, v97 = 97, v98 = 98, v99 = 99;
  var v100 = 100, v101 = 101, v102 = 102, v103 = 103, v104 = 104, v105 = 105, v106 = 106, v107 = 107, v108 = 108, v109 = 109;
  var v110 = 110, v111 = 111, v112 = 112, v113 = 113, v114 = 114, v115 = 115, v116 = 116, v117 = 117, v118 = 118, v119 = 119;
  var v120 = 120, v121 = 121, v122 = 122, v123 = 123, v124 = 124, v125 = 125, v126 = 126, v127 = 127, v128 = 128, v129 = 129;
  var v130 = 130, v131 = 131, v132 = 132, v133 = 133, v134 = 134, v135 = 135, v136 = 136, v137 = 137, v138 = 138, v139 = 139;
  var v140 = 140, v141 = 141, v142 = 142, v143 = 143, v144 = 144, v145 = 145, v146 = 146, v147 = 147, v148 = 148, v149 = 149;
  var v150 = 150, v151 = 151, v152 = 152, v153 = 153, v154 = 154, v155 = 155, v156 = 156, v157 = 157, v158 = 158, v159 = 159;
  var v160 = 160, v161 = 161, v162 = 162, v163 = 163, v164 = 164, v165 = 165, v166 = 166, v167 = 167, v168 = 168, v169 = 169;
  var v170 = 170, v171 = 171, v172 = 172, v173 = 173, v174 = 174, v175 = 175, v176 = 176, v177 = 177, v178 = 178, v179 = 179;
  var v180 = 180, v181 = 181, v182 = 182, v183 = 183, v184 = 184, v185 = 185, v186 = 186, v187 = 187, v188 = 188, v189 = 189;
  var v190 = 190, v191 = 191, v192 = 192, v193 = 193, v194 = 194, v195 = 195, v196 = 196, v197 = 197, v198 = 198, v199 = 199;
  var v200 = 200, v201 = 201, v202 = 202, v203 = 203, v204 = 204, v205 = 205, v206 = 206, v207 = 207, v208 = 208, v209 = 209;
  var v210 = 210, v211 = 211, v212 = 212, v213 = 213, v214 = 214, v215 = 215, v216 = 216, v217 = 217, v218 = 218, v219 = 219;
  var v220 = 220, v221 = 221, v222 = 222, v223 = 223, v224 = 224, v225 = 225, v226 = 226, v227 = 227, v228 = 228, v229 = 229;
  var v230 = 230, v231 = 231, v232 = 232, v233 = 233, v234 = 234, v235 = 235, v236 = 236, v237 = 237, v238 = 238, v239 = 239;
  var v240 = 240, v241 = 241, v242 = 242, v243 = 243, v244 = 244, v245 = 245, v246 = 246, v247 = 247, v248 = 248, v249 = 249;
  var v250 = 250, v251 = 251, v252 = 252, v253 = 253, v254 = 254, v255 = 255, v256 = 256, v257 = 257, v258 = 258, v259 = 259;
  var v260 = 260, v261 = 261, v262 = 262, v263 = 263, v264 = 264, v265 = 265, v266 = 266, v267 = 267, v268 = 268, v269 = 269;
  var v270 = 270, v271 = 271, v272 = 272, v273 = 273, v274 = 274, v275 = 275, v276 = 276, v277 = 277, v278 = 278, v279 = 279;
  var keys = [];
  var d0 = 0, d1 = 0, c4 = 0;
  // Hold 20 outer temps live (4 nested for-in loops x 5 temps each) so the
  // 16-reg wide-mode short temp pool is exhausted and the inner GetPNameList,
  // IteratorBegin, and Call allocate wide (>= 256) temp registers.
  for (let _s0 in "x") {
    for (let _s1 in "x") {
      for (let _s2 in "x") {
        for (let _s3 in "x") {
          for (let k in "ab") {
            keys.push(k);
          }
          [d0, d1] = [10, 20, 30];
          c4 = add3(v1, v2, v3);
        }
      }
    }
  }
  return (
    keys.join(",") + "|" +
    (d0 + d1) + "|" +
    c4 + "|" +
    (v0 + v140 + v279)
  );
}
// Closing the unfinished pattern reads the source array from a wide register.
var ArrayIterProto = Object.getPrototypeOf([][Symbol.iterator]());
var remaining = [];
ArrayIterProto.return = function () {
  remaining.push(this.next().value);
  return this;
};
print("wideOps:", wideOps(), remaining.join(","));
// CHKOUT: wideOps: 0,1|30|321|419 30
delete ArrayIterProto.return;

// 2. Prototype getter on Object.prototype[0] saving `this` and throwing,
//    invoked via `arguments[0]` in a wide function called with 0 explicit args:
//    canonical short r5 (r_args) never spills, so arguments === savedReceiver!
var savedReceiver = null;
function wideArgsThrowingGetter() {
  var a0 = 0, a1 = 1, a2 = 2, a3 = 3, a4 = 4, a5 = 5, a6 = 6, a7 = 7, a8 = 8, a9 = 9;
  var a10 = 10, a11 = 11, a12 = 12, a13 = 13, a14 = 14, a15 = 15, a16 = 16, a17 = 17, a18 = 18, a19 = 19;
  var a20 = 20, a21 = 21, a22 = 22, a23 = 23, a24 = 24, a25 = 25, a26 = 26, a27 = 27, a28 = 28, a29 = 29;
  var a30 = 30, a31 = 31, a32 = 32, a33 = 33, a34 = 34, a35 = 35, a36 = 36, a37 = 37, a38 = 38, a39 = 39;
  var a40 = 40, a41 = 41, a42 = 42, a43 = 43, a44 = 44, a45 = 45, a46 = 46, a47 = 47, a48 = 48, a49 = 49;
  var a50 = 50, a51 = 51, a52 = 52, a53 = 53, a54 = 54, a55 = 55, a56 = 56, a57 = 57, a58 = 58, a59 = 59;
  var a60 = 60, a61 = 61, a62 = 62, a63 = 63, a64 = 64, a65 = 65, a66 = 66, a67 = 67, a68 = 68, a69 = 69;
  var a70 = 70, a71 = 71, a72 = 72, a73 = 73, a74 = 74, a75 = 75, a76 = 76, a77 = 77, a78 = 78, a79 = 79;
  var a80 = 80, a81 = 81, a82 = 82, a83 = 83, a84 = 84, a85 = 85, a86 = 86, a87 = 87, a88 = 88, a89 = 89;
  var a90 = 90, a91 = 91, a92 = 92, a93 = 93, a94 = 94, a95 = 95, a96 = 96, a97 = 97, a98 = 98, a99 = 99;
  var a100 = 100, a101 = 101, a102 = 102, a103 = 103, a104 = 104, a105 = 105, a106 = 106, a107 = 107, a108 = 108, a109 = 109;
  var a110 = 110, a111 = 111, a112 = 112, a113 = 113, a114 = 114, a115 = 115, a116 = 116, a117 = 117, a118 = 118, a119 = 119;
  var a120 = 120, a121 = 121, a122 = 122, a123 = 123, a124 = 124, a125 = 125, a126 = 126, a127 = 127, a128 = 128, a129 = 129;
  var a130 = 130, a131 = 131, a132 = 132, a133 = 133, a134 = 134, a135 = 135, a136 = 136, a137 = 137, a138 = 138, a139 = 139;
  var a140 = 140, a141 = 141, a142 = 142, a143 = 143, a144 = 144, a145 = 145, a146 = 146, a147 = 147, a148 = 148, a149 = 149;
  var a150 = 150, a151 = 151, a152 = 152, a153 = 153, a154 = 154, a155 = 155, a156 = 156, a157 = 157, a158 = 158, a159 = 159;
  var a160 = 160, a161 = 161, a162 = 162, a163 = 163, a164 = 164, a165 = 165, a166 = 166, a167 = 167, a168 = 168, a169 = 169;
  var a170 = 170, a171 = 171, a172 = 172, a173 = 173, a174 = 174, a175 = 175, a176 = 176, a177 = 177, a178 = 178, a179 = 179;
  var a180 = 180, a181 = 181, a182 = 182, a183 = 183, a184 = 184, a185 = 185, a186 = 186, a187 = 187, a188 = 188, a189 = 189;
  var a190 = 190, a191 = 191, a192 = 192, a193 = 193, a194 = 194, a195 = 195, a196 = 196, a197 = 197, a198 = 198, a199 = 199;
  var a200 = 200, a201 = 201, a202 = 202, a203 = 203, a204 = 204, a205 = 205, a206 = 206, a207 = 207, a208 = 208, a209 = 209;
  var a210 = 210, a211 = 211, a212 = 212, a213 = 213, a214 = 214, a215 = 215, a216 = 216, a217 = 217, a218 = 218, a219 = 219;
  var a220 = 220, a221 = 221, a222 = 222, a223 = 223, a224 = 224, a225 = 225, a226 = 226, a227 = 227, a228 = 228, a229 = 229;
  var a230 = 230, a231 = 231, a232 = 232, a233 = 233, a234 = 234, a235 = 235, a236 = 236, a237 = 237, a238 = 238, a239 = 239;
  var a240 = 240, a241 = 241, a242 = 242, a243 = 243, a244 = 244, a245 = 245, a246 = 246, a247 = 247, a248 = 248, a249 = 249;
  var a250 = 250, a251 = 251, a252 = 252, a253 = 253, a254 = 254, a255 = 255, a256 = 256, a257 = 257, a258 = 258, a259 = 259;
  var a260 = 260, a261 = 261, a262 = 262, a263 = 263, a264 = 264, a265 = 265, a266 = 266, a267 = 267, a268 = 268, a269 = 269;
  var a270 = 270, a271 = 271, a272 = 272, a273 = 273, a274 = 274, a275 = 275, a276 = 276, a277 = 277, a278 = 278, a279 = 279;
  var caught = "none";
  try {
    var x = arguments[0];
    caught = "unexpected:" + x;
  } catch (e) {
    caught = e;
  }
  return (arguments === savedReceiver) + ":" + caught + ":" + (a0 + a140 + a279);
}

Object.defineProperty(Object.prototype, "0", {
  configurable: true,
  get: function() {
    savedReceiver = this;
    throw "getter-boom";
  },
});
var wideArgsRes = wideArgsThrowingGetter();
delete Object.prototype[0];
print("wideArgs:", wideArgsRes);
// CHKOUT: wideArgs: true:getter-boom:419

// 3. 260-formal-parameter callee invoked with 260 arguments verifying
//    p254 (LoadParam 255), p255 (LoadParamLong 256), and p259 (LoadParamLong 260).
function wideParams(p0, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21, p22, p23, p24, p25, p26, p27, p28, p29, p30, p31, p32, p33, p34, p35, p36, p37, p38, p39, p40, p41, p42, p43, p44, p45, p46, p47, p48, p49, p50, p51, p52, p53, p54, p55, p56, p57, p58, p59, p60, p61, p62, p63, p64, p65, p66, p67, p68, p69, p70, p71, p72, p73, p74, p75, p76, p77, p78, p79, p80, p81, p82, p83, p84, p85, p86, p87, p88, p89, p90, p91, p92, p93, p94, p95, p96, p97, p98, p99, p100, p101, p102, p103, p104, p105, p106, p107, p108, p109, p110, p111, p112, p113, p114, p115, p116, p117, p118, p119, p120, p121, p122, p123, p124, p125, p126, p127, p128, p129, p130, p131, p132, p133, p134, p135, p136, p137, p138, p139, p140, p141, p142, p143, p144, p145, p146, p147, p148, p149, p150, p151, p152, p153, p154, p155, p156, p157, p158, p159, p160, p161, p162, p163, p164, p165, p166, p167, p168, p169, p170, p171, p172, p173, p174, p175, p176, p177, p178, p179, p180, p181, p182, p183, p184, p185, p186, p187, p188, p189, p190, p191, p192, p193, p194, p195, p196, p197, p198, p199, p200, p201, p202, p203, p204, p205, p206, p207, p208, p209, p210, p211, p212, p213, p214, p215, p216, p217, p218, p219, p220, p221, p222, p223, p224, p225, p226, p227, p228, p229, p230, p231, p232, p233, p234, p235, p236, p237, p238, p239, p240, p241, p242, p243, p244, p245, p246, p247, p248, p249, p250, p251, p252, p253, p254, p255, p256, p257, p258, p259) {
  var s = 0;
  s += p0 + p1 + p2 + p3 + p4 + p5 + p6 + p7 + p8 + p9;
  s += p10 + p11 + p12 + p13 + p14 + p15 + p16 + p17 + p18 + p19;
  s += p20 + p21 + p22 + p23 + p24 + p25 + p26 + p27 + p28 + p29;
  s += p30 + p31 + p32 + p33 + p34 + p35 + p36 + p37 + p38 + p39;
  s += p40 + p41 + p42 + p43 + p44 + p45 + p46 + p47 + p48 + p49;
  s += p50 + p51 + p52 + p53 + p54 + p55 + p56 + p57 + p58 + p59;
  s += p60 + p61 + p62 + p63 + p64 + p65 + p66 + p67 + p68 + p69;
  s += p70 + p71 + p72 + p73 + p74 + p75 + p76 + p77 + p78 + p79;
  s += p80 + p81 + p82 + p83 + p84 + p85 + p86 + p87 + p88 + p89;
  s += p90 + p91 + p92 + p93 + p94 + p95 + p96 + p97 + p98 + p99;
  s += p100 + p101 + p102 + p103 + p104 + p105 + p106 + p107 + p108 + p109;
  s += p110 + p111 + p112 + p113 + p114 + p115 + p116 + p117 + p118 + p119;
  s += p120 + p121 + p122 + p123 + p124 + p125 + p126 + p127 + p128 + p129;
  s += p130 + p131 + p132 + p133 + p134 + p135 + p136 + p137 + p138 + p139;
  s += p140 + p141 + p142 + p143 + p144 + p145 + p146 + p147 + p148 + p149;
  s += p150 + p151 + p152 + p153 + p154 + p155 + p156 + p157 + p158 + p159;
  s += p160 + p161 + p162 + p163 + p164 + p165 + p166 + p167 + p168 + p169;
  s += p170 + p171 + p172 + p173 + p174 + p175 + p176 + p177 + p178 + p179;
  s += p180 + p181 + p182 + p183 + p184 + p185 + p186 + p187 + p188 + p189;
  s += p190 + p191 + p192 + p193 + p194 + p195 + p196 + p197 + p198 + p199;
  s += p200 + p201 + p202 + p203 + p204 + p205 + p206 + p207 + p208 + p209;
  s += p210 + p211 + p212 + p213 + p214 + p215 + p216 + p217 + p218 + p219;
  s += p220 + p221 + p222 + p223 + p224 + p225 + p226 + p227 + p228 + p229;
  s += p230 + p231 + p232 + p233 + p234 + p235 + p236 + p237 + p238 + p239;
  s += p240 + p241 + p242 + p243 + p244 + p245 + p246 + p247 + p248 + p249;
  s += p250 + p251 + p252 + p253 + p254 + p255 + p256 + p257 + p258 + p259;
  return s;
}
print("wideParams:", wideParams(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174, 175, 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186, 187, 188, 189, 190, 191, 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 207, 208, 209, 210, 211, 212, 213, 214, 215, 216, 217, 218, 219, 220, 221, 222, 223, 224, 225, 226, 227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 239, 240, 241, 242, 243, 244, 245, 246, 247, 248, 249, 250, 251, 252, 253, 254, 255, 256, 257, 258, 259));
// CHKOUT: wideParams: 33670

// 4. Mid-function normal->wide retry (180 locals <= 220 starts in normal mode,
//    reserves a nested closure BEFORE overflowing nextReg >= 256, then retries
//    in wide mode reusing compiledChildIDs_ with zero duplicate ScopeEntry rows).
function midRetry() {
  var m0 = 0, m1 = 1, m2 = 2, m3 = 3, m4 = 4, m5 = 5, m6 = 6, m7 = 7, m8 = 8, m9 = 9;
  var m10 = 10, m11 = 11, m12 = 12, m13 = 13, m14 = 14, m15 = 15, m16 = 16, m17 = 17, m18 = 18, m19 = 19;
  var m20 = 20, m21 = 21, m22 = 22, m23 = 23, m24 = 24, m25 = 25, m26 = 26, m27 = 27, m28 = 28, m29 = 29;
  var m30 = 30, m31 = 31, m32 = 32, m33 = 33, m34 = 34, m35 = 35, m36 = 36, m37 = 37, m38 = 38, m39 = 39;
  var m40 = 40, m41 = 41, m42 = 42, m43 = 43, m44 = 44, m45 = 45, m46 = 46, m47 = 47, m48 = 48, m49 = 49;
  var m50 = 50, m51 = 51, m52 = 52, m53 = 53, m54 = 54, m55 = 55, m56 = 56, m57 = 57, m58 = 58, m59 = 59;
  var m60 = 60, m61 = 61, m62 = 62, m63 = 63, m64 = 64, m65 = 65, m66 = 66, m67 = 67, m68 = 68, m69 = 69;
  var m70 = 70, m71 = 71, m72 = 72, m73 = 73, m74 = 74, m75 = 75, m76 = 76, m77 = 77, m78 = 78, m79 = 79;
  var m80 = 80, m81 = 81, m82 = 82, m83 = 83, m84 = 84, m85 = 85, m86 = 86, m87 = 87, m88 = 88, m89 = 89;
  var m90 = 90, m91 = 91, m92 = 92, m93 = 93, m94 = 94, m95 = 95, m96 = 96, m97 = 97, m98 = 98, m99 = 99;
  var m100 = 100, m101 = 101, m102 = 102, m103 = 103, m104 = 104, m105 = 105, m106 = 106, m107 = 107, m108 = 108, m109 = 109;
  var m110 = 110, m111 = 111, m112 = 112, m113 = 113, m114 = 114, m115 = 115, m116 = 116, m117 = 117, m118 = 118, m119 = 119;
  var m120 = 120, m121 = 121, m122 = 122, m123 = 123, m124 = 124, m125 = 125, m126 = 126, m127 = 127, m128 = 128, m129 = 129;
  var m130 = 130, m131 = 131, m132 = 132, m133 = 133, m134 = 134, m135 = 135, m136 = 136, m137 = 137, m138 = 138, m139 = 139;
  var m140 = 140, m141 = 141, m142 = 142, m143 = 143, m144 = 144, m145 = 145, m146 = 146, m147 = 147, m148 = 148, m149 = 149;
  var m150 = 150, m151 = 151, m152 = 152, m153 = 153, m154 = 154, m155 = 155, m156 = 156, m157 = 157, m158 = 158, m159 = 159;
  var m160 = 160, m161 = 161, m162 = 162, m163 = 163, m164 = 164, m165 = 165, m166 = 166, m167 = 167, m168 = 168, m169 = 169;
  var m170 = 170, m171 = 171, m172 = 172, m173 = 173, m174 = 174, m175 = 175, m176 = 176, m177 = 177, m178 = 178, m179 = 179;
  function getM5() {
    return m5;
  }
  var big = ((m0 + 1) + ((m1 + 1) + ((m2 + 1) + ((m3 + 1) + ((m4 + 1) + ((m5 + 1) + ((m6 + 1) + ((m7 + 1) + ((m8 + 1) + ((m9 + 1) + ((m10 + 1) + ((m11 + 1) + ((m12 + 1) + ((m13 + 1) + ((m14 + 1) + ((m15 + 1) + ((m16 + 1) + ((m17 + 1) + ((m18 + 1) + ((m19 + 1) + ((m20 + 1) + ((m21 + 1) + ((m22 + 1) + ((m23 + 1) + ((m24 + 1) + ((m25 + 1) + ((m26 + 1) + ((m27 + 1) + ((m28 + 1) + ((m29 + 1) + ((m30 + 1) + ((m31 + 1) + ((m32 + 1) + ((m33 + 1) + ((m34 + 1) + ((m35 + 1) + ((m36 + 1) + ((m37 + 1) + ((m38 + 1) + ((m39 + 1) + ((m40 + 1) + ((m41 + 1) + ((m42 + 1) + ((m43 + 1) + ((m44 + 1) + ((m45 + 1) + ((m46 + 1) + ((m47 + 1) + ((m48 + 1) + ((m49 + 1) + ((m50 + 1) + ((m51 + 1) + ((m52 + 1) + ((m53 + 1) + ((m54 + 1) + ((m55 + 1) + ((m56 + 1) + ((m57 + 1) + ((m58 + 1) + ((m59 + 1) + ((m60 + 1) + ((m61 + 1) + ((m62 + 1) + ((m63 + 1) + ((m64 + 1) + ((m65 + 1) + ((m66 + 1) + ((m67 + 1) + ((m68 + 1) + ((m69 + 1) + ((m70 + 1) + ((m71 + 1) + ((m72 + 1) + ((m73 + 1) + ((m74 + 1) + ((m75 + 1) + ((m76 + 1) + ((m77 + 1) + ((m78 + 1) + ((m79 + 1) + ((m80 + 1) + ((m81 + 1) + ((m82 + 1) + ((m83 + 1) + ((m84 + 1) + ((m85 + 1) + ((m86 + 1) + ((m87 + 1) + ((m88 + 1) + ((m89 + 1) + 0))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))));
  return getM5() + ":" + big + ":" + (m0 + m90 + m179);
}
print("midRetry:", midRetry());
// CHKOUT: midRetry: 5:4095:269

// 5. Mid-expression overflow with r0 == globalObjReg_ (`(g && g)`, `(g ? 1 : 2)`)
//    and r0 == argsReg_ (`arguments[0]` in strict and sloppy functions) verifying
//    clean wide-mode retry without sentinel-0 assertion failures.
var g = 7;
function takeLast() {
  return arguments[arguments.length - 1];
}
function takeLastTwo() {
  return arguments[arguments.length - 2] + ":" + arguments[arguments.length - 1];
}

function midOverflowGlobal() {
  return takeLastTwo(
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    (g && g),
    (g ? 1 : 2)
  );
}
print("midOverflowGlobal:", midOverflowGlobal());
// CHKOUT: midOverflowGlobal: 7:1

function midOverflowArgsStrict() {
  "use strict";
  return takeLast(
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    arguments[0]
  );
}
print("midOverflowArgsStrict:", midOverflowArgsStrict(42));
// CHKOUT: midOverflowArgsStrict: 42

function midOverflowArgsSloppy() {
  return takeLast(
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    arguments[0]
  );
}
print("midOverflowArgsSloppy:", midOverflowArgsSloppy(99));
// CHKOUT: midOverflowArgsSloppy: 99

// 6. Mid-function overflow after duplicate-property object literal verifying
//    the warning is emitted EXACTLY once (not duplicated on normal->wide retry)
//    and literal buffers / shape table are restored cleanly (zero dead entries).
function midRetryDupWarn() {
  var o = { dup: 1, dup: 2 };
  var lit = { u: 10, v: 20 };
  var res = takeLast(
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g, g,
    o.dup + lit.u + lit.v
  );
  return res;
}
print("midRetryDupWarn:", midRetryDupWarn());
// CHKOUT: midRetryDupWarn: 32
// CHKWARN: warning: the property "dup" was set multiple times in the object definition.
// CHKWARN: note: The first definition was here.
// CHKWARN-NOT: warning: the property "dup" was set multiple times in the object definition.

// 7. Wide-mode LocalReg updates: void-context in-place Inc without ToNumeric,
//    self-assignment, throwing valueOf(), BigInt, const, MaybeInit TDZ, and
//    sloppy FunctionExprName.
function wideVoidInc(n) {
  var q0 = 0, q1 = 1, q2 = 2, q3 = 3, q4 = 4, q5 = 5, q6 = 6, q7 = 7, q8 = 8, q9 = 9;
  var q10 = 10, q11 = 11, q12 = 12, q13 = 13, q14 = 14, q15 = 15, q16 = 16, q17 = 17, q18 = 18, q19 = 19;
  var q20 = 20, q21 = 21, q22 = 22, q23 = 23, q24 = 24, q25 = 25, q26 = 26, q27 = 27, q28 = 28, q29 = 29;
  var q30 = 30, q31 = 31, q32 = 32, q33 = 33, q34 = 34, q35 = 35, q36 = 36, q37 = 37, q38 = 38, q39 = 39;
  var q40 = 40, q41 = 41, q42 = 42, q43 = 43, q44 = 44, q45 = 45, q46 = 46, q47 = 47, q48 = 48, q49 = 49;
  var q50 = 50, q51 = 51, q52 = 52, q53 = 53, q54 = 54, q55 = 55, q56 = 56, q57 = 57, q58 = 58, q59 = 59;
  var q60 = 60, q61 = 61, q62 = 62, q63 = 63, q64 = 64, q65 = 65, q66 = 66, q67 = 67, q68 = 68, q69 = 69;
  var q70 = 70, q71 = 71, q72 = 72, q73 = 73, q74 = 74, q75 = 75, q76 = 76, q77 = 77, q78 = 78, q79 = 79;
  var q80 = 80, q81 = 81, q82 = 82, q83 = 83, q84 = 84, q85 = 85, q86 = 86, q87 = 87, q88 = 88, q89 = 89;
  var q90 = 90, q91 = 91, q92 = 92, q93 = 93, q94 = 94, q95 = 95, q96 = 96, q97 = 97, q98 = 98, q99 = 99;
  var q100 = 100, q101 = 101, q102 = 102, q103 = 103, q104 = 104, q105 = 105, q106 = 106, q107 = 107, q108 = 108, q109 = 109;
  var q110 = 110, q111 = 111, q112 = 112, q113 = 113, q114 = 114, q115 = 115, q116 = 116, q117 = 117, q118 = 118, q119 = 119;
  var q120 = 120, q121 = 121, q122 = 122, q123 = 123, q124 = 124, q125 = 125, q126 = 126, q127 = 127, q128 = 128, q129 = 129;
  var q130 = 130, q131 = 131, q132 = 132, q133 = 133, q134 = 134, q135 = 135, q136 = 136, q137 = 137, q138 = 138, q139 = 139;
  var q140 = 140, q141 = 141, q142 = 142, q143 = 143, q144 = 144, q145 = 145, q146 = 146, q147 = 147, q148 = 148, q149 = 149;
  var q150 = 150, q151 = 151, q152 = 152, q153 = 153, q154 = 154, q155 = 155, q156 = 156, q157 = 157, q158 = 158, q159 = 159;
  var q160 = 160, q161 = 161, q162 = 162, q163 = 163, q164 = 164, q165 = 165, q166 = 166, q167 = 167, q168 = 168, q169 = 169;
  var q170 = 170, q171 = 171, q172 = 172, q173 = 173, q174 = 174, q175 = 175, q176 = 176, q177 = 177, q178 = 178, q179 = 179;
  var q180 = 180, q181 = 181, q182 = 182, q183 = 183, q184 = 184, q185 = 185, q186 = 186, q187 = 187, q188 = 188, q189 = 189;
  var q190 = 190, q191 = 191, q192 = 192, q193 = 193, q194 = 194, q195 = 195, q196 = 196, q197 = 197, q198 = 198, q199 = 199;
  var q200 = 200, q210 = 210, q220 = 220, q230 = 230, q240 = 240, q250 = 250, q260 = 260, q270 = 270;
  var q201 = 201, q202 = 202, q203 = 203, q204 = 204, q205 = 205, q206 = 206, q207 = 207, q208 = 208, q209 = 209;
  var q211 = 211, q212 = 212, q213 = 213, q214 = 214, q215 = 215, q216 = 216, q217 = 217, q218 = 218, q219 = 219;
  var q221 = 221, q222 = 222, q223 = 223, q224 = 224, q225 = 225, q226 = 226, q227 = 227, q228 = 228, q229 = 229;
  var q231 = 231, q232 = 232, q233 = 233, q234 = 234, q235 = 235, q236 = 236, q237 = 237, q238 = 238, q239 = 239;
  var q241 = 241, q242 = 242, q243 = 243, q244 = 244, q245 = 245, q246 = 246, q247 = 247, q248 = 248, q249 = 249;
  var q251 = 251, q252 = 252, q253 = 253, q254 = 254, q255 = 255, q256 = 256, q257 = 257, q258 = 258, q259 = 259;
  var i = 0;
  while (i < n) {
    i++;
  }
  return i + q0 + q259;
}
print("wideVoidInc:", wideVoidInc(5));
// CHKOUT: wideVoidInc: 264

function wideUpdateEdges(tdzCase) {
  var u0 = 0, u1 = 1, u2 = 2, u3 = 3, u4 = 4, u5 = 5, u6 = 6, u7 = 7, u8 = 8, u9 = 9;
  var u10 = 10, u11 = 11, u12 = 12, u13 = 13, u14 = 14, u15 = 15, u16 = 16, u17 = 17, u18 = 18, u19 = 19;
  var u20 = 20, u21 = 21, u22 = 22, u23 = 23, u24 = 24, u25 = 25, u26 = 26, u27 = 27, u28 = 28, u29 = 29;
  var u30 = 30, u31 = 31, u32 = 32, u33 = 33, u34 = 34, u35 = 35, u36 = 36, u37 = 37, u38 = 38, u39 = 39;
  var u40 = 40, u41 = 41, u42 = 42, u43 = 43, u44 = 44, u45 = 45, u46 = 46, u47 = 47, u48 = 48, u49 = 49;
  var u50 = 50, u51 = 51, u52 = 52, u53 = 53, u54 = 54, u55 = 55, u56 = 56, u57 = 57, u58 = 58, u59 = 59;
  var u60 = 60, u61 = 61, u62 = 62, u63 = 63, u64 = 64, u65 = 65, u66 = 66, u67 = 67, u68 = 68, u69 = 69;
  var u70 = 70, u71 = 71, u72 = 72, u73 = 73, u74 = 74, u75 = 75, u76 = 76, u77 = 77, u78 = 78, u79 = 79;
  var u80 = 80, u81 = 81, u82 = 82, u83 = 83, u84 = 84, u85 = 85, u86 = 86, u87 = 87, u88 = 88, u89 = 89;
  var u90 = 90, u91 = 91, u92 = 92, u93 = 93, u94 = 94, u95 = 95, u96 = 96, u97 = 97, u98 = 98, u99 = 99;
  var u100 = 100, u101 = 101, u102 = 102, u103 = 103, u104 = 104, u105 = 105, u106 = 106, u107 = 107, u108 = 108, u109 = 109;
  var u110 = 110, u111 = 111, u112 = 112, u113 = 113, u114 = 114, u115 = 115, u116 = 116, u117 = 117, u118 = 118, u119 = 119;
  var u120 = 120, u121 = 121, u122 = 122, u123 = 123, u124 = 124, u125 = 125, u126 = 126, u127 = 127, u128 = 128, u129 = 129;
  var u130 = 130, u131 = 131, u132 = 132, u133 = 133, u134 = 134, u135 = 135, u136 = 136, u137 = 137, u138 = 138, u139 = 139;
  var u140 = 140, u141 = 141, u142 = 142, u143 = 143, u144 = 144, u145 = 145, u146 = 146, u147 = 147, u148 = 148, u149 = 149;
  var u150 = 150, u151 = 151, u152 = 152, u153 = 153, u154 = 154, u155 = 155, u156 = 156, u157 = 157, u158 = 158, u159 = 159;
  var u160 = 160, u161 = 161, u162 = 162, u163 = 163, u164 = 164, u165 = 165, u166 = 166, u167 = 167, u168 = 168, u169 = 169;
  var u170 = 170, u171 = 171, u172 = 172, u173 = 173, u174 = 174, u175 = 175, u176 = 176, u177 = 177, u178 = 178, u179 = 179;
  var u180 = 180, u181 = 181, u182 = 182, u183 = 183, u184 = 184, u185 = 185, u186 = 186, u187 = 187, u188 = 188, u189 = 189;
  var u190 = 190, u191 = 191, u192 = 192, u193 = 193, u194 = 194, u195 = 195, u196 = 196, u197 = 197, u198 = 198, u199 = 199;
  var u200 = 200, u201 = 201, u202 = 202, u203 = 203, u204 = 204, u205 = 205, u206 = 206, u207 = 207, u208 = 208, u209 = 209;
  var u210 = 210, u211 = 211, u212 = 212, u213 = 213, u214 = 214, u215 = 215, u216 = 216, u217 = 217, u218 = 218, u219 = 219;
  var u220 = 220, u221 = 221, u222 = 222, u223 = 223, u224 = 224, u225 = 225, u226 = 226, u227 = 227, u228 = 228, u229 = 229;
  var u230 = 230, u231 = 231, u232 = 232, u233 = 233, u234 = 234, u235 = 235, u236 = 236, u237 = 237, u238 = 238, u239 = 239;
  var u240 = 240, u241 = 241, u242 = 242, u243 = 243, u244 = 244, u245 = 245, u246 = 246, u247 = 247, u248 = 248, u249 = 249;
  var u250 = 250, u251 = 251, u252 = 252, u253 = 253, u254 = 254, u255 = 255, u256 = 256, u257 = 257, u258 = 258, u259 = 259;

  var i = 5;
  i = i++;
  var r1 = i;
  i = ++i;
  var r2 = i;
  var j = i++;
  var r3 = j + ":" + i;

  var origX = Object();
  origX.valueOf = function() {
    throw "wboom";
  };
  var x = origX;
  var y = 321;
  var e1 = "none";
  try {
    x++;
  } catch (e) {
    e1 = e;
  }
  var e2 = "none";
  try {
    y = x++;
  } catch (e) {
    e2 = e;
  }
  var e3 = "none";
  try {
    y = ++x;
  } catch (e) {
    e3 = e;
  }
  var rThrow = e1 + ":" + e2 + ":" + e3 + ":" + (x === origX) + ":" + y;

  var bi = 20n;
  bi++;
  var biOld = bi++;
  var biPre = ++bi;
  bi = bi++;
  var rBig = biOld + ":" + biPre + ":" + bi;

  const c = 9;
  var cErr1 = "none";
  try {
    c++;
  } catch (e) {
    cErr1 = e.name;
  }
  var cErr2 = "none";
  try {
    ++c;
  } catch (e) {
    cErr2 = e.name;
  }
  var rConst = cErr1 + ":" + cErr2 + ":" + c;

  var rTdz = "none";
  try {
    switch (tdzCase) {
      case 0:
        let z = 10;
      case 1:
        z++;
        rTdz = "" + z;
        break;
      case 2:
        rTdz = "" + (z++);
        break;
    }
  } catch (e) {
    rTdz = e.name;
  }

  return (
    r1 + "|" + r2 + "|" + r3 + "|" + rThrow + "|" +
    rBig + "|" + rConst + "|" + rTdz + "|" + (u0 + u259)
  );
}
print("wideUpdateEdges0:", wideUpdateEdges(0));
// CHKOUT: wideUpdateEdges0: 5|6|6:7|wboom:wboom:wboom:true:321|21:23:23|TypeError:TypeError:9|11|259
print("wideUpdateEdges1:", wideUpdateEdges(1));
// CHKOUT: wideUpdateEdges1: 5|6|6:7|wboom:wboom:wboom:true:321|21:23:23|TypeError:TypeError:9|ReferenceError|259
print("wideUpdateEdges2:", wideUpdateEdges(2));
// CHKOUT: wideUpdateEdges2: 5|6|6:7|wboom:wboom:wboom:true:321|21:23:23|TypeError:TypeError:9|ReferenceError|259

var wideSloppyFE = function wf(n) {
  var f0 = 0, f1 = 1, f2 = 2, f3 = 3, f4 = 4, f5 = 5, f6 = 6, f7 = 7, f8 = 8, f9 = 9;
  var f10 = 10, f11 = 11, f12 = 12, f13 = 13, f14 = 14, f15 = 15, f16 = 16, f17 = 17, f18 = 18, f19 = 19;
  var f20 = 20, f21 = 21, f22 = 22, f23 = 23, f24 = 24, f25 = 25, f26 = 26, f27 = 27, f28 = 28, f29 = 29;
  var f30 = 30, f31 = 31, f32 = 32, f33 = 33, f34 = 34, f35 = 35, f36 = 36, f37 = 37, f38 = 38, f39 = 39;
  var f40 = 40, f41 = 41, f42 = 42, f43 = 43, f44 = 44, f45 = 45, f46 = 46, f47 = 47, f48 = 48, f49 = 49;
  var f50 = 50, f51 = 51, f52 = 52, f53 = 53, f54 = 54, f55 = 55, f56 = 56, f57 = 57, f58 = 58, f59 = 59;
  var f60 = 60, f61 = 61, f62 = 62, f63 = 63, f64 = 64, f65 = 65, f66 = 66, f67 = 67, f68 = 68, f69 = 69;
  var f70 = 70, f71 = 71, f72 = 72, f73 = 73, f74 = 74, f75 = 75, f76 = 76, f77 = 77, f78 = 78, f79 = 79;
  var f80 = 80, f81 = 81, f82 = 82, f83 = 83, f84 = 84, f85 = 85, f86 = 86, f87 = 87, f88 = 88, f89 = 89;
  var f90 = 90, f91 = 91, f92 = 92, f93 = 93, f94 = 94, f95 = 95, f96 = 96, f97 = 97, f98 = 98, f99 = 99;
  var f100 = 100, f101 = 101, f102 = 102, f103 = 103, f104 = 104, f105 = 105, f106 = 106, f107 = 107, f108 = 108, f109 = 109;
  var f110 = 110, f111 = 111, f112 = 112, f113 = 113, f114 = 114, f115 = 115, f116 = 116, f117 = 117, f118 = 118, f119 = 119;
  var f120 = 120, f121 = 121, f122 = 122, f123 = 123, f124 = 124, f125 = 125, f126 = 126, f127 = 127, f128 = 128, f129 = 129;
  var f130 = 130, f131 = 131, f132 = 132, f133 = 133, f134 = 134, f135 = 135, f136 = 136, f137 = 137, f138 = 138, f139 = 139;
  var f140 = 140, f141 = 141, f142 = 142, f143 = 143, f144 = 144, f145 = 145, f146 = 146, f147 = 147, f148 = 148, f149 = 149;
  var f150 = 150, f151 = 151, f152 = 152, f153 = 153, f154 = 154, f155 = 155, f156 = 156, f157 = 157, f158 = 158, f159 = 159;
  var f160 = 160, f161 = 161, f162 = 162, f163 = 163, f164 = 164, f165 = 165, f166 = 166, f167 = 167, f168 = 168, f169 = 169;
  var f170 = 170, f171 = 171, f172 = 172, f173 = 173, f174 = 174, f175 = 175, f176 = 176, f177 = 177, f178 = 178, f179 = 179;
  var f180 = 180, f181 = 181, f182 = 182, f183 = 183, f184 = 184, f185 = 185, f186 = 186, f187 = 187, f188 = 188, f189 = 189;
  var f190 = 190, f191 = 191, f192 = 192, f193 = 193, f194 = 194, f195 = 195, f196 = 196, f197 = 197, f198 = 198, f199 = 199;
  var f200 = 200, f201 = 201, f202 = 202, f203 = 203, f204 = 204, f205 = 205, f206 = 206, f207 = 207, f208 = 208, f209 = 209;
  var f210 = 210, f211 = 211, f212 = 212, f213 = 213, f214 = 214, f215 = 215, f216 = 216, f217 = 217, f218 = 218, f219 = 219;
  var f220 = 220, f221 = 221, f222 = 222, f223 = 223, f224 = 224, f225 = 225, f226 = 226, f227 = 227, f228 = 228, f229 = 229;
  var f230 = 230, f231 = 231, f232 = 232, f233 = 233, f234 = 234, f235 = 235, f236 = 236, f237 = 237, f238 = 238, f239 = 239;
  var f240 = 240, f241 = 241, f242 = 242, f243 = 243, f244 = 244, f245 = 245, f246 = 246, f247 = 247, f248 = 248, f249 = 249;
  var f250 = 250, f251 = 251, f252 = 252, f253 = 253, f254 = 254, f255 = 255, f256 = 256, f257 = 257, f258 = 258, f259 = 259;
  var old = wf++;
  var pre = ++wf;
  wf++;
  return (
    (typeof wf) + ":" + isNaN(old) + ":" + isNaN(pre) + ":" +
    (f0 + f259) + ":" + (n > 0 ? wf(n - 1) : "done")
  );
};
print("wideSloppyFE:", wideSloppyFE(1));
// CHKOUT: wideSloppyFE: function:true:true:259:function:true:true:259:done

// 8. Wide-mode constPrologue_ 24-register pool exhaustion (> 24 distinct loop
//    constants + GetGlobalObject) verifying clean fallback to inline LoadConst*.
function widePrologueExhaust() {
  var w0 = 0, w1 = 1, w2 = 2, w3 = 3, w4 = 4, w5 = 5, w6 = 6, w7 = 7, w8 = 8, w9 = 9;
  var w10 = 10, w11 = 11, w12 = 12, w13 = 13, w14 = 14, w15 = 15, w16 = 16, w17 = 17, w18 = 18, w19 = 19;
  var w20 = 20, w21 = 21, w22 = 22, w23 = 23, w24 = 24, w25 = 25, w26 = 26, w27 = 27, w28 = 28, w29 = 29;
  var w30 = 30, w31 = 31, w32 = 32, w33 = 33, w34 = 34, w35 = 35, w36 = 36, w37 = 37, w38 = 38, w39 = 39;
  var w40 = 40, w41 = 41, w42 = 42, w43 = 43, w44 = 44, w45 = 45, w46 = 46, w47 = 47, w48 = 48, w49 = 49;
  var w50 = 50, w51 = 51, w52 = 52, w53 = 53, w54 = 54, w55 = 55, w56 = 56, w57 = 57, w58 = 58, w59 = 59;
  var w60 = 60, w61 = 61, w62 = 62, w63 = 63, w64 = 64, w65 = 65, w66 = 66, w67 = 67, w68 = 68, w69 = 69;
  var w70 = 70, w71 = 71, w72 = 72, w73 = 73, w74 = 74, w75 = 75, w76 = 76, w77 = 77, w78 = 78, w79 = 79;
  var w80 = 80, w81 = 81, w82 = 82, w83 = 83, w84 = 84, w85 = 85, w86 = 86, w87 = 87, w88 = 88, w89 = 89;
  var w90 = 90, w91 = 91, w92 = 92, w93 = 93, w94 = 94, w95 = 95, w96 = 96, w97 = 97, w98 = 98, w99 = 99;
  var w100 = 100, w101 = 101, w102 = 102, w103 = 103, w104 = 104, w105 = 105, w106 = 106, w107 = 107, w108 = 108, w109 = 109;
  var w110 = 110, w111 = 111, w112 = 112, w113 = 113, w114 = 114, w115 = 115, w116 = 116, w117 = 117, w118 = 118, w119 = 119;
  var w120 = 120, w121 = 121, w122 = 122, w123 = 123, w124 = 124, w125 = 125, w126 = 126, w127 = 127, w128 = 128, w129 = 129;
  var w130 = 130, w131 = 131, w132 = 132, w133 = 133, w134 = 134, w135 = 135, w136 = 136, w137 = 137, w138 = 138, w139 = 139;
  var w140 = 140, w141 = 141, w142 = 142, w143 = 143, w144 = 144, w145 = 145, w146 = 146, w147 = 147, w148 = 148, w149 = 149;
  var w150 = 150, w151 = 151, w152 = 152, w153 = 153, w154 = 154, w155 = 155, w156 = 156, w157 = 157, w158 = 158, w159 = 159;
  var w160 = 160, w161 = 161, w162 = 162, w163 = 163, w164 = 164, w165 = 165, w166 = 166, w167 = 167, w168 = 168, w169 = 169;
  var w170 = 170, w171 = 171, w172 = 172, w173 = 173, w174 = 174, w175 = 175, w176 = 176, w177 = 177, w178 = 178, w179 = 179;
  var w180 = 180, w181 = 181, w182 = 182, w183 = 183, w184 = 184, w185 = 185, w186 = 186, w187 = 187, w188 = 188, w189 = 189;
  var w190 = 190, w191 = 191, w192 = 192, w193 = 193, w194 = 194, w195 = 195, w196 = 196, w197 = 197, w198 = 198, w199 = 199;
  var w200 = 200, w201 = 201, w202 = 202, w203 = 203, w204 = 204, w205 = 205, w206 = 206, w207 = 207, w208 = 208, w209 = 209;
  var w210 = 210, w211 = 211, w212 = 212, w213 = 213, w214 = 214, w215 = 215, w216 = 216, w217 = 217, w218 = 218, w219 = 219;
  var w220 = 220, w221 = 221, w222 = 222, w223 = 223, w224 = 224, w225 = 225, w226 = 226, w227 = 227, w228 = 228, w229 = 229;
  var w230 = 230, w231 = 231, w232 = 232, w233 = 233, w234 = 234, w235 = 235, w236 = 236, w237 = 237, w238 = 238, w239 = 239;
  var w240 = 240, w241 = 241, w242 = 242, w243 = 243, w244 = 244, w245 = 245, w246 = 246, w247 = 247, w248 = 248, w249 = 249;
  var w250 = 250, w251 = 251, w252 = 252, w253 = 253, w254 = 254, w255 = 255, w256 = 256, w257 = 257, w258 = 258, w259 = 259;
  var w260 = 260, w261 = 261, w262 = 262, w263 = 263, w264 = 264, w265 = 265, w266 = 266, w267 = 267, w268 = 268, w269 = 269;
  var w270 = 270, w271 = 271, w272 = 272, w273 = 273, w274 = 274, w275 = 275, w276 = 276, w277 = 277, w278 = 278, w279 = 279;
  var total = 0;
  for (var k = 0; k < 3; k++) {
    total += g;
    total += 1001;
    total += 1002;
    total += 1003;
    total += 1004;
    total += 1005;
    total += 1006;
    total += 1007;
    total += 1008;
    total += 1009;
    total += 1010;
    total += 1011;
    total += 1012;
    total += 1013;
    total += 1014;
    total += 1015;
    total += 1016;
    total += 1017;
    total += 1018;
    total += 1019;
    total += 1020;
    total += 1021;
    total += 1022;
    total += 1023;
    total += 1024;
    total += 1025;
    total += 1026;
    total += 1027;
    total += 1028;
    total += 1029;
    total += 1030;
  }
  return total + w0 + w140 + w279;
}
print("widePrologueExhaust:", widePrologueExhaust());
// CHKOUT: widePrologueExhaust: 91835

// CHKBC: Shape table count: 3
// CHKBC: Function<wideOps>(1 params,
// CHKBC-NOT: Call4
// CHKBC: GetGlobalObject {{r([5-9]|1[0-9]|2[0-8])}}
// CHKBC: LoadConstString {{r[0-4]}}, "ab"
// CHKBC: MovLong [[BASE_S:r[0-4]]], [[BASE_W:r(25[6-9]|2[6-9][0-9]|[3-9][0-9][0-9])]]
// CHKBC-NEXT: MovLong [[IDX_S:r[0-4]]], [[IDX_W:r(25[6-9]|2[6-9][0-9]|[3-9][0-9][0-9])]]
// CHKBC-NEXT: MovLong [[SIZE_S:r[0-4]]], [[SIZE_W:r(25[6-9]|2[6-9][0-9]|[3-9][0-9][0-9])]]
// CHKBC-NEXT: GetPNameList [[ITER_S:r[0-4]]], [[BASE_S]], [[IDX_S]], [[SIZE_S]]
// CHKBC-NEXT: MovLong [[BASE_W]], [[BASE_S]]
// CHKBC-NEXT: MovLong [[IDX_W]], [[IDX_S]]
// CHKBC-NEXT: MovLong [[SIZE_W]], [[SIZE_S]]
// CHKBC-NEXT: MovLong [[ITER_W:r(25[6-9]|2[6-9][0-9]|[3-9][0-9][0-9])]], [[ITER_S]]

// CHKBC: NewArrayWithBuffer
// CHKBC-NEXT: MovLong [[ARR_W:r(25[6-9]|2[6-9][0-9]|[3-9][0-9][0-9])]], r0
// CHKBC-NEXT: MovLong [[SRC_W:r(25[6-9]|2[6-9][0-9]|[3-9][0-9][0-9])]], [[ARR_W]]
// CHKBC-NOT: MovLong r0, r{{(25[6-9]|2[6-9][0-9]|[3-9][0-9][0-9])}}
// CHKBC-NEXT: MovLong [[SRC_S:r[0-4]]], [[SRC_W]]
// CHKBC-NEXT: IteratorBegin [[ITB_S:r[0-4]]], [[SRC_S]]
// CHKBC-NEXT: MovLong [[SRC_W]], [[SRC_S]]
// CHKBC-NEXT: MovLong [[ITB_W:r(25[6-9]|2[6-9][0-9]|[3-9][0-9][0-9])]], [[ITB_S]]
// CHKBC: JmpUndefinedLong L{{[0-9]+}}, r{{[0-4]}}
// CHKBC-NEXT: MovLong [[CIT_S:r[0-4]]], [[ITB_W]]
// CHKBC-NEXT: MovLong [[CSRC_S:r[0-4]]], [[SRC_W]]
// CHKBC-NEXT: IteratorClose [[CIT_S]], [[CSRC_S]], 0

// CHKBC-NOT: Call4
// CHKBC: Call {{r[0-4]}}, {{r[0-4]}}, 4

// CHKBC: Function<wideArgsThrowingGetter>(1 params,
// CHKBC: LoadConstUndefined r5
// CHKBC: GetArgumentsPropByValLoose {{r[0-4]}}, {{r[0-9]+}}, r5
// CHKBC: ReifyArgumentsLoose r5

// CHKBC: Function<wideParams>(261 params,
// CHKBC: LoadParam {{r[0-4]}}, 255
// CHKBC-NEXT: MovLong {{r(25[6-9]|2[6-9][0-9]|[3-9][0-9][0-9])}}, {{r[0-4]}}
// CHKBC: LoadParamLong {{r[0-4]}}, 256
// CHKBC-NEXT: MovLong {{r(25[6-9]|2[6-9][0-9]|[3-9][0-9][0-9])}}, {{r[0-4]}}
// CHKBC: LoadParamLong {{r[0-4]}}, 260
// CHKBC-NEXT: MovLong {{r(25[6-9]|2[6-9][0-9]|[3-9][0-9][0-9])}}, {{r[0-4]}}

// CHKBC: Function<midRetry>(1 params, {{2[6-9][0-9]|[3-9][0-9][0-9]}} registers,

// CHKBC: Function<wideVoidInc>(2 params,
// CHKBC-NOT: ToNumeric
// CHKBC: JNotLessLong
// CHKBC-NEXT: MovLong [[INC_IN:r[0-4]]], [[I_WIDE:r(25[6-9]|2[6-9][0-9]|[3-9][0-9][0-9])]]
// CHKBC-NEXT: Inc [[INC_OUT:r[0-4]]], [[INC_IN]]
// CHKBC-NEXT: MovLong [[I_WIDE]], [[INC_OUT]]

// CHKBC: Function<widePrologueExhaust>(1 params,
// CHKBC: GetGlobalObject {{r([5-9]|1[0-9]|2[0-8])}}
// CHKBC: LoadConstInt {{r([5-9]|1[0-9]|2[0-8])}}, 1001
// CHKBC: LoadConstInt r28, 1021
// CHKBC: JNotLessLong
// CHKBC: LoadConstInt {{r(29|3[0-9]|4[0-4])}}, 1022
// CHKBC: LoadConstInt {{r(29|3[0-9]|4[0-4])}}, 1030

// CHKBC: Function<getM5>(1 params,
// CHKBC-NOT: Function<getM5>

/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck %s
// RUN: %hermes -Od -lazy -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck %s
// RUN: %hermes -Od -eager -Xg3 -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck %s
// RUN: %hermes -Od -lazy -Xg3 -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck %s
// RUN: %hermes -Od -Xdirect-force-fallback-generators -eager -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck %s
// RUN: %hermes -Od -Xdirect-force-fallback-generators -lazy -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck %s

// 1. Lazy class constructors & methods (bodies > 200 B so isLazyFunctionBody
//    is true under -lazy), including lazy MethodDefinition re-parsing.
function testLazyClassMethods() {
  const padOuter = "padding inside testLazyClassMethods so enclosing scope is large";
  class LazyBase {
    constructor(seed) {
      const p0 = "padding inside lazy Base constructor body to exceed 200 bytes";
      const p1 = "more padding inside lazy Base constructor body cleanly";
      const p2 = "even more padding inside lazy Base constructor body";
      this.seed = p0.length > 0 && p1.length > 0 && p2.length > 0 ? seed : 0;
    }
    baseMethod(k) {
      const p0 = "padding inside lazy Base method body to exceed 200 bytes";
      const p1 = "more padding inside lazy Base method body cleanly";
      const p2 = "even more padding inside lazy Base method body";
      return p0.length > 0 && p1.length > 0 && p2.length > 0
        ? this.seed * k
        : 0;
    }
  }

  class LazySub extends LazyBase {
    #priv = 10;
    constructor(seed, extra) {
      const p0 = "padding inside lazy Derived constructor body to exceed 200B";
      const p1 = "more padding inside lazy Derived constructor body cleanly";
      const p2 = "even more padding inside lazy Derived constructor body";
      super(p0.length > 0 && p1.length > 0 && p2.length > 0 ? seed : 0);
      this.extra = extra;
    }
    #lazyPrivMethod(n) {
      const p0 = "padding inside lazy private method body to exceed 200 bytes";
      const p1 = "more padding inside lazy private method body cleanly";
      const p2 = "even more padding inside lazy private method body";
      return p0.length > 0 && p1.length > 0 && p2.length > 0
        ? this.#priv + n
        : 0;
    }
    get lazyGetter() {
      const p0 = "padding inside lazy getter body to exceed 200 bytes cleanly";
      const p1 = "more padding inside lazy getter body cleanly";
      const p2 = "even more padding inside lazy getter body";
      return p0.length > 0 && p1.length > 0 && p2.length > 0
        ? this.#lazyPrivMethod(this.extra)
        : 0;
    }
    compute(k) {
      const p0 = "padding inside lazy compute method body to exceed 200 bytes";
      const p1 = "more padding inside lazy compute method body cleanly";
      const p2 = "even more padding inside lazy compute method body";
      return p0.length > 0 && p1.length > 0 && p2.length > 0
        ? super.baseMethod(k) + this.lazyGetter
        : 0;
    }
    static lazyStatic(x) {
      const p0 = "padding inside lazy static method body to exceed 200 bytes";
      const p1 = "more padding inside lazy static method body cleanly";
      const p2 = "even more padding inside lazy static method body";
      return p0.length > 0 && p1.length > 0 && p2.length > 0 ? x + 100 : 0;
    }
  }

  let s = new LazySub(7, 5);
  return padOuter.length > 0 ? s.compute(3) + ":" + LazySub.lazyStatic(23) : "";
}
print("lazy-class:", testLazyClassMethods());
// CHECK: lazy-class: 36:123

// 2. Direct class containing `async` & `function*` methods reading/writing
//    Direct private fields, private methods, standalone private getters,
//    standalone private setters (P2), getter/setter pairs, `#x in this`,
//    `super.prop`, plus an `async` arrow inside a Direct derived constructor
//    calling `super()`.
class BridgeBase {
  constructor(v) {
    this.base = v;
    this._sp = 10;
  }
  get sp() {
    return this._sp;
  }
  set sp(v) {
    this._sp = v;
  }
}

class BridgeSub extends BridgeBase {
  #val = 5;
  #sink = 0;
  #gsVal = 100;

  constructor(v, deferSuper) {
    if (deferSuper) {
      const initAsync = async () => {
        await Promise.resolve();
        super(v);
        return this.base + this.#val;
      };
      return { deferred: initAsync };
    }
    super(v);
  }

  #mul(k) {
    return this.#val * k;
  }
  get #getOnly() {
    return this.#val + 2;
  }
  set #setOnly(v) {
    this.#sink = v;
  }
  get #gs() {
    return this.#gsVal;
  }
  set #gs(v) {
    this.#gsVal = v;
  }

  // Eager async method hitting all bridged private slots & super.prop.
  async asyncExercise(k) {
    await Promise.resolve();
    this.#val += 3; // 8
    this.#setOnly = 42;
    const g = this.#getOnly; // 10
    const m = this.#mul(k); // 8 * k
    const gs0 = this.#gs; // 100
    this.#gs = 111;
    const gs1 = this.#gs; // 111
    const hasF = #val in this;
    const hasM = #mul in this;
    const hasS = #setOnly in this;
    const sp0 = super.sp;
    super.sp = 25;
    const sp1 = super["sp"];
    return [
      this.#val,
      this.#sink,
      g,
      m,
      gs0,
      gs1,
      hasF,
      hasM,
      hasS,
      sp0,
      sp1,
    ].join(",");
  }

  // Lazy generator method (> 200B) hitting bridged private slots & super.prop.
  *genExercise(step) {
    const p0 = "padding inside lazy generator method to exceed 200 bytes";
    const p1 = "more padding inside lazy generator method for lazy IR fallback";
    const p2 = "even more padding inside lazy generator method body";
    if (p0.length + p1.length + p2.length === 0) return;
    this.#setOnly = this.#sink + step;
    yield this.#sink;
    yield this.#mul(2);
    yield this.#getOnly;
    this.#gs = this.#gs + step;
    yield this.#gs;
    yield (#gs in this) + ":" + super.sp;
  }
}

// 3. Wide-mode (> 256 locals) function creating:
//    - multiple sibling base & derived classes (including sibling classes
//      inside loops at the same depth per P9),
//    - mid-function normal->wide retry reading ClassExprName & private names
//      inside computed keys (P4),
//    - wide CreateDerivedClass, PutByValWithReceiver, GetByIdWithReceiverLong,
//      GetOwnPrivateBySym, PutOwnPrivateBySym, PrivateIsIn, CreateThisForSuper,
//      and wide `super(...)` with > 255 args!
function testMidFunctionRetryClass() {
  // 200 locals so fixedLocalEnd_ <= 220 and the function genuinely starts in
  // normal mode, emits same-function ClassExprName & private-name expressions
  // inside computed keys, then overflows >= 256 regs mid-function AFTER the
  // classes via 14 nested for-in loops, triggering normal->wide retry and
  // envDeclStorage_ repopulation (P4).
  var r0=0,r1=1,r2=2,r3=3,r4=4,r5=5,r6=6,r7=7,r8=8,r9=9;
  var r10=10,r11=11,r12=12,r13=13,r14=14,r15=15,r16=16,r17=17,r18=18,r19=19;
  var r20=20,r21=21,r22=22,r23=23,r24=24,r25=25,r26=26,r27=27,r28=28,r29=29;
  var r30=30,r31=31,r32=32,r33=33,r34=34,r35=35,r36=36,r37=37,r38=38,r39=39;
  var r40=40,r41=41,r42=42,r43=43,r44=44,r45=45,r46=46,r47=47,r48=48,r49=49;
  var r50=50,r51=51,r52=52,r53=53,r54=54,r55=55,r56=56,r57=57,r58=58,r59=59;
  var r60=60,r61=61,r62=62,r63=63,r64=64,r65=65,r66=66,r67=67,r68=68,r69=69;
  var r70=70,r71=71,r72=72,r73=73,r74=74,r75=75,r76=76,r77=77,r78=78,r79=79;
  var r80=80,r81=81,r82=82,r83=83,r84=84,r85=85,r86=86,r87=87,r88=88,r89=89;
  var r90=90,r91=91,r92=92,r93=93,r94=94,r95=95,r96=96,r97=97,r98=98,r99=99;
  var r100=100,r101=101,r102=102,r103=103,r104=104,r105=105,r106=106,r107=107,r108=108,r109=109;
  var r110=110,r111=111,r112=112,r113=113,r114=114,r115=115,r116=116,r117=117,r118=118,r119=119;
  var r120=120,r121=121,r122=122,r123=123,r124=124,r125=125,r126=126,r127=127,r128=128,r129=129;
  var r130=130,r131=131,r132=132,r133=133,r134=134,r135=135,r136=136,r137=137,r138=138,r139=139;
  var r140=140,r141=141,r142=142,r143=143,r144=144,r145=145,r146=146,r147=147,r148=148,r149=149;
  var r150=150,r151=151,r152=152,r153=153,r154=154,r155=155,r156=156,r157=157,r158=158,r159=159;
  var r160=160,r161=161,r162=162,r163=163,r164=164,r165=165,r166=166,r167=167,r168=168,r169=169;
  var r170=170,r171=171,r172=172,r173=173,r174=174,r175=175,r176=176,r177=177,r178=178,r179=179;
  var r180=180,r181=181,r182=182,r183=183,r184=184,r185=185,r186=186,r187=187,r188=188,r189=189;
  var r190=190,r191=191,r192=192,r193=193,r194=194,r195=195,r196=196,r197=197,r198=198,r199=199;

  // Same-function ClassExprName computed-key TDZ read and same-function
  // private-name expression so envDeclStorage_ repopulation on normal->wide
  // retry is directly exercised.
  let tdzHit = false;
  try {
    void (class RetryTDZ {
      [RetryTDZ]() {}
    });
  } catch (e) {
    tdzHit = e instanceof ReferenceError;
  }
  let privInCompKey = false;
  const Cls = class RetryC {
    #p = 9;
    m1() {
      return this.#p;
    }
    [((privInCompKey = !(#p in {})), "m2")]() {
      return RetryC === Cls;
    }
  };

  // Exhaust remaining normal registers mid-function AFTER the classes via 14
  // nested for-in loops (14 * ~4 live temps = ~56 live temps -> > 256 regs)
  // while keeping fixedLocalEnd_ <= 220.
  let acc = 0;
  let k;
  for (k in "x") {
    for (k in "x") {
      for (k in "x") {
        for (k in "x") {
          for (k in "x") {
            for (k in "x") {
              for (k in "x") {
                for (k in "x") {
                  for (k in "x") {
                    for (k in "x") {
                      for (k in "x") {
                        for (k in "x") {
                          for (k in "x") {
                            for (k in "x") {
                              acc += r0 + r100 + r199;
                            }
                          }
                        }
                      }
                    }
                  }
                }
              }
            }
          }
        }
      }
    }
  }
  const inst = new Cls();
  return tdzHit + ":" + privInCompKey + ":" + inst.m1() + ":" + inst.m2() + ":" + acc;
}
print("retry-wide:", testMidFunctionRetryClass());
// CHECK: retry-wide: true:true:9:true:299

function testWideClassesAndOpcodes() {
  var v0=0,v1=1,v2=2,v3=3,v4=4,v5=5,v6=6,v7=7,v8=8,v9=9;
  var v10=10,v11=11,v12=12,v13=13,v14=14,v15=15,v16=16,v17=17,v18=18,v19=19;
  var v20=20,v21=21,v22=22,v23=23,v24=24,v25=25,v26=26,v27=27,v28=28,v29=29;
  var v30=30,v31=31,v32=32,v33=33,v34=34,v35=35,v36=36,v37=37,v38=38,v39=39;
  var v40=40,v41=41,v42=42,v43=43,v44=44,v45=45,v46=46,v47=47,v48=48,v49=49;
  var v50=50,v51=51,v52=52,v53=53,v54=54,v55=55,v56=56,v57=57,v58=58,v59=59;
  var v60=60,v61=61,v62=62,v63=63,v64=64,v65=65,v66=66,v67=67,v68=68,v69=69;
  var v70=70,v71=71,v72=72,v73=73,v74=74,v75=75,v76=76,v77=77,v78=78,v79=79;
  var v80=80,v81=81,v82=82,v83=83,v84=84,v85=85,v86=86,v87=87,v88=88,v89=89;
  var v90=90,v91=91,v92=92,v93=93,v94=94,v95=95,v96=96,v97=97,v98=98,v99=99;
  var v100=100,v101=101,v102=102,v103=103,v104=104,v105=105,v106=106,v107=107,v108=108,v109=109;
  var v110=110,v111=111,v112=112,v113=113,v114=114,v115=115,v116=116,v117=117,v118=118,v119=119;
  var v120=120,v121=121,v122=122,v123=123,v124=124,v125=125,v126=126,v127=127,v128=128,v129=129;
  var v130=130,v131=131,v132=132,v133=133,v134=134,v135=135,v136=136,v137=137,v138=138,v139=139;
  var v140=140,v141=141,v142=142,v143=143,v144=144,v145=145,v146=146,v147=147,v148=148,v149=149;
  var v150=150,v151=151,v152=152,v153=153,v154=154,v155=155,v156=156,v157=157,v158=158,v159=159;
  var v160=160,v161=161,v162=162,v163=163,v164=164,v165=165,v166=166,v167=167,v168=168,v169=169;
  var v170=170,v171=171,v172=172,v173=173,v174=174,v175=175,v176=176,v177=177,v178=178,v179=179;
  var v180=180,v181=181,v182=182,v183=183,v184=184,v185=185,v186=186,v187=187,v188=188,v189=189;
  var v190=190,v191=191,v192=192,v193=193,v194=194,v195=195,v196=196,v197=197,v198=198,v199=199;
  var v200=200,v201=201,v202=202,v203=203,v204=204,v205=205,v206=206,v207=207,v208=208,v209=209;
  var v210=210,v211=211,v212=212,v213=213,v214=214,v215=215,v216=216,v217=217,v218=218,v219=219;
  var v220=220,v221=221,v222=222,v223=223,v224=224,v225=225,v226=226,v227=227,v228=228,v229=229;
  var v230=230,v231=231,v232=232,v233=233,v234=234,v235=235,v236=236,v237=237,v238=238,v239=239;
  var v240=240,v241=241,v242=242,v243=243,v244=244,v245=245,v246=246,v247=247,v248=248,v249=249;
  var v250=250,v251=251,v252=252,v253=253,v254=254,v255=255,v256=256,v257=257,v258=258,v259=259;
  var v260=260,v261=261,v262=262,v263=263,v264=264,v265=265,v266=266,v267=267,v268=268,v269=269;

  // Sibling base & derived classes inside loops at the same depth (P9), with
  // 4 nested for-in loops exhausting the 16-reg wide-mode short temp pool so
  // CreateBaseClass & CreateDerivedClass spill wide outs & ins!
  let loopRes = [];
  for (let s0 in "x") {
    for (let s1 in "x") {
      for (let s2 in "x") {
        for (let s3 in "x") {
          for (let i = 0; i < 2; ++i) {
            class SibBase {
              constructor() {
                this.n = arguments.length;
                this.sum = arguments[0] + arguments[259];
                this._p = i;
              }
              get p() {
                return this._p;
              }
              set p(val) {
                this._p = val;
              }
            }
            class SibDerived1 extends SibBase {
              #x = i + 10;
              constructor() {
                // Wide constructor (> 256 locals) calling super(...) with 260 args
                // AND exercising wide PutByValWithReceiver, GetByIdWithReceiverLong,
                // GetOwnPrivateBySym, PutOwnPrivateBySym, PrivateIsIn, CreateThisForSuper!
                var w0=0,w1=1,w2=2,w3=3,w4=4,w5=5,w6=6,w7=7,w8=8,w9=9;
                var w10=10,w11=11,w12=12,w13=13,w14=14,w15=15,w16=16,w17=17,w18=18,w19=19;
                var w20=20,w21=21,w22=22,w23=23,w24=24,w25=25,w26=26,w27=27,w28=28,w29=29;
                var w30=30,w31=31,w32=32,w33=33,w34=34,w35=35,w36=36,w37=37,w38=38,w39=39;
                var w40=40,w41=41,w42=42,w43=43,w44=44,w45=45,w46=46,w47=47,w48=48,w49=49;
                var w50=50,w51=51,w52=52,w53=53,w54=54,w55=55,w56=56,w57=57,w58=58,w59=59;
                var w60=60,w61=61,w62=62,w63=63,w64=64,w65=65,w66=66,w67=67,w68=68,w69=69;
                var w70=70,w71=71,w72=72,w73=73,w74=74,w75=75,w76=76,w77=77,w78=78,w79=79;
                var w80=80,w81=81,w82=82,w83=83,w84=84,w85=85,w86=86,w87=87,w88=88,w89=89;
                var w90=90,w91=91,w92=92,w93=93,w94=94,w95=95,w96=96,w97=97,w98=98,w99=99;
                var w100=100,w101=101,w102=102,w103=103,w104=104,w105=105,w106=106,w107=107,w108=108,w109=109;
                var w110=110,w111=111,w112=112,w113=113,w114=114,w115=115,w116=116,w117=117,w118=118,w119=119;
                var w120=120,w121=121,w122=122,w123=123,w124=124,w125=125,w126=126,w127=127,w128=128,w129=129;
                var w130=130,w131=131,w132=132,w133=133,w134=134,w135=135,w136=136,w137=137,w138=138,w139=139;
                var w140=140,w141=141,w142=142,w143=143,w144=144,w145=145,w146=146,w147=147,w148=148,w149=149;
                var w150=150,w151=151,w152=152,w153=153,w154=154,w155=155,w156=156,w157=157,w158=158,w159=159;
                var w160=160,w161=161,w162=162,w163=163,w164=164,w165=165,w166=166,w167=167,w168=168,w169=169;
                var w170=170,w171=171,w172=172,w173=173,w174=174,w175=175,w176=176,w177=177,w178=178,w179=179;
                var w180=180,w181=181,w182=182,w183=183,w184=184,w185=185,w186=186,w187=187,w188=188,w189=189;
                var w190=190,w191=191,w192=192,w193=193,w194=194,w195=195,w196=196,w197=197,w198=198,w199=199;
                var w200=200,w201=201,w202=202,w203=203,w204=204,w205=205,w206=206,w207=207,w208=208,w209=209;
                var w210=210,w211=211,w212=212,w213=213,w214=214,w215=215,w216=216,w217=217,w218=218,w219=219;
                var w220=220,w221=221,w222=222,w223=223,w224=224,w225=225,w226=226,w227=227,w228=228,w229=229;
                var w230=230,w231=231,w232=232,w233=233,w234=234,w235=235,w236=236,w237=237,w238=238,w239=239;
                var w240=240,w241=241,w242=242,w243=243,w244=244,w245=245,w246=246,w247=247,w248=248,w249=249;
                var w250=250,w251=251,w252=252,w253=253,w254=254,w255=255,w256=256,w257=257,w258=258,w259=259;
                var called = false;
                for (let t0 in "x") {
                  for (let t1 in "x") {
                    for (let t2 in "x") {
                      for (let t3 in "x") {
                        if (!called) {
                          called = true;
                          super(
                            w0,w1,w2,w3,w4,w5,w6,w7,w8,w9,
                            w10,w11,w12,w13,w14,w15,w16,w17,w18,w19,
                            w20,w21,w22,w23,w24,w25,w26,w27,w28,w29,
                            w30,w31,w32,w33,w34,w35,w36,w37,w38,w39,
                            w40,w41,w42,w43,w44,w45,w46,w47,w48,w49,
                            w50,w51,w52,w53,w54,w55,w56,w57,w58,w59,
                            w60,w61,w62,w63,w64,w65,w66,w67,w68,w69,
                            w70,w71,w72,w73,w74,w75,w76,w77,w78,w79,
                            w80,w81,w82,w83,w84,w85,w86,w87,w88,w89,
                            w90,w91,w92,w93,w94,w95,w96,w97,w98,w99,
                            w100,w101,w102,w103,w104,w105,w106,w107,w108,w109,
                            w110,w111,w112,w113,w114,w115,w116,w117,w118,w119,
                            w120,w121,w122,w123,w124,w125,w126,w127,w128,w129,
                            w130,w131,w132,w133,w134,w135,w136,w137,w138,w139,
                            w140,w141,w142,w143,w144,w145,w146,w147,w148,w149,
                            w150,w151,w152,w153,w154,w155,w156,w157,w158,w159,
                            w160,w161,w162,w163,w164,w165,w166,w167,w168,w169,
                            w170,w171,w172,w173,w174,w175,w176,w177,w178,w179,
                            w180,w181,w182,w183,w184,w185,w186,w187,w188,w189,
                            w190,w191,w192,w193,w194,w195,w196,w197,w198,w199,
                            w200,w201,w202,w203,w204,w205,w206,w207,w208,w209,
                            w210,w211,w212,w213,w214,w215,w216,w217,w218,w219,
                            w220,w221,w222,w223,w224,w225,w226,w227,w228,w229,
                            w230,w231,w232,w233,w234,w235,w236,w237,w238,w239,
                            w240,w241,w242,w243,w244,w245,w246,w247,w248,w249,
                            w250,w251,w252,w253,w254,w255,w256,w257,w258,w259
                          );
                        }
                        super.p = super.p + 5;
                        this.#x = this.#x + (#x in this ? 1 : 0);
                      }
                    }
                  }
                }
              }
              read() {
                return this.n + ":" + this.sum + ":" + super.p + ":" + this.#x;
              }
            }
            class SibDerived2 extends SibBase {
              #y = i + 20;
              read() {
                return super.p + ":" + this.#y;
              }
            }
            loopRes.push(new SibDerived1().read() + "/" + new SibDerived2().read());
          }
        }
      }
    }
  }
  return loopRes.join("|") + "|" + (v0 + v130 + v269);
}
print("wide-classes:", testWideClassesAndOpcodes());
// CHECK: wide-classes: 260:259:5:11/0:20|260:259:6:12/1:21|399

// Run async & generator bridged tests last so microtask output is deterministic.
const bInst = new BridgeSub(50, false);
const bDeferred = new BridgeSub(80, true);
bInst.asyncExercise(4).then(function (asyncOut) {
  print("bridge-async:", asyncOut);
  const it = bInst.genExercise(5);
  const gVals = [
    it.next().value,
    it.next().value,
    it.next().value,
    it.next().value,
    it.next().value,
  ];
  print("bridge-gen:", gVals.join(","));
  return bDeferred.deferred();
}).then(function (defOut) {
  print("bridge-async-super:", defOut);
});
// CHECK: bridge-async: 8,42,10,32,100,111,true,true,true,10,25
// CHECK: bridge-gen: 47,16,10,116,true:25
// CHECK: bridge-async-super: 85

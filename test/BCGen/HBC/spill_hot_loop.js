/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -dump-bytecode %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines --check-prefix=EXEC %s

// More than 256 values are live across the loop, so some registers must be
// spilled. The loop's values must get low registers, so the loop body needs no
// MovLong.

function hot(f, n) {
  var v0 = f(0); var v1 = f(1); var v2 = f(2); var v3 = f(3);
  var v4 = f(4); var v5 = f(5); var v6 = f(6); var v7 = f(7);
  var v8 = f(8); var v9 = f(9); var v10 = f(10); var v11 = f(11);
  var v12 = f(12); var v13 = f(13); var v14 = f(14); var v15 = f(15);
  var v16 = f(16); var v17 = f(17); var v18 = f(18); var v19 = f(19);
  var v20 = f(20); var v21 = f(21); var v22 = f(22); var v23 = f(23);
  var v24 = f(24); var v25 = f(25); var v26 = f(26); var v27 = f(27);
  var v28 = f(28); var v29 = f(29); var v30 = f(30); var v31 = f(31);
  var v32 = f(32); var v33 = f(33); var v34 = f(34); var v35 = f(35);
  var v36 = f(36); var v37 = f(37); var v38 = f(38); var v39 = f(39);
  var v40 = f(40); var v41 = f(41); var v42 = f(42); var v43 = f(43);
  var v44 = f(44); var v45 = f(45); var v46 = f(46); var v47 = f(47);
  var v48 = f(48); var v49 = f(49); var v50 = f(50); var v51 = f(51);
  var v52 = f(52); var v53 = f(53); var v54 = f(54); var v55 = f(55);
  var v56 = f(56); var v57 = f(57); var v58 = f(58); var v59 = f(59);
  var v60 = f(60); var v61 = f(61); var v62 = f(62); var v63 = f(63);
  var v64 = f(64); var v65 = f(65); var v66 = f(66); var v67 = f(67);
  var v68 = f(68); var v69 = f(69); var v70 = f(70); var v71 = f(71);
  var v72 = f(72); var v73 = f(73); var v74 = f(74); var v75 = f(75);
  var v76 = f(76); var v77 = f(77); var v78 = f(78); var v79 = f(79);
  var v80 = f(80); var v81 = f(81); var v82 = f(82); var v83 = f(83);
  var v84 = f(84); var v85 = f(85); var v86 = f(86); var v87 = f(87);
  var v88 = f(88); var v89 = f(89); var v90 = f(90); var v91 = f(91);
  var v92 = f(92); var v93 = f(93); var v94 = f(94); var v95 = f(95);
  var v96 = f(96); var v97 = f(97); var v98 = f(98); var v99 = f(99);
  var v100 = f(100); var v101 = f(101); var v102 = f(102); var v103 = f(103);
  var v104 = f(104); var v105 = f(105); var v106 = f(106); var v107 = f(107);
  var v108 = f(108); var v109 = f(109); var v110 = f(110); var v111 = f(111);
  var v112 = f(112); var v113 = f(113); var v114 = f(114); var v115 = f(115);
  var v116 = f(116); var v117 = f(117); var v118 = f(118); var v119 = f(119);
  var v120 = f(120); var v121 = f(121); var v122 = f(122); var v123 = f(123);
  var v124 = f(124); var v125 = f(125); var v126 = f(126); var v127 = f(127);
  var v128 = f(128); var v129 = f(129); var v130 = f(130); var v131 = f(131);
  var v132 = f(132); var v133 = f(133); var v134 = f(134); var v135 = f(135);
  var v136 = f(136); var v137 = f(137); var v138 = f(138); var v139 = f(139);
  var v140 = f(140); var v141 = f(141); var v142 = f(142); var v143 = f(143);
  var v144 = f(144); var v145 = f(145); var v146 = f(146); var v147 = f(147);
  var v148 = f(148); var v149 = f(149); var v150 = f(150); var v151 = f(151);
  var v152 = f(152); var v153 = f(153); var v154 = f(154); var v155 = f(155);
  var v156 = f(156); var v157 = f(157); var v158 = f(158); var v159 = f(159);
  var v160 = f(160); var v161 = f(161); var v162 = f(162); var v163 = f(163);
  var v164 = f(164); var v165 = f(165); var v166 = f(166); var v167 = f(167);
  var v168 = f(168); var v169 = f(169); var v170 = f(170); var v171 = f(171);
  var v172 = f(172); var v173 = f(173); var v174 = f(174); var v175 = f(175);
  var v176 = f(176); var v177 = f(177); var v178 = f(178); var v179 = f(179);
  var v180 = f(180); var v181 = f(181); var v182 = f(182); var v183 = f(183);
  var v184 = f(184); var v185 = f(185); var v186 = f(186); var v187 = f(187);
  var v188 = f(188); var v189 = f(189); var v190 = f(190); var v191 = f(191);
  var v192 = f(192); var v193 = f(193); var v194 = f(194); var v195 = f(195);
  var v196 = f(196); var v197 = f(197); var v198 = f(198); var v199 = f(199);
  var v200 = f(200); var v201 = f(201); var v202 = f(202); var v203 = f(203);
  var v204 = f(204); var v205 = f(205); var v206 = f(206); var v207 = f(207);
  var v208 = f(208); var v209 = f(209); var v210 = f(210); var v211 = f(211);
  var v212 = f(212); var v213 = f(213); var v214 = f(214); var v215 = f(215);
  var v216 = f(216); var v217 = f(217); var v218 = f(218); var v219 = f(219);
  var v220 = f(220); var v221 = f(221); var v222 = f(222); var v223 = f(223);
  var v224 = f(224); var v225 = f(225); var v226 = f(226); var v227 = f(227);
  var v228 = f(228); var v229 = f(229); var v230 = f(230); var v231 = f(231);
  var v232 = f(232); var v233 = f(233); var v234 = f(234); var v235 = f(235);
  var v236 = f(236); var v237 = f(237); var v238 = f(238); var v239 = f(239);
  var v240 = f(240); var v241 = f(241); var v242 = f(242); var v243 = f(243);
  var v244 = f(244); var v245 = f(245); var v246 = f(246); var v247 = f(247);
  var v248 = f(248); var v249 = f(249); var v250 = f(250); var v251 = f(251);
  var v252 = f(252); var v253 = f(253); var v254 = f(254); var v255 = f(255);
  var v256 = f(256); var v257 = f(257); var v258 = f(258); var v259 = f(259);
  var v260 = f(260); var v261 = f(261); var v262 = f(262); var v263 = f(263);
  var v264 = f(264); var v265 = f(265); var v266 = f(266); var v267 = f(267);
  var v268 = f(268); var v269 = f(269); var v270 = f(270); var v271 = f(271);
  var v272 = f(272); var v273 = f(273); var v274 = f(274); var v275 = f(275);
  var v276 = f(276); var v277 = f(277); var v278 = f(278); var v279 = f(279);
  var v280 = f(280); var v281 = f(281); var v282 = f(282); var v283 = f(283);
  var v284 = f(284); var v285 = f(285); var v286 = f(286); var v287 = f(287);
  var v288 = f(288); var v289 = f(289); var v290 = f(290); var v291 = f(291);
  var v292 = f(292); var v293 = f(293); var v294 = f(294); var v295 = f(295);
  var v296 = f(296); var v297 = f(297); var v298 = f(298); var v299 = f(299);
  var s = 0;
  for (var i = 0; i < n; i++) s += i * i;
  return s + v0 + v1 + v2 + v3 + v4 + v5 + v6 + v7 + v8 + v9 + v10 + v11 + v12
      + v13 + v14 + v15 + v16 + v17 + v18 + v19 + v20 + v21 + v22 + v23 + v24
      + v25 + v26 + v27 + v28 + v29 + v30 + v31 + v32 + v33 + v34 + v35 + v36
      + v37 + v38 + v39 + v40 + v41 + v42 + v43 + v44 + v45 + v46 + v47 + v48
      + v49 + v50 + v51 + v52 + v53 + v54 + v55 + v56 + v57 + v58 + v59 + v60
      + v61 + v62 + v63 + v64 + v65 + v66 + v67 + v68 + v69 + v70 + v71 + v72
      + v73 + v74 + v75 + v76 + v77 + v78 + v79 + v80 + v81 + v82 + v83 + v84
      + v85 + v86 + v87 + v88 + v89 + v90 + v91 + v92 + v93 + v94 + v95 + v96
      + v97 + v98 + v99 + v100 + v101 + v102 + v103 + v104 + v105 + v106 +
      v107 + v108 + v109 + v110 + v111 + v112 + v113 + v114 + v115 + v116 +
      v117 + v118 + v119 + v120 + v121 + v122 + v123 + v124 + v125 + v126 +
      v127 + v128 + v129 + v130 + v131 + v132 + v133 + v134 + v135 + v136 +
      v137 + v138 + v139 + v140 + v141 + v142 + v143 + v144 + v145 + v146 +
      v147 + v148 + v149 + v150 + v151 + v152 + v153 + v154 + v155 + v156 +
      v157 + v158 + v159 + v160 + v161 + v162 + v163 + v164 + v165 + v166 +
      v167 + v168 + v169 + v170 + v171 + v172 + v173 + v174 + v175 + v176 +
      v177 + v178 + v179 + v180 + v181 + v182 + v183 + v184 + v185 + v186 +
      v187 + v188 + v189 + v190 + v191 + v192 + v193 + v194 + v195 + v196 +
      v197 + v198 + v199 + v200 + v201 + v202 + v203 + v204 + v205 + v206 +
      v207 + v208 + v209 + v210 + v211 + v212 + v213 + v214 + v215 + v216 +
      v217 + v218 + v219 + v220 + v221 + v222 + v223 + v224 + v225 + v226 +
      v227 + v228 + v229 + v230 + v231 + v232 + v233 + v234 + v235 + v236 +
      v237 + v238 + v239 + v240 + v241 + v242 + v243 + v244 + v245 + v246 +
      v247 + v248 + v249 + v250 + v251 + v252 + v253 + v254 + v255 + v256 +
      v257 + v258 + v259 + v260 + v261 + v262 + v263 + v264 + v265 + v266 +
      v267 + v268 + v269 + v270 + v271 + v272 + v273 + v274 + v275 + v276 +
      v277 + v278 + v279 + v280 + v281 + v282 + v283 + v284 + v285 + v286 +
      v287 + v288 + v289 + v290 + v291 + v292 + v293 + v294 + v295 + v296 +
      v297 + v298 + v299;
}

print(hot(function (x) { return x; }, 10));
// EXEC: 45135

// CHECK-LABEL: Function<hot>{{.*}}
// CHECK:       [[LOOP:L[0-9]+]]:
// CHECK-NOT:     MovLong
// CHECK:         JLess [[LOOP]], {{.*}}

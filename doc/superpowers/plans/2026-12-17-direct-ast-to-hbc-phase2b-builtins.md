# Direct AST-to-HBC Compiler (Phase 2b: Syntactic `.call`/`.apply` & `Math.imul` Fast Paths) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add syntactic fast paths in `DirectBCGen` for `fn.call(...)`, `fn.apply(thisVal, arguments)`, and `Math.imul(...)` (under `-fstatic-builtins` / `"use static builtin"`), recovering `raytrace`'s full `-O` execution speed and eliminating `Math.imul` builtin call overhead with zero HBC format or opcode changes.

**Architecture:** Extend `DirectFuncEmitter.{h,cpp}` with wide-safe `emitJmpBuiltinIsNotTo`, `emitJmpNotUndefinedTo` (or reuse `emitJNotUndefined`), and `emitImul` opcode wrappers, then add three surgical syntactic fast paths in `DirectFuncEmitter-expr.cpp::genCallExpr`:
1. **`fn.call(arg0, ...)`:** Evaluate receiver `fn`, `callee = fn.call`, and all arguments once in exact JS order; branch on `JmpBuiltinIsNotLong(slowLabel, HermesBuiltin_functionPrototypeCall, callee)`; fast path calls `fn` directly with `this = arg0` (or `undefined`) and `arg1..`; slow path calls `callee(fn, arg0, ...)`.
2. **`fn.apply(thisVal, arguments)`:** When `arguments` is the current non-arrow function's own uncaptured special `arguments` (non-global, non-eval, `!debugMode_`, `!hasEval`, `!containsArrowFunctionsUsingArguments`, non-spread 2-arg call), evaluate `fn`, `callee = fn.apply`, and `thisVal` WITHOUT reifying `arguments`; branch to `slowLabel` if `argsReg_` is already reified (`JNotUndefinedLong`) OR `callee !== HermesBuiltin_functionPrototypeApply` (`JmpBuiltinIsNotLong`); fast path calls `CallBuiltin(HermesBuiltin_applyArguments, {fn, thisVal})`; slow path reifies `argsReg_` and calls `callee(fn, thisVal, argsReg_)`.
3. **`Math.imul(...)` (under `staticBuiltins`):** When `context_.getOptimizationSettings().staticBuiltins` is true, `Math` resolves to an unshadowed `GlobalProperty` / `UndeclaredGlobalProperty`, and the call is non-spread, evaluate all arguments left-to-right (protecting the first two against later side effects, padding missing operands with `0`), and emit `Imul` directly (or `LoadConstZero` for 0 arguments).

**Tech Stack:** C++17 (no exceptions/RTTI, 80-col, 2-space indent, MIT headers, doc comments), Sapling (`sl`), CMake + Ninja + Clang (`/usr/local/bin/clang.par`, `/usr/local/bin/clang++.par`), `hermes-lit` (`-j16`).

**Spec reference:** `doc/superpowers/specs/2026-12-16-direct-ast-to-hbc-design.md` (§Phase 2: syntactic `.call`/`.apply` fast path and `Math.imul` → `Imul` under `staticBuiltins`).

---

## Global Build, Test & Hygiene Constraints

1. **Out-of-tree builds only:**
   - ASan + Debug + Debugger + MemoryInstrumentation: `/tmp/sh-build-asan` (warm on current node).
   - Release + Debugger + JIT (`-DHERMESVM_ALLOW_JIT=2`): `/tmp/sh-build-release` (configure & build in Task 2).
2. **Parallelism caps:** Compile with `-- -j12`; run `hermes-lit` with `-j16`.
3. **Lean VM & GC safety:** Zero edits to `Bytecode.h`, `HBCStub.cpp`, `lib/VM/`, or `API/hermes/`.
4. **Prove-can-fail rule:** Verify every new fast-path and guard test fails when its code/guard is temporarily broken, then restore and re-verify green.
5. **Lint & formatting:** `arc lint` clean (0 errors, 0 warnings, 80-col) before committing.

---

## Task 1: Opcode Wrappers & Syntactic `.call`, `.apply(thisVal, arguments)`, and `Math.imul` Fast Paths + Direct Tests

**Files:**
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-expr.cpp`
- Create: `test/BCGen/HBC/Direct/call-apply-imul.js`

- [ ] **Step 1.1: Add wide-safe opcode wrappers (`DirectFuncEmitter.{h,cpp}`)**
  - Verify operand orders & types against `include/hermes/BCGen/HBC/BytecodeList.def`, `lib/BCGen/HBC/ISel.cpp`, and `lib/VM/Interpreter.cpp`:
    - `emitJmpBuiltinIsNotTo(Label &target, BuiltinMethod::Enum builtinIdx, uint32_t valReg)`:
      - `DEFINE_OPCODE_3(JmpBuiltinIsNotLong, Addr32, UInt8, Reg8)` (`BytecodeList.def:1009`, `Interpreter.cpp:2481-2491`).
      - Wide-safe: spill `valReg` via `shortIn(valReg)` **before** recording `instLoc` / emitting `JmpBuiltinIsNotLong(0, static_cast<uint8_t>(builtinIdx), shortVal)` (so `target.patchList` points at the jump opcode itself, matching `emitCondJmp1`!), `canThrow = false`.
      - Emit forward jump via `JmpBuiltinIsNotLong` (consistent with DirectBCGen's forward-long jump rule; never emits backward jumps).
    - `emitJNotUndefinedTo(Label &target, uint32_t valReg)`:
      - Check if `emitJNotUndefined` / `emitCondJmp1` already supports `JmpUndefined` / `JNotEqual` — verify `BytecodeList.def`! Notice `BytecodeList.def` has `JmpUndefined` (`DEFINE_JUMP_2(JmpUndefined)`) and `JStrictNotEqual` (`DEFINE_JUMP_3(JStrictNotEqual)`), NOT `JmpNotUndefined`!
      - Check exact `BytecodeList.def` jump opcodes:
        - To branch to `slowLabel` when `argsReg_` is NOT `undefined` (i.e. already reified!):
          - Option A: `JmpUndefinedLong(checkBuiltinLabel, argsReg_)` followed by `JmpLong(slowLabel)` and `bindLabel(checkBuiltinLabel)` — ZERO extra registers, 1 taken branch on the hot path (`argsReg_ === undefined` jumps straight to `checkBuiltinLabel`!)!
          - Option B: `JStrictNotEqualLong(slowLabel, argsReg_, undefReg)` — uses cached prologue `undefReg` (0 spills when `< 256`), 1 not-taken branch on the hot path!
          - Compare: Option A needs NO `undefReg` register at all, works identically in wide mode with canonical short `argsReg_` (`r5`, `< 256`, ZERO spills!), and jumps cleanly to `checkBuiltinLabel` (or emit `JmpUndefinedLong(fastCheckLabel, argsReg_); JmpLong(slowLabel); bindLabel(fastCheckLabel);` — wait: if `slowLabel` comes AFTER `fastPath`, Option B (`JStrictNotEqualLong(slowLabel, argsReg_, undefReg)`) falls straight through to `JmpBuiltinIsNotLong(slowLabel, ...)` -> `CallBuiltin(HermesBuiltin_applyArguments)` with **ZERO taken branches** on the hot path!).
          - Pick **Option B** (`emitJStrictNotEqualTo(slowLabel, argsReg_, undefReg)` using `getConstReg(ExprVal::makeUndefined(), undefIsTemp)` — already hoisted in `constPrologue_` or short wide-prologue pool!) so the hot path is straight-line fall-through with ZERO taken branches until `JmpLong(doneLabel)`!
    - `emitImul(uint32_t dst, uint32_t lhs, uint32_t rhs)`:
      - `DEFINE_OPCODE_3(Imul, Reg8, Reg8, Reg8)` (`BytecodeList.def:256`, `Interpreter.cpp:3194-3216`, `Interpreter-slowpaths.cpp:1450-1468`).
      - Define via **`DIRECT_EMIT_OUT1_IN2_0(Imul, true, true)`** (`DirectFuncEmitter.cpp:4419`) so wide-mode `shortOut(dst)` + `shortIn(lhs)` + `shortIn(rhs)` + post-instruction `flushSpill(spDst)` (writing back wide destinations `>= 256`!) and `canThrow = true, forceValid = true` debug records are guaranteed automatically!

- [ ] **Step 1.2: Implement `Math.imul(...)` fast path under `staticBuiltins` (`DirectFuncEmitter-expr.cpp`)**
  - Add cached `UniqueString *identCall{}`, `UniqueString *identApply{}`, `UniqueString *identMath{}`, `UniqueString *identImul{}` on `DirectModuleContext` (initialized via `context.getIdentifier(...).getUnderlyingPointer()` once per module — matches `ESTree::IdentifierNode::_name` directly with zero per-call string lookup!).
  - Add helper `tryGenStaticMathImul(ESTree::CallExpressionNode *call, uint32_t dstReg, ExprVal &outVal)` called near the top of `genCallExpr` (BEFORE member evaluation so `Math` and `.imul` property lookups are completely elided, matching `LowerBuiltinCalls.cpp:188-193`!):
    - Conditions (all required):
      1. `context_.getOptimizationSettings().staticBuiltins` is `true`.
      2. No `SpreadElementNode` in `call->_arguments`.
      3. `call->_callee` is a non-computed `MemberExpressionNode` whose `_property` is `IdentifierNode` with `_name == modCtx_.identImul` and whose `_object` is an `IdentifierNode` with `_name == modCtx_.identMath`.
      4. `const sema::Decl *mathDecl = semCtx_.getExpressionDecl(mathId)` is non-null AND `(mathDecl->kind == sema::Decl::Kind::UndeclaredGlobalProperty || mathDecl->kind == sema::Decl::Kind::GlobalProperty)` (rejects local `var`/`let`/`const`/param `Math`, top-level `let Math`, etc.!).
    - Emission:
      - Collect `argNodes` and compute `suffixMutates` (reusing the exact same mutation-suffix pattern as `genCallExpr`).
      - If `argNodes.empty()`: return `ExprVal::makeNumber(0.0)` (or materialize `0` into `dstReg` if `dstReg != kNoReg`) — zero `Imul` instruction needed (`Math.imul() === 0`, cannot throw).
      - Evaluate every `argNodes[i]` left-to-right:
        - Keep `argVals[0]` and (if `argNodes.size() >= 2`) `argVals[1]`, copying mutable local regs into temps whenever `suffixMutates[i + 1]` is true (so `Math.imul(x, 3, x = 10)` computes `Imul(2, 3) = 6`!).
        - For `i >= 2`: evaluate via `genExprVoid(argNodes[i])` for side effects!
      - If `argNodes.size() == 1`: pad `rhsVal = ExprVal::makeNumber(0.0)` (note: MUST still emit `Imul(lhsReg, zeroReg)` so `Math.imul(1n)` or `Math.imul({ valueOf() { throw ... } })` still throws!).
      - Materialize `lhsReg`, `rhsReg`, allocate `dst = chooseDst(dstReg, dstIsTemp)`, emit `emitImul(dst, lhsReg, rhsReg)`, free any temps in reverse order, return `ExprVal::makeReg(dst, dstIsTemp)`.
      - *(Note: `doImulSlowPath_RJS` only writes `O1REG(Imul)` after both `toInt32_RJS` succeed, so `dst == lhsReg` / `dst == rhsReg` / `isUserLocalReg(dst)` is completely safe!)*

- [ ] **Step 1.3: Implement syntactic `fn.call(...)` and `fn.apply(thisVal, arguments)` fast paths (`DirectFuncEmitter-expr.cpp`)**
  - In `genCallExpr`, when `!hasSpread` and `call->_callee` is a plain non-computed `MemberExpressionNode` (`!mem->_computed`, `!llvh::isa<ESTree::SuperNode>(mem->_object)`, `!llvh::isa<ESTree::PrivateNameNode>(mem->_property)`):
    - **`fn.apply(thisVal, arguments)` fast path** (`propId->_name == modCtx_.identApply` && `argNodes.size() == 2`):
      - Check ALL static eligibility guards:
        1. `!isArrowLike_ && !isGlobalProgram_ && !isEval_ && funcKind_ == DirectFuncKind::Regular`
        2. `!debugMode_` (under `DebugInfoSetting::ALL`, keep simple unbranched call / reified `arguments` consistent with debugger inspection)
        3. `!semInfo_->containsArrowFunctionsUsingArguments && !semInfo_->hasEval`
        4. `argNodes[1]` is an `IdentifierNode` whose `semCtx_.getExpressionDecl(arg1Id)` has `decl->special == sema::Decl::Special::Arguments && decl->scope->parentFunction == semInfo_` (guaranteed `argsReg_ != kInvalidReg` and `< 256`!).
      - Emission (exact JS evaluation order!):
        1. Evaluate `fn` (`thisReg`, protected against mutation by `argNodes[0]`!) and `calleeReg = GetById(thisReg, "apply")` (already done by `genCallExpr`'s `MemberExpression` branch!).
        2. Evaluate `arg0Val = genExpr(argNodes[0])` (note: `argNodes[1]` is `arguments` — no side effect to evaluate, and we intentionally do NOT reify `arguments` yet!). Materialize `arg0Reg` (note: `arg0` is evaluated ONCE before the branch!).
        3. Emit runtime guards to `slowLabel`:
           - `uint32_t undefReg = getConstReg(ExprVal::makeUndefined(), undefIsTemp);`
           - `emitJStrictNotEqualTo(slowLabel, argsReg_, undefReg);` (bails to slow path if `arguments` was ALREADY reified/mutated earlier in the function or on a previous loop iteration!)
           - `emitJmpBuiltinIsNotTo(slowLabel, BuiltinMethod::HermesBuiltin_functionPrototypeApply, calleeReg);`
        4. **Fast path:**
           - `uint32_t applyArgs[2] = {thisReg, arg0Reg};`
           - `emitBuiltinCall(dst, BuiltinMethod::HermesBuiltin_applyArguments, applyArgs);`
           - `emitJmpTo(doneLabel);`
        5. **Slow path (`bindLabel(slowLabel)`):**
           - Reify `arguments` based on `strictMode_` (matching `emitDeclLoad` at `DirectFuncEmitter.cpp:3652`): `if (strictMode_) emitReifyArgumentsStrict(argsReg_); else emitReifyArgumentsLoose(argsReg_);` (no-op if already reified!).
           - `ExprVal slowArgs[2] = {ExprVal::makeReg(arg0Reg, false), ExprVal::makeReg(argsReg_, false)};`
           - `emitCallSequenceVals(dst, calleeReg, thisReg, slowArgs);`
        6. `bindLabel(doneLabel);` and free temps (`arg0Reg`, `undefReg`, `calleeReg`, `thisReg`) cleanly!
        - **Double-check `dst` aliasing on slow path:** If `dstReg` is a user local that aliases `thisReg` or `arg0Reg` (e.g., `x = x.apply(y, arguments)` or `y = f.apply(y, arguments)`), neither fast path (`CallBuiltin`) nor slow path (`Call3`) writes `dst` until after reading all its operands and returning, AND `thisReg`/`arg0Reg` are only read on whichever branch runs!
        - **Double-check `argsReg_` in `prepassEnvScopes` / `assignFixedRegisters`:** Sema ALREADY sets `semInfo_->usesArguments = true` whenever `arguments` appears in the function, so `argsReg_` is ALREADY allocated (and `LoadConstUndefined`'d in `emitPrologue()`, and `< 256` in wide mode!).
    - **`fn.call(arg0, ...)` fast path** (`propId->_name == modCtx_.identCall`):
      - Evaluate `fn` (`thisReg`, protected against argument mutations!), `calleeReg = GetById(thisReg, "call")`, and ALL `argVals[0..N-1]` left-to-right (with `suffixMutates` protection, identical to the normal call loop!).
      - Emit `emitJmpBuiltinIsNotTo(slowLabel, BuiltinMethod::HermesBuiltin_functionPrototypeCall, calleeReg);`
      - **Fast path:**
        - If `argVals.empty()`:
          - `uint32_t fastThis = getConstReg(ExprVal::makeUndefined(), fastThisIsTemp);`
          - `emitCallSequenceVals(dst, thisReg, fastThis, {});`
        - Else:
          - Materialize `argVals[0]` into `fastThis` (if not already a `Reg` — note: materialize `argVals[0]` **BEFORE** `JmpBuiltinIsNotLong` if it's a `Const`, OR materialize into a temp inside fast path / reuse `argVals[0]` on slow path! Wait: even cleaner — if `argVals[0]` is a `Const`, `materializeToReg` inside `fastPath` only loads a constant with zero side effects and frees its temp before `emitJmpTo(doneLabel)`, while `slowPath` passes `argVals` unchanged to `emitCallSequenceVals`!).
          - `emitCallSequenceVals(dst, thisReg, fastThis, llvh::ArrayRef<ExprVal>(argVals).drop_front(1));`
        - `emitJmpTo(doneLabel);`
      - **Slow path (`bindLabel(slowLabel)`):**
        - `emitCallSequenceVals(dst, calleeReg, thisReg, argVals);`
      - `bindLabel(doneLabel);` and release all `argVals`, `calleeReg`, `thisReg`!
      - **CRITICAL CHECK ON `argVals` OWNERSHIP:** `emitCallSequenceVals` MUST NOT mutate or release `argVals` (verify in `DirectFuncEmitter-expr.cpp` — it takes `llvh::ArrayRef<ExprVal>` and does NOT release `argVals`, caller releases `argVals` after!), so passing `argVals.drop_front(1)` in fast path and `argVals` in slow path, then releasing `argVals` ONCE after `doneLabel`, has ZERO double-frees and ZERO temp leaks!

- [ ] **Step 1.4: Write comprehensive tests (`test/BCGen/HBC/Direct/call-apply-imul.js`) & prove-can-fail**
  - `RUN:` lines covering:
    - `-Xdirect-hbc -O0 -eager -fstatic-builtins -dump-bytecode` (`CHKBC` — verifies `JmpBuiltinIsNotLong`, `CallBuiltin [HermesBuiltin.applyArguments]`, `ReifyArguments` ONLY on slow path, `Imul`, zero `GetGlobalObject` for `Math.imul`!)
    - `-Xdirect-hbc -O0 -eager -fno-static-builtins -dump-bytecode` (`NOSB` — verifies NO `Imul` when static builtins disabled!)
    - `-Xdirect-hbc -O0 -eager -fstatic-builtins` (`CHKOUT`)
    - `-Xdirect-hbc -O0 -eager -fno-static-builtins` (`CHKOUT`)
    - `-Xdirect-hbc -O0 -eager -Xg3 -fstatic-builtins` (`CHKOUT` — verifies debug mode!)
  - Test cases:
    1. `fn.call()`: 0 args (`this === undefined` in strict, global in sloppy), 1 arg (`thisVal`), 2–5 args (`Call1..4` & `Call`), `> 255` args (`CallWithNewTargetLong`), argument mutation aliasing (`f.call(x, f = h, x = 2)`), overridden `obj.call = customCall` (slow path!), non-callable `{ call: Function.prototype.call }.call(1)` (`TypeError`), monkey-patched `Function.prototype.call` (slow path!).
    2. `fn.apply(thisVal, arguments)`: basic forwarding (0, 1, 3, 6 args, `this` binding, `raytrace` `Class.create` pattern), overridden `obj.apply = customApply` (slow path receives real `arguments`!), monkey-patched `Function.prototype.apply` (slow path!), **loop with iteration 0 taking slow path & mutating `arguments[0] = 99` and iteration 1 testing `JStrictNotEqualLong` bailout so iteration 1 sees `99`**, conditional prior `arguments` mutation (`arguments[0] = 77; f.apply(this, arguments)`), prior read-only `arguments.length` followed by fast `f.apply(this, arguments)`, arrow function (`() => f.apply(this, arguments)` forwards enclosing `arguments`, NOT arrow's!), shadowed `function f(arguments)` & `var arguments`, non-callable `{ apply: Function.prototype.apply }.apply(this, arguments)` (`TypeError`), wide-mode (`> 256` regs) `fn.call(...)` and `fn.apply(thisVal, arguments)`.
    3. `Math.imul(...)`: 0 args (`0`), 1 arg (`Math.imul(5) === 0`, `Math.imul(1n)` throws `TypeError`, `Math.imul({ valueOf() { throw "boom"; } })` throws `"boom"`), 2 args (wrapping 32-bit overflow `Math.imul(0xffffffff, 5) === -5`, `0x7fffffff`, `-0` -> `0`, NaN/Infinity -> `0`, strings `"5"`), `> 2` args with side effect & local mutation (`var x = 2; Math.imul(x, 3, x = 10)` === `6`, `x === 10`), spread (`Math.imul(...[3, 4]) === 12`), shadowed `Math` (`let Math = { imul: () => 99 }`, param `function f(Math)`), `"use static builtin"` directive, and wide-mode (`> 256` locals) `Math.imul` targeting a **wide destination local register `v270 >= 256`** (`v270 = Math.imul(v268, v269)` — proving `flushSpill(spDst)` writes back wide `dst`!).
  - **Prove-can-fail** (3 mutations):
    1. Temporarily omit `emitJStrictNotEqualTo(slowLabel, argsReg_, undefReg)` in `fn.apply(thisVal, arguments)` → verify the loop slow-then-fast mutation test FAILS (iteration 1 gets `1` instead of `99`)!
    2. Temporarily omit `suffixMutates` protection on `Math.imul` args → verify `var x = 2; Math.imul(x, 3, x = 10)` FAILS (`30` instead of `6`)!
    3. Temporarily ignore `staticBuiltins` flag in `tryGenStaticMathImul` → verify `NOSB` (`-fno-static-builtins`) `FileCheck` FAILS!
  - Restore all 3, rebuild `hermes hermesc HermesBCGenTests` in `/tmp/sh-build-asan -- -j12`, run ALL 12 `test/BCGen/HBC/Direct/` lit tests (`-j16`) + `HermesBCGenTests` green, run `arc lint` clean, and `sl commit` Task 1!

---

## Task 2: Full Verification Matrix (ASan+Debug+Debugger 5,329+ Suite, Release + JIT, & Octane `raytrace` / 10-Benchmark Geomean)

- [ ] **Step 2.1:** Run full ASan + Debug + Debugger + MemoryInstrumentation `hermes-lit -sv -j16` suite across `test/` + `unittests/` in `/tmp/sh-build-asan`: require **0 unexpected failures**.
- [ ] **Step 2.2:** Configure & build `/tmp/sh-build-release` (`Release + Debugger + HERMESVM_ALLOW_JIT=2`), run all non-`hdb` `test/BCGen/HBC/Direct/*.js` (including `call-apply-imul.js`!) with `-Xjit=force`: require 100% pass.
- [ ] **Step 2.3:** Benchmark **Release Octane `raytrace` + all 10 Octane benchmarks** (pure `.hbc`, 3-run median, interpreter `-Xjit=off`) comparing Direct Phase 2b against `-O` and `-O0`, confirming:
  - `raytrace` drops from `1.525×` down to `~1.05×–1.15×` of `-O` (closing the `.apply` gap!),
  - 10-benchmark Octane geomean improves from `1.147×` to `~1.09×–1.12×` of `-O` (with 10/10 exact parity)!

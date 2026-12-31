/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/JIT/Config.h"
#if HERMESVM_JIT_ARM64
#include "../JitHandlers.h"
#include "JitEmitter-internal.h"
#include "JitEmitter.h"

#include "../RuntimeOffsets.h"

namespace hermes::vm::arm64 {

void Emitter::toNumber(FR frRes, FR frInput) {
  comment("// %s r%u, r%u", "toNumber", frRes.index(), frInput.index());
  if (isFRKnownNumber(frInput)) {
    emitTypeAssertFR(frInput, TypePred::IsNumber);
    return mov(frRes, frInput, false);
  }

  HWReg hwRes, hwInput;
  asmjit::Label slowPathLab = newSlowPathLabel();
  asmjit::Label contLab = newContLabel();
  syncAllFRTempExcept(frRes != frInput ? frRes : FR());
  syncToFrame(frInput);

  hwInput = getOrAllocFRInVecD(frInput, true);

  // We don't free frRes so that if it is the same as frThis, the register is
  // simply persisted and we do not need to perform a move in the fast path.
  freeAllFRTempExcept(frRes);
  hwRes = getOrAllocFRInVecD(frRes, false);
  frUpdatedWithHW(frRes, hwRes, FRType::Number);

  // Since HermesValue is NaN-boxed we know that all non-number values will be
  // NaN. So we can conveniently test for non-number values by checking for NaN
  // (which does not compare equal to itself).
  static_assert(HERMESVALUE_VERSION == 2, "Non-numbers must be NaN");
  a.fcmp(hwInput.a64VecD(), hwInput.a64VecD());
  a.b_ne(slowPathLab);
  movHWFromHW<false>(hwRes, hwInput);

  a.bind(contLab);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [frRes, frInput, hwRes](Emitter &em, SlowPath &sp) {
        em.comment(
            "// Slow path: toNumber r%u, r%u", frRes.index(), frInput.index());
        em.a.bind(sp.slowPathLab);
        em.a.mov(a64::x0, xRuntime);
        em.loadFrameAddr(a64::x1, frInput);
        EMIT_RUNTIME_CALL(
            em,
            double (*)(SHRuntime *, const SHLegacyValue *),
            _sh_ljs_to_double_rjs);
        em.movHWFromHW<false>(hwRes, HWReg::vecD(0));
        em.a.b(sp.contLab);
      });
}

void Emitter::toNumeric(FR frRes, FR frInput) {
  comment("// %s r%u, r%u", "toNumeric", frRes.index(), frInput.index());
  if (isFRKnownNumber(frInput)) {
    emitTypeAssertFR(frInput, TypePred::IsNumber);
    return mov(frRes, frInput, false);
  }

  HWReg hwRes, hwInput;
  asmjit::Label slowPathLab = newSlowPathLabel();
  asmjit::Label contLab = newContLabel();
  syncAllFRTempExcept(frRes != frInput ? frRes : FR());
  syncToFrame(frInput);

  hwInput = getOrAllocFRInVecD(frInput, true);

  // We don't free frRes so that if it is the same as frThis, the register is
  // simply persisted and we do not need to perform a move in the fast path.
  freeAllFRTempExcept(frRes);
  hwRes = getOrAllocFRInVecD(frRes, false);
  frUpdatedWithHW(frRes, hwRes, FRType::UnknownPtr);

  // Since HermesValue is NaN-boxed we know that all non-number values will be
  // NaN. So we can conveniently test for non-number values by checking for NaN
  // (which does not compare equal to itself).
  static_assert(HERMESVALUE_VERSION == 2, "Non-numbers must be NaN");
  a.fcmp(hwInput.a64VecD(), hwInput.a64VecD());
  a.b_ne(slowPathLab);
  movHWFromHW<false>(hwRes, hwInput);

  a.bind(contLab);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [frRes, frInput, hwRes](Emitter &em, SlowPath &sp) {
        em.comment(
            "// Slow path: toNumeric r%u, r%u", frRes.index(), frInput.index());
        em.a.bind(sp.slowPathLab);
        em.a.mov(a64::x0, xRuntime);
        em.loadFrameAddr(a64::x1, frInput);
        EMIT_RUNTIME_CALL(
            em,
            SHLegacyValue (*)(SHRuntime *, const SHLegacyValue *),
            _sh_ljs_to_numeric_rjs);
        em.movHWFromHW<false>(hwRes, HWReg::gpX(0));
        em.a.b(sp.contLab);
      });
}

void Emitter::toInt32(FR frRes, FR frInput, bool isSigned) {
  comment(
      "// %s r%u, r%u",
      isSigned ? "ToInt32" : "ToUint32",
      frRes.index(),
      frInput.index());

  HWReg hwTempGpX = allocTempGpX();
  HWReg hwTempVecD = allocTempVecD();

  syncAllFRTempExcept(frRes != frInput ? frRes : FR());
  // TODO: As with binary bit ops, it should be possible to only do this in the
  // slow path.
  syncToFrame(frInput);

  asmjit::Label slowPathLab = newSlowPathLabel();
  asmjit::Label contLab = newContLabel();

  HWReg hwInput = getOrAllocFRInVecD(frInput, true);
  emit_double_is_int(
      a, hwTempGpX.a64GpX(), hwTempVecD.a64VecD(), hwInput.a64VecD());
  a.b_ne(slowPathLab);

  // Done allocating registers. Free them all and allocate the result.
  freeAllFRTempExcept({});
  freeReg(hwTempGpX);
  freeReg(hwTempVecD);
  HWReg hwRes = getOrAllocFRInVecD(frRes, false);
  frUpdatedWithHW(frRes, hwRes, FRType::Number);

  if (isSigned) {
    // Convert int32 back to double.
    a.scvtf(hwRes.a64VecD(), hwTempGpX.a64GpX().w());
  } else {
    // Convert uint32 back to double.
    a.ucvtf(hwRes.a64VecD(), hwTempGpX.a64GpX().w());
  }

  a.bind(contLab);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [isSigned, frRes, frInput, hwRes](Emitter &em, SlowPath &sp) {
        em.comment(
            "// Slow path: %s, r%u, r%u",
            isSigned ? "ToInt32" : "ToUint32",
            frRes.index(),
            frInput.index());
        em.a.bind(sp.slowPathLab);
        em.a.mov(a64::x0, xRuntime);
        em.loadFrameAddr(a64::x1, frInput);
        em.callRuntimeWithSavedIP(
            isSigned ? (void *)_sh_ljs_to_int32_rjs
                     : (void *)_sh_ljs_to_uint32_rjs,
            isSigned ? "_sh_ljs_to_int32_rjs" : "_sh_ljs_to_uint32_rjs");
        em.movHWFromHW<false>(hwRes, HWReg::vecD(0));
        em.a.b(sp.contLab);
      });
}

void Emitter::toBits32(FR frRes, FR frInput) {
  comment("// ToBits32 r%u, r%u", frRes.index(), frInput.index());

  // A value that is not a number is a NaN as a double, so it becomes 0.
  static_assert(HERMESVALUE_VERSION == 2, "Non-numbers must be NaN");
  HWReg hwInput = getOrAllocFRInVecD(frInput, true);
  HWReg hwRes = getOrAllocFRInGpX(frRes, false);
  frUpdatedWithHW(frRes, hwRes, FRType::Number);

  asmjit::Label slowPathLab = newSlowPathLabel();
  asmjit::Label contLab = newContLabel();
  const a64::GpX xRes = hwRes.a64GpX();

  // If the number fits in 64 bits after truncation, the result is the low half
  // of that integer. If not, the CPU returns INT64_MIN or INT64_MAX. They are
  // the only values from which subtracting one or to which adding one
  // overflows. For NaN it returns zero, which is right.
  a.fcvtzs(xRes, hwInput.a64VecD());
  a.cmp(xRes, 1);
  // The flags for the case that the first test failed: only V.
  a.ccmn(xRes, 1, 1, a64::CondCode::kVC);
  a.b_vs(slowPathLab);
  // Clear the upper half.
  a.mov(xRes.w(), xRes.w());
  a.bind(contLab);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [frRes, frInput, hwRes, hwInput](Emitter &em, SlowPath &sp) {
        em.comment(
            "// Slow path: ToBits32 r%u, r%u", frRes.index(), frInput.index());
        em.a.bind(sp.slowPathLab);
        // The number is an integer of at least 2^63 or infinite. An integer is
        // its mantissa shifted left by the exponent minus 1075, the bias plus
        // the size of the mantissa. The shift is at least 11, so the low half
        // of the result depends only on the low half of the double. This needs
        // no call, so the other registers keep their values.
        asmjit::Label positiveLab = em.a.newLabel();
        asmjit::Label negativeLab = em.a.newLabel();
        const a64::GpW wRes = hwRes.a64GpX().w();
        const a64::GpW wBits = xScratch.w();
        const a64::GpW wCount = xScratch2.w();
        em.a.fmov(xScratch, hwInput.a64VecD());
        // The sign and the exponent.
        em.a.lsr(xScratch2, xScratch, 52);
        em.a.sub(wCount, wCount, 1075);
        em.a.cmp(wCount, 31);
        em.a.b_ls(positiveLab);
        // The same without the sign.
        em.a.sub(wCount, wCount, 1 << 11);
        em.a.cmp(wCount, 31);
        em.a.b_ls(negativeLab);
        // All low bits are zero, or it is infinite.
        em.a.mov(wRes, a64::wzr);
        em.a.b(sp.contLab);
        em.a.bind(negativeLab);
        em.a.neg(wBits, wBits);
        em.a.bind(positiveLab);
        em.a.lsl(wRes, wBits, wCount);
        em.a.b(sp.contLab);
      });
}

void Emitter::bits32ToNumber(FR frRes, FR frInput, bool isSigned) {
  comment(
      "// %s r%u, r%u",
      isSigned ? "I32ToN" : "U32ToN",
      frRes.index(),
      frInput.index());

  HWReg hwInput = getOrAllocFRInGpX(frInput, true);
  emitTypeAssert(frInput, hwInput, TypePred::IsBits32);
  HWReg hwRes = getOrAllocFRInVecD(frRes, false);
  frUpdatedWithHW(frRes, hwRes, FRType::Number);

  if (isSigned)
    a.scvtf(hwRes.a64VecD(), hwInput.a64GpX().w());
  else
    a.ucvtf(hwRes.a64VecD(), hwInput.a64GpX().w());
}

void Emitter::bits32BinOp(
    FR frRes,
    FR frLeft,
    FR frRight,
    const char *name,
    void (*op)(
        a64::Assembler &a,
        const a64::GpW &res,
        const a64::GpW &left,
        const a64::GpW &right)) {
  comment(
      "// %s r%u, r%u, r%u",
      name,
      frRes.index(),
      frLeft.index(),
      frRight.index());

  HWReg hwLeft = getOrAllocFRInGpX(frLeft, true);
  HWReg hwRight = getOrAllocFRInGpX(frRight, true);
  emitTypeAssert(frLeft, hwLeft, TypePred::IsBits32);
  emitTypeAssert(frRight, hwRight, TypePred::IsBits32);
  HWReg hwRes = getOrAllocFRInGpX(frRes, false);
  frUpdatedWithHW(frRes, hwRes, FRType::Number);

  // A 32-bit operation clears the upper half of its result.
  op(a, hwRes.a64GpX().w(), hwLeft.a64GpX().w(), hwRight.a64GpX().w());
}

void Emitter::addEmptyString(FR frRes, FR frInput) {
  comment("// AddEmptyString r%u, r%u", frRes.index(), frInput.index());

  syncAllFRTempExcept(frRes != frInput ? frRes : FR());
  // TODO: As with binary bit ops, it should be possible to only do this in the
  // slow path.
  syncToFrame(frInput);

  asmjit::Label slowPathLab = newSlowPathLabel();
  asmjit::Label contLab = newContLabel();

  HWReg hwInput = getOrAllocFRInGpX(frInput, true);
  HWReg hwTemp = allocTempGpX();
  freeReg(hwTemp);
  freeAllFRTempExcept(frRes);

  HWReg hwRes = getOrAllocFRInGpX(frRes, false);

  // Check if the input is already a string and don't do anything.
  emit_sh_ljs_is_string(a, hwTemp.a64GpX(), hwInput.a64GpX());
  a.b_ne(slowPathLab);

  // Fast path.
  movHWFromHW<false>(hwRes, hwInput);
  frUpdatedWithHW(frRes, hwRes, FRType::Pointer);

  a.bind(contLab);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [frRes, frInput, hwRes](Emitter &em, SlowPath &sp) {
        em.comment(
            "// Slow path: AddEmptyString r%u, r%u",
            frRes.index(),
            frInput.index());
        em.a.bind(sp.slowPathLab);
        em.a.mov(a64::x0, xRuntime);
        em.loadFrameAddr(a64::x1, frInput);
        EMIT_RUNTIME_CALL(
            em,
            SHLegacyValue (*)(SHRuntime *, const SHLegacyValue *),
            _sh_ljs_add_empty_string_rjs);
        em.movHWFromHW<false>(hwRes, HWReg::gpX(0));
        em.a.b(sp.contLab);
      });
}

void Emitter::arithUnop(
    bool forceNumber,
    FR frRes,
    FR frInput,
    const char *name,
    void (*fast)(
        a64::Assembler &a,
        const a64::VecD &dst,
        const a64::VecD &src,
        const a64::VecD &tmp),
    void *slowCall,
    const char *slowCallName) {
  comment("// %s r%u, r%u", name, frRes.index(), frInput.index());

  HWReg hwRes, hwInput;
  asmjit::Label slowPathLab;
  asmjit::Label contLab;
  bool inputIsNum;

  if (forceNumber) {
    frameRegs_[frInput.index()].localType = FRType::Number;
    inputIsNum = true;
  } else {
    inputIsNum = isFRKnownNumber(frInput);
  }

  hwInput = getOrAllocFRInVecD(frInput, true);
  if (inputIsNum)
    emitTypeAssert(frInput, hwInput, TypePred::IsNumber);
  if (!inputIsNum) {
    slowPathLab = newSlowPathLabel();
    contLab = newContLabel();
    syncAllFRTempExcept(frRes != frInput ? frRes : FR());
    syncToFrame(frInput);

    // Since HermesValue is NaN-boxed we know that all non-number values will be
    // NaN. So we can conveniently test for non-number values by checking for
    // NaN (which does not compare equal to itself).
    static_assert(HERMESVALUE_VERSION == 2, "Non-numbers must be NaN");
    a.fcmp(hwInput.a64VecD(), hwInput.a64VecD());
    a.b_ne(slowPathLab);
  }

  hwRes = getOrAllocFRInVecD(frRes, false);
  HWReg hwTmp = hwRes != hwInput ? hwRes : allocTempVecD();
  fast(a, hwRes.a64VecD(), hwInput.a64VecD(), hwTmp.a64VecD());
  if (hwRes == hwInput)
    freeReg(hwTmp);

  frUpdatedWithHW(
      frRes, hwRes, inputIsNum ? FRType::Number : FRType::UnknownPtr);

  if (inputIsNum)
    return;

  freeAllFRTempExcept(frRes);
  a.bind(contLab);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [name, frRes, frInput, hwRes, slowCall, slowCallName](
          Emitter &em, SlowPath &sp) {
        em.comment(
            "// Slow path: %s r%u, r%u", name, frRes.index(), frInput.index());
        em.a.bind(sp.slowPathLab);
        em.a.mov(a64::x0, xRuntime);
        em.loadFrameAddr(a64::x1, frInput);
        em.callRuntimeWithSavedIP(slowCall, slowCallName);
        em.movHWFromHW<false>(hwRes, HWReg::gpX(0));
        em.a.b(sp.contLab);
      });
}

void Emitter::booleanNot(FR frRes, FR frInput) {
  comment("// Not r%u, r%u", frRes.index(), frInput.index());

  // !x decided inline with the cases of jmpTrueFalse(). frRes may be frInput,
  // so on every path the result register is written only after the last read
  // of the input.
  if (isFRKnownType(frInput, FRType::Number)) {
    HWReg hwInput = getOrAllocFRInVecD(frInput, true);
    emitTypeAssert(frInput, hwInput, TypePred::IsNumber);
    HWReg hwRes = getOrAllocFRInGpX(frRes, false);
    const a64::GpX xRes = hwRes.a64GpX();

    // !x is true exactly for 0, -0 and NaN. fcmp reports equal (EQ) and
    // unordered (VS) separately, so set the result on EQ and then force it
    // to 1 when the compare was unordered.
    a.fcmp(hwInput.a64VecD(), 0.0);
    a.cset(xRes, a64::CondCode::kEQ);
    a.csinc(xRes, xRes, a64::xzr, a64::CondCode::kVC);
    emit_sh_ljs_bool(a, xRes);
    frUpdatedWithHW(frRes, hwRes, FRType::Bool);
    return;
  }

  if (isFRKnownType(frInput, FRType::Bool)) {
    HWReg hwInput = getOrAllocFRInGpX(frInput, true);
    emitTypeAssert(frInput, hwInput, TypePred::IsBool);
    HWReg hwRes = getOrAllocFRInGpX(frRes, false);

    static_assert(
        HERMESVALUE_VERSION == 2, "bool is encoded as a bit at kHV_BoolBitIdx");
    // The two booleans differ only in the bool bit.
    a.eor(hwRes.a64GpX(), hwInput.a64GpX(), 1ull << kHV_BoolBitIdx);
    frUpdatedWithHW(frRes, hwRes, FRType::Bool);
    return;
  }

  // toBoolean() inline for objects, undefined, null, booleans, symbols and
  // numbers; a string, a bigint and the empty value go to the helper, out of
  // line. The helper is a call, so no temp survives this instruction on
  // either path except the result, which the slow path writes after the
  // call.
  syncAllFRTempExcept(frRes != frInput ? frRes : FR());
  syncToFrame(frInput);
  HWReg hwInput = getOrAllocFRInGpX(frInput, true);
  // As in jmpTrueFalse(), the temps emit no code: every FR but frRes is
  // synced. They are allocated before hwRes so that it cannot alias them.
  HWReg hwTag = allocTempGpX();
  HWReg hwNum = allocTempVecD();
  freeAllFRTempExcept(frRes);
  HWReg hwRes = getOrAllocFRInGpX(frRes, false);
  freeReg(hwTag);
  freeReg(hwNum);

  const a64::GpX xInput = hwInput.a64GpX();
  const a64::GpX xTag = hwTag.a64GpX();
  const a64::GpX xRes = hwRes.a64GpX();
  asmjit::Label slowPathLab = newSlowPathLabel();
  asmjit::Label contLab = newContLabel();
  asmjit::Label numLab = a.newLabel();
  asmjit::Label truthyLab = a.newLabel();
  asmjit::Label falsyLab = a.newLabel();
  asmjit::Label encodeLab = a.newLabel();

  emitToBooleanDispatch(xInput, xTag, truthyLab, falsyLab, numLab, slowPathLab);
  // A boolean or a symbol: only `false` is falsy. The tag is dead, so its
  // register holds the constant.
  emit_sh_ljs_bool_const(a, xTag, false);
  a.cmp(xInput, xTag);
  a.cset(xRes, a64::CondCode::kEQ);
  a.b(encodeLab);

  a.bind(numLab);
  // As above: EQ for 0 and -0, VS for NaN.
  a.fmov(hwNum.a64VecD(), xInput);
  a.fcmp(hwNum.a64VecD(), 0.0);
  a.cset(xRes, a64::CondCode::kEQ);
  a.csinc(xRes, xRes, a64::xzr, a64::CondCode::kVC);
  a.bind(encodeLab);
  emit_sh_ljs_bool(a, xRes);
  a.b(contLab);

  a.bind(falsyLab);
  emit_sh_ljs_bool_const(a, xRes, true);
  a.b(contLab);

  a.bind(truthyLab);
  emit_sh_ljs_bool_const(a, xRes, false);
  a.bind(contLab);
  frUpdatedWithHW(frRes, hwRes, FRType::Bool);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [frRes, frInput, hwRes](Emitter &em, SlowPath &sp) {
        em.comment(
            "// Slow path: Not r%u, r%u", frRes.index(), frInput.index());
        em.a.bind(sp.slowPathLab);
        // The value was synced to the frame before the tests.
        em.loadFrameAddr(a64::x0, frInput);
        em.a.ldr(a64::x0, a64::Mem(a64::x0));
        EMIT_RUNTIME_CALL(em, bool (*)(SHLegacyValue), _sh_ljs_to_boolean);
        // Negate the result and add the bool tag.
        em.a.eor(hwRes.a64GpX(), a64::x0, 1);
        emit_sh_ljs_bool(em.a, hwRes.a64GpX());
        em.a.b(sp.contLab);
      });
}

void Emitter::bitNot(FR frRes, FR frInput) {
  comment("// BitNot r%u, r%u", frRes.index(), frInput.index());

  HWReg hwTempGpX = allocTempGpX();
  HWReg hwTempVecD = allocTempVecD();

  syncAllFRTempExcept(frRes != frInput ? frRes : FR());
  // TODO: As with binary bit ops, it should be possible to only do this in the
  // slow path.
  syncToFrame(frInput);

  asmjit::Label slowPathLab = newSlowPathLabel();
  asmjit::Label contLab = newContLabel();

  HWReg hwInput = getOrAllocFRInVecD(frInput, true);
  emit_double_is_int(
      a, hwTempGpX.a64GpX(), hwTempVecD.a64VecD(), hwInput.a64VecD());
  a.b_ne(slowPathLab);

  // Done allocating registers. Free them all and allocate the result.
  freeAllFRTempExcept({});
  freeReg(hwTempGpX);
  freeReg(hwTempVecD);
  HWReg hwRes = getOrAllocFRInVecD(frRes, false);
  frUpdatedWithHW(
      frRes,
      hwRes,
      isFRKnownType(frInput, FRType::Number) ? FRType::Number
                                             : FRType::UnknownPtr);

  // Perform the negation and write it to the result.
  a.mvn(hwTempGpX.a64GpX().w(), hwTempGpX.a64GpX().w());
  a.scvtf(hwRes.a64VecD(), hwTempGpX.a64GpX().w());

  a.bind(contLab);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [frRes, frInput, hwRes](Emitter &em, SlowPath &sp) {
        em.comment(
            "// Slow path: bitNot r%u, r%u", frRes.index(), frInput.index());
        em.a.bind(sp.slowPathLab);
        em.a.mov(a64::x0, xRuntime);
        em.loadFrameAddr(a64::x1, frInput);
        EMIT_RUNTIME_CALL(
            em,
            SHLegacyValue (*)(SHRuntime *, const SHLegacyValue *),
            _sh_ljs_bit_not_rjs);
        em.movHWFromHW<false>(hwRes, HWReg::gpX(0));
        em.a.b(sp.contLab);
      });
}

void Emitter::typeOf(FR frRes, FR frInput) {
  comment("// TypeOf r%u, r%u", frRes.index(), frInput.index());
  syncAllFRTempExcept(frRes == frInput ? FR() : frRes);
  syncToFrame(frInput);
  freeAllFRTempExcept(FR());

  a.mov(a64::x0, xRuntime);
  loadFrameAddr(a64::x1, frInput);
  // TODO: Use a function that preserves temporary registers.
  EMIT_RUNTIME_CALL(
      *this, SHLegacyValue (*)(SHRuntime *, SHLegacyValue *), _sh_ljs_typeof);

  HWReg hwRes = getOrAllocFRInAnyReg(frRes, false, HWReg::gpX(0));
  movHWFromHW<false>(hwRes, HWReg::gpX(0));
  frUpdatedWithHW(frRes, hwRes);
}

void Emitter::addS(FR frRes, FR frLeft, FR frRight) {
  comment(
      "// AddS r%u, r%u, r%u", frRes.index(), frLeft.index(), frRight.index());

  syncAllFRTempExcept(frRes != frLeft && frRes != frRight ? frRes : FR());
  syncToFrame(frLeft);
  syncToFrame(frRight);
  freeAllFRTempExcept({});

  a.mov(a64::x0, xRuntime);
  loadFrameAddr(a64::x1, frLeft);
  loadFrameAddr(a64::x2, frRight);
  EMIT_RUNTIME_CALL(
      *this,
      SHLegacyValue (*)(SHRuntime *, SHLegacyValue *, SHLegacyValue *),
      _sh_ljs_string_add);
  HWReg hwRes = getOrAllocFRInAnyReg(frRes, false, HWReg::gpX(0));
  movHWFromHW<false>(hwRes, HWReg::gpX(0));
  frUpdatedWithHW(frRes, hwRes);
}

void Emitter::mod(bool forceNumber, FR frRes, FR frLeft, FR frRight) {
  comment(
      "// %s%s r%u, r%u, r%u",
      "mod",
      forceNumber ? "N" : "",
      frRes.index(),
      frLeft.index(),
      frRight.index());
  HWReg hwRes, hwLeft, hwRight;
  asmjit::Label slowPathLab;
  asmjit::Label contLab;
  bool leftIsNum, rightIsNum, slow;

  if (forceNumber) {
    frameRegs_[frLeft.index()].localType = FRType::Number;
    frameRegs_[frRight.index()].localType = FRType::Number;
    leftIsNum = rightIsNum = true;
    slow = false;
  } else {
    leftIsNum = isFRKnownNumber(frLeft);
    rightIsNum = isFRKnownNumber(frRight);
    slow = !(rightIsNum && leftIsNum);
  }

  syncAllFRTempExcept(frRes != frLeft && frRes != frRight ? frRes : FR());

  if (slow) {
    slowPathLab = newSlowPathLabel();
    contLab = newContLabel();
    syncToFrame(frLeft);
    syncToFrame(frRight);
  }

  hwLeft = getOrAllocFRInVecD(frLeft, true);
  hwRight = getOrAllocFRInVecD(frRight, true);

  if (leftIsNum)
    emitTypeAssert(frLeft, hwLeft, TypePred::IsNumber);
  if (rightIsNum)
    emitTypeAssert(frRight, hwRight, TypePred::IsNumber);

  if (slow) {
    // Since HermesValue is NaN-boxed we know that all non-number values will be
    // NaN. So we can conveniently test for non-number values by checking for
    // NaN. We can do that with the VS condition code, which is set if either
    // operand to fcmp is NaN.
    static_assert(HERMESVALUE_VERSION == 2, "Non-numbers must be NaN");
    a.fcmp(hwLeft.a64VecD(), hwRight.a64VecD());
    a.b_vs(slowPathLab);
  }

  // Make sure d0, d1 are unused.
  syncAndFreeTempReg(HWReg::vecD(0));
  movHWFromFR(HWReg::vecD(0), frLeft);
  syncAndFreeTempReg(HWReg::vecD(1));
  movHWFromFR(HWReg::vecD(1), frRight);

  EMIT_RUNTIME_CALL(*this, double (*)(double, double), _sh_mod_double);
  freeAllFRTempExcept({});
  hwRes = getOrAllocFRInAnyReg(frRes, false, HWReg::vecD(0));
  movHWFromHW<false>(hwRes, HWReg::vecD(0));
  frUpdatedWithHW(frRes, hwRes);

  if (!slow)
    return;

  a.bind(contLab);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [frRes, frLeft, frRight, hwRes](Emitter &em, SlowPath &sp) {
        em.comment(
            "// mod r%u, r%u, r%u",
            frRes.index(),
            frLeft.index(),
            frRight.index());
        em.a.bind(sp.slowPathLab);
        em.a.mov(a64::x0, xRuntime);
        em.loadFrameAddr(a64::x1, frLeft);
        em.loadFrameAddr(a64::x2, frRight);
        EMIT_RUNTIME_CALL(
            em,
            SHLegacyValue (*)(
                SHRuntime *, const SHLegacyValue *, const SHLegacyValue *),
            _sh_ljs_mod_rjs);
        em.movHWFromHW<false>(hwRes, HWReg::gpX(0));
        em.a.b(sp.contLab);
      });
}

void Emitter::arithBinOp(
    bool forceNumber,
    FR frRes,
    FR frLeft,
    FR frRight,
    const char *name,
    void (*fast)(
        a64::Assembler &a,
        const a64::VecD &res,
        const a64::VecD &dl,
        const a64::VecD &dr),
    void *slowCall,
    const char *slowCallName) {
  comment(
      "// %s r%u, r%u, r%u",
      name,
      frRes.index(),
      frLeft.index(),
      frRight.index());
  HWReg hwRes, hwLeft, hwRight;
  asmjit::Label slowPathLab;
  asmjit::Label contLab;
  bool leftIsNum, rightIsNum, slow;

  if (forceNumber) {
    frameRegs_[frLeft.index()].localType = FRType::Number;
    frameRegs_[frRight.index()].localType = FRType::Number;
    leftIsNum = rightIsNum = true;
    slow = false;
  } else {
    leftIsNum = isFRKnownNumber(frLeft);
    rightIsNum = isFRKnownNumber(frRight);
    slow = !(rightIsNum && leftIsNum);
  }

  hwLeft = getOrAllocFRInVecD(frLeft, true);
  hwRight = getOrAllocFRInVecD(frRight, true);

  if (leftIsNum)
    emitTypeAssert(frLeft, hwLeft, TypePred::IsNumber);
  if (rightIsNum)
    emitTypeAssert(frRight, hwRight, TypePred::IsNumber);

  if (slow) {
    slowPathLab = newSlowPathLabel();
    contLab = newContLabel();
    syncAllFRTempExcept(frRes != frLeft && frRes != frRight ? frRes : FR());
    syncToFrame(frLeft);
    syncToFrame(frRight);
    freeAllFRTempExcept({});
  }

  hwRes = getOrAllocFRInVecD(frRes, false);
  frUpdatedWithHW(frRes, hwRes, !slow ? FRType::Number : FRType::UnknownPtr);

  if (slow) {
    // Since HermesValue is NaN-boxed we know that all non-number values will be
    // NaN. So we can conveniently test for non-number values by checking for
    // NaN. We can do that with the VS condition code, which is set if either
    // operand to fcmp is NaN.
    static_assert(HERMESVALUE_VERSION == 2, "Non-numbers must be NaN");
    a.fcmp(hwLeft.a64VecD(), hwRight.a64VecD());
    a.b_vs(slowPathLab);
  }

  fast(a, hwRes.a64VecD(), hwLeft.a64VecD(), hwRight.a64VecD());

  if (!slow)
    return;

  a.bind(contLab);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [name, frRes, frLeft, frRight, hwRes, slowCall, slowCallName](
          Emitter &em, SlowPath &sp) {
        em.comment(
            "// %s r%u, r%u, r%u",
            name,
            frRes.index(),
            frLeft.index(),
            frRight.index());
        em.a.bind(sp.slowPathLab);
        em.a.mov(a64::x0, xRuntime);
        em.loadFrameAddr(a64::x1, frLeft);
        em.loadFrameAddr(a64::x2, frRight);
        em.callRuntimeWithSavedIP(slowCall, slowCallName);
        em.movHWFromHW<false>(hwRes, HWReg::gpX(0));
        em.a.b(sp.contLab);
      });
}

void Emitter::bitBinOp(
    FR frRes,
    FR frLeft,
    FR frRight,
    bool unsignedRes,
    const char *name,
    SHLegacyValue (*slowCall)(
        SHRuntime *shr,
        const SHLegacyValue *a,
        const SHLegacyValue *b),
    const char *slowCallName,
    void (*fast)(
        a64::Assembler &a,
        const a64::GpX &res,
        const a64::GpX &dl,
        const a64::GpX &dr)) {
  comment(
      "// %s r%u, r%u, r%u",
      name,
      frRes.index(),
      frLeft.index(),
      frRight.index());

  HWReg hwTempLGpX = allocTempGpX();
  HWReg hwTempRGpX = allocTempGpX();
  HWReg hwTempLVecD = allocTempVecD();
  HWReg hwTempRVecD = allocTempVecD();

  syncAllFRTempExcept(frRes != frLeft && frRes != frRight ? frRes : FR());
  // TODO: In principle, it should be possible to only sync these in the slow
  // path. If we do that, we have to ensure that the frameUpToDate bit is not
  // set, since subsequent instructions cannot rely on it. To do this, we would
  // need to preserve information for the slow path to know whether they were
  // already sync'd to memory.
  syncToFrame(frLeft);
  syncToFrame(frRight);

  asmjit::Label slowPathLab = newSlowPathLabel();
  asmjit::Label contLab = newContLabel();

  HWReg hwLeft = getOrAllocFRInVecD(frLeft, true);
  emit_double_is_int(
      a, hwTempLGpX.a64GpX(), hwTempLVecD.a64VecD(), hwLeft.a64VecD());
  a.b_ne(slowPathLab);

  // Do the same for the RHS.
  HWReg hwRight = getOrAllocFRInVecD(frRight, true);
  emit_double_is_int(
      a, hwTempRGpX.a64GpX(), hwTempRVecD.a64VecD(), hwRight.a64VecD());
  a.b_ne(slowPathLab);

  // Done allocating registers. Free them all and allocate the result.
  freeAllFRTempExcept({});
  freeReg(hwTempLGpX);
  freeReg(hwTempRGpX);
  freeReg(hwTempLVecD);
  freeReg(hwTempRVecD);
  HWReg hwRes = getOrAllocFRInVecD(frRes, false);
  frUpdatedWithHW(
      frRes,
      hwRes,
      isFRKnownNumber(frLeft) && isFRKnownNumber(frRight) ? FRType::Number
                                                          : FRType::UnknownPtr);

  // Invoke the fast path, and move the result back as a 32 bit integer.
  fast(a, hwTempLGpX.a64GpX(), hwTempLGpX.a64GpX(), hwTempRGpX.a64GpX());
  if (unsignedRes)
    a.ucvtf(hwRes.a64VecD(), hwTempLGpX.a64GpX().w());
  else
    a.scvtf(hwRes.a64VecD(), hwTempLGpX.a64GpX().w());

  a.bind(contLab);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [name, frRes, frLeft, frRight, hwRes, slowCall, slowCallName](
          Emitter &em, SlowPath &sp) {
        em.comment(
            "// %s r%u, r%u, r%u",
            name,
            frRes.index(),
            frLeft.index(),
            frRight.index());
        em.a.bind(sp.slowPathLab);
        em.a.mov(a64::x0, xRuntime);
        em.loadFrameAddr(a64::x1, frLeft);
        em.loadFrameAddr(a64::x2, frRight);
        em.callRuntimeWithSavedIP((void *)slowCall, slowCallName);
        em.movHWFromHW<false>(hwRes, HWReg::gpX(0));
        em.a.b(sp.contLab);
      });
}

void Emitter::strictEqualImpl(bool invert, FR frRes, FR frLeft, FR frRight) {
  comment(
      "// %s r%u, r%u, r%u",
      !invert ? "StrictEq" : "StrictNEq",
      frRes.index(),
      frLeft.index(),
      frRight.index());

  // Fast path for raw-only comparison. One of the operands is a non-number
  // non-pointer value, meaning we can compare bits directly.
  if (isFRKnownBool(frLeft) || isFRKnownBool(frRight) ||
      isFRKnownOtherNonPtr(frLeft) || isFRKnownOtherNonPtr(frRight)) {
    HWReg hwLeft = getOrAllocFRInGpX(frLeft, true);
    HWReg hwRight = getOrAllocFRInGpX(frRight, true);

    // Evaluate and check the guards before frRes is declared updated below:
    // frRes may alias frLeft/frRight, and frUpdatedWithHW would otherwise
    // make isFRKnownBool/isFRKnownOtherNonPtr true only because of the
    // result declaration, asserting a predicate against a register that
    // still holds the (differently-typed) original operand.
    if (isFRKnownBool(frLeft) || isFRKnownOtherNonPtr(frLeft))
      emitTypeAssert(frLeft, hwLeft, TypePred::BitComparable);
    if (isFRKnownBool(frRight) || isFRKnownOtherNonPtr(frRight))
      emitTypeAssert(frRight, hwRight, TypePred::BitComparable);

    HWReg hwRes = getOrAllocFRInGpX(frRes, false);
    frUpdatedWithHW(frRes, hwRes, FRType::Bool);

    a.cmp(hwLeft.a64GpX(), hwRight.a64GpX());
    a.cset(hwRes.a64GpX(), !invert ? a64::CondCode::kEQ : a64::CondCode::kNE);
    emit_sh_ljs_bool(a, hwRes.a64GpX());
    return;
  }

  // Fast path for number (double) comparison.
  // One of the operands is a number, so there's two cases:
  // * It's NaN: it'll fcmp false against everything which is what we want.
  // * It's not NaN: It won't have NaN tag bits so it'll compare false against
  //   all non-double HVs and correctly fcmp true against the same number.
  if (isFRKnownNumber(frLeft) || isFRKnownNumber(frRight)) {
    // Do this always, since this could be the end of the BB.
    HWReg hwLeftD = getOrAllocFRInVecD(frLeft, true);
    HWReg hwRightD = getOrAllocFRInVecD(frRight, true);

    // See the raw-bit tier above: evaluate and check the guards before
    // frRes is declared updated, since frRes may alias frLeft/frRight and
    // frUpdatedWithHW would otherwise perturb isFRKnownNumber's answer.
    if (isFRKnownNumber(frLeft))
      emitTypeAssert(frLeft, hwLeftD, TypePred::IsNumber);
    if (isFRKnownNumber(frRight))
      emitTypeAssert(frRight, hwRightD, TypePred::IsNumber);

    HWReg hwRes = getOrAllocFRInGpX(frRes, false);
    frUpdatedWithHW(frRes, hwRes, FRType::Bool);

    a.fcmp(hwLeftD.a64VecD(), hwRightD.a64VecD());
    a.cset(hwRes.a64GpX(), !invert ? a64::CondCode::kEQ : a64::CondCode::kNE);
    emit_sh_ljs_bool(a, hwRes.a64GpX());
    return;
  }

  HWReg hwLeftD = getOrAllocFRInVecD(frLeft, true);
  HWReg hwRightD = getOrAllocFRInVecD(frRight, true);

  // Allocate registers used for non-number comparisons.
  HWReg hwLeft = getOrAllocFRInGpX(frLeft, true);
  HWReg hwRight = getOrAllocFRInGpX(frRight, true);
  HWReg hwTmpLeft = allocTempGpX();
  HWReg hwTmpRight = allocTempGpX();
  a64::GpX xTmpLeft = hwTmpLeft.a64GpX();
  a64::GpX xTmpRight = hwTmpRight.a64GpX();
  freeReg(hwTmpLeft);
  freeReg(hwTmpRight);

  // Labels for non-number comparisons.
  auto nonNumberLab = a.newLabel();
  auto equalLab = a.newLabel();
  auto notEqualLab = a.newLabel();

  // Set up slow path.
  auto slowPathLab = newSlowPathLabel();
  auto contLab = newContLabel();
  syncAllFRTempExcept(frRes != frLeft && frRes != frRight ? frRes : FR());
  syncToFrame(frLeft);
  syncToFrame(frRight);
  freeAllFRTempExcept({});

  HWReg hwRes = getOrAllocFRInGpX(frRes, false, HWReg::gpX(0));
  frUpdatedWithHW(frRes, hwRes, FRType::Bool);
  a64::GpX xRes = hwRes.a64GpX();

  // Start by comparing doubles with fcmp.
  a.fcmp(hwLeftD.a64VecD(), hwRightD.a64VecD());

  // Since HermesValue is NaN-boxed we know that all non-number values will be
  // NaN. So we can conveniently test for non-number values by checking for
  // NaN. We can do that with the VS condition code, which is set if either
  // operand to fcmp is NaN.
  static_assert(HERMESVALUE_VERSION == 2, "Non-numbers must be NaN");
  a.b_vs(nonNumberLab);

  // Store the result of the comparison in the lowest bit of tmpCmpRes.
  // asmjit will convert CondCode to the correct encoding for use in the opcode.
  a.cset(xRes, invert ? a64::CondCode::kNE : a64::CondCode::kEQ);
  emit_sh_ljs_bool(a, xRes);

  a.b(contLab);

  // May be JS NaN (not a number, but really it is a number).
  a.bind(nonNumberLab);
  emit_sh_ljs_is_double(a, hwLeft.a64GpX(), xTmpLeft);
  // Left is actually the JS NaN, which is never equal to anything.
  // No need to check RHS for JS NaN, because it won't cause false positive
  // on the raw bit check below.
  a.b_lo(notEqualLab);

  // Compare bits directly.
  // If they match exactly, the two values are equal.
  a.cmp(hwLeft.a64GpX(), hwRight.a64GpX());
  a.b_eq(equalLab);

  // First compare the tags. If they don't match, the two values are NOT equal.
  emit_sh_ljs_get_tag(a, xTmpLeft, hwLeft.a64GpX());
  emit_sh_ljs_get_tag(a, xTmpRight, hwRight.a64GpX());
  a.cmp(xTmpLeft, xTmpRight);
  a.b_ne(notEqualLab);

  // If the LHS is either a non-pointer or an object, we can compare raw values
  // only. We've already checked and we know that the raw values are not the
  // same, so if this is a non-pointer or an object, then the two values are NOT
  // strictly equal.
  emit_sh_ljs_tag_is_pointer(a, xTmpLeft);
  a.b_lo(notEqualLab);
  emit_sh_ljs_tag_is_object(a, xTmpLeft);
  a.b_eq(notEqualLab);

  // Now we know that the LHS is a non-object pointer.

  // Fast string path: string inequality can be easily determined by checking
  // the lengths. If the LHS isn't a string, go to slow path.
  emit_sh_ljs_tag_is_string(a, xTmpLeft);
  a.b_ne(slowPathLab);

  emit_stringprim_get_length_and_flags(a, xTmpLeft, hwLeft.a64GpX());
  emit_stringprim_get_length_and_flags(a, xTmpRight, hwRight.a64GpX());
  // XOR the lengths together and mask the result.
  // xTmpLeft will be nonzero if the lengths don't match.
  a.eor(xTmpLeft, xTmpLeft, xTmpRight);
  a.and_(xTmpLeft, xTmpLeft, RuntimeOffsets::stringPrimitiveLengthMask);
  // Length mismatch means we're done, the two values are NOT equal.
  a.cbnz(xTmpLeft, notEqualLab);
  a.b(slowPathLab);

  // Jump here if the result should be "equal".
  // Returns true if not inverted, false if inverted.
  a.bind(equalLab);
  emit_sh_ljs_bool_const(a, xRes, !invert);
  a.b(contLab);

  // Jump here if the result should be "not equal".
  // Returns false if not inverted, true if inverted.
  a.bind(notEqualLab);
  emit_sh_ljs_bool_const(a, xRes, invert);

  a.bind(contLab);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [invert, frRes, frLeft, frRight, hwRes](Emitter &em, SlowPath &sp) {
        em.comment(
            "// Slow path: %s r%u, r%u, r%u",
            !invert ? "StrictEq" : "StrictNEq",
            frRes.index(),
            frLeft.index(),
            frRight.index());
        em.a.bind(sp.slowPathLab);
        // _sh_ljs_strict_equal takes its arguments by value.
        em._loadFrame(HWReg::gpX(0), frLeft);
        em._loadFrame(HWReg::gpX(1), frRight);
        em.callRuntimeWithSavedIP(
            (void *)_sh_ljs_strict_equal, "_sh_ljs_strict_equal");

        // Invert the slow path result if needed.
        if (invert)
          em.a.eor(hwRes.a64GpX(), a64::x0, 1);
        else
          em.movHWFromHW<false>(hwRes, HWReg::gpX(0));

        // Comparison functions return bool, so encode it.
        emit_sh_ljs_bool(em.a, hwRes.a64GpX());
        em.a.b(sp.contLab);
      });
}

void Emitter::compareImpl(
    FR frRes,
    FR frLeft,
    FR frRight,
    const char *name,
    a64::CondCode condCode,
    void *slowCall,
    const char *slowCallName,
    bool invSlow,
    bool passArgsByVal) {
  comment(
      "// %s r%u, r%u, r%u",
      name,
      frRes.index(),
      frLeft.index(),
      frRight.index());
  HWReg hwLeft, hwRight;
  asmjit::Label slowPathLab;
  asmjit::Label contLab;
  bool leftIsNum, rightIsNum, slow;

  leftIsNum = isFRKnownNumber(frLeft);
  rightIsNum = isFRKnownNumber(frRight);
  slow = !(rightIsNum && leftIsNum);

  hwLeft = getOrAllocFRInVecD(frLeft, true);
  hwRight = getOrAllocFRInVecD(frRight, true);
  if (leftIsNum)
    emitTypeAssert(frLeft, hwLeft, TypePred::IsNumber);
  if (rightIsNum)
    emitTypeAssert(frRight, hwRight, TypePred::IsNumber);
  if (slow) {
    slowPathLab = newSlowPathLabel();
    contLab = newContLabel();
    syncAllFRTempExcept(frRes != frLeft && frRes != frRight ? frRes : FR());
    syncToFrame(frLeft);
    syncToFrame(frRight);
    freeAllFRTempExcept({});
  }

  HWReg hwRes = getOrAllocFRInGpX(frRes, false, HWReg::gpX(0));
  a64::GpX xRes = hwRes.a64GpX();

  a.fcmp(hwLeft.a64VecD(), hwRight.a64VecD());

  if (slow) {
    // Since HermesValue is NaN-boxed we know that all non-number values will be
    // NaN. So we can conveniently test for non-number values by checking for
    // NaN. We can do that with the VS condition code, which is set if either
    // operand to fcmp is NaN.
    static_assert(HERMESVALUE_VERSION == 2, "Non-numbers must be NaN");
    a.b_vs(slowPathLab);
  }

  // Store the result of the comparison in the lowest bit of tmpCmpRes.
  // asmjit will convert CondCode to the correct encoding for use in the opcode.
  a.cset(xRes, condCode);

  // Encode bool.
  emit_sh_ljs_bool(a, xRes);
  frUpdatedWithHW(frRes, hwRes, FRType::Bool);

  if (!slow)
    return;

  a.bind(contLab);

  slowPaths_.emplace_back(
      slowPathLab,
      contLab,
      emittingIP,
      [name,
       frRes,
       frLeft,
       frRight,
       hwRes,
       invSlow,
       passArgsByVal,
       slowCall,
       slowCallName](Emitter &em, SlowPath &sp) {
        em.comment(
            "// Slow path: j_%s r%u, r%u, r%u",
            name,
            frRes.index(),
            frLeft.index(),
            frRight.index());
        em.a.bind(sp.slowPathLab);
        if (passArgsByVal) {
          em._loadFrame(HWReg::gpX(0), frLeft);
          em._loadFrame(HWReg::gpX(1), frRight);
        } else {
          em.a.mov(a64::x0, xRuntime);
          em.loadFrameAddr(a64::x1, frLeft);
          em.loadFrameAddr(a64::x2, frRight);
        }
        em.callRuntimeWithSavedIP(slowCall, slowCallName);

        // Invert the slow path result if needed.
        if (invSlow)
          em.a.eor(hwRes.a64GpX(), a64::x0, 1);
        else
          em.movHWFromHW<false>(hwRes, HWReg::gpX(0));

        // Comparison functions return bool, so encode it.
        emit_sh_ljs_bool(em.a, hwRes.a64GpX());
        em.a.b(sp.contLab);
      });
}

} // namespace hermes::vm::arm64
#endif // HERMESVM_JIT_ARM64

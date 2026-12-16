/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/JIT/Config.h"
#if HERMESVM_JIT_ARM64

#include "JitEmitter-internal.h"

#include "hermes/VM/BoxedDouble.h"
#include "hermes/VM/JSObject-inline.h"
#include "llvh/Support/Debug.h"

#define DEBUG_TYPE "jit"

namespace hermes::vm::arm64 {

void Emit_sh_shv_decode::emitFirstCase(a64::Assembler &a) {
#ifdef HERMESVM_BOXED_DOUBLES
  static_assert(HERMESVALUE_VERSION == 2, "Constructing HermesValue from bits");
  static_assert(HermesValue32::kVersion == 1, "Decoding HV32 bits");
  constexpr uint64_t kHV32TagMask = (1 << HermesValue32::kNumTagBits) - 1;

  // Start by testing the tag bits for 0, if so, this is a "compressed HV64".
  static_assert((int)HermesValue32::Tag::CompressedHV64 == 0);
  a.tst(xInOut, kHV32TagMask);
  // If the tag is non-zero, jump to the pointer check.
  a.b_ne(ptrLab);
  // CompressedHV64, just shift the bits if needed. Note the case where
  // HermesValue32 is actually 64 bits is only used for testing, so it is not
  // worth optimising here.
  if constexpr (sizeof(SmallHermesValue) < sizeof(HermesValue))
    a.lsl(xInOut, xInOut, 32);
#endif
}

void Emit_sh_shv_decode::emitRestCases(a64::Assembler &a) {
#ifndef NDEBUG
  assert(!restEmitted && "Rest cases already emitted");
  restEmitted = true;
#endif
#ifdef HERMESVM_BOXED_DOUBLES
  asmjit::Label symLab = a.newLabel();
  asmjit::Label bdLab = a.newLabel();

  static_assert(HERMESVALUE_VERSION == 2, "Constructing HermesValue from bits");
  static_assert(HermesValue32::kVersion == 1, "Decoding HV32 bits");
  constexpr uint64_t kHV32TagMask = (1 << HermesValue32::kNumTagBits) - 1;

  a.bind(ptrLab);

  // See the comments below for why the exact bits are important.
  static_assert((int)HermesValue32::Tag::String == 0b01);
  static_assert((int)HermesValue32::Tag::BigInt == 0b10);
  static_assert((int)HermesValue32::Tag::Object == 0b11);
  // We know that the tag is 3 bits, and we have already checked for 0, so we
  // can check for the 3 interesting pointer tags (which are in the range 1-3,
  // i.e., less than 2^2) just by testing the most significant bit of the tag.
  a.tbnz(xInOut, 2, symLab);
  // We can decompress the pointer right away, since the HV32 representation
  // just makes it look like an unaligned compressed pointer.
  emit_sh_cp_decode_non_null(a, xInOut);
  // Now we insert the new tag. First compute the "base" tag. The HV64 tag for a
  // pointer can be computed by adding the HV32 tag to this base.
  constexpr uint16_t baseTag =
      (uint16_t)HermesValue::Tag::Str - (uint16_t)HermesValue32::Tag::String;
  // Move in the base tag.
  a.movk(xInOut, baseTag, kHV_NumDataBits);

  // We know that the base tag has zeroes in its low 2 bits, and the HV32 tag is
  // known to be in the low 2 bits at this point. So we can use bfi to simply
  // copy those low bits over.
  static_assert((baseTag & 0b11) == 0);
  a.bfi(xInOut, xInOut, kHV_NumDataBits, 2);

  // Clear the HV32 tag in the low bits.
  a.and_(xInOut, xInOut, ~kHV32TagMask);
  a.b(doneLab);

  a.bind(symLab);
  // There are only two cases left, Symbol and BoxedDouble. We can distinguish
  // them with a single bit.
  static_assert((int)HermesValue32::Tag::BoxedDouble == 0b100);
  static_assert((int)HermesValue32::Tag::Symbol == 0b101);
  static_assert((int)HermesValue32::Tag::_Last == 0b110);
  // Test the low bit, to distinguish Symbol and BoxedDouble.
  a.tbz(xInOut, 0, bdLab);
  // SymbolID has a 17-bit tag in HV64, which means the tag cannot be inserted
  // in a single instruction. However, we can exploit the fact that HV64 tags
  // are particular double NaN's, with a sign bit of 1 and all-1 exponents, so
  // they start with 0xfff. This means that the most significant bits of the tag
  // are 1, and we can shift in those bits with an asr below as we shift out the
  // HV32 tag. First, insert the low 14 bits of the symbol tag as a 16 bit
  // immediate.
  constexpr uint16_t symTag =
      (uint16_t)((uint32_t)HVETag_Symbol << (HermesValue32::kNumTagBits - 1));
  // Assert that the top bits are preserved with an arithmetic right shift.
  static_assert(
      ((int16_t)symTag) >> (HermesValue32::kNumTagBits - 1) == HVETag_Symbol);
  a.movk(xInOut, symTag, kHV_NumDataBits);
  // Next, shift in the high 1's as we shift out the HV32 tag.
  a.asr(xInOut, xInOut, HermesValue32::kNumTagBits);
  a.b(doneLab);

  a.bind(bdLab);
  // It is a boxed double. As with pointers, we can decode it as a compressed
  // pointer first.
  emit_sh_cp_decode_non_null(a, xInOut);
  // Since the tag is still present, subtract it from the offset.
  constexpr size_t bdOffs = RuntimeOffsets::boxedDoubleValue -
      (size_t)HermesValue32::Tag::BoxedDouble;
  a.ldr(xInOut, a64::Mem(xInOut, bdOffs));
#endif
}

#ifdef HERMESVM_BOXED_DOUBLES
void emit_shv_encode_or_slow(
    a64::Assembler &a,
    const a64::GpX &xOut,
    const a64::GpX &xIn,
    const a64::GpX &xTemp,
    const asmjit::Label &slowLab,
    const asmjit::Label &boxLab) {
  assert(xOut != xIn && "the output must not alias the input");
  assert(xTemp != xIn && xTemp != xOut && "the scratch must differ from both");
  static_assert(HERMESVALUE_VERSION == 2, "Reading a HermesValue's ETag");
  static_assert(HermesValue32::kVersion == 1, "Encoding HV32 bits");

  // The comment is emitted here rather than by the callers so that the
  // default heap-value mode, where this function does not exist, emits
  // nothing whatsoever -- not even a comment line. Emitter::commentV() ends
  // in exactly this call.
  a.comment("// Encode the value as a SmallHermesValue");

  asmjit::Label ptrLab = a.newLabel();
  asmjit::Label symLab = a.newLabel();
  asmjit::Label doneLab = a.newLabel();

  // HermesValue32::encodeHermesValue(), case for case:
  //
  //   number or compressible -> a right shift, or a BoxedDouble, which the
  //                             caller allocates: jump to boxLab;
  //   String/BigInt/Object   -> a compressed pointer with a remapped tag;
  //   Symbol                 -> the id shifted up over the tag.
  //
  // The dispatch is on the ETag rather than the tag, because the first case
  // is an ETag range test -- HermesValue::isNumberOrCompressible() -- and the
  // other two fall out of the same value with no second shift.
  a.asr(xOut, xIn, kHV_NumDataBits - 1);
  // isNumberOrCompressible(): etag <= LastNumberOrCompressible read as
  // unsigned, which is exactly the comparison the runtime makes. Every
  // double's ETag is either a small non-negative number or below
  // HVETag_Empty; the tags this excludes -- Symbol, RawHV32 and the three
  // pointer tags -- are precisely the ones that sort ABOVE it once the
  // negative ETags are read as unsigned.
  //
  // arm64: the ETags are negative, and negating one makes it a small positive
  // that encodes as an ADD/SUB immediate, so this is `cmn` against its
  // negation rather than x86-64's `cmp` against a sign-extended imm32. The
  // flags are the same ones `cmp` would set -- adding N is subtracting -N --
  // so b.hi is `ja`. It is the idiom every emit_sh_ljs_is_*() next door uses.
  static_assert(
      (int16_t)HVETag_LastNumberOrCompressible == (int16_t)(-10),
      "HVETag_LastNumberOrCompressible must be -10");
  a.cmn(xOut, -HVETag_LastNumberOrCompressible);
  a.b_hi(ptrLab);

#if HERMESVM_SANITIZE_HANDLES != 0
  // Handle sanitization has encodeHermesValue() allocate on EVERY non-pointer
  // encode -- canInlineCompressibleOrNumberHV64() refuses to inline any
  // number, so that callers cannot get away with treating a
  // SmallHermesValue holding one as anything but a pointer, and
  // encodeHermesValue() additionally forces a throwaway encodeNumberValue()
  // for its side effect of moving the heap. The caller's inline box
  // allocation would skip the young collection HadesGC::makeAImpl() forces
  // in that mode, so this whole case is declined to the helper, which does
  // both, and boxLab is never taken.
  //
  // Be honest about what that does NOT cover: only this arm declines. The
  // symbol arm below still encodes inline, so a JIT symbol store skips the
  // heap move that the runtime's encodeSymbolValue() path would have
  // triggered, and a stale handle that only that store would have exposed
  // stays hidden. That is a loss of sanitizer coverage, not of correctness --
  // the encoding written is the one the runtime writes -- and closing it
  // would mean declining every store under Handle-San, which is a bigger
  // behavior change than the sanitizer is worth here.
  (void)boxLab;
  a.b(slowLab);
#else
  // canInlineCompressibleOrNumberHV64(): the value is inline-representable
  // exactly when its low 64 - kShvValueBits bits are zero.
  //
  // arm64: those bits are a run of low ones, which is the shape of an AArch64
  // logical immediate, so this is a single `tst` against the mask and needs
  // neither the scratch nor the copy x86-64's shift-them-off-the-top spends.
  static_assert(
      RuntimeOffsets::kShvValueBits != 0 && RuntimeOffsets::kShvValueBits < 64,
      "the mask must be a non-empty, non-full run of ones to encode as a "
      "logical immediate");
  constexpr uint64_t kInlineMask =
      ((uint64_t)1 << (64 - RuntimeOffsets::kShvValueBits)) - 1;
  assert(
      a64::Utils::isLogicalImm(kInlineMask, 64) &&
      "the inline-representability mask must encode as a logical immediate");
  a.tst(xIn, kInlineMask);
  // A double that does not fit has to become a heap-allocated BoxedDouble,
  // which the caller allocates at boxLab. Nothing has been stored yet.
  a.b_ne(boxLab);
  // bitsToCompressedHV64(): the CompressedHV64 tag is zero, so the encode is
  // the shift alone, and it is not even that when a SmallHermesValue is as
  // wide as a HermesValue (the boxed build without compressed pointers).
  if constexpr (RuntimeOffsets::kShvRawTypeBits < 64)
    a.lsr(xOut, xIn, 64 - RuntimeOffsets::kShvRawTypeBits);
  else
    a.mov(xOut, xIn);
  a.b(doneLab);
#endif

  a.bind(ptrLab);
  // Symbol and RawHV32 are the only ETags left below the pointers, so one
  // more unsigned compare separates the pointer cases from them. Same `cmn`
  // form as above; b.lo is `jb`.
  static_assert(
      (int16_t)HVETag_FirstPointer == (int16_t)(-6),
      "HVETag_FirstPointer must be -6");
  a.cmn(xOut, -HVETag_FirstPointer);
  a.b_lo(symLab);
  // encodePointerImpl(): a compressed pointer with the tag or-ed into its low
  // bits, which are zero by heap alignment. The tag is the HermesValue's own,
  // biased by a constant (toHV32Tag()); recovering it from the ETag is a
  // second arithmetic shift, and the addition leaves a value in 1..3 with a
  // clear upper half, so the or below cannot disturb the pointer.
  static_assert(
      RuntimeOffsets::kShvPointerTagBias > 0,
      "a negative bias would need a SUB here, not an ADD");
  assert(
      a64::Utils::isAddSubImm(RuntimeOffsets::kShvPointerTagBias) &&
      "the pointer tag bias must encode as an ADD immediate");
  a.asr(xOut, xOut, 1);
  a.add(xOut, xOut, RuntimeOffsets::kShvPointerTagBias);
  emit_sh_ljs_get_pointer(a, xTemp, xIn);
  emit_sh_cp_encode_non_null(a, xTemp);
  a.orr(xOut, xOut, xTemp);
  a.b(doneLab);

  a.bind(symLab);
  // encodeHermesValue() asserts at this point that what is left is a symbol.
  // An assert is not available here, and RawHV32 -- the one other ETag that
  // reaches this branch -- has no SmallHermesValue encoding at all, so
  // anything that is not a symbol is declined instead.
  static_assert(
      (int16_t)HVETag_Symbol == (int16_t)(-9), "HVETag_Symbol must be -9");
  a.cmn(xOut, -HVETag_Symbol);
  a.b_ne(slowLab);
  // fromTagAndValue(Tag::Symbol, id): a SymbolID is a uint32 held in the low
  // half of the HermesValue, so the 32-bit move both extracts it and clears
  // the upper half.
  //
  // arm64: the tag goes in with an ADD rather than an ORR. The shift has just
  // cleared the low kShvTagBits bits, so over a tag that fits in them the two
  // are the same operation -- and the tag is 0b101, which is not a run of
  // ones at any element size and therefore not an AArch64 logical immediate,
  // while every value that small is an ADD immediate.
  static_assert(
      (uint32_t)HermesValue32::Tag::Symbol <
          ((uint32_t)1 << RuntimeOffsets::kShvTagBits),
      "the symbol tag must fit the bits the shift cleared, or the ADD below "
      "is not an OR");
  a.mov(xOut.w(), xIn.w());
  a.lsl(xOut, xOut, RuntimeOffsets::kShvTagBits);
  a.add(xOut, xOut, (uint32_t)HermesValue32::Tag::Symbol);

  a.bind(doneLab);
}
#endif // HERMESVM_BOXED_DOUBLES

void emit_stringprim_get_length_and_flags(
    a64::Assembler &a,
    const a64::GpX &xOut,
    const a64::GpX &xIn) {
  emit_sh_ljs_get_pointer(a, xOut, xIn);
  a.ldr(
      xOut.w(), a64::Mem(xOut, RuntimeOffsets::stringPrimitiveLengthAndFlags));
}

void emit_jsobject_init(
    a64::Assembler &a,
    const a64::GpX &xObj,
    const a64::GpX &xTempOrPropStorageOpt,
    bool hasPropStorage,
    const a64::GpX &xClazzOpt) {
  // obj->flags = 0
  a.str(a64::wzr, a64::Mem(xObj, offsetof(SHJSObject, flags)));

  if (hasPropStorage) {
    emit_sh_cp_encode_non_null(a, xTempOrPropStorageOpt);
    emit_store_cp(
        a,
        xTempOrPropStorageOpt,
        a64::Mem(xObj, offsetof(SHJSObject, propStorage)));
  }

  // No longer need the propStorage pointer. Alias for clarity.
  const a64::GpX &xTemp = xTempOrPropStorageOpt;

  if (!xClazzOpt.isValid()) {
    a.ldr(xTemp, a64::Mem(xRuntime, offsetof(Runtime, classJSObject)));
    emit_sh_ljs_get_pointer(a, xTemp, xTemp);
    emit_sh_cp_encode_non_null(a, xTemp);
  }

  const a64::GpX &xClazz = xClazzOpt.isValid() ? xClazzOpt : xTemp;

  // Store the parent and hidden class.
  // obj->parent = xParent
  // obj->clazz = xClazz (may be the same as xTemp).
  assert(xClazz.isValid());
  emit_store_cp(a, xClazz, a64::Mem(xObj, offsetof(SHJSObject, clazz)));

  // If !hasPropStorage, obj->propStorage = nullptr.

  // obj->directProps[N] = SmallHermesValue::encodeRawZeroValue()

  // We want to zero the rest of the object. To simplify things, we align the
  // size to the heap alignment of 8 bytes, which ensures that the end of the
  // fill region is aligned to 8 bytes.
  // Start the fill at propStorage if HasPropStorage is false,
  // otherwise start after propStorage in the directProps.
  size_t startZeroOffset = hasPropStorage
      ? offsetof(SHJSObjectAndDirectProps, directProps)
      : offsetof(SHJSObject, propStorage);
  size_t bytesToZero = heapAlignSize(cellSize<JSObject>()) - startZeroOffset;
  size_t zeroedBytes = 0;
  assert(bytesToZero % 4 == 0 && "Must be a multiple of 4");

  // If there is some amount that is not a multiple of 8, store that first.
  if (bytesToZero & 4) {
    a.str(a64::wzr, a64::Mem(xObj, startZeroOffset));
    zeroedBytes += 4;
  }

  // Now store any amount that is not a multiple of 16. Note that since the end
  // of the fill region is aligned to 8 bytes, we know all further stores will
  // be aligned to 8 bytes.
  if (bytesToZero & 8) {
    a.str(a64::xzr, a64::Mem(xObj, startZeroOffset + zeroedBytes));
    zeroedBytes += 8;
  }
  // Store the rest as multiples of 16.
  for (; zeroedBytes < bytesToZero; zeroedBytes += 16) {
    a.stp(a64::xzr, a64::xzr, a64::Mem(xObj, startZeroOffset + zeroedBytes));
  }
  assert(zeroedBytes == bytesToZero && "Did not zero the whole object");
}

/// Emit code to initialize the fields of a newly created environment.
/// \param xNewEnvPtr contains a pointer to the object to initialise.
/// \param xParentEnv contains a compressed pointer to the parent environment.
/// \param xTemp is a temporary register for use by the emitted code.
/// \param vTemp is a temporary vector register for use by the emitted code.
/// \param size is the number of slots in the new environment.
void emit_environment_init(
    a64::Assembler &a,
    const a64::GpX &xNewEnvPtr,
    const a64::GpX &xParentEnv,
    const a64::GpX &xTemp,
    const a64::VecV &vTemp,
    uint32_t size) {
  // Store the size and parent to the first two fields.
  a.mov(xTemp, size);
  if constexpr (sizeof(CompressedPointer) == 4) {
    a.stp(
        xParentEnv.w(),
        xTemp.w(),
        a64::Mem(xNewEnvPtr, offsetof(SHEnvironment, parentEnvironment)));
  } else {
    a.str(
        xParentEnv,
        a64::Mem(xNewEnvPtr, offsetof(SHEnvironment, parentEnvironment)));
    a.str(xTemp.w(), a64::Mem(xNewEnvPtr, offsetof(SHEnvironment, size)));
  }

  // Load undefined.
  a.mov(xTemp, _sh_ljs_undefined().raw);

  auto slotsToFill = size;
  // Before we fill 4 at a time, make sure any excess slots are filled.
  if (slotsToFill % 2) {
    a.str(xTemp, a64::Mem(xNewEnvPtr, offsetof(SHEnvironment, slots)));
    --slotsToFill;
  }
  if (slotsToFill % 4) {
    auto slotOffs = sizeof(SHLegacyValue) * (size - slotsToFill);
    a.stp(
        xTemp,
        xTemp,
        a64::Mem(xNewEnvPtr, offsetof(SHEnvironment, slots) + slotOffs));
    slotsToFill -= 2;
  }

  // The remaining number of slots must be a multiple of 4, which we can fill 4
  // at a time.
  assert((slotsToFill % 4) == 0 && "Remaining slots must be multiple of 4");
  if (slotsToFill) {
    // Copy the value into a vector register, so we can fill faster.
    a.dup(vTemp.d2(), xTemp);

    auto slotOffs = sizeof(SHLegacyValue) * (size - slotsToFill);
    // Initialize the pointer to the slots.
    a.add(xTemp, xNewEnvPtr, offsetof(SHEnvironment, slots) + slotOffs);

    // Fill the slots with undefined 4 at a time.
    for (; slotsToFill; slotsToFill -= 4)
      a.stp(vTemp, vTemp, a64::Mem(xTemp).post(32));
  }
  assert(slotsToFill == 0 && "All slots must be filled");
}

void OurErrorHandler::handleError(
    asmjit::Error err,
    const char *message,
    asmjit::BaseEmitter *origin) {
  if (err == expectedError_) {
    LLVM_DEBUG(
        llvh::outs() << "Expected AsmJit error: " << err << ": "
                     << asmjit::DebugUtils::errorAsString(err) << ": "
                     << message << "\n");
    return;
  }

  std::string formattedMsg{};
  {
    // Ensure we run any destructors for the ostream before longjmp.
    llvh::raw_string_ostream OS{formattedMsg};
    OS << "AsmJit error: " << err << ": "
       << asmjit::DebugUtils::errorAsString(err) << ": " << message;
    OS.flush();
  }

  // IMPORTANT: From here on, we MUST ensure that no destructors need to run.
  // One exception: formattedMsg will have its destructor skipped, but we're
  // moving out of it so in practice the std::string won't have anything to
  // free, avoiding leaks.
  LLVM_DEBUG(llvh::dbgs() << formattedMsg << "\n");
  longjmpError_(std::move(formattedMsg));
}

/// Helper function to load a pointer to the builtin closure with index
/// \p builtinIndex and place it in \p xRes.
void emit_load_builtin_closure(
    a64::Assembler &a,
    const a64::GpX &xRes,
    uint32_t builtinIndex) {
  static_assert(
      std::is_same_v<
          TransparentOwningPtr<Callable *, llvh::FreeDeleter>,
          RuntimeOffsets::BuiltinsType>,
      "builtins_ is a list of Callable *");
  static_assert(
      offsetof(TransparentOwningPtr<Callable *>, ptr) == 0,
      "TransparentOwningPtr must be transparent");

  a.ldr(xRes, a64::Mem(xRuntime, RuntimeOffsets::builtins));
  a.ldr(xRes, a64::Mem(xRes, builtinIndex * sizeof(Callable *)));
}

#ifndef ASMJIT_NO_LOGGING
asmjit::Error OurLogger::_log(const char *data, size_t size) noexcept {
  auto str =
      (size == SIZE_MAX ? llvh::StringRef(data) : llvh::StringRef(data, size));
  if (str.empty())
    return asmjit::kErrorOk;
  if (dumpJitCode_)
    llvh::outs() << str;
  if (!perfJitDump_)
    return asmjit::kErrorOk;

  // Comments by default do not have indentation, except some pseudocode
  // comments, which start with ';' after indentation.
  auto trimmed = str.ltrim();
  if (str.front() != ' ' || (!trimmed.empty() && trimmed.front() == ';')) {
    perfJitDump_->addCodeComment(str, a_.offset());
  }
  return asmjit::kErrorOk;
}
#endif

#if HERMES_JIT_INLINE_SAFE_STORE
// The 64-bit runtime words the store predicate tests are loaded with LDR's
// unsigned-offset form, whose immediate is a 12-bit multiple of the access
// width. Both offsets are well inside that today (2136 and 5416), but they
// are offsetof()s into Runtime, which grows: pin them so that outgrowing the
// encoding breaks the build rather than making every JIT compilation fail at
// emission time.
static_assert(
    RuntimeOffsets::runtimeHadesYGStart % 8 == 0 &&
        RuntimeOffsets::runtimeHadesYGStart < kMaxInlineBaseOffset,
    "the young-gen start must be reachable by an unsigned-offset LDR");
static_assert(
    RuntimeOffsets::runtimeHadesCompacteeStart % 8 == 0 &&
        RuntimeOffsets::runtimeHadesCompacteeStart < kMaxInlineBaseOffset,
    "the compactee start must be reachable by an unsigned-offset LDR");

/// The mask that turns a pointer into the start of its segment. A power of
/// two minus one inverted is a run of ones, which is exactly the shape of an
/// AArch64 logical immediate, so an AND with it needs no scratch register.
static constexpr uint64_t kSegmentMask =
    ~(uint64_t)(RuntimeOffsets::kSegmentUnitSize - 1);

void Emitter::emitYoungTargetOrSlow(
    const a64::GpX &loc,
    const a64::GpX &t1,
    const asmjit::Label &slowLab) {
  assert(t1 != loc && "t1 must not alias loc");
  assert(
      a64::Utils::isLogicalImm(kSegmentMask, 64) &&
      "the segment mask must encode as a logical immediate");
  comment("// Inline store into the young generation");
  // HadesGC::writeBarrier() step (1): a slot in the young generation never
  // needs a barrier of any kind. RuntimeOffsets::runtimeHadesYGStart is
  // loaded rather than baked in because setYoungGen() can swap the segment.
  a.and_(t1, loc, kSegmentMask);
  a.ldr(xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.cmp(t1, xScratch);
  a.b_ne(slowLab);
}

void Emitter::emitNonPointerStoreOrSlow(
    const a64::GpX &loc,
    const a64::GpX &value,
    const asmjit::Label &slowLab) {
  comment("// Inline store of a non-pointer");
  asmjit::Label storeLab = a.newLabel();
  // A value that is not a pointer never needs a card, so the snapshot
  // barrier is the whole write barrier, and it does nothing unless the old
  // generation is being marked and the slot holds a symbol or a pointer.
  // That holds wherever the slot is, so its generation is not tested.
  // RuntimeOffsets::runtimeHadesOGMarkingBarriers.
  emit_load_from_base_offset<1, true>(
      a, xScratch, xRuntime, {}, RuntimeOffsets::runtimeHadesOGMarkingBarriers);
  a.cbz(xScratch.w(), storeLab);
  // Unsigned, every extended tag below the symbol's is none of a symbol
  // and the pointers, whose extended tags are the highest.
  static_assert(
      (int)HVETag_Symbol < 0 && (int)HVETag_Symbol < (int)HVETag_Str1,
      "the symbol and pointer extended tags are the top of the range");
  a.ldr(xScratch, a64::Mem(loc));
  emit_sh_ljs_is_symbol(a, xScratch, xScratch);
  a.b_hs(slowLab);
  a.bind(storeLab);
  a.str(value, a64::Mem(loc));
}

void Emitter::emitSnapshotBarrierCall(
    const a64::GpX &loc,
    bool slotIsSHV,
    const asmjit::Label &skipLab,
    const asmjit::Label &slowLab) {
  comment("// Snapshot barrier");
  asmjit::Label *thunkLab = &snapshotThunkHVLab_;
  const char *name = "SNAPSHOT_HV";
  // Old contents that are a number, undefined, null or a boolean need no
  // barrier, and are the common case: test for them here, without the call.
#ifdef HERMESVM_BOXED_DOUBLES
  if (slotIsSHV) {
    thunkLab = &snapshotThunkSHVLab_;
    name = "SNAPSHOT_SHV";
    emit_load_shv(a, xScratch, a64::Mem(loc));
    // Tag 0 is a compressed HermesValue64: no pointer, no symbol.
    static_assert(
        (uint32_t)HermesValue32::Tag::CompressedHV64 == 0,
        "the compressed-HV64 tag must be zero");
    a.tst(xScratch, ((uint64_t)1 << RuntimeOffsets::kShvTagBits) - 1);
    a.b_eq(skipLab);
  } else
#endif
  {
    (void)slotIsSHV;
    // Unsigned, every extended tag below the symbol's is none of a symbol
    // and the pointers, whose extended tags are the highest.
    static_assert(
        (int)HVETag_Symbol < 0 && (int)HVETag_Symbol < (int)HVETag_Str1,
        "the symbol and pointer extended tags are the top of the range");
    a.ldr(xScratch, a64::Mem(loc));
    emit_sh_ljs_is_symbol(a, xScratch2, xScratch);
    a.b_lo(skipLab);
  }
  if (!thunkLab->isValid())
    *thunkLab = a.newNamedLabel(name);
  // The prologue saved x30, and nothing keeps a value in it.
  a.bl(*thunkLab);
  a.b_ne(slowLab);
}

void Emitter::emitSnapshotBarrierThunk(bool slotIsSHV) {
  // The chunk and its index are addressed off xRuntime with the
  // unsigned-offset forms, so that the thunk needs no register beyond the
  // two scratch ones.
  static_assert(
      RuntimeOffsets::runtimeHadesBarrierPushChunk % 8 == 0 &&
          RuntimeOffsets::runtimeHadesBarrierPushChunk <
              maxNaturalBaseOffset(8),
      "the push chunk must be reachable by an unsigned-offset STR");
  static_assert(
      RuntimeOffsets::runtimeHadesBarrierChunkIndex % 4 == 0 &&
          RuntimeOffsets::runtimeHadesBarrierChunkIndex <
              maxNaturalBaseOffset(4),
      "the chunk index must be reachable by an unsigned-offset LDR");
  static_assert(
      RuntimeOffsets::kHadesBarrierChunkSize < 4096,
      "the chunk size must encode as a compare immediate");
  assert(
      a64::Utils::isLogicalImm(kSegmentMask, 64) &&
      "the segment mask must encode as a logical immediate");

  asmjit::Label storeLab = a.newLabel();
  asmjit::Label declineLab = a.newLabel();

#ifdef HERMESVM_BOXED_DOUBLES
  if (slotIsSHV) {
    static_assert(
        (uint32_t)HermesValue32::Tag::CompressedHV64 == 0 &&
            (uint32_t)HermesValue32::Tag::FirstPointer == 1 &&
            (uint32_t)HermesValue32::Tag::Symbol ==
                (uint32_t)HermesValue32::Tag::LastPointer + 1 &&
            (uint32_t)HermesValue32::Tag::_Last ==
                (uint32_t)HermesValue32::Tag::Symbol + 1,
        "tag 0 is not a pointer, the pointer tags follow, then Symbol");
    constexpr uint64_t kTagMask =
        ((uint64_t)1 << RuntimeOffsets::kShvTagBits) - 1;
    assert(
        a64::Utils::isLogicalImm(kTagMask, 64) &&
        a64::Utils::isLogicalImm(~kTagMask, 64) &&
        "the tag mask and its inverse must encode as logical immediates");
    a.ands(xScratch2, xScratch, kTagMask);
    // A compressed HermesValue64 is not a pointer.
    a.b_eq(storeLab);
    a.cmp(xScratch2, (uint32_t)HermesValue32::Tag::LastPointer);
    // A symbol.
    a.b_hi(declineLab);
    // xScratch = the old cell.
    a.and_(xScratch, xScratch, ~kTagMask);
    emit_sh_cp_decode_non_null(a, xScratch);
  } else
#endif
  {
    (void)slotIsSHV;
    emit_sh_ljs_is_symbol(a, xScratch2, xScratch);
    a.b_eq(declineLab);
    // xScratch2 is the old value's extended tag; the pointer tags are the
    // highest, so the compare is unsigned, as in
    // emit_sh_ljs_tag_is_pointer().
    static_assert(
        (int)HVETag_Str1 < 0 && (int)HVETag_Str1 == (int)HVTag_FirstPointer * 2,
        "the pointer extended tags are the top of the range");
    a.cmn(xScratch2, -(int)HVETag_Str1);
    a.b_lo(storeLab);
    // xScratch = the old cell.
    emit_sh_ljs_get_pointer(a, xScratch, xScratch);
  }

  // A cell in the young generation is not the marker's concern. The young
  // generation's start is a segment's start, so the two are in one segment
  // exactly when they differ in the offset bits alone.
  a.ldr(xScratch2, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.eor(xScratch2, xScratch2, xScratch);
  a.tst(xScratch2, kSegmentMask);
  a.b_eq(storeLab);
  // HadesGC::barrierEnqueue(), while the chunk has room. The 32-bit load
  // zero-extends the index.
  a.ldr(
      xScratch2.w(),
      a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesBarrierChunkIndex));
  a.cmp(xScratch2.w(), RuntimeOffsets::kHadesBarrierChunkSize);
  a.b_hs(declineLab);
  a.add(xScratch2, xRuntime, xScratch2, a64::lsl(3));
  a.str(
      xScratch,
      a64::Mem(xScratch2, RuntimeOffsets::runtimeHadesBarrierPushChunk));
  a.ldr(
      xScratch2.w(),
      a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesBarrierChunkIndex));
  a.add(xScratch2.w(), xScratch2.w(), 1);
  a.str(
      xScratch2.w(),
      a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesBarrierChunkIndex));

  a.bind(storeLab);
  // Z = 1: store.
  a.cmp(xScratch, xScratch);
  a.ret(a64::x30);

  a.bind(declineLab);
  // Z = 0: decline. The runtime pointer is never null.
  a.cmp(xRuntime, 0);
  a.ret(a64::x30);
}

void Emitter::emitStoreHVThunkCall(const a64::GpX &loc, const a64::GpX &value) {
  if (!storeThunkHVLab_.isValid())
    storeThunkHVLab_ = a.newNamedLabel("STORE_HV");
  // The thunk takes the address in xScratch and the value in xScratch2.
  a.mov(xScratch, loc);
  a.mov(xScratch2, value);
  // The prologue saved x30, and nothing keeps a value in it.
  a.bl(storeThunkHVLab_);
}

void Emitter::emitStoreHVThunk() {
  if (!storeThunkHVLab_.isValid())
    return;
  comment("// Store thunk");
  a.bind(storeThunkHVLab_);
  // In: xScratch, the slot's address; xScratch2, the value. The caller has
  // no live temp, so the temps are free here; the predicate needs both
  // scratch registers, and its snapshot barrier is a call, so the return
  // address moves to a temp too.
  const a64::GpX loc = a64::x0;
  const a64::GpX value = a64::x1;
  const a64::GpX ret = a64::x4;
  asmjit::Label fallbackLab = a.newLabel();
  a.mov(loc, xScratch);
  a.mov(value, xScratch2);
  a.mov(ret, a64::x30);
  emitSafeStoreHVOrSlow(loc, value, a64::x2, a64::x3, fallbackLab);
  a.ret(ret);

  // What the predicate declines goes to the runtime, as a tail call: with
  // x30 restored the function returns to the store site. Nothing was
  // stored. The function is void (*)(SHRuntime *, SHLegacyValue *,
  // SHLegacyValue), and neither allocates nor throws, so it needs no saved
  // IP.
  a.bind(fallbackLab);
  comment("// b _jit_store_hv_slot");
  void (*fn)(SHRuntime *, SHLegacyValue *, SHLegacyValue) = _jit_store_hv_slot;
  a.mov(a64::x30, ret);
  a.mov(a64::x2, value);
  a.mov(a64::x1, loc);
  a.mov(a64::x0, xRuntime);
  loadBits64InGp(xScratch, (uint64_t)fn, "_jit_store_hv_slot");
  a.br(xScratch);
}

void Emitter::emitPutByIdAddThunkCall(
    const a64::GpX &objPtr,
    const a64::GpX &value,
    uint8_t cacheIdx,
    const asmjit::Label &helperLab) {
  comment("// Cached property add");
  if (!putAddThunkLab_.isValid())
    putAddThunkLab_ = a.newNamedLabel("PUT_ADD");
  // The operands move first: either may be in x0.
  a.mov(xScratch, objPtr);
  a.mov(xScratch2, value);
  a.mov(a64::w0, (uint32_t)(sizeof(SHWritePropertyCacheEntry) * cacheIdx));
  // The prologue saved x30, and nothing keeps a value in it.
  a.bl(putAddThunkLab_);
  a.b_ne(helperLab);
}

void Emitter::emitPutByIdAddThunk() {
  if (!putAddThunkLab_.isValid())
    return;
  comment("// PutById add thunk");
  a.bind(putAddThunkLab_);

  // The caller has no live temp, so they are free here. The operands move
  // out of the scratch registers, which the loads below need.
  const a64::GpX entry = a64::x0;
  const a64::GpX obj = a64::x1;
  const a64::GpX value = a64::x2;
  const a64::GpX clazz = a64::x3;
  const a64::GpX result = a64::x4;
  const a64::GpX slot = a64::x5;
  const a64::GpX t = a64::x6;
  const a64::GpX storage = a64::x7;
  const a64::GpX loc = a64::x8;
#ifdef HERMESVM_BOXED_DOUBLES
  // The box allocation calls out in ASan builds, with x0-x15 saved.
  const a64::GpX ret = a64::x15;
  a.mov(ret, a64::x30);
#else
  const a64::GpX ret = a64::x30;
#endif
  a.mov(obj, xScratch);
  a.mov(value, xScratch2);

  asmjit::Label failLab = a.newLabel();
  asmjit::Label indirectLab = a.newLabel();
  asmjit::Label storeLab = a.newLabel();
  asmjit::Label noBarrierLab = a.newLabel();
  asmjit::Label noSizeLab = a.newLabel();

  assert(
      a64::Utils::isLogicalImm(kSegmentMask, 64) &&
      "the segment mask must encode as a logical immediate");

  // entry = the site's write cache entry; slot = the index of its add
  // cache entry, which is above the slot byte
  // (WritePropertyCacheEntry::getAddCacheIndex()). Index 0 is an entry that
  // is never filled in, so its null start class matches no object.
  static_assert(
      WritePropertyCacheEntry::kSlotMask == 0xff,
      "the add cache index is the word shifted right by the slot's byte");
  a.ldr(xScratch, a64::Mem(roDataLabel_, roOfsWritePropertyCachePtr_));
  a.add(entry, entry, xScratch);
  a.ldr(
      slot.w(),
      a64::Mem(
          entry, offsetof(SHWritePropertyCacheEntry, slotAndAddCacheIndex)));
  a.lsr(slot.w(), slot.w(), 8);
  // entry = the add cache entry.
  loadBits64InGp(
      entry,
      (uint64_t)codeBlock_->getRuntimeModule() +
          RuntimeOffsets::runtimeModuleAddCacheEntries,
      "add cache entries");
  a.ldr(entry, a64::Mem(entry));
  a.mov(t.w(), RuntimeOffsets::addCacheEntrySize);
  a.umaddl(entry, slot.w(), t.w(), entry);

  // The object's class must be the start class. A compressed pointer loads
  // zero-extended, so the compares are of whole registers.
  emit_load_cp(a, clazz, a64::Mem(obj, offsetof(SHJSObject, clazz)));
  emit_load_cp(a, t, a64::Mem(entry, RuntimeOffsets::addCacheStartClazz));
  a.cmp(clazz, t);
  a.b_ne(failLab);
  // The result class is a weak reference, and may have been cleared.
  emit_load_cp(a, result, a64::Mem(entry, RuntimeOffsets::addCacheResultClazz));
  a.cbz(result, failLab);
  // The parent cache epoch must be the one the entry recorded
  // (Runtime::getParentCacheEpoch()).
  a.ldr(slot.w(), a64::Mem(entry, RuntimeOffsets::addCacheParentEpochAndSlot));
  emit_load_from_base_offset<4>(
      a, t, xRuntime, xScratch, RuntimeOffsets::runtimeParentCacheEpoch);
  assert(
      a64::Utils::isLogicalImm(RuntimeOffsets::kAddCacheParentEpochMask, 32) &&
      "the epoch mask must encode as a logical immediate");
  a.and_(t.w(), t.w(), RuntimeOffsets::kAddCacheParentEpochMask);
  a.lsr(xScratch.w(), slot.w(), 8);
  a.cmp(xScratch.w(), t.w());
  a.b_ne(failLab);
  // So must the parent, which the class holds.
  emit_sh_cp_decode_non_null(a, clazz);
  emit_load_cp(a, t, a64::Mem(clazz, RuntimeOffsets::hiddenClassObjectParent));
  emit_load_cp(a, xScratch, a64::Mem(entry, RuntimeOffsets::addCacheParent));
  a.cmp(t, xScratch);
  a.b_ne(failLab);
  // JSObject::updateClass() bumps the parent cache epoch for an object
  // whose class is cached by epoch: leave that to the helper.
  assert(
      a64::Utils::isLogicalImm(
          RuntimeOffsets::classFlagsCachedUsingEpochMask(), 32) &&
      RuntimeOffsets::classFlagsCachedUsingEpochMask() <= 0xFFFF &&
      "the flag must be one logical immediate in the 16-bit ClassFlags word");
  a.ldrh(t.w(), a64::Mem(clazz, RuntimeOffsets::hiddenClassFlags));
  a.tst(t.w(), RuntimeOffsets::classFlagsCachedUsingEpochMask());
  a.b_ne(failLab);
  // Only a young object: then neither the class nor the slot needs a write
  // barrier.
  a.and_(t, obj, kSegmentMask);
  a.ldr(xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.cmp(t, xScratch);
  a.b_ne(failLab);

  // loc = the address of the slot; storage = the property storage to grow
  // by one, or null for a direct slot.
  a.and_(slot.w(), slot.w(), 0xff);
  a.cmp(slot.w(), HERMESVM_DIRECT_PROPERTY_SLOTS);
  a.b_hs(indirectLab);
  a.add(loc, obj, slot, a64::lsl(RuntimeOffsets::kLogSmallHermesValueSize));
  a.add(loc, loc, offsetof(SHJSObjectAndDirectProps, directProps));
  a.mov(storage, 0);
  a.b(storeLab);

  a.bind(indirectLab);
  // As JSObject::addNewOwnPropertyInSlot(): the storage exists, the slot is
  // the one after its last, and it has room. Storing into an existing
  // element and growing the storage are the helper's.
  emit_load_cp(a, storage, a64::Mem(obj, offsetof(SHJSObject, propStorage)));
  a.cbz(storage, failLab);
  emit_sh_cp_decode_non_null(a, storage);
  // A young storage, for the same reason as the object. It is then no large
  // cell either, so its KindAndSize holds its size.
  a.and_(t, storage, kSegmentMask);
  a.ldr(xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.cmp(t, xScratch);
  a.b_ne(failLab);
  a.sub(slot.w(), slot.w(), HERMESVM_DIRECT_PROPERTY_SLOTS);
  a.ldr(t.w(), a64::Mem(storage, offsetof(SHArrayStorageSmall, size)));
  a.cmp(slot.w(), t.w());
  a.b_ne(failLab);
  // The element must end within the cell (ArrayStorageBase::capacity()).
  static_assert(
      RuntimeOffsets::kindAndSizeNumSizeBits <= 32,
      "the size field must fit the 32-bit load below");
  a.ldr(t.w(), a64::Mem(storage, offsetof(SHGCCell, kindAndSize)));
  if constexpr (RuntimeOffsets::kindAndSizeNumSizeBits < 32) {
    constexpr uint32_t kSizeMask =
        (uint32_t)(((uint64_t)1 << RuntimeOffsets::kindAndSizeNumSizeBits) - 1);
    assert(
        a64::Utils::isLogicalImm(kSizeMask, 32) &&
        "the size mask must encode as a logical immediate");
    a.and_(t.w(), t.w(), kSizeMask);
  }
  a.lsl(loc, slot, RuntimeOffsets::kLogSmallHermesValueSize);
  a.add(
      loc,
      loc,
      offsetof(SHArrayStorageSmall, storage) +
          RuntimeOffsets::kSmallHermesValueSize);
  a.cmp(loc, t);
  a.b_hi(failLab);
  a.add(loc, storage, slot, a64::lsl(RuntimeOffsets::kLogSmallHermesValueSize));
  a.add(loc, loc, offsetof(SHArrayStorageSmall, storage));

  a.bind(storeLab);
  // Nothing has changed yet, and from here only a full push chunk, the
  // encode and a full young generation can still decline, each before the
  // first store.
  //
  // Reading a weak reference while the old generation is being marked hands
  // its cell to the marker (HadesGC::weakRefReadBarrier()), unless it is
  // young: the same append as the snapshot barrier's.
  emit_load_from_base_offset<1, true>(
      a, xScratch, xRuntime, {}, RuntimeOffsets::runtimeHadesOGMarkingBarriers);
  a.cbz(xScratch.w(), noBarrierLab);
  static_assert(
      RuntimeOffsets::runtimeHadesBarrierPushChunk % 8 == 0 &&
          RuntimeOffsets::runtimeHadesBarrierPushChunk <
              maxNaturalBaseOffset(8) &&
          RuntimeOffsets::runtimeHadesBarrierChunkIndex % 4 == 0 &&
          RuntimeOffsets::runtimeHadesBarrierChunkIndex <
              maxNaturalBaseOffset(4),
      "the push chunk and its index must be reachable by unsigned offsets");
  a.mov(clazz, result);
  emit_sh_cp_decode_non_null(a, clazz);
  a.and_(t, clazz, kSegmentMask);
  a.ldr(xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.cmp(t, xScratch);
  a.b_eq(noBarrierLab);
  a.ldr(
      t.w(), a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesBarrierChunkIndex));
  a.cmp(t.w(), RuntimeOffsets::kHadesBarrierChunkSize);
  a.b_hs(failLab);
  a.add(xScratch, xRuntime, t, a64::lsl(3));
  a.str(
      clazz, a64::Mem(xScratch, RuntimeOffsets::runtimeHadesBarrierPushChunk));
  a.add(t.w(), t.w(), 1);
  a.str(
      t.w(), a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesBarrierChunkIndex));
  a.bind(noBarrierLab);

  // The value, then the storage's size, then the class.
#ifdef HERMESVM_BOXED_DOUBLES
  {
    // clazz, slot and t are dead: they serve the encode and the box.
    asmjit::Label boxLab = a.newLabel();
    asmjit::Label storedLab = a.newLabel();
    emit_shv_encode_or_slow(a, clazz, value, t, failLab, boxLab);
    emit_store_shv(a, clazz, a64::Mem(loc));
    a.b(storedLab);
    a.bind(boxLab);
    emitBoxDoubleAndStore(
        loc, value, t, clazz, slot, JitCounter::NumPutByIdBoxes, failLab);
    a.bind(storedLab);
  }
#else
  a.str(value, a64::Mem(loc));
#endif
  a.cbz(storage, noSizeLab);
  // The slot was the one after the last.
  a.ldr(t.w(), a64::Mem(storage, offsetof(SHArrayStorageSmall, size)));
  a.add(t.w(), t.w(), 1);
  a.str(t.w(), a64::Mem(storage, offsetof(SHArrayStorageSmall, size)));
  a.bind(noSizeLab);
  emit_store_cp(a, result, a64::Mem(obj, offsetof(SHJSObject, clazz)));
  // Z = 1: added.
  a.cmp(obj, obj);
  a.ret(ret);

  a.bind(failLab);
  // Z = 0: decline. The runtime pointer is never null.
  a.cmp(xRuntime, 0);
  a.ret(ret);
}

void Emitter::emitSnapshotBarrierThunks() {
  if (snapshotThunkHVLab_.isValid()) {
    comment("// Snapshot barrier thunk");
    a.bind(snapshotThunkHVLab_);
    emitSnapshotBarrierThunk(/* slotIsSHV */ false);
  }
#ifdef HERMESVM_BOXED_DOUBLES
  if (snapshotThunkSHVLab_.isValid()) {
    comment("// Snapshot barrier thunk, SmallHermesValue slot");
    a.bind(snapshotThunkSHVLab_);
    emitSnapshotBarrierThunk(/* slotIsSHV */ true);
  }
#endif
}

void Emitter::emitSafeStoreHVOrSlow(
    const a64::GpX &loc,
    const a64::GpX &value,
    const a64::GpX &t1,
    const a64::GpX &t2,
    const asmjit::Label &slowLab) {
  assert(t1 != loc && t1 != value && "t1 must not alias loc or value");
  assert(t2 != loc && t2 != value && "t2 must not alias loc or value");
  assert(t1 != t2 && "the two temporaries must differ");
  // Every runtime word tested below is loaded into xScratch rather than
  // into a temporary: x86-64 can compare against memory and so needs no
  // register at all for those, while arm64 must load first, and t1 holds
  // the segment start the card store indexes off.
  assert(
      a64::Utils::isLogicalImm(kSegmentMask, 64) &&
      "the segment mask must encode as a logical immediate");

  comment("// Inline store with barrier predicate");

  asmjit::Label storeLab = a.newLabel();
  asmjit::Label doneLab = a.newLabel();
  asmjit::Label youngTargetLab = a.newLabel();

  // t1 = the start of the segment containing the slot.
  a.and_(t1, loc, kSegmentMask);

  // HadesGC::writeBarrier() step (1): a slot in the young generation never
  // needs a barrier of any kind. RuntimeOffsets::runtimeHadesYGStart is
  // loaded rather than baked in because setYoungGen() can swap the segment.
  a.ldr(xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.cmp(t1, xScratch);
  a.b_eq(youngTargetLab);

  // The card-dirty store at the bottom writes the segment's INLINE card
  // status array, which only exists in a segment exactly one unit long; a
  // jumbo segment keeps its card array out of line and is barriered
  // through AlignedHeapSegment::dirtyCardForAddressInLargeObj(). Declining
  // here is what makes the card math valid.
  //
  // It is NOT, on its own, what makes this safe for an arbitrary address:
  // this load only reads SHSegmentInfo when `loc` is inside the first unit
  // of its segment, which is the precondition documented on the
  // declaration. A jumbo segment is unit-ALIGNED but several units long,
  // so for a `loc` further in, `loc & ~(unit-1)` names a later unit and
  // the halfword below is object payload. Callers bound `loc`: PutById
  // through WritePropertyCacheEntry::kMaxSlot, array stores through a
  // storage-size gate. RuntimeOffsets::segmentShiftedSize.
  a.ldrh(xScratch.w(), a64::Mem(t1, RuntimeOffsets::segmentShiftedSize));
  a.cmp(xScratch.w(), 1);
  a.b_ne(slowLab);

  // Step (3), first half: relocationWriteBarrier() dirties no card for a
  // pointer from the segment being compacted into itself. Rather than
  // replicate that, decline a store into the compactee. When there is no
  // compactee the field holds kHadesNoCompactee, which is no segment's
  // start. RuntimeOffsets::runtimeHadesCompacteeStart.
  a.ldr(
      xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesCompacteeStart));
  a.cmp(t1, xScratch);
  a.b_eq(slowLab);

  // Step (2): if the OG marking barriers are on, the snapshot barrier must
  // see the slot's OLD value before the store. This is the last test before
  // the store, so nothing declines after a snapshot.
  // RuntimeOffsets::runtimeHadesOGMarkingBarriers.
  emit_load_from_base_offset<1, true>(
      a, xScratch, xRuntime, {}, RuntimeOffsets::runtimeHadesOGMarkingBarriers);
  a.cbz(xScratch.w(), storeLab);

  // The snapshot barrier, HadesGC::snapshotWriteBarrierInternal(): the
  // slot's old value, if it is a pointer outside the young generation, goes
  // into the marker's push chunk (HadesGC::barrierEnqueue()). An old value
  // that is a symbol, and a full chunk, go to the helper, before anything
  // is written. The thunk leaves t1, the target's segment start, alone.
  emitSnapshotBarrierCall(loc, /* slotIsSHV */ false, storeLab, slowLab);

  // The barrier is now known to be at most a card-dirty. Store.
  a.bind(storeLab);
  a.str(value, a64::Mem(loc));

  // relocationWriteBarrier() is only reached for a pointer value.
  emit_sh_ljs_get_tag(a, t2, value);
  emit_sh_ljs_tag_is_pointer(a, t2);
  a.b_lo(doneLab);

  // t2 = the start of the segment containing the pointed-to cell.
  // relocationWriteBarrier(): an old-to-young pointer needs a card, and so
  // does a pointer into the segment being compacted (the target is outside
  // it: a store into the compactee was declined above). Any other old-to-old
  // pointer does not.
  asmjit::Label dirtyCardLab = a.newLabel();
  emit_sh_ljs_get_pointer(a, t2, value);
  a.and_(t2, t2, kSegmentMask);
  a.ldr(xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.cmp(t2, xScratch);
  a.b_eq(dirtyCardLab);
  a.ldr(
      xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesCompacteeStart));
  a.cmp(t2, xScratch);
  a.b_ne(doneLab);

  a.bind(dirtyCardLab);
  // FixedSizeHeapSegment::dirtyCardForAddress(loc), inline:
  //   segLoc[(loc - segLoc) >> kLogCardSize] = CardStatus::Dirty
  // The card array base is the segment start itself, since
  // RuntimeOffsets::segmentInlineCards is 0, so the store needs no
  // displacement on top of the base+index addressing. The runtime writes this
  // byte with a relaxed atomic store, which on arm64 is this same
  // instruction.
  static_assert(
      RuntimeOffsets::segmentInlineCards == 0,
      "the card store indexes off the segment start with no displacement");
  a.sub(t2, loc, t1);
  a.lsr(t2, t2, RuntimeOffsets::kLogCardSize);
  a.mov(xScratch.w(), RuntimeOffsets::kCardDirty);
  a.strb(xScratch.w(), a64::Mem(t1, t2));
  a.b(doneLab);

  a.bind(youngTargetLab);
  a.str(value, a64::Mem(loc));

  a.bind(doneLab);
}

#ifdef HERMESVM_BOXED_DOUBLES
void Emitter::emitBoxDoubleAndStore(
    const a64::GpX &loc,
    const a64::GpX &value,
    const a64::GpX &t1,
    const a64::GpX &t2,
    const a64::GpX &t3,
    JitCounter boxCounter,
    const asmjit::Label &fullLab) {
  comment("// Box the double in the young generation");
  allocInYoung(
      CellKind::BoxedDoubleKind, cellSize<BoxedDouble>(), t2, t1, t3, fullLab);
  static_assert(
      RuntimeOffsets::boxedDoubleValue % 8 == 0 &&
          RuntimeOffsets::boxedDoubleValue < maxNaturalBaseOffset(8),
      "the double in a BoxedDouble must be reachable by an unsigned-offset "
      "STR");
  a.str(value, a64::Mem(t2, RuntimeOffsets::boxedDoubleValue));
  // encodePointerImpl(box, Tag::BoxedDouble): the compressed pointer with the
  // tag in its low bits, which heap alignment leaves clear. 0b100 is a single
  // bit, an AArch64 logical immediate.
  emit_sh_cp_encode_non_null(a, t2);
  static_assert(
      (uint32_t)HermesValue32::Tag::BoxedDouble <
          ((uint32_t)1 << RuntimeOffsets::kShvTagBits),
      "the BoxedDouble tag must fit the bits heap alignment leaves clear");
  assert(
      a64::Utils::isLogicalImm((uint64_t)HermesValue32::Tag::BoxedDouble, 64) &&
      "the BoxedDouble tag must encode as a logical immediate");
  a.orr(t2, t2, (uint64_t)HermesValue32::Tag::BoxedDouble);
  emit_store_shv(a, t2, a64::Mem(loc));
  emitIncrementCounter(boxCounter);
}

void Emitter::emitYoungStoreOrSlow(
    const a64::GpX &loc,
    const a64::GpX &value,
    const a64::GpX &t1,
    const a64::GpX &t2,
    const a64::GpX &t3,
    JitCounter boxCounter,
    const asmjit::Label &slowLab,
    JitCounter fullCounter) {
  assert(t1 != loc && t1 != value && "t1 must not alias loc or value");
  assert(t2 != loc && t2 != value && "t2 must not alias loc or value");
  assert(t3 != loc && t3 != value && "t3 must not alias loc or value");
  assert(t1 != t2 && t1 != t3 && t2 != t3 && "the temporaries must differ");

  asmjit::Label boxLab = a.newLabel();
  asmjit::Label doneLab = a.newLabel();
  // With -Xjit-emit-counters a full young generation goes through an
  // out-of-line block that counts it; otherwise straight to the helper.
  asmjit::Label slowFullLab = emitCounters_ ? a.newLabel() : slowLab;

  emitYoungTargetOrSlow(loc, t1, slowLab);
  // As in emitSafeStoreOrSlow(): every decline precedes the slot store and
  // the publication of a box.
  emit_shv_encode_or_slow(a, t2, value, t3, slowLab, boxLab);
  emit_store_shv(a, t2, a64::Mem(loc));
  a.b(doneLab);

  if (emitCounters_) {
    a.bind(slowFullLab);
    comment("// Young generation full: count the fallback");
    emitIncrementCounter(fullCounter);
    a.b(slowLab);
  }

  // A box is young, and so is the target: no card.
  a.bind(boxLab);
  emitBoxDoubleAndStore(loc, value, t1, t2, t3, boxCounter, slowFullLab);

  a.bind(doneLab);
}

void Emitter::emitSafeStoreOrSlow(
    const a64::GpX &loc,
    const a64::GpX &value,
    const a64::GpX &t1,
    const a64::GpX &t2,
    const a64::GpX &t3,
    JitCounter boxCounter,
    const asmjit::Label &slowLab,
    JitCounter fullCounter) {
  assert(t1 != loc && t1 != value && "t1 must not alias loc or value");
  assert(t2 != loc && t2 != value && "t2 must not alias loc or value");
  assert(t3 != loc && t3 != value && "t3 must not alias loc or value");
  assert(t1 != t2 && t1 != t3 && t2 != t3 && "the temporaries must differ");
  // Every runtime word tested below is loaded into xScratch rather than into
  // a temporary -- x86-64 can compare against memory and so needs no
  // register at all for those, while arm64 must load first -- and consumed
  // by the next instruction: t1 holds the segment start from the first
  // instruction to the card store, except across the box allocation, which
  // uses it as a temporary and then recomputes it, and t2 and t3 belong to
  // the encode and the box arm. So nothing is held in xScratch across the
  // box allocation, whose ASan build calls out (see allocInYoung()).
  assert(
      a64::Utils::isLogicalImm(kSegmentMask, 64) &&
      "the segment mask must encode as a logical immediate");

  comment("// Inline store with barrier predicate");

  // A young target skips the barrier checks but not the encode: it jumps to
  // the join, where every path that stores begins.
  asmjit::Label joinLab = a.newLabel();
  const asmjit::Label &youngTargetLab = joinLab;
  asmjit::Label boxLab = a.newLabel();
  asmjit::Label dirtyCardLab = a.newLabel();
  // With -Xjit-emit-counters a full young generation goes through an
  // out-of-line block that counts it; otherwise straight to the helper.
  asmjit::Label slowFullLab = emitCounters_ ? a.newLabel() : slowLab;
  asmjit::Label doneLab = a.newLabel();

  // t1 = the start of the segment containing the slot.
  a.and_(t1, loc, kSegmentMask);

  // HadesGC::writeBarrier() step (1): a slot in the young generation never
  // needs a barrier of any kind. RuntimeOffsets::runtimeHadesYGStart is
  // loaded rather than baked in because setYoungGen() can swap the segment.
  a.ldr(xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.cmp(t1, xScratch);
  a.b_eq(youngTargetLab);

  // The card-dirty store at the bottom writes the segment's INLINE card
  // status array, which only exists in a segment exactly one unit long; a
  // jumbo segment keeps its card array out of line and is barriered through
  // AlignedHeapSegment::dirtyCardForAddressInLargeObj(). Declining here is
  // what makes the card math valid.
  //
  // It is NOT, on its own, what makes this safe for an arbitrary address:
  // this load only reads SHSegmentInfo when `loc` is inside the first unit
  // of its segment, which is the precondition documented on the declaration.
  // A jumbo segment is unit-ALIGNED but several units long, so for a `loc`
  // further in, `loc & ~(unit-1)` names a later unit and the halfword below
  // is object payload. Callers bound `loc`: PutById through
  // WritePropertyCacheEntry::kMaxSlot, array stores through a storage-size
  // gate. RuntimeOffsets::segmentShiftedSize.
  a.ldrh(xScratch.w(), a64::Mem(t1, RuntimeOffsets::segmentShiftedSize));
  a.cmp(xScratch.w(), 1);
  a.b_ne(slowLab);

  // Step (3), first half: relocationWriteBarrier() dirties no card for a
  // pointer from the segment being compacted into itself. Rather than
  // replicate that, decline a store into the compactee. When there is no
  // compactee the field holds kHadesNoCompactee, which is no segment's
  // start. RuntimeOffsets::runtimeHadesCompacteeStart.
  a.ldr(
      xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesCompacteeStart));
  a.cmp(t1, xScratch);
  a.b_eq(slowLab);

  // Step (2): if the OG marking barriers are on, the snapshot barrier must
  // see the slot's OLD value before the store: the slot's old value, if it
  // is a pointer outside the young generation, goes into the marker's push
  // chunk (HadesGC::barrierEnqueue()). An old value that is a symbol, and a
  // full chunk, go to the helper, before anything is written. A cell
  // appended here and then appended again by the helper, when a later test
  // declines the store, is marked once. The thunk leaves t1 alone.
  // RuntimeOffsets::runtimeHadesOGMarkingBarriers.
  emit_load_from_base_offset<1, true>(
      a, xScratch, xRuntime, {}, RuntimeOffsets::runtimeHadesOGMarkingBarriers);
  a.cbz(xScratch.w(), joinLab);
  emitSnapshotBarrierCall(loc, /* slotIsSHV */ true, joinLab, slowLab);

  // The join. Live: loc, value and t1, the segment start; t2 and t3 are
  // free, and nothing is live in a vector temp or xScratch, which is
  // what allocInYoung() below needs under ASan. The structural guards and
  // the barrier checks have run; the declines left are the encode's RawHV32
  // and Handle-San rejections, inside it, and the box arm's full young
  // generation, which branches from the bump before the new level is
  // stored. Each precedes the slot store and the publication of a box. The
  // slot is one SmallHermesValue wide -- four bytes under compressed
  // pointers, eight otherwise -- which is why the stores go through
  // emit_store_shv() rather than a bare str.
  a.bind(joinLab);
  emit_shv_encode_or_slow(a, t2, value, t3, slowLab, boxLab);
  emit_store_shv(a, t2, a64::Mem(loc));
  // HadesGC::writeBarrier() step (1) again: a young target needs no barrier
  // for any value.
  a.ldr(xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.cmp(t1, xScratch);
  a.b_eq(doneLab);

  // relocationWriteBarrier() is only reached for a pointer value. The test is
  // made on the ORIGINAL HermesValue rather than on what was just stored,
  // which is both cheaper and more accurate: a HermesValue carries its
  // pointer uncompressed, which is what the segment compare below needs. The
  // one pointer a SmallHermesValue has that a HermesValue does not -- a
  // BoxedDouble -- never reaches this test: the box arm below stores it. \p
  // t2 is dead once the store above has consumed it.
  emit_sh_ljs_get_tag(a, t2, value);
  emit_sh_ljs_tag_is_pointer(a, t2);
  a.b_lo(doneLab);

  // t2 = the start of the segment containing the pointed-to cell.
  // relocationWriteBarrier(): an old-to-young pointer needs a card, and so
  // does a pointer into the segment being compacted (the target is outside
  // it: a store into the compactee was declined above). Any other old-to-old
  // pointer does not. The runtime words come back into xScratch, the same
  // non-allocated scratch the tests above used.
  emit_sh_ljs_get_pointer(a, t2, value);
  a.and_(t2, t2, kSegmentMask);
  a.ldr(xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.cmp(t2, xScratch);
  a.b_eq(dirtyCardLab);
  a.ldr(
      xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesCompacteeStart));
  a.cmp(t2, xScratch);
  a.b_ne(doneLab);

  a.b(dirtyCardLab);

  if (emitCounters_) {
    // Out of line: doneLab falls through into the tier's branch to its
    // continuation, so nothing may sit between them.
    a.bind(slowFullLab);
    comment("// Young generation full: count the fallback");
    emitIncrementCounter(fullCounter);
    a.b(slowLab);
  }

  // The box arm, HermesValue32::encodeHermesValue()'s BoxedDouble::create()
  // inline: bump-allocate the box in the young generation (t2 the cell, t1
  // and t3 its temporaries), write the double into it, and store the tagged
  // compressed pointer. A full young generation branches before the new
  // level is published, so a box is never allocated and abandoned. Nothing
  // here is a GC safepoint: in ASan builds the bump calls
  // __asan_unpoison_memory_region with x0-x15 saved, and that is the only
  // call.
  a.bind(boxLab);
  emitBoxDoubleAndStore(loc, value, t1, t2, t3, boxCounter, slowFullLab);
  // t1 was an allocation temporary: recompute the segment start. A young
  // target is done; an old one always needs its card, because the box is
  // young by construction.
  a.and_(t1, loc, kSegmentMask);
  a.ldr(xScratch, a64::Mem(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.cmp(t1, xScratch);
  a.b_eq(doneLab);

  a.bind(dirtyCardLab);

  // FixedSizeHeapSegment::dirtyCardForAddress(loc), inline:
  //   segLoc[(loc - segLoc) >> kLogCardSize] = CardStatus::Dirty
  // The card array base is the segment start itself, since
  // RuntimeOffsets::segmentInlineCards is 0, so the store needs no
  // displacement on top of the base+index addressing. The runtime writes this
  // byte with a relaxed atomic store, which on arm64 is this same
  // instruction.
  static_assert(
      RuntimeOffsets::segmentInlineCards == 0,
      "the card store indexes off the segment start with no displacement");
  a.sub(t2, loc, t1);
  a.lsr(t2, t2, RuntimeOffsets::kLogCardSize);
  a.mov(xScratch.w(), RuntimeOffsets::kCardDirty);
  a.strb(xScratch.w(), a64::Mem(t1, t2));

  a.bind(doneLab);
}
#else
void Emitter::emitSafeStoreOrSlow(
    const a64::GpX &loc,
    const a64::GpX &shv,
    const a64::GpX &value,
    const a64::GpX &t1,
    const a64::GpX &t2,
    const asmjit::Label &slowLab) {
  // In the default heap-value mode a slot holds the HermesValue itself, so
  // the tiers pass \p value as \p shv.
  assert(shv == value && "a slot holds the HermesValue itself");
  static_assert(
      sizeof(SHGCSmallHermesValue) == sizeof(SHLegacyValue),
      "a slot holds the HermesValue itself");
  emitSafeStoreHVOrSlow(loc, value, t1, t2, slowLab);
}

void Emitter::emitYoungStoreOrSlow(
    const a64::GpX &loc,
    const a64::GpX &value,
    const a64::GpX &t1,
    const asmjit::Label &slowLab) {
  emitYoungTargetOrSlow(loc, t1, slowLab);
  a.str(value, a64::Mem(loc));
}
#endif
#endif // HERMES_JIT_INLINE_SAFE_STORE

} // namespace hermes::vm::arm64

#endif // HERMESVM_JIT_ARM64

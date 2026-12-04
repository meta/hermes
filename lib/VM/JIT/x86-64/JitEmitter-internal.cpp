/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/JIT/Config.h"
#if HERMESVM_JIT_X86_64
#include "JitEmitter-internal.h"

#include "hermes/VM/BoxedDouble.h"
#include "hermes/VM/JSObject-inline.h"

#define DEBUG_TYPE "jit"

namespace hermes::vm::x86_64 {

void Emit_sh_shv_decode::emitFirstCase([[maybe_unused]] x86::Assembler &a) {
#ifdef HERMESVM_BOXED_DOUBLES
  static_assert(HERMESVALUE_VERSION == 2, "Constructing HermesValue from bits");
  static_assert(HermesValue32::kVersion == 1, "Decoding HV32 bits");
  constexpr uint64_t kHV32TagMask = (1 << HermesValue32::kNumTagBits) - 1;

  // Start by testing the tag bits for 0, if so, this is a "compressed HV64".
  static_assert((int)HermesValue32::Tag::CompressedHV64 == 0);
  a.test(inOut, asmjit::Imm(kHV32TagMask));
  // If the tag is non-zero, jump to the pointer check.
  a.jnz(ptrLab);
  // CompressedHV64, just shift the bits if needed. Note the case where
  // HermesValue32 is actually 64 bits is only used for testing, so it is not
  // worth optimising here.
  if constexpr (sizeof(SmallHermesValue) < sizeof(HermesValue))
    a.shl(inOut, 32);
#endif
}

void Emit_sh_shv_decode::emitRestCases([[maybe_unused]] x86::Assembler &a) {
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
  //
  // x86-64: arm64's tbnz is a test-and-branch in one instruction; here it is
  // a `test` of that single bit followed by a jnz.
  a.test(inOut, asmjit::Imm(0b100));
  a.jnz(symLab);
  // We can decompress the pointer right away, since the HV32 representation
  // just makes it look like an unaligned compressed pointer.
  emit_sh_cp_decode_non_null(a, inOut);
  // Now we insert the new tag. First compute the "base" tag. The HV64 tag for
  // a pointer can be computed by adding the HV32 tag to this base.
  constexpr uint16_t baseTag =
      (uint16_t)HermesValue::Tag::Str - (uint16_t)HermesValue32::Tag::String;
  // We know that the base tag has zeroes in its low 2 bits, and the HV32 tag
  // is known to be in the low 2 bits at this point, so the two simply or
  // together.
  static_assert((baseTag & 0b11) == 0);
  //
  // x86-64: arm64 builds the tag field in place with a movk followed by a bfi
  // that copies the two HV32 tag bits up into it. x86 has neither, and the
  // finished tag constant is far too wide for a sign-extended imm32, so the
  // whole 16-bit field is computed in xScratch instead and or-ed in after the
  // low tag bits have been cleared out of the pointer. See the note on the
  // class: xScratch must be dead at every call site.
  //
  // The or-merge below is equivalent to arm64's movk, which *replaces* the
  // top 16 bits, only because bits 63:48 of the decoded pointer are already
  // zero. They are: this is a heap pointer on x86-64, where user-space
  // virtual addresses are 47-bit (or 56-bit with LA57, still leaving 63:57
  // clear and 56:48 set only in kernel space), and it was reconstructed by
  // adding the runtime base to a 32-bit compressed pointer, so it cannot
  // carry high bits either. If this decode is ever reached with a pointer
  // that has anything in 63:48, the tag has to be cleared first -- which on
  // x86 means the rol/mov-r16/ror sequence the symbol case below uses.
  a.mov(xScratch, inOut);
  a.and_(xScratch, asmjit::Imm(kHV32TagMask));
  a.or_(xScratch, asmjit::Imm((uint32_t)baseTag));
  a.shl(xScratch, kHV_NumDataBits);
  // Clear the HV32 tag in the low bits.
  a.and_(inOut, asmjit::Imm(~kHV32TagMask));
  a.or_(inOut, xScratch);
  a.jmp(doneLab);

  a.bind(symLab);
  // There are only two cases left, Symbol and BoxedDouble. We can distinguish
  // them with a single bit.
  static_assert((int)HermesValue32::Tag::BoxedDouble == 0b100);
  static_assert((int)HermesValue32::Tag::Symbol == 0b101);
  static_assert((int)HermesValue32::Tag::_Last == 0b110);
  // Test the low bit, to distinguish Symbol and BoxedDouble.
  a.test(inOut, asmjit::Imm(1));
  a.jz(bdLab);
  // SymbolID has a 17-bit tag in HV64, which means the tag cannot be inserted
  // in a single instruction. However, we can exploit the fact that HV64 tags
  // are particular double NaN's, with a sign bit of 1 and all-1 exponents, so
  // they start with 0xfff. This means that the most significant bits of the
  // tag are 1, and we can shift in those bits with an arithmetic shift right
  // below as we shift out the HV32 tag. First, insert the low 14 bits of the
  // symbol tag as a 16 bit immediate.
  constexpr uint16_t symTag =
      (uint16_t)((uint32_t)HVETag_Symbol << (HermesValue32::kNumTagBits - 1));
  // Assert that the top bits are preserved with an arithmetic right shift.
  static_assert(
      ((int16_t)symTag) >> (HermesValue32::kNumTagBits - 1) == HVETag_Symbol);
  //
  // x86-64: this is arm64's movk of the top 16 bits. x86 can only write the
  // *low* 16-bit subregister, so the value is rotated to bring the tag field
  // down, overwritten there, and rotated back. Unlike the pointer case above
  // this needs no scratch, because the field is replaced wholesale rather
  // than combined with bits of the input.
  constexpr unsigned kTagBits = 64 - kHV_NumDataBits;
  static_assert(kTagBits == 16, "the tag must be exactly the top 16 bits");
  a.rol(inOut, kTagBits);
  a.mov(inOut.r16(), asmjit::Imm(symTag));
  a.ror(inOut, kTagBits);
  // Next, shift in the high 1's as we shift out the HV32 tag.
  a.sar(inOut, HermesValue32::kNumTagBits);
  a.jmp(doneLab);

  a.bind(bdLab);
  // It is a boxed double. As with pointers, we can decode it as a compressed
  // pointer first.
  emit_sh_cp_decode_non_null(a, inOut);
  // Since the tag is still present, subtract it from the offset.
  constexpr size_t bdOffs = RuntimeOffsets::boxedDoubleValue -
      (size_t)HermesValue32::Tag::BoxedDouble;
  static_assert(
      bdOffs <= (size_t)INT32_MAX, "boxed double offset must fit a disp32");
  a.mov(inOut, x86::qword_ptr(inOut, (int32_t)bdOffs));
#endif
}

#ifdef HERMESVM_BOXED_DOUBLES
void emit_shv_encode_or_slow(
    x86::Assembler &a,
    const x86::Gp &out,
    const x86::Gp &in,
    const x86::Gp &temp,
    const asmjit::Label &slowLab,
    const asmjit::Label &boxLab) {
  assert(out != in && "the output must not alias the input");
  assert(temp != in && temp != out && "the scratch must differ from both");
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
  a.mov(out, in);
  a.sar(out, kHV_NumDataBits - 1);
  // isNumberOrCompressible(): (uint32_t)etag <= LastNumberOrCompressible,
  // unsigned, which is exactly the comparison the runtime makes. Every
  // double's ETag is either a small non-negative number or below
  // HVETag_Empty; the tags this excludes -- Symbol, RawHV32 and the three
  // pointer tags -- are precisely the ones that sort ABOVE it once the
  // negative ETags are read as unsigned.
  static_assert(
      (int16_t)HVETag_LastNumberOrCompressible == (int16_t)(-10),
      "HVETag_LastNumberOrCompressible must be -10");
  a.cmp(out.r32(), asmjit::Imm((int32_t)HVETag_LastNumberOrCompressible));
  a.ja(ptrLab);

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
  a.jmp(slowLab);
#else
  // canInlineCompressibleOrNumberHV64(): the value is inline-representable
  // exactly when its low 64 - kNumValueBits bits are zero. Shifting those
  // bits up to the top of the register is that test -- shl sets ZF from its
  // result -- and costs no immediate wide enough to need a register.
  a.mov(temp, in);
  a.shl(temp, RuntimeOffsets::kShvValueBits);
  // A double that does not fit has to become a heap-allocated BoxedDouble,
  // which the caller allocates at boxLab. Nothing has been stored yet.
  a.jnz(boxLab);
  // bitsToCompressedHV64(): the CompressedHV64 tag is zero, so the encode is
  // the shift alone, and it is not even that when a SmallHermesValue is as
  // wide as a HermesValue (the boxed build without compressed pointers).
  a.mov(out, in);
  if constexpr (RuntimeOffsets::kShvRawTypeBits < 64)
    a.shr(out, 64 - RuntimeOffsets::kShvRawTypeBits);
  a.jmp(doneLab);
#endif

  a.bind(ptrLab);
  // Symbol and RawHV32 are the only ETags left below the pointers, so one
  // more unsigned compare separates the pointer cases from them.
  static_assert(
      (int16_t)HVETag_FirstPointer == (int16_t)(-6),
      "HVETag_FirstPointer must be -6");
  a.cmp(out.r32(), asmjit::Imm((int32_t)HVETag_FirstPointer));
  a.jb(symLab);
  // encodePointerImpl(): a compressed pointer with the tag or-ed into its low
  // bits, which are zero by heap alignment. The tag is the HermesValue's own,
  // biased by a constant (toHV32Tag()); recovering it from the ETag is a
  // second arithmetic shift, and the addition leaves a value in 1..3 with a
  // clear upper half, so the or below cannot disturb the pointer.
  a.sar(out, 1);
  a.add(out, asmjit::Imm(RuntimeOffsets::kShvPointerTagBias));
  emit_sh_ljs_get_pointer(a, temp, in);
  emit_sh_cp_encode_non_null(a, temp);
  a.or_(out, temp);
  a.jmp(doneLab);

  a.bind(symLab);
  // encodeHermesValue() asserts at this point that what is left is a symbol.
  // An assert is not available here, and RawHV32 -- the one other ETag that
  // reaches this branch -- has no SmallHermesValue encoding at all, so
  // anything that is not a symbol is declined instead.
  static_assert(
      (int16_t)HVETag_Symbol == (int16_t)(-9), "HVETag_Symbol must be -9");
  a.cmp(out.r32(), asmjit::Imm((int32_t)HVETag_Symbol));
  a.jne(slowLab);
  // fromTagAndValue(Tag::Symbol, id): a SymbolID is a uint32 held in the low
  // half of the HermesValue, so the 32-bit move both extracts it and clears
  // the upper half.
  a.mov(out.r32(), in.r32());
  a.shl(out, RuntimeOffsets::kShvTagBits);
  a.or_(out, asmjit::Imm((uint32_t)HermesValue32::Tag::Symbol));

  a.bind(doneLab);
}
#endif // HERMESVM_BOXED_DOUBLES

void emit_jsobject_init(
    x86::Assembler &a,
    const x86::Gp &obj,
    const x86::Gp &tempOrPropStorageOpt,
    bool hasPropStorage,
    const x86::Gp &clazzOpt) {
  // obj->flags = 0
  // x86-64: a 32-bit store of an immediate needs no register, so arm64's
  // wzr has no counterpart to give up here.
  a.mov(x86::dword_ptr(obj, offsetof(SHJSObject, flags)), asmjit::Imm(0));

  if (hasPropStorage) {
    emit_sh_cp_encode_non_null(a, tempOrPropStorageOpt);
    emit_store_cp(
        a,
        tempOrPropStorageOpt,
        x86::ptr(obj, offsetof(SHJSObject, propStorage)));
  }

  // No longer need the propStorage pointer. Alias for clarity.
  const x86::Gp &temp = tempOrPropStorageOpt;

  if (!clazzOpt.isValid()) {
    // Load the hidden class compressed pointer into clazz.
    a.mov(temp, x86::qword_ptr(xRuntime, offsetof(Runtime, classJSObject)));
    emit_sh_ljs_get_pointer(a, temp, temp);
    emit_sh_cp_encode_non_null(a, temp);
  }

  const x86::Gp &clazz = clazzOpt.isValid() ? clazzOpt : temp;

  // Store the hidden class, which also determines the parent.
  // obj->clazz = clazz (may be the same register as temp).
  assert(clazz.isValid());
  emit_store_cp(a, clazz, x86::ptr(obj, offsetof(SHJSObject, clazz)));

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

  // x86-64: `mov mem, imm` needs no source register, so unlike arm64 there is
  // nothing to gain from pairing the stores and the 16-byte step disappears.
  // If there is some amount that is not a multiple of 8, store that first.
  if (bytesToZero & 4) {
    a.mov(x86::dword_ptr(obj, (int32_t)startZeroOffset), asmjit::Imm(0));
    zeroedBytes += 4;
  }

  // The rest of the fill region is a multiple of 8 and, since the end of the
  // region is 8-byte aligned, so is every store below.
  for (; zeroedBytes < bytesToZero; zeroedBytes += 8) {
    a.mov(
        x86::qword_ptr(obj, (int32_t)(startZeroOffset + zeroedBytes)),
        asmjit::Imm(0));
  }
  assert(zeroedBytes == bytesToZero && "Did not zero the whole object");
}

/// Emit code to initialize the fields of a newly created environment.
/// \param newEnvPtr contains a pointer to the object to initialise.
/// \param parentEnv contains a compressed pointer to the parent environment.
/// \param temp is a temporary register for use by the emitted code.
/// \param vTemp is a temporary vector register for use by the emitted code.
/// \param size is the number of slots in the new environment.
///
/// No write barrier is emitted for the parent pointer, and none is needed:
/// the cell was just bump-allocated in the young generation, so it cannot be
/// an old-gen object pointing at a young one, and it is not yet reachable
/// from anything the GC scans. The same reasoning covers the slots, which are
/// filled with undefined. This mirrors arm64 exactly.
void emit_environment_init(
    x86::Assembler &a,
    const x86::Gp &newEnvPtr,
    const x86::Gp &parentEnv,
    const x86::Gp &temp,
    const x86::Xmm &vTemp,
    uint32_t size) {
  // Store the size and parent to the first two fields.
  // x86-64: arm64 pairs the two narrow stores with stp, which forces the size
  // into a register first. Here a store of an immediate is a single
  // instruction in both compressed-pointer configurations, so the two cases
  // collapse into one and differ only in the width of the parent store, which
  // emit_store_cp() picks.
  emit_store_cp(
      a,
      parentEnv,
      x86::ptr(newEnvPtr, offsetof(SHEnvironment, parentEnvironment)));
  a.mov(
      x86::dword_ptr(newEnvPtr, offsetof(SHEnvironment, size)),
      asmjit::Imm(size));

  // Load undefined.
  a.mov(temp, asmjit::Imm(_sh_ljs_undefined().raw));

  // x86-64: every slot is reachable through the store's signed 32-bit
  // displacement, so arm64's post-indexed walk over a slot pointer (and the
  // register it consumes) is replaced by folded displacements. The vector
  // stores are unaligned: a cell is only guaranteed 8-byte aligned, so the
  // 16-byte stores below must not require more.
  auto slotsToFill = size;
  /// \return the displacement of the first unfilled slot, plus \p extra.
  const auto slotOfs = [size](uint32_t remaining, uint32_t extra) {
    size_t ofs = offsetof(SHEnvironment, slots) +
        sizeof(SHLegacyValue) * (size_t)(size - remaining) + extra;
    assert(ofs <= (size_t)INT32_MAX && "slot offset must fit a disp32");
    return (int32_t)ofs;
  };

  // Before we fill 4 at a time, make sure any excess slots are filled.
  if (slotsToFill % 2) {
    a.mov(x86::qword_ptr(newEnvPtr, offsetof(SHEnvironment, slots)), temp);
    --slotsToFill;
  }
  if (slotsToFill % 4) {
    // x86-64: arm64's stp of the same register twice is a pair of stores.
    a.mov(x86::qword_ptr(newEnvPtr, slotOfs(slotsToFill, 0)), temp);
    a.mov(x86::qword_ptr(newEnvPtr, slotOfs(slotsToFill, 8)), temp);
    slotsToFill -= 2;
  }

  // The remaining number of slots must be a multiple of 4, which we can fill 4
  // at a time.
  assert((slotsToFill % 4) == 0 && "Remaining slots must be multiple of 4");
  if (slotsToFill) {
    // Copy the value into a vector register, so we can fill faster. vmovq
    // zeroes the upper half, which vpunpcklqdq then overwrites with a second
    // copy of the low half -- arm64 does both in one `dup`.
    a.vmovq(vTemp, temp);
    a.vpunpcklqdq(vTemp, vTemp, vTemp);

    // Fill the slots with undefined 4 at a time. Each 16-byte store covers
    // two slots, where arm64's stp of two vector registers covers four.
    for (; slotsToFill; slotsToFill -= 4) {
      a.vmovups(x86::xmmword_ptr(newEnvPtr, slotOfs(slotsToFill, 0)), vTemp);
      a.vmovups(x86::xmmword_ptr(newEnvPtr, slotOfs(slotsToFill, 16)), vTemp);
    }
  }
  assert(slotsToFill == 0 && "All slots must be filled");
}

/// Helper function to load a pointer to the builtin closure with index
/// \p builtinIndex and place it in \p res.
void emit_load_builtin_closure(
    x86::Assembler &a,
    const x86::Gp &res,
    uint32_t builtinIndex) {
  static_assert(
      std::is_same_v<
          TransparentOwningPtr<Callable *, llvh::FreeDeleter>,
          RuntimeOffsets::BuiltinsType>,
      "builtins_ is a list of Callable *");
  static_assert(
      offsetof(TransparentOwningPtr<Callable *>, ptr) == 0,
      "TransparentOwningPtr must be transparent");

  a.mov(res, x86::qword_ptr(xRuntime, RuntimeOffsets::builtins));
  a.mov(res, x86::qword_ptr(res, (int32_t)(builtinIndex * sizeof(Callable *))));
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
// The mask that turns a pointer into the start of its segment. It is
// negative, so it reaches the emitted instruction as a sign-extended imm32.
static_assert(
    RuntimeOffsets::kSegmentUnitSize <= ((size_t)1 << 31),
    "the segment mask must fit a sign-extended imm32");
static constexpr int64_t kSegmentMask =
    ~(int64_t)(RuntimeOffsets::kSegmentUnitSize - 1);

void Emitter::emitYoungTargetOrSlow(
    const x86::Gp &loc,
    const x86::Gp &t1,
    const asmjit::Label &slowLab) {
  assert(t1 != loc && "t1 must not alias loc");
  comment("// Inline store into the young generation");
  // HadesGC::writeBarrier() step (1): a slot in the young generation never
  // needs a barrier of any kind. RuntimeOffsets::runtimeHadesYGStart is
  // loaded rather than baked in because setYoungGen() can swap the segment.
  a.mov(t1, loc);
  a.and_(t1, asmjit::Imm(kSegmentMask));
  a.cmp(t1, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.jne(slowLab);
}

void Emitter::emitNonPointerStoreOrSlow(
    const x86::Gp &loc,
    const x86::Gp &value,
    const asmjit::Label &slowLab) {
  assert(loc != xScratch && "the slot address must not be in xScratch");
  comment("// Inline store of a non-pointer");
  asmjit::Label storeLab = a.newLabel();
  // A value that is not a pointer never needs a card, so the snapshot
  // barrier is the whole write barrier, and it does nothing unless the old
  // generation is being marked and the slot holds a symbol or a pointer.
  // That holds wherever the slot is, so its generation is not tested.
  // RuntimeOffsets::runtimeHadesOGMarkingBarriers.
  a.cmp(
      x86::byte_ptr(xRuntime, RuntimeOffsets::runtimeHadesOGMarkingBarriers),
      asmjit::Imm(0));
  a.je(storeLab);
  // Unsigned, every HermesValue below the first symbol is none of a symbol
  // and the pointers, whose extended tags are the highest.
  static_assert(
      (int)HVETag_Symbol < 0 && (int)HVETag_Symbol < (int)HVETag_FirstPointer,
      "the symbol and pointer extended tags are the top of the range");
  a.mov(xScratch, x86::qword_ptr(loc));
  a.cmp(
      xScratch,
      roConst64(
          (uint64_t)(int64_t)HVETag_Symbol << (kHV_NumDataBits - 1),
          "first symbol"));
  a.jae(slowLab);
  a.bind(storeLab);
  a.mov(x86::qword_ptr(loc), value);
}

void Emitter::emitSnapshotBarrierCall(
    const x86::Gp &loc,
    bool slotIsSHV,
    const asmjit::Label &skipLab,
    const asmjit::Label &slowLab) {
  assert(loc != xScratch && "the slot address must not be in xScratch");
  comment("// Snapshot barrier");
  asmjit::Label *thunkLab = &snapshotThunkHVLab_;
  const char *name = "SNAPSHOT_HV";
  // Old contents that are a number, undefined, null or a boolean need no
  // barrier, and are the common case: test for them here, without the call.
#ifdef HERMESVM_BOXED_DOUBLES
  if (slotIsSHV) {
    thunkLab = &snapshotThunkSHVLab_;
    name = "SNAPSHOT_SHV";
    emit_load_shv(a, xScratch, x86::ptr(loc));
    // Tag 0 is a compressed HermesValue64: no pointer, no symbol.
    static_assert(
        (uint32_t)HermesValue32::Tag::CompressedHV64 == 0,
        "the compressed-HV64 tag must be zero");
    a.test(
        xScratch.r8(),
        asmjit::Imm(((uint32_t)1 << RuntimeOffsets::kShvTagBits) - 1));
    a.jz(skipLab);
  } else
#endif
  {
    (void)slotIsSHV;
    // Unsigned, every HermesValue below the first symbol is none of a
    // symbol and the pointers, whose extended tags are the highest.
    static_assert(
        (int)HVETag_Symbol < 0 && (int)HVETag_Symbol < (int)HVETag_FirstPointer,
        "the symbol and pointer extended tags are the top of the range");
    a.mov(xScratch, x86::qword_ptr(loc));
    a.cmp(
        xScratch,
        roConst64(
            (uint64_t)(int64_t)HVETag_Symbol << (kHV_NumDataBits - 1),
            "first symbol"));
    a.jb(skipLab);
  }
  if (!thunkLab->isValid())
    *thunkLab = a.newNamedLabel(name);
  a.call(*thunkLab);
  a.jne(slowLab);
}

void Emitter::emitSnapshotBarrierThunk(bool slotIsSHV) {
  static_assert(
      RuntimeOffsets::kHadesBarrierChunkSize <= (uint32_t)INT32_MAX,
      "the chunk size must fit an imm32");

  asmjit::Label storeLab = a.newLabel();
  asmjit::Label declineLab = a.newLabel();
  // The one temporary. The thunk calls nothing, so the stack's alignment
  // does not matter here.
  const x86::Gp temp = x86::rax;
  a.push(temp);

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
    a.mov(temp.r32(), xScratch.r32());
    a.and_(
        temp.r32(),
        asmjit::Imm(((uint32_t)1 << RuntimeOffsets::kShvTagBits) - 1));
    // A compressed HermesValue64 is not a pointer.
    a.jz(storeLab);
    a.cmp(temp.r32(), asmjit::Imm((uint32_t)HermesValue32::Tag::LastPointer));
    // A symbol.
    a.ja(declineLab);
    // xScratch = the old cell.
    a.and_(
        xScratch,
        asmjit::Imm(-(int64_t)((uint64_t)1 << RuntimeOffsets::kShvTagBits)));
    emit_sh_cp_decode_non_null(a, xScratch);
  } else
#endif
  {
    (void)slotIsSHV;
    emit_sh_ljs_is_symbol(a, temp, xScratch);
    a.je(declineLab);
    // temp is the old value's extended tag; the pointer tags are the
    // highest.
    static_assert(
        (int)HVETag_FirstPointer < 0 && (int)HVETag_Object2 == -1,
        "the pointer extended tags are the top of the range");
    a.cmp(temp, asmjit::Imm((int)HVETag_FirstPointer));
    a.jb(storeLab);
    // xScratch = the old cell.
    emit_sh_ljs_get_pointer(a, xScratch, xScratch);
  }

  // A cell in the young generation is not the marker's concern.
  a.mov(temp, xScratch);
  a.and_(temp, asmjit::Imm(kSegmentMask));
  a.cmp(temp, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.je(storeLab);
  // HadesGC::barrierEnqueue(), while the chunk has room.
  a.mov(
      temp.r32(),
      x86::dword_ptr(xRuntime, RuntimeOffsets::runtimeHadesBarrierChunkIndex));
  a.cmp(temp.r32(), asmjit::Imm(RuntimeOffsets::kHadesBarrierChunkSize));
  a.jae(declineLab);
  a.mov(
      x86::qword_ptr(
          xRuntime, temp, 3, RuntimeOffsets::runtimeHadesBarrierPushChunk),
      xScratch);
  a.inc(
      x86::dword_ptr(xRuntime, RuntimeOffsets::runtimeHadesBarrierChunkIndex));

  a.bind(storeLab);
  // ZF = 1: store. pop leaves EFLAGS alone.
  a.cmp(temp, temp);
  a.pop(temp);
  a.ret();

  a.bind(declineLab);
  // ZF = 0: decline. The runtime pointer is never null.
  a.test(xRuntime, xRuntime);
  a.pop(temp);
  a.ret();
}

void Emitter::emitStoreHVThunkCall(const x86::Gp &loc, const x86::Gp &value) {
  assert(loc != xScratch && "the slot address must not be in xScratch");
  // The thunk may jump to a C function, which then sees the stack as this
  // call left it.
  assert(rspDelta_ % 16 == 0 && "rsp not 16-byte aligned at call emission");
  if (!storeThunkHVLab_.isValid())
    storeThunkHVLab_ = a.newNamedLabel("STORE_HV");
  // The thunk takes the value in xScratch and the address in rax. The value
  // moves first: it may be in rax.
  a.mov(xScratch, value);
  if (loc != x86::rax)
    a.mov(x86::rax, loc);
  a.call(storeThunkHVLab_);
}

void Emitter::emitStoreHVThunk() {
  if (!storeThunkHVLab_.isValid())
    return;
  comment("// Store thunk");
  a.bind(storeThunkHVLab_);
  // In: rax, the slot's address; xScratch, the value. The caller has no
  // live temp, so the temps are free here, and the predicate's snapshot
  // barrier needs xScratch.
  const x86::Gp loc = x86::rax;
  const x86::Gp value = x86::rcx;
  asmjit::Label fallbackLab = a.newLabel();
  a.mov(value, xScratch);
  emitSafeStoreHVOrSlow(loc, value, x86::rdx, x86::rsi, fallbackLab);
  a.ret();

  // What the predicate declines goes to the runtime, as a tail call: the
  // thunk was entered with a call, so the stack is as a C function expects
  // it on entry, and the function returns to the store site. Nothing was
  // stored. The function is void (*)(SHRuntime *, SHLegacyValue *,
  // SHLegacyValue), and neither allocates nor throws, so it needs no saved
  // IP.
  a.bind(fallbackLab);
  comment("// jmp _jit_store_hv_slot");
  void (*fn)(SHRuntime *, SHLegacyValue *, SHLegacyValue) = _jit_store_hv_slot;
  a.mov(x86::rdx, value);
  a.mov(x86::rsi, loc);
  a.mov(x86::rdi, xRuntime);
  loadBits64InGp(xScratch, (uint64_t)fn, "_jit_store_hv_slot");
  a.jmp(xScratch);
}

void Emitter::emitPutByIdAddThunkCall(
    const x86::Gp &objPtr,
    const x86::Gp &value,
    uint8_t cacheIdx,
    const asmjit::Label &helperLab) {
  assert(objPtr != xScratch && "the object must not be in xScratch");
  comment("// Cached property add");
  if (!putAddThunkLab_.isValid())
    putAddThunkLab_ = a.newNamedLabel("PUT_ADD");
  // The value moves first: it may be in rax or rcx.
  a.mov(xScratch, value);
  if (objPtr != x86::rax)
    a.mov(x86::rax, objPtr);
  a.mov(
      x86::ecx,
      asmjit::Imm((uint32_t)(sizeof(SHWritePropertyCacheEntry) * cacheIdx)));
  a.call(putAddThunkLab_);
  a.jne(helperLab);
}

void Emitter::emitPutByIdAddThunk() {
  if (!putAddThunkLab_.isValid())
    return;
  comment("// PutById add thunk");
  a.bind(putAddThunkLab_);
#ifdef HERMESVM_BOXED_DOUBLES
  // The box allocation calls out in ASan builds, and the call that entered
  // the thunk left the stack 8 bytes off.
  a.sub(x86::rsp, asmjit::Imm(8));
#endif

  // The caller has no live temp, so all eight are free here.
  const x86::Gp obj = x86::rax;
  const x86::Gp value = xScratch;
  const x86::Gp entry = x86::rcx;
  const x86::Gp clazz = x86::rdx;
  const x86::Gp result = x86::rsi;
  const x86::Gp slot = x86::rdi;
  const x86::Gp t = x86::r8;
  const x86::Gp storage = x86::r9;
  const x86::Gp loc = x86::r10;

  asmjit::Label failLab = a.newLabel();
  asmjit::Label indirectLab = a.newLabel();
  asmjit::Label storeLab = a.newLabel();
  asmjit::Label noBarrierLab = a.newLabel();
  asmjit::Label noSizeLab = a.newLabel();

  /// Compare the compressed pointer in \p reg with the one at \p mem.
  auto cmpCP = [this](const x86::Gp &reg, x86::Mem mem) {
    if (sizeof(SHCompressedPointerRawType) == 4) {
      mem.setSize(4);
      a.cmp(reg.r32(), mem);
    } else {
      mem.setSize(8);
      a.cmp(reg, mem);
    }
  };

  // entry = the site's write cache entry; slot = the offset of its add
  // cache entry, whose index is above the slot byte
  // (WritePropertyCacheEntry::getAddCacheIndex()). Index 0 is an entry that
  // is never filled in, so its null start class matches no object.
  static_assert(
      WritePropertyCacheEntry::kSlotMask == 0xff,
      "the add cache index is the word shifted right by the slot's byte");
  a.add(entry, x86::qword_ptr(roDataLabel_, roOfsWritePropertyCachePtr_));
  a.mov(
      slot.r32(),
      x86::dword_ptr(
          entry, offsetof(SHWritePropertyCacheEntry, slotAndAddCacheIndex)));
  a.shr(slot.r32(), asmjit::Imm(8));
  a.imul(
      slot.r32(), slot.r32(), asmjit::Imm(RuntimeOffsets::addCacheEntrySize));
  // entry = the add cache entry.
  loadBits64InGp(
      entry,
      (uint64_t)codeBlock_->getRuntimeModule() +
          RuntimeOffsets::runtimeModuleAddCacheEntries,
      "add cache entries");
  a.mov(entry, x86::qword_ptr(entry));
  a.add(entry, slot);

  // The object's class must be the start class.
  emit_load_cp(a, clazz, x86::ptr(obj, offsetof(SHJSObject, clazz)));
  cmpCP(clazz, x86::ptr(entry, RuntimeOffsets::addCacheStartClazz));
  a.jne(failLab);
  // The result class is a weak reference, and may have been cleared.
  emit_load_cp(a, result, x86::ptr(entry, RuntimeOffsets::addCacheResultClazz));
  a.test(result, result);
  a.jz(failLab);
  // The parent cache epoch must be the one the entry recorded
  // (Runtime::getParentCacheEpoch()).
  a.mov(
      slot.r32(),
      x86::dword_ptr(entry, RuntimeOffsets::addCacheParentEpochAndSlot));
  a.mov(
      t.r32(),
      x86::dword_ptr(xRuntime, RuntimeOffsets::runtimeParentCacheEpoch));
  a.and_(t.r32(), asmjit::Imm(RuntimeOffsets::kAddCacheParentEpochMask));
  a.mov(loc.r32(), slot.r32());
  a.shr(loc.r32(), asmjit::Imm(8));
  a.cmp(loc.r32(), t.r32());
  a.jne(failLab);
  // So must the parent, which the class holds.
  emit_sh_cp_decode_non_null(a, clazz);
  emit_load_cp(a, t, x86::ptr(clazz, RuntimeOffsets::hiddenClassObjectParent));
  cmpCP(t, x86::ptr(entry, RuntimeOffsets::addCacheParent));
  a.jne(failLab);
  // JSObject::updateClass() bumps the parent cache epoch for an object
  // whose class is cached by epoch: leave that to the helper.
  assert(
      RuntimeOffsets::classFlagsCachedUsingEpochMask() <= 0xFFFF &&
      "the flag must be in the 16-bit ClassFlags word");
  a.test(
      x86::word_ptr(clazz, RuntimeOffsets::hiddenClassFlags),
      asmjit::Imm(RuntimeOffsets::classFlagsCachedUsingEpochMask()));
  a.jnz(failLab);
  // Only a young object: then neither the class nor the slot needs a write
  // barrier.
  a.mov(t, obj);
  a.and_(t, asmjit::Imm(kSegmentMask));
  a.cmp(t, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.jne(failLab);

  // loc = the address of the slot; storage = the property storage to grow
  // by one, or null for a direct slot.
  a.movzx(slot.r32(), slot.r8());
  a.cmp(slot.r32(), asmjit::Imm(HERMESVM_DIRECT_PROPERTY_SLOTS));
  a.jae(indirectLab);
  a.lea(
      loc,
      x86::ptr(
          obj,
          slot,
          RuntimeOffsets::kLogSmallHermesValueSize,
          (int32_t)offsetof(SHJSObjectAndDirectProps, directProps)));
  a.xor_(storage.r32(), storage.r32());
  a.jmp(storeLab);

  a.bind(indirectLab);
  // As JSObject::addNewOwnPropertyInSlot(): the storage exists, the slot is
  // the one after its last, and it has room. Storing into an existing
  // element and growing the storage are the helper's.
  emit_load_cp(a, storage, x86::ptr(obj, offsetof(SHJSObject, propStorage)));
  a.test(storage, storage);
  a.jz(failLab);
  emit_sh_cp_decode_non_null(a, storage);
  // A young storage, for the same reason as the object. It is then no large
  // cell either, so its KindAndSize holds its size.
  a.mov(t, storage);
  a.and_(t, asmjit::Imm(kSegmentMask));
  a.cmp(t, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.jne(failLab);
  a.sub(slot.r32(), asmjit::Imm(HERMESVM_DIRECT_PROPERTY_SLOTS));
  a.cmp(
      slot.r32(), x86::dword_ptr(storage, offsetof(SHArrayStorageSmall, size)));
  a.jne(failLab);
  // The element must end within the cell (ArrayStorageBase::capacity()).
  static_assert(
      RuntimeOffsets::kindAndSizeNumSizeBits <= 32,
      "the size field must fit the 32-bit load below");
  a.mov(t.r32(), x86::dword_ptr(storage, offsetof(SHGCCell, kindAndSize)));
  if constexpr (RuntimeOffsets::kindAndSizeNumSizeBits < 32) {
    constexpr uint32_t kSizeMask =
        (uint32_t)(((uint64_t)1 << RuntimeOffsets::kindAndSizeNumSizeBits) - 1);
    a.and_(t.r32(), asmjit::Imm(kSizeMask));
  }
  a.mov(loc.r32(), slot.r32());
  a.shl(loc.r32(), asmjit::Imm(RuntimeOffsets::kLogSmallHermesValueSize));
  a.add(
      loc.r32(),
      asmjit::Imm((uint32_t)(offsetof(SHArrayStorageSmall, storage) +
                             RuntimeOffsets::kSmallHermesValueSize)));
  a.cmp(loc, t);
  a.ja(failLab);
  a.lea(
      loc,
      x86::ptr(
          storage,
          slot,
          RuntimeOffsets::kLogSmallHermesValueSize,
          (int32_t)offsetof(SHArrayStorageSmall, storage)));

  a.bind(storeLab);
  // Nothing has changed yet, and from here only a full push chunk, the
  // encode and a full young generation can still decline, each before the
  // first store.
  //
  // Reading a weak reference while the old generation is being marked hands
  // its cell to the marker (HadesGC::weakRefReadBarrier()), unless it is
  // young: the same append as the snapshot barrier's.
  a.cmp(
      x86::byte_ptr(xRuntime, RuntimeOffsets::runtimeHadesOGMarkingBarriers),
      asmjit::Imm(0));
  a.je(noBarrierLab);
  a.mov(clazz, result);
  emit_sh_cp_decode_non_null(a, clazz);
  a.mov(t, clazz);
  a.and_(t, asmjit::Imm(kSegmentMask));
  a.cmp(t, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.je(noBarrierLab);
  a.mov(
      t.r32(),
      x86::dword_ptr(xRuntime, RuntimeOffsets::runtimeHadesBarrierChunkIndex));
  a.cmp(t.r32(), asmjit::Imm(RuntimeOffsets::kHadesBarrierChunkSize));
  a.jae(failLab);
  a.mov(
      x86::qword_ptr(
          xRuntime, t, 3, RuntimeOffsets::runtimeHadesBarrierPushChunk),
      clazz);
  a.inc(
      x86::dword_ptr(xRuntime, RuntimeOffsets::runtimeHadesBarrierChunkIndex));
  a.bind(noBarrierLab);

  // The value, then the storage's size, then the class.
#ifdef HERMESVM_BOXED_DOUBLES
  {
    // entry, clazz, slot and t are dead: the value moves out of xScratch,
    // which the box allocation does not preserve, and the others serve the
    // encode and the box.
    const x86::Gp hv = entry;
    asmjit::Label boxLab = a.newLabel();
    asmjit::Label storedLab = a.newLabel();
    a.mov(hv, value);
    emit_shv_encode_or_slow(a, clazz, hv, t, failLab, boxLab);
    emit_store_shv(a, clazz, x86::ptr(loc));
    a.jmp(storedLab);
    a.bind(boxLab);
    emitBoxDoubleAndStore(
        loc, hv, t, clazz, slot, JitCounter::NumPutByIdBoxes, failLab);
    a.bind(storedLab);
  }
#else
  a.mov(x86::qword_ptr(loc), value);
#endif
  a.test(storage, storage);
  a.jz(noSizeLab);
  // The slot was the one after the last.
  a.inc(x86::dword_ptr(storage, offsetof(SHArrayStorageSmall, size)));
  a.bind(noSizeLab);
  emit_store_cp(a, result, x86::ptr(obj, offsetof(SHJSObject, clazz)));
#ifdef HERMESVM_BOXED_DOUBLES
  a.add(x86::rsp, asmjit::Imm(8));
#endif
  // ZF = 1: added.
  a.cmp(obj, obj);
  a.ret();

  a.bind(failLab);
#ifdef HERMESVM_BOXED_DOUBLES
  a.add(x86::rsp, asmjit::Imm(8));
#endif
  // ZF = 0: decline. The runtime pointer is never null.
  a.test(xRuntime, xRuntime);
  a.ret();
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
    const x86::Gp &loc,
    const x86::Gp &value,
    const x86::Gp &t1,
    const x86::Gp &t2,
    const asmjit::Label &slowLab) {
  assert(t1 != loc && t1 != value && "t1 must not alias loc or value");
  assert(t2 != loc && t2 != value && "t2 must not alias loc or value");
  assert(t1 != t2 && "the two temporaries must differ");

  comment("// Inline store with barrier predicate");

  asmjit::Label storeLab = a.newLabel();
  asmjit::Label doneLab = a.newLabel();
  asmjit::Label youngTargetLab = a.newLabel();

  // t1 = the start of the segment containing the slot.
  a.mov(t1, loc);
  a.and_(t1, asmjit::Imm(kSegmentMask));

  // HadesGC::writeBarrier() step (1): a slot in the young generation never
  // needs a barrier of any kind. RuntimeOffsets::runtimeHadesYGStart is
  // loaded rather than baked in because setYoungGen() can swap the segment.
  a.cmp(t1, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.je(youngTargetLab);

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
  // the word below is object payload. Callers bound `loc`: PutById through
  // WritePropertyCacheEntry::kMaxSlot, array stores through a storage-size
  // gate. RuntimeOffsets::segmentShiftedSize.
  a.cmp(x86::word_ptr(t1, RuntimeOffsets::segmentShiftedSize), asmjit::Imm(1));
  a.jne(slowLab);

  // Step (3), first half: relocationWriteBarrier() dirties no card for a
  // pointer from the segment being compacted into itself. Rather than
  // replicate that, decline a store into the compactee. When there is no
  // compactee the field holds kHadesNoCompactee, which is no segment's
  // start. RuntimeOffsets::runtimeHadesCompacteeStart.
  a.cmp(
      t1, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesCompacteeStart));
  a.je(slowLab);

  // Step (2): if the OG marking barriers are on, the snapshot barrier must
  // see the slot's OLD value before the store. This is the last test before
  // the store, so nothing declines after a snapshot.
  // RuntimeOffsets::runtimeHadesOGMarkingBarriers.
  a.cmp(
      x86::byte_ptr(xRuntime, RuntimeOffsets::runtimeHadesOGMarkingBarriers),
      asmjit::Imm(0));
  a.je(storeLab);

  // The snapshot barrier, HadesGC::snapshotWriteBarrierInternal(): the
  // slot's old value, if it is a pointer outside the young generation, goes
  // into the marker's push chunk (HadesGC::barrierEnqueue()). An old value
  // that is a symbol, and a full chunk, go to the helper, before anything
  // is written. The thunk leaves t1, the target's segment start, alone.
  emitSnapshotBarrierCall(loc, /* slotIsSHV */ false, storeLab, slowLab);

  // The barrier is now known to be at most a card-dirty. Store.
  a.bind(storeLab);
  a.mov(x86::qword_ptr(loc), value);

  // relocationWriteBarrier() is only reached for a pointer value.
  emit_sh_ljs_get_tag(a, t2, value);
  emit_sh_ljs_tag_is_pointer(a, t2);
  a.jb(doneLab);

  // t2 = the start of the segment containing the pointed-to cell.
  // relocationWriteBarrier(): an old-to-young pointer needs a card, and so
  // does a pointer into the segment being compacted (the target is outside
  // it: a store into the compactee was declined above). Any other old-to-old
  // pointer does not.
  asmjit::Label dirtyCardLab = a.newLabel();
  emit_sh_ljs_get_pointer(a, t2, value);
  a.and_(t2, asmjit::Imm(kSegmentMask));
  a.cmp(t2, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.je(dirtyCardLab);
  a.cmp(
      t2, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesCompacteeStart));
  a.jne(doneLab);

  a.bind(dirtyCardLab);
  // FixedSizeHeapSegment::dirtyCardForAddress(loc), inline:
  //   segLoc[(loc - segLoc) >> kLogCardSize] = CardStatus::Dirty
  // The card array base is the segment start itself, since
  // RuntimeOffsets::segmentInlineCards is 0. The runtime writes this byte
  // with a relaxed atomic store, which on x86 is this same instruction.
  a.mov(t2, loc);
  a.sub(t2, t1);
  a.shr(t2, asmjit::Imm(RuntimeOffsets::kLogCardSize));
  a.mov(
      x86::byte_ptr(t1, t2, 0, (int32_t)RuntimeOffsets::segmentInlineCards),
      asmjit::Imm(RuntimeOffsets::kCardDirty));
  a.jmp(doneLab);

  a.bind(youngTargetLab);
  a.mov(x86::qword_ptr(loc), value);

  a.bind(doneLab);
}

#ifdef HERMESVM_BOXED_DOUBLES
void Emitter::emitBoxDoubleAndStore(
    const x86::Gp &loc,
    const x86::Gp &value,
    const x86::Gp &t1,
    const x86::Gp &t2,
    const x86::Gp &t3,
    JitCounter boxCounter,
    const asmjit::Label &fullLab) {
  comment("// Box the double in the young generation");
  allocInYoung(
      CellKind::BoxedDoubleKind, cellSize<BoxedDouble>(), t2, t1, t3, fullLab);
  static_assert(
      RuntimeOffsets::boxedDoubleValue <= (uint32_t)INT32_MAX,
      "the double's offset in a BoxedDouble must fit a disp32");
  a.mov(x86::qword_ptr(t2, (int32_t)RuntimeOffsets::boxedDoubleValue), value);
  // encodePointerImpl(box, Tag::BoxedDouble): the compressed pointer with the
  // tag in its low bits, which heap alignment leaves clear.
  emit_sh_cp_encode_non_null(a, t2);
  static_assert(
      (uint32_t)HermesValue32::Tag::BoxedDouble <
          ((uint32_t)1 << RuntimeOffsets::kShvTagBits),
      "the BoxedDouble tag must fit the bits heap alignment leaves clear");
  a.or_(t2, asmjit::Imm((uint32_t)HermesValue32::Tag::BoxedDouble));
  emit_store_shv(a, t2, x86::ptr(loc));
  emitIncrementCounter(boxCounter);
}

void Emitter::emitYoungStoreOrSlow(
    const x86::Gp &loc,
    const x86::Gp &value,
    const x86::Gp &t1,
    const x86::Gp &t2,
    const x86::Gp &t3,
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
  emit_store_shv(a, t2, x86::ptr(loc));
  a.jmp(doneLab);

  if (emitCounters_) {
    a.bind(slowFullLab);
    comment("// Young generation full: count the fallback");
    emitIncrementCounter(fullCounter);
    a.jmp(slowLab);
  }

  // A box is young, and so is the target: no card.
  a.bind(boxLab);
  emitBoxDoubleAndStore(loc, value, t1, t2, t3, boxCounter, slowFullLab);

  a.bind(doneLab);
}

void Emitter::emitSafeStoreOrSlow(
    const x86::Gp &loc,
    const x86::Gp &value,
    const x86::Gp &t1,
    const x86::Gp &t2,
    const x86::Gp &t3,
    JitCounter boxCounter,
    const asmjit::Label &slowLab,
    JitCounter fullCounter) {
  assert(t1 != loc && t1 != value && "t1 must not alias loc or value");
  assert(t2 != loc && t2 != value && "t2 must not alias loc or value");
  assert(t3 != loc && t3 != value && "t3 must not alias loc or value");
  assert(t1 != t2 && t1 != t3 && t2 != t3 && "the temporaries must differ");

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
  a.mov(t1, loc);
  a.and_(t1, asmjit::Imm(kSegmentMask));

  // HadesGC::writeBarrier() step (1): a slot in the young generation never
  // needs a barrier of any kind. RuntimeOffsets::runtimeHadesYGStart is
  // loaded rather than baked in because setYoungGen() can swap the segment.
  a.cmp(t1, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.je(youngTargetLab);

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
  // further in, `loc & ~(unit-1)` names a later unit and the word below is
  // object payload. Callers bound `loc`: PutById through
  // WritePropertyCacheEntry::kMaxSlot, array stores through a storage-size
  // gate. RuntimeOffsets::segmentShiftedSize.
  a.cmp(x86::word_ptr(t1, RuntimeOffsets::segmentShiftedSize), asmjit::Imm(1));
  a.jne(slowLab);

  // Step (3), first half: relocationWriteBarrier() dirties no card for a
  // pointer from the segment being compacted into itself. Rather than
  // replicate that, decline a store into the compactee. When there is no
  // compactee the field holds kHadesNoCompactee, which is no segment's
  // start. RuntimeOffsets::runtimeHadesCompacteeStart.
  a.cmp(
      t1, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesCompacteeStart));
  a.je(slowLab);

  // Step (2): if the OG marking barriers are on, the snapshot barrier must
  // see the slot's OLD value before the store: the slot's old value, if it
  // is a pointer outside the young generation, goes into the marker's push
  // chunk (HadesGC::barrierEnqueue()). An old value that is a symbol, and a
  // full chunk, go to the helper, before anything is written. A cell
  // appended here and then appended again by the helper, when a later test
  // declines the store, is marked once. The thunk leaves t1 alone.
  // RuntimeOffsets::runtimeHadesOGMarkingBarriers.
  a.cmp(
      x86::byte_ptr(xRuntime, RuntimeOffsets::runtimeHadesOGMarkingBarriers),
      asmjit::Imm(0));
  a.je(joinLab);
  emitSnapshotBarrierCall(loc, /* slotIsSHV */ true, joinLab, slowLab);

  // The join. Live: loc, value and t1, the segment start; t2 and t3 are
  // free, and nothing is live in a vector register or xScratch, which is
  // what allocInYoung() below needs under ASan. The structural guards and
  // the barrier checks have run; the declines left are the encode's RawHV32
  // and Handle-San rejections, inside it, and the box arm's full young
  // generation, which branches from the bump before the new level is
  // stored. Each precedes the slot store and the publication of a box.
  a.bind(joinLab);
  emit_shv_encode_or_slow(a, t2, value, t3, slowLab, boxLab);
  emit_store_shv(a, t2, x86::ptr(loc));
  // HadesGC::writeBarrier() step (1) again: a young target needs no barrier
  // for any value. The compare is repeated because the encode clobbered
  // EFLAGS.
  a.cmp(t1, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.je(doneLab);

  // relocationWriteBarrier() is only reached for a pointer value. The test is
  // made on the ORIGINAL HermesValue rather than on what was just stored,
  // which is both cheaper and more accurate: a HermesValue carries its
  // pointer uncompressed, which is what the segment compare below needs. The
  // one pointer a SmallHermesValue has that a HermesValue does not -- a
  // BoxedDouble -- never reaches this test: the box arm below stores it. \p
  // t2 is dead once the store above has consumed it.
  emit_sh_ljs_get_tag(a, t2, value);
  emit_sh_ljs_tag_is_pointer(a, t2);
  a.jb(doneLab);

  // t2 = the start of the segment containing the pointed-to cell.
  // relocationWriteBarrier(): an old-to-young pointer needs a card, and so
  // does a pointer into the segment being compacted (the target is outside
  // it: a store into the compactee was declined above). Any other old-to-old
  // pointer does not.
  emit_sh_ljs_get_pointer(a, t2, value);
  a.and_(t2, asmjit::Imm(kSegmentMask));
  a.cmp(t2, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.je(dirtyCardLab);
  a.cmp(
      t2, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesCompacteeStart));
  a.jne(doneLab);

  a.jmp(dirtyCardLab);

  if (emitCounters_) {
    // Out of line: doneLab falls through into the tier's jump to its
    // continuation, so nothing may sit between them.
    a.bind(slowFullLab);
    comment("// Young generation full: count the fallback");
    emitIncrementCounter(fullCounter);
    a.jmp(slowLab);
  }

  // The box arm, HermesValue32::encodeHermesValue()'s BoxedDouble::create()
  // inline: bump-allocate the box in the young generation (t2 the cell, t1
  // and t3 its temporaries), write the double into it, and store the tagged
  // compressed pointer. A full young generation jumps before the new level
  // is published, so a box is never allocated and abandoned. Nothing here
  // is a GC safepoint: in ASan builds the bump calls
  // __asan_unpoison_memory_region with the GP temps saved, and that is the
  // only call.
  a.bind(boxLab);
  emitBoxDoubleAndStore(loc, value, t1, t2, t3, boxCounter, slowFullLab);
  // t1 was an allocation temporary: recompute the segment start. A young
  // target is done; an old one always needs its card, because the box is
  // young by construction.
  a.mov(t1, loc);
  a.and_(t1, asmjit::Imm(kSegmentMask));
  a.cmp(t1, x86::qword_ptr(xRuntime, RuntimeOffsets::runtimeHadesYGStart));
  a.je(doneLab);

  a.bind(dirtyCardLab);

  // FixedSizeHeapSegment::dirtyCardForAddress(loc), inline:
  //   segLoc[(loc - segLoc) >> kLogCardSize] = CardStatus::Dirty
  // The card array base is the segment start itself, since
  // RuntimeOffsets::segmentInlineCards is 0. The runtime writes this byte
  // with a relaxed atomic store, which on x86 is this same instruction.
  a.mov(t2, loc);
  a.sub(t2, t1);
  a.shr(t2, asmjit::Imm(RuntimeOffsets::kLogCardSize));
  a.mov(
      x86::byte_ptr(t1, t2, 0, (int32_t)RuntimeOffsets::segmentInlineCards),
      asmjit::Imm(RuntimeOffsets::kCardDirty));

  a.bind(doneLab);
}
#else
void Emitter::emitSafeStoreOrSlow(
    const x86::Gp &loc,
    const x86::Gp &shv,
    const x86::Gp &value,
    const x86::Gp &t1,
    const x86::Gp &t2,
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
    const x86::Gp &loc,
    const x86::Gp &value,
    const x86::Gp &t1,
    const asmjit::Label &slowLab) {
  emitYoungTargetOrSlow(loc, t1, slowLab);
  a.mov(x86::qword_ptr(loc), value);
}
#endif
#endif // HERMES_JIT_INLINE_SAFE_STORE

} // namespace hermes::vm::x86_64
#endif // HERMESVM_JIT_X86_64

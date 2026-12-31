/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_INST_INST_H
#define HERMES_INST_INST_H

#include "llvh/ADT/StringRef.h"

#include <cassert>
#include <cstdint>

namespace hermes {
namespace inst {

/// Every instruction has a value, in the order of BytecodeList.def.
/// The instructions before ExtPrefix are in the first level and are encoded as
/// one byte, their value. The ones after ExtPrefix are in the second level:
/// they are encoded as the byte ExtPrefix, followed by a byte that is their
/// value relative to the first of them. ExtPrefix itself is not an instruction.
enum class OpCode : uint16_t {
#define DEFINE_OPCODE(name) name,
#define DEFINE_EXT_PREFIX(name) name,
#include "hermes/BCGen/HBC/BytecodeList.def"
  _last
};

static_assert(
    (unsigned)OpCode::ExtPrefix <= UINT8_MAX,
    "too many instructions in the first level");
static_assert(
    (unsigned)OpCode::_last - (unsigned)OpCode::ExtPrefix - 1 <= UINT8_MAX + 1,
    "too many instructions in the second level");

/// \return whether instruction \p op is in the second level.
constexpr bool isExtOpCode(OpCode op) {
  return op > OpCode::ExtPrefix;
}

// Instructions that must have an opcode of one byte.
// The compilers patch the operands of jumps and switches at constant offsets.
#define DEFINE_JUMP_LONG_VARIANT(shortName, longName)                    \
  static_assert(                                                         \
      !isExtOpCode(OpCode::shortName) && !isExtOpCode(OpCode::longName), \
      "jumps must be in the first level");
// The interpreter looks at the first byte of a call to find its size.
#define DEFINE_RET_TARGET(name) \
  static_assert(!isExtOpCode(OpCode::name), "calls must be in the first level");
#include "hermes/BCGen/HBC/BytecodeList.def"
static_assert(
    !isExtOpCode(OpCode::UIntSwitchImm) &&
        !isExtOpCode(OpCode::StringSwitchImm),
    "switches must be in the first level");
// Interpreter::executeExtInst() can only continue with the next instruction.
static_assert(!isExtOpCode(OpCode::Ret), "Ret must be in the first level");
// DirectBCGen patches the first operand at a constant offset.
static_assert(
    !isExtOpCode(OpCode::MovLong),
    "MovLong must be in the first level");
// A breakpoint replaces the first byte of an instruction with Debugger.
static_assert(
    !isExtOpCode(OpCode::Debugger),
    "Debugger must be in the first level");

/// The maximum size of an encoded opcode in bytes.
constexpr unsigned kMaxOpCodeSize = 2;

/// \return the size of the encoded opcode of instruction \p op in bytes.
constexpr unsigned getOpCodeSize(OpCode op) {
  return isExtOpCode(op) ? 2 : 1;
}

/// Write the encoded opcode of instruction \p op to \p buf.
/// \return its size in bytes, at most kMaxOpCodeSize.
constexpr unsigned encodeOpCode(OpCode op, uint8_t *buf) {
  assert(op < OpCode::_last && op != OpCode::ExtPrefix && "invalid OpCode");
  if (!isExtOpCode(op)) {
    buf[0] = (uint8_t)op;
    return 1;
  }
  buf[0] = (uint8_t)OpCode::ExtPrefix;
  buf[1] = (uint8_t)((unsigned)op - (unsigned)OpCode::ExtPrefix - 1);
  return 2;
}

/// \return the instruction in the second level that has \p extOpCodeByte as its
/// second byte.
inline OpCode decodeExtOpCode(uint8_t extOpCodeByte) {
  auto op = (OpCode)((unsigned)OpCode::ExtPrefix + 1 + extOpCodeByte);
  assert(op < OpCode::_last && "invalid opcode in the second level");
  return op;
}

/// The bytes at the start of an instruction that encode its opcode.
/// \tparam isExt whether the instruction is in the second level.
template <bool isExt>
struct OpCodeBytes {
  uint8_t first;
};
template <>
struct OpCodeBytes<true> {
  uint8_t first;
  uint8_t second;
};

// Define all instructions.
#define DEFINE_OPERAND_TYPE(name, type) typedef type Operand##name;

#define DEFINE_OPCODE_0(name)                           \
  LLVM_PACKED(struct name##Inst {                       \
    OpCodeBytes<isExtOpCode(OpCode::name)> opCodeBytes; \
  });

#define DEFINE_OPCODE_1(name, op1type)                  \
  LLVM_PACKED(struct name##Inst {                       \
    OpCodeBytes<isExtOpCode(OpCode::name)> opCodeBytes; \
    Operand##op1type op1;                               \
  });

#define DEFINE_OPCODE_2(name, op1type, op2type)         \
  LLVM_PACKED(struct name##Inst {                       \
    OpCodeBytes<isExtOpCode(OpCode::name)> opCodeBytes; \
    Operand##op1type op1;                               \
    Operand##op2type op2;                               \
  });

#define DEFINE_OPCODE_3(name, op1type, op2type, op3type) \
  LLVM_PACKED(struct name##Inst {                        \
    OpCodeBytes<isExtOpCode(OpCode::name)> opCodeBytes;  \
    Operand##op1type op1;                                \
    Operand##op2type op2;                                \
    Operand##op3type op3;                                \
  });

#define DEFINE_OPCODE_4(name, op1type, op2type, op3type, op4type) \
  LLVM_PACKED(struct name##Inst {                                 \
    OpCodeBytes<isExtOpCode(OpCode::name)> opCodeBytes;           \
    Operand##op1type op1;                                         \
    Operand##op2type op2;                                         \
    Operand##op3type op3;                                         \
    Operand##op4type op4;                                         \
  });

#define DEFINE_OPCODE_5(name, op1type, op2type, op3type, op4type, op5type) \
  LLVM_PACKED(struct name##Inst {                                          \
    OpCodeBytes<isExtOpCode(OpCode::name)> opCodeBytes;                    \
    Operand##op1type op1;                                                  \
    Operand##op2type op2;                                                  \
    Operand##op3type op3;                                                  \
    Operand##op4type op4;                                                  \
    Operand##op5type op5;                                                  \
  });

#define DEFINE_OPCODE_6(                                        \
    name, op1type, op2type, op3type, op4type, op5type, op6type) \
  LLVM_PACKED(struct name##Inst {                               \
    OpCodeBytes<isExtOpCode(OpCode::name)> opCodeBytes;         \
    Operand##op1type op1;                                       \
    Operand##op2type op2;                                       \
    Operand##op3type op3;                                       \
    Operand##op4type op4;                                       \
    Operand##op5type op5;                                       \
    Operand##op6type op6;                                       \
  });

#include "hermes/BCGen/HBC/BytecodeList.def"

/// A union of all instructions.
LLVM_PACKED_START
struct Inst {
  union {
    /// The first byte of the instruction: its OpCode if it is in the first
    /// level, or OpCode::ExtPrefix.
    uint8_t opCodeByte;
    /// The opcode of an instruction in the second level.
    OpCodeBytes<true> extOpCodeBytes;
#define DEFINE_OPCODE(name) name##Inst i##name;
#include "hermes/BCGen/HBC/BytecodeList.def"
  };

  /// \return the opcode of the instruction, which can be in any level.
  OpCode getOpCode() const {
    if (opCodeByte == (uint8_t)OpCode::ExtPrefix)
      return getExtOpCode();
    assert((OpCode)opCodeByte < OpCode::ExtPrefix && "invalid opcode");
    return (OpCode)opCodeByte;
  }

  /// \return the opcode of the instruction, which must be in the second level.
  OpCode getExtOpCode() const {
    assert(opCodeByte == (uint8_t)OpCode::ExtPrefix && "not an ExtPrefix");
    return decodeExtOpCode(extOpCodeBytes.second);
  }
};
LLVM_PACKED_END

} // namespace inst
} // namespace hermes

#endif

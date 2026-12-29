/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

/// \file
/// Tests of the C code and the registers for raw integers, the values of type
/// bits32. No source program needs them here: the tests build the IR.

#include "../../lib/BCGen/SH/LoweringPasses.h"
#include "../../lib/BCGen/SH/SHRegAlloc.h"
#include "../Optimizer/Scalar/RawIntegersModule.h"

#include "hermes/BCGen/LowerStoreInstrs.h"
#include "hermes/BCGen/MovElimination.h"
#include "hermes/BCGen/RemoveMovs.h"
#include "hermes/BCGen/SH/SH.h"
#include "hermes/IR/Analysis.h"

#include "gtest/gtest.h"

#include "llvh/ADT/StringExtras.h"
#include "llvh/ADT/StringRef.h"
#include "llvh/Support/raw_ostream.h"

#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

using namespace hermes;

namespace {

/// A module for one test case. The function has a value of each of some types,
/// from a variable, so that no pass can know more about it than its type.
class SHModule : public RawIntegersModule {
  /// \return a value of type \p t, loaded from a variable.
  Instruction *load(Type t) {
    return builder.createLoadFrameInst(
        scope, builder.createVariable(varScope, "v", t, false));
  }

 public:
  /// The scope of the variables of the function.
  VariableScope *varScope = builder.createVariableScope(nullptr);

  // The comments are the names that statements() gives to these values.

  /// locals.t0
  CreateScopeInst *scope =
      builder.createCreateScopeInst(varScope, builder.getEmptySentinel());
  /// b0 and b1: raw integers.
  Instruction *a = load(bits32);
  Instruction *b = load(bits32);
  /// np0, np1 and np2: numbers.
  Instruction *n = load(number);
  Instruction *i = load(int32);
  Instruction *u = load(uint32);
  /// np3
  Instruction *nullValue = load(null);
  /// np4: a raw integer or undefined.
  Instruction *orUndef = load(either(bits32, Type::createUndefined()));
  /// locals.t1
  Instruction *s = load(string);
  /// locals.t2: a raw integer or a string.
  Instruction *orString = load(either(bits32, string));

  /// Use all of these values, so that no other value gets the register of one.
  void useAll() {
    for (Instruction *value : {a, b, n, i, u, nullValue, orUndef, s, orString})
      builder.createStoreFrameInst(
          scope,
          value,
          builder.createVariable(varScope, "used", value->getType(), false));
  }

  /// Add a conversion of \p value to \p type. IRBuilder would not create it if
  /// the types do not match.
  /// \param kind the kind of the conversion.
  Instruction *convert(ValueKind kind, Value *value, Type type) {
    Value *res = kind == ValueKind::NumberToBitsInstKind
        ? builder.createNumberToBits(n)
        : builder.createBitsToNumber(kind, a);
    auto *inst = llvh::cast<Instruction>(res);
    inst->setOperand(value, 0);
    inst->setType(type);
    return inst;
  }

  /// End the function, which returns undefined.
  /// \param optimize whether to run the passes for optimized code too.
  /// \return the C code of the module.
  std::string generate(bool optimize = false) {
    finish();
    BytecodeGenerationOptions options{EmitBundle};
    options.optimizationEnabled = optimize;
    options.emitMain = false;
    options.verifyIR = true;
    std::string code;
    llvh::raw_string_ostream os(code);
    sh::generateSH(&M, os, "", options);
    EXPECT_EQ(context().getSourceErrorManager().getErrorCount(), 0u);
    return os.str();
  }

  /// \return the context of the module.
  Context &context() {
    return M.getContext();
  }
};

/// Replaces the names of registers in C statements by names for the values in
/// them, which do not depend on the register allocator: that of the class of
/// the register, with the number of values that the class had before.
class ValueNames {
  /// The current value of each register.
  std::map<std::string, std::string> values_{};
  /// How many values the registers of each class have had.
  std::map<std::string, unsigned> counts_{};

  /// \return the length of the name of a register class if \p text starts with
  ///   one and the number of a register. Otherwise 0.
  static size_t classLength(llvh::StringRef text) {
    for (llvh::StringRef name : {"locals.t", "locals.b", "np", "b"}) {
      if (text.startswith(name) &&
          !text.drop_front(name.size()).take_while(llvh::isDigit).empty())
        return name.size();
    }
    return 0;
  }

  /// \return \p text with the values that the registers in it have now.
  std::string renameUses(llvh::StringRef text) const {
    std::string res;
    while (!text.empty()) {
      size_t length = classLength(text);
      if (length == 0 ||
          (!res.empty() && (llvh::isAlnum(res.back()) || res.back() == '_'))) {
        res += text.front();
        text = text.drop_front();
        continue;
      }
      llvh::StringRef reg = text.take_front(length);
      text = text.drop_front(length);
      llvh::StringRef number = text.take_while(llvh::isDigit);
      text = text.drop_front(number.size());
      auto it = values_.find((reg + number).str());
      res += it != values_.end() ? it->second : "undefined";
    }
    return res;
  }

 public:
  /// \return \p statement with the names of values.
  std::string rename(llvh::StringRef statement) {
    auto [reg, value] = statement.split(" = ");
    size_t length = classLength(reg);
    if (value.empty() || length == 0)
      return renameUses(statement);
    std::string assignment = " = " + renameUses(value);
    std::string regClass = reg.take_front(length).str();
    std::string name = regClass + std::to_string(counts_[regClass]++);
    values_[reg.str()] = name;
    return name + assignment;
  }
};

/// \return the statements of the function f in the C code \p code, without its
///   declarations, with the names of values.
std::vector<std::string> statements(llvh::StringRef code) {
  ValueNames names;
  std::vector<std::string> res;
  code = code.split("static SHLegacyValue _0_f(SHRuntime *shr) {").second;
  code = code.split("\n}\n").first.split("L0:\n").second;
  while (!code.empty()) {
    llvh::StringRef line;
    std::tie(line, code) = code.split('\n');
    line = line.trim();
    if (!line.empty() && line != ";")
      res.push_back(names.rename(line));
  }
  return res;
}

/// Check the C code of instructions.
/// \param line the line of the test case.
/// \param expected the statements.
/// \param build adds the instructions to a module.
void checkCode(
    int line,
    std::vector<std::string> expected,
    llvh::function_ref<void(SHModule &)> build) {
  SCOPED_TRACE("line " + std::to_string(line));
  SHModule m;
  const size_t numValues = m.F->front().size();
  build(m);
  m.useAll();
  std::vector<std::string> actual = statements(m.generate());
  // The values of SHModule, their uses, and what the function ends with: a load
  // of undefined, a call and a return.
  const size_t numUses = numValues - 1;
  ASSERT_GE(actual.size(), numValues + numUses + 3);
  actual.erase(actual.begin(), actual.begin() + numValues);
  actual.erase(actual.end() - 3 - numUses, actual.end());
  EXPECT_EQ(actual, expected);
}

/// Check that the C code of \p EXPR, in which `m` is an SHModule, are the
/// statements that follow.
#define EXPECT_CODE(EXPR, ...) \
  checkCode(__LINE__, {__VA_ARGS__}, [&](SHModule &m) { EXPR; })

/// The operations wrap, shift by the count modulo 32, and only the arithmetic
/// shift reads its operand as signed.
TEST(SHBits32Test, Operations) {
  /// The code for a kind of instruction.
  struct Case {
    ValueKind kind;
    const char *code;
  };
  const Case operations[] = {
      {ValueKind::BAddInstKind, "b2 = b0 + b1;"},
      {ValueKind::BSubInstKind, "b2 = b0 - b1;"},
      {ValueKind::BMulInstKind, "b2 = b0 * b1;"},
      {ValueKind::BAndInstKind, "b2 = b0 & b1;"},
      {ValueKind::BOrInstKind, "b2 = b0 | b1;"},
      {ValueKind::BXorInstKind, "b2 = b0 ^ b1;"},
      {ValueKind::BShlInstKind, "b2 = b0 << (b1 & 31);"},
      {ValueKind::SShrInstKind, "b2 = (int32_t)b0 >> (b1 & 31);"},
      {ValueKind::UShrInstKind, "b2 = b0 >> (b1 & 31);"},
  };
  // All but UModInst.
  EXPECT_EQ(
      llvh::array_lengthof(operations) + 1,
      HERMES_IR_CLASS_LENGTH(BitsBinaryInst));
  for (const Case &c : operations) {
    EXPECT_CODE(m.builder.createBitsBinaryInst(c.kind, m.a, m.b), c.code);
  }
  const Case comparisons[] = {
      {ValueKind::BEqInstKind, "np5 = _sh_ljs_bool(b0 == b1);"},
      {ValueKind::BNeqInstKind, "np5 = _sh_ljs_bool(b0 != b1);"},
      {ValueKind::SLessInstKind,
       "np5 = _sh_ljs_bool((int32_t)b0 < (int32_t)b1);"},
      {ValueKind::SLessEqInstKind,
       "np5 = _sh_ljs_bool((int32_t)b0 <= (int32_t)b1);"},
      {ValueKind::ULessInstKind, "np5 = _sh_ljs_bool(b0 < b1);"},
      {ValueKind::ULessEqInstKind, "np5 = _sh_ljs_bool(b0 <= b1);"},
  };
  EXPECT_EQ(
      llvh::array_lengthof(comparisons),
      HERMES_IR_CLASS_LENGTH(BitsCompareInst));
  for (const Case &c : comparisons) {
    EXPECT_CODE(m.builder.createBitsCompareInst(c.kind, m.a, m.b), c.code);
  }
}

/// Literals are unsigned. The divisor of UModInst is not loaded into a
/// register, in optimized code neither.
TEST(SHBits32Test, Literals) {
  EXPECT_CODE(
      m.builder.createBitsBinaryInst(
          ValueKind::BSubInstKind,
          m.builder.getLiteralBits32(0),
          m.builder.getLiteralBits32(0xffffffff)),
      "b2 = 0u;",
      "b3 = 4294967295u;",
      "b4 = b2 - b3;");
  EXPECT_CODE(
      m.builder.createBitsBinaryInst(
          ValueKind::UModInstKind, m.a, m.builder.getLiteralBits32(0xffffffff)),
      "b2 = b0 % 4294967295u;");

  SHModule m;
  auto *mod = m.builder.createBitsBinaryInst(
      ValueKind::UModInstKind, m.a, m.builder.getLiteralBits32(10));
  m.use(m.builder.createUBitsToNumber(mod));
  EXPECT_NE(m.generate(/* optimize */ true).find(" % 10u;"), std::string::npos);
}

/// Conversions of plain numbers and raw integers. A number is only converted
/// without a check if its type is an integer type with one sign.
TEST(SHBits32Test, ConversionsOfPlainValues) {
  EXPECT_CODE(
      m.builder.createNumberToBits(m.n),
      "b2 = _sh_to_bits_double(_sh_ljs_get_double(np0));");
  EXPECT_CODE(
      m.builder.createNumberToBits(m.i),
      "b2 = _sh_int32_to_bits(_sh_ljs_get_double(np1));");
  EXPECT_CODE(
      m.builder.createNumberToBits(m.u),
      "b2 = _sh_uint32_to_bits(_sh_ljs_get_double(np2));");
  const Type uint31 = Type::createUInt31();
  EXPECT_CODE(
      m.builder.createNumberToBits(
          m.builder.createUnionNarrowTrustedInst(m.u, uint31)),
      "np5 = np2;",
      "b2 = _sh_int32_to_bits(_sh_ljs_get_double(np5));");
  EXPECT_CODE(
      m.builder.createNumberToBits(m.builder.createUnionNarrowTrustedInst(
          m.n, m.either(m.int32, m.uint32))),
      "np5 = np0;",
      "b2 = _sh_to_bits_double(_sh_ljs_get_double(np5));");

  EXPECT_CODE(
      m.builder.createSBitsToNumber(m.a), "np5 = _sh_ljs_double((int32_t)b0);");
  EXPECT_CODE(m.builder.createUBitsToNumber(m.a), "np5 = _sh_ljs_double(b0);");
}

/// In a union, only the numbers or raw integers are converted.
TEST(SHBits32Test, ConversionsOfUnions) {
  auto numberOr = [](SHModule &m, Type numbers, Type other) {
    return m.builder.createUnionNarrowTrustedInst(
        m.s, m.either(numbers, other));
  };
  EXPECT_CODE(
      m.builder.createNumberToBits(numberOr(m, m.number, m.string)),
      "locals.t3 = locals.t1;",
      "locals.t4 = _sh_ljs_is_double(locals.t3) ? "
      "_sh_ljs_native_uint32(_sh_to_bits_double(_sh_ljs_get_double(locals.t3)))"
      " : locals.t3;");
  EXPECT_CODE(
      m.builder.createNumberToBits(numberOr(m, m.int32, m.null)),
      "np5 = locals.t1;",
      "np6 = _sh_ljs_is_double(np5) ? "
      "_sh_ljs_native_uint32(_sh_int32_to_bits(_sh_ljs_get_double(np5)))"
      " : np5;");
  EXPECT_CODE(
      m.builder.createNumberToBits(numberOr(m, m.uint32, m.string)),
      "locals.t3 = locals.t1;",
      "locals.t4 = _sh_ljs_is_double(locals.t3) ? "
      "_sh_ljs_native_uint32(_sh_uint32_to_bits(_sh_ljs_get_double(locals.t3)))"
      " : locals.t3;");
  EXPECT_CODE(
      m.builder.createSBitsToNumber(m.orString),
      "locals.t3 = _sh_ljs_is_double(locals.t2) ? "
      "_sh_ljs_double((int32_t)_sh_ljs_get_native_uint32(locals.t2))"
      " : locals.t2;");
  EXPECT_CODE(
      m.builder.createUBitsToNumber(m.orUndef),
      "np5 = _sh_ljs_is_double(np4) ? "
      "_sh_ljs_double(_sh_ljs_get_native_uint32(np4)) : np4;");
}

/// Types can get narrower after the last pass that could remove a conversion.
/// Then one of the operand and the result can be plain and the other a union,
/// or there is nothing to convert. In code that is never reached, the two can
/// have nothing in common.
TEST(SHBits32Test, ConversionsWithOtherTypes) {
  const ValueKind toBits = ValueKind::NumberToBitsInstKind;
  const ValueKind fromSigned = ValueKind::SBitsToNumberInstKind;
  const ValueKind fromUnsigned = ValueKind::UBitsToNumberInstKind;

  // A plain operand and a union as the result, and the reverse, which a
  // conversion to a raw integer cannot have.
  EXPECT_CODE(
      m.convert(toBits, m.n, m.either(m.bits32, m.string)),
      "locals.t3 = "
      "_sh_ljs_native_uint32(_sh_to_bits_double(_sh_ljs_get_double(np0)));");
  EXPECT_CODE(
      m.convert(fromSigned, m.a, m.either(m.int32, m.string)),
      "locals.t3 = _sh_ljs_double((int32_t)b0);");
  EXPECT_CODE(
      m.convert(fromUnsigned, m.orString, m.uint32),
      "np5 = _sh_ljs_is_double(locals.t2) ? "
      "_sh_ljs_double(_sh_ljs_get_native_uint32(locals.t2))"
      " : locals.t2;");

  // Nothing to convert.
  EXPECT_CODE(
      m.convert(toBits, m.s, m.either(m.bits32, m.string)),
      "locals.t3 = locals.t1;");
  EXPECT_CODE(
      m.convert(fromSigned, m.s, m.either(m.int32, m.string)),
      "locals.t3 = locals.t1;");
  EXPECT_CODE(m.convert(fromUnsigned, m.s, m.string), "locals.t3 = locals.t1;");

  // Never reached.
  EXPECT_CODE(m.convert(fromSigned, m.nullValue, m.int32), "np5 = np3;");
  EXPECT_CODE(
      m.convert(fromUnsigned, m.a, m.string),
      "locals.t3 = _sh_ljs_double(b0);");
}

/// A narrowing changes the representation if one of the operand and the result
/// is a raw integer and the other is not.
TEST(SHBits32Test, Narrows) {
  auto narrow = [](SHModule &m, Value *value, Type type) {
    m.builder.createUnionNarrowTrustedInst(value, type);
  };
  EXPECT_CODE(narrow(m, m.a, m.bits32), "b2 = b0;");
  EXPECT_CODE(
      narrow(m, m.orString, m.bits32),
      "b2 = _sh_ljs_get_native_uint32(locals.t2);");
  EXPECT_CODE(
      narrow(m, m.a, m.either(m.bits32, m.string)),
      "locals.t3 = _sh_ljs_native_uint32(b0);");
  EXPECT_CODE(
      narrow(m, m.orString, m.either(m.bits32, m.string)),
      "locals.t3 = locals.t2;");
  EXPECT_CODE(narrow(m, m.orString, m.string), "locals.t3 = locals.t2;");
  // The optimizer can do this where a variable has no value yet. Nothing uses
  // the result.
  EXPECT_CODE(
      narrow(m, m.builder.getLiteralUndefined(), m.bits32),
      "np5 = _sh_ljs_undefined();",
      "b2 = _sh_ljs_get_native_uint32(np5);");
  // Never reached.
  EXPECT_CODE(
      narrow(m, m.nullValue, m.bits32), "b2 = _sh_ljs_get_native_uint32(np3);");
  EXPECT_CODE(
      narrow(m, m.a, m.string), "locals.t3 = _sh_ljs_native_uint32(b0);");
}

/// The same for casts, which test the tag before.
TEST(SHBits32Test, Casts) {
  auto cast = [](SHModule &m, Value *value, Type type) {
    m.builder.createCheckedTypeCastInst(value, type);
  };
  const std::string error =
      "_sh_throw_type_error_ascii(shr, \"Checked cast failed\");";
  EXPECT_CODE(cast(m, m.a, m.bits32), "b2 = b0;");
  EXPECT_CODE(
      cast(m, m.a, m.either(m.bits32, m.string)),
      "locals.t3 = _sh_ljs_native_uint32(b0);");
  EXPECT_CODE(
      cast(m, m.orString, m.bits32),
      "if (!(_sh_ljs_is_double(locals.t2))) " + error,
      "b2 = _sh_ljs_get_native_uint32(locals.t2);");
  EXPECT_CODE(
      cast(m, m.orString, m.string),
      "if (!(_sh_ljs_is_string(locals.t2))) " + error,
      "locals.t3 = locals.t2;");
  // Here the raw integer is the bad type, and there are more good ones.
  EXPECT_CODE(
      cast(m, m.orUndef, m.either(m.string, Type::createUndefined())),
      "if (_sh_ljs_is_double(np4)) " + error,
      "locals.t3 = np4;");
  // These always throw.
  EXPECT_CODE(
      cast(m, m.nullValue, m.bits32),
      "if (!(_sh_ljs_is_double(np3))) " + error,
      "b2 = _sh_ljs_get_native_uint32(np3);");
  EXPECT_CODE(
      cast(m, m.a, m.string),
      "if (!(_sh_ljs_is_string(_sh_ljs_native_uint32(b0)))) " + error,
      "locals.t3 = _sh_ljs_native_uint32(b0);");
}

/// ThrowIfInst checks for values that a raw integer cannot be, so there is a
/// raw integer only if types got narrower.
TEST(SHBits32Test, ThrowIf) {
  auto throwIf = [](SHModule &m, Value *value, Type type) {
    m.builder.createThrowIfInst(value, Type::createEmpty())->setType(type);
  };
  EXPECT_CODE(
      throwIf(m, m.a, m.bits32),
      "if (!(_sh_ljs_is_double(_sh_ljs_native_uint32(b0)))) "
      "_sh_throw_empty(shr);",
      "b2 = b0;");
  EXPECT_CODE(
      throwIf(m, m.orString, m.either(m.bits32, m.string)),
      "if (_sh_ljs_is_empty(locals.t2)) _sh_throw_empty(shr);",
      "locals.t3 = locals.t2;");
  EXPECT_CODE(
      throwIf(
          m,
          m.builder.createUnionNarrowTrustedInst(m.s, Type::createEmpty()),
          m.bits32),
      "locals.t3 = locals.t1;",
      "if (!(_sh_ljs_is_double(locals.t3))) _sh_throw_empty(shr);",
      "b2 = _sh_ljs_get_native_uint32(locals.t3);");
}

/// A raw integer has the type "number", and is neither null nor undefined.
TEST(SHBits32Test, TagTests) {
  SHModule m;
  m.builder.createTypeOfInst(m.a);
  m.builder.createTypeOfInst(m.orString);
  std::string code = m.generate();
  EXPECT_NE(
      code.find(" = _sh_ljs_get_string(shr, get_symbols(shUnit)["),
      std::string::npos);
  EXPECT_NE(code.find("] /*number*/);\n"), std::string::npos);
  EXPECT_NE(code.find(" = _sh_ljs_typeof(shr, &locals.t"), std::string::npos);

  auto isNumber = [](SHModule &m, Value *value) {
    m.builder.createTypeOfIsInst(
        value,
        m.builder.getLiteralTypeOfIsTypes(TypeOfIsTypes{}.withNumber(true)));
  };
  const std::string types =
      std::to_string(TypeOfIsTypes{}.withNumber(true).getRaw());
  EXPECT_CODE(
      isNumber(m, m.a),
      "np5 = _sh_ljs_bool("
      "_sh_ljs_typeof_is_inline(_sh_ljs_native_uint32(b0), " +
          types + "));");
  EXPECT_CODE(
      isNumber(m, m.orString),
      "np5 = _sh_ljs_bool(_sh_ljs_typeof_is_inline(locals.t2, " + types +
          "));");
}

/// The operators for equality can compare raw integers, and unions with them,
/// with null and undefined.
TEST(SHBits32Test, EqualToNullOrUndefined) {
  /// An operator, the result for a raw integer, and the comparison of `np4`
  /// with `np3`.
  struct Case {
    ValueKind kind;
    const char *plain;
    const char *either;
  };
  const Case cases[] = {
      {ValueKind::BinaryEqualInstKind,
       "false",
       "_sh_ljs_equal_rjs_inline(shr, &np4, &np3)"},
      {ValueKind::BinaryNotEqualInstKind,
       "true",
       "!_sh_ljs_equal_rjs_inline(shr, &np4, &np3)"},
      {ValueKind::BinaryStrictlyEqualInstKind, "false", "np4.raw == np3.raw"},
      {ValueKind::BinaryStrictlyNotEqualInstKind, "true", "np4.raw != np3.raw"},
  };
  for (const Case &c : cases) {
    const std::string plain = std::string("_sh_ljs_bool(") + c.plain + ");";
    EXPECT_CODE(
        m.builder.createBinaryOperatorInst(m.a, m.nullValue, c.kind),
        "locals.t3 = " + plain);
    EXPECT_CODE(
        m.builder.createBinaryOperatorInst(
            m.builder.getLiteralUndefined(), m.a, c.kind),
        "np5 = _sh_ljs_undefined();",
        "locals.t3 = " + plain);
    EXPECT_CODE(
        m.builder.createBinaryOperatorInst(m.orUndef, m.nullValue, c.kind),
        std::string("locals.t3 = _sh_ljs_bool(") + c.either + ");");
  }
}

/// The slot of a variable is an SHLegacyValue. A plain raw integer needs no
/// barrier for pointers.
TEST(SHBits32Test, Variables) {
  EXPECT_CODE(
      m.builder.createStoreFrameInst(
          m.scope,
          m.a,
          m.builder.createVariable(m.varScope, "x", m.bits32, false)),
      "_sh_ljs_store_np_to_env(shr, locals.t0,_sh_ljs_native_uint32(b0), 9);");
  // The same for a variable of a union type.
  EXPECT_CODE(
      m.builder.createStoreFrameInst(
          m.scope,
          m.a,
          m.builder.createVariable(
              m.varScope, "x", m.either(m.bits32, m.string), false)),
      "_sh_ljs_store_np_to_env(shr, locals.t0,_sh_ljs_native_uint32(b0), 9);");
  EXPECT_CODE(
      m.builder.createStoreFrameInst(
          m.scope,
          m.orString,
          m.builder.createVariable(
              m.varScope, "x", m.either(m.bits32, m.string), false)),
      "_sh_ljs_store_to_env(shr, locals.t0,locals.t2, 9);");
  EXPECT_CODE(
      m.builder.createLoadFrameInst(
          m.scope, m.builder.createVariable(m.varScope, "x", m.bits32, false)),
      "b2 = _sh_ljs_get_native_uint32(_sh_ljs_load_from_env(locals.t0, 9));");
  EXPECT_CODE(
      m.builder.createLoadFrameInst(
          m.scope,
          m.builder.createVariable(
              m.varScope, "x", m.either(m.bits32, m.string), false)),
      "locals.t3 = _sh_ljs_load_from_env(locals.t0, 9);");
}

/// A raw integer that goes into a stack location of a union type becomes an
/// SHLegacyValue before.
TEST(SHBits32Test, IntoUnions) {
  auto slot = [](SHModule &m, Type type) {
    auto *slot = m.builder.createAllocStackInst("x", type);
    m.builder.createStoreStackInst(m.a, slot);
    m.builder.createLoadStackInst(slot);
  };
  // The first value of the class is that of the slot before it is set.
  EXPECT_CODE(slot(m, m.bits32), "// AllocStackInst", "b2 = b0;", "b3 = b2;");
  EXPECT_CODE(
      slot(m, m.either(m.bits32, m.string)),
      "// AllocStackInst",
      "locals.t3 = _sh_ljs_native_uint32(b0);",
      "locals.t4 = locals.t3;",
      "locals.t5 = locals.t4;");
}

/// An index that is a raw integer is only compared with the length.
TEST(SHBits32Test, FastArrayIndex) {
  auto array = [](SHModule &m) {
    return m.builder.createUnionNarrowTrustedInst(m.s, Type::createObject());
  };
  EXPECT_CODE(
      m.builder.createFastArrayLoadInst(array(m), m.a, m.number),
      "locals.t3 = locals.t1;",
      "np5 = _sh_fastarray_load_u32(shr, &locals.t3, b0);");
  EXPECT_CODE(
      m.builder.createFastArrayStoreInst(m.n, array(m), m.a),
      "locals.t3 = locals.t1;",
      "_sh_fastarray_store_u32(shr, &np0, &locals.t3, b0);");
  EXPECT_CODE(
      m.builder.createFastArrayLoadInst(array(m), m.u, m.number),
      "locals.t3 = locals.t1;",
      "np5 = _sh_fastarray_load(shr, &locals.t3, _sh_ljs_get_double(np2));");
  EXPECT_CODE(
      m.builder.createFastArrayStoreInst(m.n, array(m), m.u),
      "locals.t3 = locals.t1;",
      "_sh_fastarray_store(shr, &np0, &locals.t3, _sh_ljs_get_double(np2));");
}

/// \return the C code of a function with a raw integer and a string, before the
///   first block.
std::string declarations(bool withTry) {
  SHModule m;
  m.use(m.builder.createSBitsToNumber(m.a));
  if (withTry) {
    BasicBlock *body = m.builder.createBasicBlock(m.F);
    BasicBlock *handler = m.builder.createBasicBlock(m.F);
    BasicBlock *exit = m.builder.createBasicBlock(m.F);
    m.builder.createTryStartInst(body, handler);
    m.builder.setInsertionBlock(body);
    m.builder.createTryEndInst(handler, exit);
    m.builder.setInsertionBlock(handler);
    m.builder.createCatchInst();
    m.builder.createBranchInst(exit);
    m.builder.setInsertionBlock(exit);
  }
  return llvh::StringRef(m.generate())
      .split("static SHLegacyValue _0_f(SHRuntime *shr) {")
      .second.split("L0:")
      .first.str();
}

/// \return the number of times that \p what is in \p text.
size_t count(llvh::StringRef text, llvh::StringRef what) {
  return text.count(what);
}

/// Raw integers are local variables. If the function has a try, they are fields
/// after those that the GC looks at, and their values survive a longjmp.
TEST(SHBits32Test, Declarations) {
  std::string code = declarations(false);
  EXPECT_EQ(count(code, "  uint32_t b0 = 0;\n"), 1u) << code;
  EXPECT_EQ(count(code, "locals.b"), 0u) << code;

  code = declarations(true);
  const unsigned numValues = count(code, "    SHLegacyValue t");
  EXPECT_GT(numValues, 0u);
  // The last field for a JS value, then the first raw integer.
  EXPECT_EQ(
      count(
          code,
          "    SHLegacyValue t" + std::to_string(numValues - 1) +
              ";\n    uint32_t b0;\n"),
      1u)
      << code;
  EXPECT_EQ(
      count(code, "  locals.head.count =" + std::to_string(numValues) + ";\n"),
      1u)
      << code;
  EXPECT_EQ(count(code, "  locals.b0 = 0;\n"), 1u) << code;
  EXPECT_EQ(count(code, "  uint32_t b0 = 0;\n"), 0u) << code;
  // They are set before the setjmp.
  EXPECT_LT(code.find("locals.b0 = 0;"), code.find("_sh_try("));
}

/// Add a loop in which raw integers, unions with them and other values are
/// swapped in each iteration. A phi and a stack location of a union type get a
/// raw integer and an object in turns.
/// \param withTry whether the loop is in a try. The function uses some of the
///   values after it.
void addLoop(SHModule &m, bool withTry) {
  IRBuilder &builder = m.builder;
  const Type object = Type::createObject();
  Value *obj = builder.createUnionNarrowTrustedInst(m.s, object);
  Value *max = builder.getLiteralBits32(0xffffffff);
  auto *slot = builder.createAllocStackInst("slot", m.either(m.bits32, object));
  auto *rawSlot = builder.createAllocStackInst("raw", m.bits32);
  builder.createStoreStackInst(obj, slot);
  builder.createStoreStackInst(m.a, rawSlot);

  BasicBlock *entry = builder.getInsertionBlock();
  BasicBlock *loop = builder.createBasicBlock(m.F);
  BasicBlock *exit = builder.createBasicBlock(m.F);
  BasicBlock *handler = nullptr;
  if (withTry) {
    BasicBlock *body = builder.createBasicBlock(m.F);
    handler = builder.createBasicBlock(m.F);
    builder.createTryStartInst(body, handler);
    builder.setInsertionBlock(body);
    entry = body;
  }
  builder.createBranchInst(loop);

  builder.setInsertionBlock(loop);
  // Raw integers, with a constant and one that changes.
  PhiInst *x = builder.createPhiInst({m.a}, {entry});
  PhiInst *y = builder.createPhiInst({builder.getLiteralBits32(7)}, {entry});
  PhiInst *count =
      builder.createPhiInst({builder.getLiteralBits32(0)}, {entry});
  // Numbers.
  PhiInst *v = builder.createPhiInst({m.n}, {entry});
  PhiInst *w = builder.createPhiInst({builder.getLiteralNumber(7)}, {entry});
  // Unions.
  PhiInst *p = builder.createPhiInst({obj}, {entry});
  PhiInst *q = builder.createPhiInst({max}, {entry});
  p->setType(m.either(m.bits32, object));
  q->setType(p->getType());

  builder.createStoreStackInst(max, slot);
  builder.createStoreStackInst(p, slot);
  builder.createStoreStackInst(x, rawSlot);
  m.use(builder.createSBitsToNumber(builder.createLoadStackInst(slot)));
  m.use(builder.createUBitsToNumber(p));
  auto *next = builder.createBitsBinaryInst(
      ValueKind::BAddInstKind, count, builder.getLiteralBits32(1));
  auto *cond = builder.createBitsCompareInst(ValueKind::ULessInstKind, next, y);
  x->addEntry(y, loop);
  y->addEntry(x, loop);
  count->addEntry(next, loop);
  v->addEntry(w, loop);
  w->addEntry(v, loop);
  p->addEntry(q, loop);
  q->addEntry(p, loop);
  BasicBlock *end = withTry ? builder.createBasicBlock(m.F) : exit;
  builder.createCondBranchInst(cond, loop, end);

  if (withTry) {
    builder.setInsertionBlock(end);
    builder.createTryEndInst(handler, exit);
    builder.setInsertionBlock(handler);
    m.use(builder.createCatchInst());
    m.use(builder.createUBitsToNumber(builder.createLoadStackInst(rawSlot)));
    builder.createBranchInst(exit);
  }
  builder.setInsertionBlock(exit);
  m.use(builder.createSBitsToNumber(builder.createLoadStackInst(rawSlot)));
  if (!withTry) {
    m.use(builder.createSBitsToNumber(x));
    m.use(w);
    m.use(builder.createSBitsToNumber(q));
  }
}

/// Check the classes of the registers in the blocks \p order, and their names
/// in dumps.
/// \param hasTry whether the function has a try.
void checkClasses(
    llvh::ArrayRef<BasicBlock *> order,
    const sh::SHRegisterAllocator &RA,
    bool hasTry) {
  unsigned numRaw = 0;
  unsigned numMoves = 0;
  for (BasicBlock *BB : order) {
    for (Instruction &I : *BB) {
      if (!I.hasOutput())
        continue;
      const bool isRaw = I.getType().isBits32Type();
      const sh::Register reg = RA.getRegister(&I);
      const sh::RegClass regClass = reg.getClass();
      EXPECT_EQ(regClass == sh::RegClass::Bits32, isRaw)
          << I.getKindStr().str();
      if (hasTry && !isRaw)
        EXPECT_EQ(regClass, sh::RegClass::LocalPtr) << I.getKindStr().str();
      std::string name;
      llvh::raw_string_ostream os(name);
      os << reg;
      EXPECT_EQ(os.str() == "b" + std::to_string(reg.getIndex()), isRaw)
          << name;
      numRaw += isRaw;
      if (auto *mov = llvh::dyn_cast<MovInst>(&I)) {
        EXPECT_EQ(mov->getSingleOperand()->getType().isBits32Type(), isRaw);
        numMoves += isRaw;
      }
    }
  }
  EXPECT_GT(numRaw, 0u);
  EXPECT_GT(numMoves, 0u);
}

/// Raw integers are in registers of their own class with both ways to allocate
/// registers, also after the moves between them were removed.
TEST(SHBits32Test, RegisterClasses) {
  for (bool withTry : {false, true}) {
    for (bool fast : {false, true}) {
      SCOPED_TRACE(
          std::string(withTry ? "try" : "no try") + (fast ? ", fast" : ""));
      SHModule m;
      addLoop(m, withTry);
      m.finish();
      m.run([](PassManager &PM) {
        PM.addPass(sh::createLoadConstants());
        PM.addPass(sh::createLowerBitsToUnion());
      });

      auto PO = postOrderAnalysis(m.F);
      std::vector<BasicBlock *> order(PO.rbegin(), PO.rend());
      sh::SHRegisterAllocator RA(m.F);
      if (fast)
        RA.setFastPassThreshold(std::numeric_limits<unsigned>::max());
      RA.allocate(order);
      checkClasses(order, RA, withTry);

      PassManager PM("SHBits32Test");
      PM.addPass(new LowerStoreInstrs(RA));
      PM.addPass(new MovElimination(RA));
      PM.addPass(sh::createRecreateCheapValues(RA));
      PM.addPass(new RemoveMovs(RA));
      PM.run(m.F);
      checkClasses(order, RA, withTry);
    }
  }
}

/// \return whether \p reg, the name of a register or of a value in one, is that
///   of a raw integer.
bool isRawName(llvh::StringRef reg) {
  return reg.startswith("b") || reg.startswith("locals.b");
}

/// The same in the code for the whole loop, where all passes have run. In
/// builds with asserts, the code generator also checks the class of each
/// register that it prints.
TEST(SHBits32Test, MovesInOptimizedLoop) {
  for (bool withTry : {false, true}) {
    SHModule m;
    addLoop(m, withTry);
    std::string code = m.generate(/* optimize */ true);
    unsigned numRawMoves = 0;
    unsigned numUnionMoves = 0;
    for (llvh::StringRef statement : statements(code)) {
      auto [result, value] = statement.split(" = ");
      if (value.empty())
        continue;
      // A raw integer ends with "u". Another literal is the state of the try.
      if (llvh::isDigit(value[0])) {
        EXPECT_EQ(isRawName(result), value.endswith("u;")) << statement.str();
        continue;
      }
      // Only moves have nothing but the name of a register there.
      if (!value.consume_back(";") ||
          value.find_first_of("( ") != llvh::StringRef::npos)
        continue;
      EXPECT_EQ(isRawName(result), isRawName(value)) << statement.str() << "\n"
                                                     << code;
      if (isRawName(value))
        EXPECT_EQ(value.startswith("locals."), withTry) << statement.str();
      ++(isRawName(result) ? numRawMoves : numUnionMoves);
    }
    EXPECT_GT(numRawMoves, 0u);
    EXPECT_GT(numUnionMoves, 0u);
  }
}

} // namespace

/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "DirectFuncEmitter.h"

#include "llvh/ADT/ScopeExit.h"
#include "llvh/Support/SaveAndRestore.h"

#include "hermes/Support/BigIntSupport.h"
#include "hermes/Support/Conversions.h"
#include "hermes/Support/UTF8.h"

#include "llvh/ADT/StringMap.h"
#include "llvh/ADT/StringSwitch.h"
#include "llvh/Support/raw_ostream.h"

#include <cmath>

namespace hermes {
namespace hbc {

namespace {

/// \return true if \p val is an integer representable as uint8_t (for
/// GetByIndex).
bool isUInt8Index(double val, uint8_t &outIdx) {
  if (val >= 0.0 && val <= 255.0) {
    uint8_t idx = static_cast<uint8_t>(val);
    if (static_cast<double>(idx) == val) {
      outIdx = idx;
      return true;
    }
  }
  return false;
}

/// Map a compound assignment operator string (`+=`, etc.) to its underlying
/// binary operator string (`+`, etc.).
llvh::StringRef compoundAssignToBinaryOp(llvh::StringRef op) {
  assert(op.size() >= 2 && op.back() == '=' && "invalid compound assignment");
  return op.drop_back(1);
}

/// \return true if \p list contains any SpreadElementNode.
bool hasSpreadElement(ESTree::NodeList &list) {
  for (ESTree::Node &n : list) {
    if (llvh::isa<ESTree::SpreadElementNode>(&n))
      return true;
  }
  return false;
}

/// Map a JS typeof result string to its TypeOfIsTypes bitmask.
TypeOfIsTypes typeOfStringToTypes(llvh::StringRef str) {
  return llvh::StringSwitch<TypeOfIsTypes>(str)
      .Case("undefined", TypeOfIsTypes{}.withUndefined(true))
      .Case("object", TypeOfIsTypes{}.withNull(true).withObject(true))
      .Case("string", TypeOfIsTypes{}.withString(true))
      .Case("symbol", TypeOfIsTypes{}.withSymbol(true))
      .Case("boolean", TypeOfIsTypes{}.withBoolean(true))
      .Case("number", TypeOfIsTypes{}.withNumber(true))
      .Case("bigint", TypeOfIsTypes{}.withBigint(true))
      .Case("function", TypeOfIsTypes{}.withFunction(true))
      .Default(TypeOfIsTypes{});
}

/// Check if \p bin is `typeof x === "str"` (or `==`, `!=`, `!==`, in either
/// operand order).
/// If it is, set \p outTypeof to the `typeof` expression and \p outTypes to the
/// types that make the comparison true.
bool matchTypeOfCompare(
    ESTree::BinaryExpressionNode *bin,
    const Keywords &kw,
    ESTree::UnaryExpressionNode *&outTypeof,
    TypeOfIsTypes &outTypes) {
  llvh::StringRef op = bin->_operator->str();
  bool isNegated = false;
  if (op == "===" || op == "==") {
    isNegated = false;
  } else if (op == "!==" || op == "!=") {
    isNegated = true;
  } else {
    return false;
  }

  ESTree::UnaryExpressionNode *typeofNode = nullptr;
  ESTree::StringLiteralNode *strNode = nullptr;

  if (auto *u = llvh::dyn_cast<ESTree::UnaryExpressionNode>(bin->_left)) {
    if (u->_operator == kw.identTypeof) {
      if (auto *s = llvh::dyn_cast<ESTree::StringLiteralNode>(bin->_right)) {
        typeofNode = u;
        strNode = s;
      }
    }
  }
  if (!typeofNode) {
    if (auto *u = llvh::dyn_cast<ESTree::UnaryExpressionNode>(bin->_right)) {
      if (u->_operator == kw.identTypeof) {
        if (auto *s = llvh::dyn_cast<ESTree::StringLiteralNode>(bin->_left)) {
          typeofNode = u;
          strNode = s;
        }
      }
    }
  }
  if (!typeofNode || !strNode)
    return false;

  outTypeof = typeofNode;
  outTypes = typeOfStringToTypes(strNode->_value->str());
  if (isNegated) {
    outTypes = outTypes.invert();
  }
  return true;
}

/// \return true if \p propName encodes as a numeric array-index key in an
/// object literal key buffer (matching LowerAllocObjectLiteral).
DirectLiteralElem makeObjectKeyElem(
    llvh::StringRef keyStr,
    DirectModuleContext &modCtx,
    bool &outIsNumeric,
    uint32_t &outNumIdx) {
  if (auto arrIdx = toArrayIndex(keyStr)) {
    outIsNumeric = true;
    outNumIdx = *arrIdx;
    if (*arrIdx <= static_cast<uint32_t>(std::numeric_limits<int32_t>::max())) {
      return DirectLiteralElem::makeInteger(static_cast<int32_t>(*arrIdx));
    }
    return DirectLiteralElem::makeNumber(static_cast<double>(*arrIdx));
  }
  outIsNumeric = false;
  outNumIdx = 0;
  return DirectLiteralElem::makeString(modCtx.getOrAddIdentifierID(keyStr));
}

} // namespace

void LocalMutationSet::addReg(uint32_t reg) {
  if (size_ == kAll)
    return;
  for (uint8_t i = 0; i < size_; ++i) {
    if (regs_[i] == reg)
      return;
  }
  if (size_ == kMaxRegs) {
    size_ = kAll;
    return;
  }
  regs_[size_++] = reg;
}

void LocalMutationSet::unionWith(const LocalMutationSet &other) {
  if (size_ == kAll || other.size_ == 0)
    return;
  if (other.size_ == kAll) {
    size_ = kAll;
    return;
  }
  for (uint8_t i = 0; i < other.size_; ++i)
    addReg(other.regs_[i]);
}

LocalMutationSet DirectFuncEmitter::collectLocalMutations(
    const ESTree::Node *node) {
  LocalMutationSet out{};
  if (!node)
    return out;
  static constexpr DirectNodeKindMask kTrivialPureMask{
      ESTree::NodeKind::Empty,
      ESTree::NodeKind::Identifier,
      ESTree::NodeKind::NullLiteral,
      ESTree::NodeKind::BooleanLiteral,
      ESTree::NodeKind::NumericLiteral,
      ESTree::NodeKind::StringLiteral,
      ESTree::NodeKind::RegExpLiteral,
      ESTree::NodeKind::BigIntLiteral,
      ESTree::NodeKind::ThisExpression,
      ESTree::NodeKind::Super,
      ESTree::NodeKind::MetaProperty,
      ESTree::NodeKind::FunctionExpression,
      ESTree::NodeKind::ArrowFunctionExpression,
  };
  if (kTrivialPureMask.test(node->getKind()))
    return out;

  static constexpr DirectNodeKindMask kMutationInterestMask{
      ESTree::NodeKind::AssignmentExpression,
      ESTree::NodeKind::UpdateExpression,
      ESTree::NodeKind::CallExpression,
  };
  bool stop = false;
  auto mayAssignAny = [&]() {
    out.setAll();
    stop = true;
  };
  // Record the register of an assignment target naming a register local.
  // Member targets assign no local; their subexpressions are walked anyway.
  auto addTarget = [&](ESTree::Node *target) {
    if (llvh::isa<ESTree::PatternNode>(target)) {
      mayAssignAny();
      return;
    }
    auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(target);
    if (!id)
      return;
    const sema::Decl *decl = resolveIdentDecl(id);
    if (!decl) {
      mayAssignAny();
      return;
    }
    auto it = declStorage_.find(decl);
    if (it != declStorage_.end() &&
        it->second.kind == DeclStorage::Kind::LocalReg) {
      out.addReg(it->second.index);
    }
  };
  walkDirectExecutableAST(
      const_cast<ESTree::Node *>(node),
      kMutationInterestMask,
      [&](ESTree::Node *n) -> bool {
        if (stop)
          return false;
        if (auto *ae = llvh::dyn_cast<ESTree::AssignmentExpressionNode>(n)) {
          addTarget(ae->_left);
          return !stop;
        }
        if (auto *ue = llvh::dyn_cast<ESTree::UpdateExpressionNode>(n)) {
          addTarget(ue->_argument);
          return !stop;
        }
        if (auto *call = llvh::dyn_cast<ESTree::CallExpressionNode>(n)) {
          if (auto *id =
                  llvh::dyn_cast<ESTree::IdentifierNode>(call->_callee)) {
            if (id->_name == kw_.identEval) {
              mayAssignAny();
              return false;
            }
          }
        }
        return true;
      },
      /* onLeave */ {},
      /* onDepthExceeded */ [&](ESTree::Node *) { mayAssignAny(); },
      &stop);
  return out;
}

void DirectFuncEmitter::collectSuffixMutations(
    llvh::ArrayRef<ESTree::Node *> nodes,
    llvh::SmallVectorImpl<LocalMutationSet> &out) {
  out.resize(nodes.size() + 1);
  for (size_t i = nodes.size(); i > 0; --i) {
    if (out[i].isAll()) {
      out[i - 1].setAll();
      continue;
    }
    out[i - 1] = out[i];
    out[i - 1].unionWith(collectLocalMutations(nodes[i - 1]));
  }
}

bool DirectFuncEmitter::laterMayClobber(
    const ExprVal &val,
    const ESTree::Node *later) {
  return val.isMutableLocal() && collectLocalMutations(later).mayClobber(val);
}

void DirectFuncEmitter::genExprVoid(ESTree::Node *node) {
  if (!node)
    return;
  if (auto *ue = llvh::dyn_cast<ESTree::UpdateExpressionNode>(node)) {
    ScopedLocChange slc(curLoc_, ue->getDebugLoc());
    ExprVal v = genUpdateExpr(ue, kNoReg, /* resultUnused */ true);
    releaseVal(v);
    return;
  }
  if (auto *seq = llvh::dyn_cast<ESTree::SequenceExpressionNode>(node)) {
    for (ESTree::Node &elem : seq->_expressions) {
      genExprVoid(&elem);
    }
    return;
  }
  ExprVal v = genExpr(node, kNoReg);
  releaseVal(v);
}

void DirectFuncEmitter::genCondBranch(
    ESTree::Node *expr,
    DirectLabel &onTrue,
    DirectLabel &onFalse,
    bool fallthroughTrue) {
  ScopedLocChange slc(curLoc_, expr->getDebugLoc());

  // 1. Constant-folded condition.
  ExprVal cv;
  if (tryEvalConstExpr(expr, cv)) {
    if (isConstTruthy(cv)) {
      if (!fallthroughTrue)
        emitJmpTo(onTrue);
    } else {
      if (fallthroughTrue)
        emitJmpTo(onFalse);
    }
    return;
  }

  // 2. Logical NOT `!e`.
  if (auto *u = llvh::dyn_cast<ESTree::UnaryExpressionNode>(expr)) {
    if (u->_operator == kw_.identBang) {
      genCondBranch(u->_argument, onFalse, onTrue, !fallthroughTrue);
      return;
    }
  }

  // 3. Short-circuit `&&` and `||`.
  if (auto *log = llvh::dyn_cast<ESTree::LogicalExpressionNode>(expr)) {
    if (log->_operator == kw_.identLogicalAnd) {
      DirectLabel rhsLabel;
      genCondBranch(log->_left, rhsLabel, onFalse, /* fallthroughTrue */ true);
      TdzStateMap preRhsTdz = curTdzState_;
      bindLabel(rhsLabel);
      genCondBranch(log->_right, onTrue, onFalse, fallthroughTrue);
      if (!fallthroughTrue) {
        joinTdzState(curTdzState_, preRhsTdz);
      }
      return;
    }
    if (log->_operator == kw_.identLogicalOr) {
      DirectLabel rhsLabel;
      genCondBranch(log->_left, onTrue, rhsLabel, /* fallthroughTrue */ false);
      TdzStateMap preRhsTdz = curTdzState_;
      bindLabel(rhsLabel);
      genCondBranch(log->_right, onTrue, onFalse, fallthroughTrue);
      if (fallthroughTrue) {
        joinTdzState(curTdzState_, preRhsTdz);
      }
      return;
    }
  }

  // 4. Fused comparisons and `typeof x === "string"`.
  if (auto *bin = llvh::dyn_cast<ESTree::BinaryExpressionNode>(expr)) {
    ESTree::UnaryExpressionNode *typeofExpr = nullptr;
    TypeOfIsTypes typeofTypes{};
    if (matchTypeOfCompare(bin, kw_, typeofExpr, typeofTypes)) {
      ExprVal argVal;
      if (auto *id =
              llvh::dyn_cast<ESTree::IdentifierNode>(typeofExpr->_argument)) {
        // Unlike genExpr(), this does not set the location.
        ScopedLocChange typeofSlc(curLoc_, typeofExpr->getDebugLoc());
        argVal = genIdentifierExpr(id, /* inhibitThrow */ true, kNoReg);
      } else {
        argVal = genExpr(typeofExpr->_argument);
      }
      bool argIsTemp = false;
      uint32_t argReg = materializeToReg(argVal, argIsTemp);
      if (fallthroughTrue) {
        emitJmpTypeOfIsTo(onFalse, argReg, typeofTypes.invert().getRaw());
      } else {
        emitJmpTypeOfIsTo(onTrue, argReg, typeofTypes.getRaw());
      }
      if (argIsTemp)
        freeTemp(argReg);
      return;
    }

    llvh::StringRef op = bin->_operator->str();
    Operator shortOp = UnreachableOp;
    Operator longOp = UnreachableOp;
    // NaN-safe negation when fallthroughTrue (jump to onFalse on false).
    if (op == "<") {
      shortOp = fallthroughTrue ? JNotLessOp : JLessOp;
      longOp = fallthroughTrue ? JNotLessLongOp : JLessLongOp;
    } else if (op == "<=") {
      shortOp = fallthroughTrue ? JNotLessEqualOp : JLessEqualOp;
      longOp = fallthroughTrue ? JNotLessEqualLongOp : JLessEqualLongOp;
    } else if (op == ">") {
      shortOp = fallthroughTrue ? JNotGreaterOp : JGreaterOp;
      longOp = fallthroughTrue ? JNotGreaterLongOp : JGreaterLongOp;
    } else if (op == ">=") {
      shortOp = fallthroughTrue ? JNotGreaterEqualOp : JGreaterEqualOp;
      longOp = fallthroughTrue ? JNotGreaterEqualLongOp : JGreaterEqualLongOp;
    } else if (op == "==") {
      shortOp = fallthroughTrue ? JNotEqualOp : JEqualOp;
      longOp = fallthroughTrue ? JNotEqualLongOp : JEqualLongOp;
    } else if (op == "!=") {
      shortOp = fallthroughTrue ? JEqualOp : JNotEqualOp;
      longOp = fallthroughTrue ? JEqualLongOp : JNotEqualLongOp;
    } else if (op == "===") {
      shortOp = fallthroughTrue ? JStrictNotEqualOp : JStrictEqualOp;
      longOp = fallthroughTrue ? JStrictNotEqualLongOp : JStrictEqualLongOp;
    } else if (op == "!==") {
      shortOp = fallthroughTrue ? JStrictEqualOp : JStrictNotEqualOp;
      longOp = fallthroughTrue ? JStrictEqualLongOp : JStrictNotEqualLongOp;
    }

    if (shortOp != UnreachableOp) {
      ExprVal lhsVal = genExpr(bin->_left);
      if (laterMayClobber(lhsVal, bin->_right)) {
        lhsVal = copyToTemp(lhsVal);
      }
      bool lhsIsTemp = false;
      uint32_t lhsReg = materializeToReg(lhsVal, lhsIsTemp);

      ExprVal rhsVal = genExpr(bin->_right);
      bool rhsIsTemp = false;
      uint32_t rhsReg = materializeToReg(rhsVal, rhsIsTemp);

      emitCondJmp2(
          shortOp, longOp, fallthroughTrue ? onFalse : onTrue, lhsReg, rhsReg);

      if (rhsIsTemp)
        freeTemp(rhsReg);
      if (lhsIsTemp)
        freeTemp(lhsReg);
      return;
    }
  }

  // 5. General truthiness branch.
  ExprVal val = genExpr(expr);
  bool isTemp = false;
  uint32_t reg = materializeToReg(val, isTemp);
  if (fallthroughTrue) {
    emitCondJmp1(JmpFalseOp, JmpFalseLongOp, onFalse, reg);
  } else {
    emitCondJmp1(JmpTrueOp, JmpTrueLongOp, onTrue, reg);
  }
  if (isTemp)
    freeTemp(reg);
}

ExprVal DirectFuncEmitter::genExpr(
    ESTree::Node *node,
    uint32_t dstReg,
    Identifier nameHint) {
  assert(node && "expression node must not be null");
  ScopedLocChange slc(curLoc_, node->getDebugLoc());

  switch (node->getKind()) {
    case ESTree::NodeKind::NullLiteral: {
      ExprVal v = ExprVal::makeNull();
      if (dstReg != kNoReg) {
        emitMaterializeInto(v, dstReg);
        return ExprVal::makeReg(dstReg, /* isTemp */ false);
      }
      return v;
    }
    case ESTree::NodeKind::BooleanLiteral: {
      auto *lit = llvh::cast<ESTree::BooleanLiteralNode>(node);
      ExprVal v = ExprVal::makeBool(lit->_value);
      if (dstReg != kNoReg) {
        emitMaterializeInto(v, dstReg);
        return ExprVal::makeReg(dstReg, /* isTemp */ false);
      }
      return v;
    }
    case ESTree::NodeKind::NumericLiteral: {
      auto *lit = llvh::cast<ESTree::NumericLiteralNode>(node);
      ExprVal v = ExprVal::makeNumber(lit->_value);
      if (dstReg != kNoReg) {
        emitMaterializeInto(v, dstReg);
        return ExprVal::makeReg(dstReg, /* isTemp */ false);
      }
      return v;
    }
    case ESTree::NodeKind::StringLiteral: {
      auto *lit = llvh::cast<ESTree::StringLiteralNode>(node);
      ExprVal v = ExprVal::makeString(lit->_value);
      if (dstReg != kNoReg) {
        emitMaterializeInto(v, dstReg);
        return ExprVal::makeReg(dstReg, /* isTemp */ false);
      }
      return v;
    }
    case ESTree::NodeKind::RegExpLiteral:
      return genRegExpLiteral(
          llvh::cast<ESTree::RegExpLiteralNode>(node), dstReg);
    case ESTree::NodeKind::BigIntLiteral:
      return genBigIntLiteral(
          llvh::cast<ESTree::BigIntLiteralNode>(node), dstReg);
    case ESTree::NodeKind::TemplateLiteral:
      return genTemplateLiteral(
          llvh::cast<ESTree::TemplateLiteralNode>(node), dstReg);
    case ESTree::NodeKind::TaggedTemplateExpression:
      return genTaggedTemplateExpr(
          llvh::cast<ESTree::TaggedTemplateExpressionNode>(node), dstReg);
    case ESTree::NodeKind::Identifier:
      return genIdentifierExpr(
          llvh::cast<ESTree::IdentifierNode>(node),
          /* inhibitThrow */ false,
          dstReg);
    case ESTree::NodeKind::ThisExpression:
      return genThisExpr(dstReg);
    case ESTree::NodeKind::MetaProperty:
      return genMetaProperty(
          llvh::cast<ESTree::MetaPropertyNode>(node), dstReg);
    case ESTree::NodeKind::UnaryExpression:
      return genUnaryExpr(
          llvh::cast<ESTree::UnaryExpressionNode>(node), dstReg);
    case ESTree::NodeKind::BinaryExpression:
      return genBinaryExpr(
          llvh::cast<ESTree::BinaryExpressionNode>(node), dstReg);
    case ESTree::NodeKind::LogicalExpression:
      return genLogicalExpr(
          llvh::cast<ESTree::LogicalExpressionNode>(node), dstReg);
    case ESTree::NodeKind::ConditionalExpression:
      return genConditionalExpr(
          llvh::cast<ESTree::ConditionalExpressionNode>(node), dstReg);
    case ESTree::NodeKind::SequenceExpression:
      return genSequenceExpr(
          llvh::cast<ESTree::SequenceExpressionNode>(node), dstReg);
    case ESTree::NodeKind::MemberExpression:
      return genMemberExpr(
          llvh::cast<ESTree::MemberExpressionNode>(node), dstReg);
    case ESTree::NodeKind::OptionalMemberExpression:
      return genOptionalMemberExpr(
          llvh::cast<ESTree::OptionalMemberExpressionNode>(node),
          /* shortCircuit */ nullptr,
          /* isDelete */ false,
          /* outBaseReg */ nullptr,
          /* outBaseIsTemp */ nullptr,
          dstReg);
    case ESTree::NodeKind::OptionalCallExpression:
      return genOptionalCallExpr(
          llvh::cast<ESTree::OptionalCallExpressionNode>(node),
          /* shortCircuit */ nullptr,
          dstReg);
    case ESTree::NodeKind::AssignmentExpression:
      return genAssignmentExpr(
          llvh::cast<ESTree::AssignmentExpressionNode>(node), dstReg);
    case ESTree::NodeKind::UpdateExpression:
      return genUpdateExpr(
          llvh::cast<ESTree::UpdateExpressionNode>(node), dstReg);
    case ESTree::NodeKind::CallExpression:
      return genCallExpr(llvh::cast<ESTree::CallExpressionNode>(node), dstReg);
    case ESTree::NodeKind::NewExpression:
      return genNewExpr(llvh::cast<ESTree::NewExpressionNode>(node), dstReg);
    case ESTree::NodeKind::ArrayExpression:
      return genArrayExpr(
          llvh::cast<ESTree::ArrayExpressionNode>(node), dstReg);
    case ESTree::NodeKind::ObjectExpression:
      return genObjectExpr(
          llvh::cast<ESTree::ObjectExpressionNode>(node), dstReg);
    case ESTree::NodeKind::FunctionExpression:
      return genFunctionExpr(
          llvh::cast<ESTree::FunctionExpressionNode>(node), dstReg, nameHint);
    case ESTree::NodeKind::ArrowFunctionExpression:
      return genArrowFunctionExpr(
          llvh::cast<ESTree::ArrowFunctionExpressionNode>(node),
          dstReg,
          nameHint);
    case ESTree::NodeKind::ClassExpression:
      return genClassExpression(
          llvh::cast<ESTree::ClassExpressionNode>(node), dstReg, nameHint);
    case ESTree::NodeKind::YieldExpression:
      return genYieldExpr(
          llvh::cast<ESTree::YieldExpressionNode>(node), dstReg);
    case ESTree::NodeKind::AwaitExpression:
      return genAwaitExpr(
          llvh::cast<ESTree::AwaitExpressionNode>(node), dstReg);
    default:
      stageError(node->getSourceRange(), "Invalid expression encountered");
      return ExprVal::makeUndefined();
  }
}

ExprVal DirectFuncEmitter::genIdentifierExpr(
    ESTree::IdentifierNode *id,
    bool inhibitThrow,
    uint32_t dstReg) {
  const sema::Decl *decl = semCtx_.getExpressionDecl(id);
  assert(decl && "IdentifierNode must have resolved expression Decl");
  if (LLVM_UNLIKELY(id->isBehindWith())) {
    uint32_t withReg = emitWithResolve(id);
    ExprVal res = emitWithLoad(withReg, id->_name, decl, inhibitThrow, dstReg);
    freeTemp(withReg);
    return res;
  }
  return emitDeclLoad(decl, inhibitThrow, dstReg);
}

uint32_t DirectFuncEmitter::emitWithResolve(ESTree::IdentifierNode *id) {
  assert(id->isBehindWith() && "no with statement around the identifier");
  uint32_t declDepth = resolveIdentDecl(id)->scope->depth;

  uint32_t resReg = allocTemp();
  llvh::SmallVector<ExprVal, 4> args;
  args.push_back(ExprVal::makeString(id->_name));
  for (sema::LexicalScope *with = curLexScope_->innermostWith;
       with && with->depth > declDepth;
       with = with->getOuterWith()) {
    args.push_back(emitDeclLoad(
        with->getWithObjectDecl(), /* inhibitThrow */ false, kNoReg));
  }
  assert(args.size() > 1 && "no with statement around the identifier");
  emitBuiltinCallVals(resReg, BuiltinMethod::HermesBuiltin_withResolve, args);
  for (size_t i = args.size(); i > 0; --i)
    releaseVal(args[i - 1]);
  return resReg;
}

ExprVal DirectFuncEmitter::emitWithLoad(
    uint32_t withReg,
    UniqueString *name,
    const sema::Decl *decl,
    bool inhibitThrow,
    uint32_t dstReg) {
  const bool useTempRes = dstReg == kNoReg || isUserLocalReg(dstReg);
  uint32_t resReg = useTempRes ? allocTemp() : dstReg;

  DirectLabel directLabel;
  DirectLabel doneLabel;
  emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, directLabel, withReg);
  emitBuiltinCallVals(
      resReg,
      BuiltinMethod::HermesBuiltin_withGet,
      {ExprVal::makeReg(withReg, /* isTemp */ false),
       ExprVal::makeString(name),
       ExprVal::makeBool(strictMode_)});
  emitJmpTo(doneLabel);

  bindLabel(directLabel);
  TdzStateMap preTdz = curTdzState_;
  {
    llvh::SaveAndRestore<bool> fallback(inWithFallback_, true);
    ExprVal val = emitDeclLoad(decl, inhibitThrow, resReg);
    if (val.kind != ExprVal::Kind::Reg || val.reg != resReg) {
      emitMaterializeInto(val, resReg);
      releaseVal(val);
    }
  }
  joinTdzState(curTdzState_, preTdz);
  bindLabel(doneLabel);

  if (useTempRes && dstReg != kNoReg) {
    emitMov(dstReg, resReg);
    freeTemp(resReg);
    return ExprVal::makeReg(dstReg, /* isTemp */ false);
  }
  return ExprVal::makeReg(resReg, useTempRes);
}

void DirectFuncEmitter::emitWithStore(
    uint32_t withReg,
    UniqueString *name,
    const sema::Decl *decl,
    uint32_t valReg,
    bool isDeclInit) {
  DirectLabel directLabel;
  DirectLabel doneLabel;
  emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, directLabel, withReg);
  uint32_t unusedReg = allocTemp();
  emitBuiltinCallVals(
      unusedReg,
      BuiltinMethod::HermesBuiltin_withPut,
      {ExprVal::makeReg(withReg, /* isTemp */ false),
       ExprVal::makeString(name),
       ExprVal::makeReg(valReg, /* isTemp */ false),
       ExprVal::makeBool(strictMode_)});
  freeTemp(unusedReg);
  emitJmpTo(doneLabel);

  bindLabel(directLabel);
  TdzStateMap preTdz = curTdzState_;
  {
    llvh::SaveAndRestore<bool> fallback(inWithFallback_, true);
    emitDeclStore(decl, valReg, isDeclInit);
  }
  joinTdzState(curTdzState_, preTdz);
  bindLabel(doneLabel);
}

bool DirectFuncEmitter::tryGenWithCallee(
    ESTree::Node *callee,
    ExprVal &outCallee,
    uint32_t &outThisReg) {
  auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(callee);
  if (LLVM_LIKELY(!id || !id->isBehindWith()))
    return false;
  ScopedLocChange slc(curLoc_, id->getDebugLoc());
  outThisReg = emitWithResolve(id);
  outCallee = emitWithLoad(
      outThisReg,
      id->_name,
      resolveIdentDecl(id),
      /* inhibitThrow */ false,
      kNoReg);
  return true;
}

/// \return true if the evaluation of the assignment target \p target, which is
/// not a pattern, has side effects, so it must be done before the value to
/// store is computed.
static bool targetHasSideEffects(const ESTree::Node *target) {
  if (auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(target))
    return id->isBehindWith();
  return llvh::isa<ESTree::MemberExpressionNode>(target);
}

ExprVal DirectFuncEmitter::genThisExpr(uint32_t dstReg) {
  // Derived class constructors, arrows inside them, and arrow-shaped debugger
  // evals inside them MUST guard `this` with ThrowIfEmpty (preserving C1
  // user-local `dstReg` safety by loading into a fresh temp first).
  if (const sema::FunctionInfo *nearest = semCtx_.nearestNonArrow(semInfo_);
      nearest &&
      nearest->constructorKind ==
          sema::FunctionInfo::ConstructorKind::Derived) {
    assert(
        curCapturedState_.thisSlot.isValid() &&
        "derived constructor / inner arrow must have thisSlot");
    bool envIsTemp = false;
    uint32_t envReg =
        loadEnvRegForDepth(curCapturedState_.thisSlot.envDepth, envIsTemp);
    uint32_t tmp = allocTemp();
    emitLoadFromEnv(tmp, envReg, curCapturedState_.thisSlot.slot);
    if (envIsTemp)
      freeTemp(envReg);
    bool dstIsTemp = false;
    uint32_t dst = chooseDst(dstReg, dstIsTemp);
    emitThrowIfEmpty(dst, tmp);
    freeTemp(tmp);
    return dstIsTemp ? ExprVal::makeThis(dst, /* isTemp */ true)
                     : ExprVal::makeReg(dst, /* isTemp */ false);
  }

  // Base class constructors, arrow functions, generator/async inner functions,
  // and arrow-shaped debugger evals load `this` directly from `thisSlot` (no
  // ThrowIfEmpty required).
  if (isArrowLike_ || isGeneratorInner() ||
      semInfo_->constructorKind == sema::FunctionInfo::ConstructorKind::Base) {
    assert(
        curCapturedState_.thisSlot.isValid() &&
        "arrow function, generator inner, or base constructor must have "
        "thisSlot");
    bool envIsTemp = false;
    uint32_t envReg =
        loadEnvRegForDepth(curCapturedState_.thisSlot.envDepth, envIsTemp);
    bool dstIsTemp = false;
    uint32_t dst = chooseDst(dstReg, dstIsTemp);
    emitLoadFromEnv(dst, envReg, curCapturedState_.thisSlot.slot);
    if (envIsTemp)
      freeTemp(envReg);
    return dstIsTemp ? ExprVal::makeThis(dst, /* isTemp */ true)
                     : ExprVal::makeReg(dst, /* isTemp */ false);
  }

  assert(thisReg_ != kInvalidReg && "thisReg_ must be allocated");
  if (dstReg != kNoReg && dstReg != thisReg_) {
    emitMov(dstReg, thisReg_);
    return ExprVal::makeReg(dstReg, /* isTemp */ false);
  }
  return ExprVal::makeThis(thisReg_, /* isTemp */ false);
}

void DirectFuncEmitter::emitLoadNewTarget(uint32_t dst) {
  if (!isArrowLike_ && !isGeneratorInner()) {
    emitGetNewTarget(dst);
  } else if (curCapturedState_.newTargetSlot.isValid()) {
    bool envIsTemp = false;
    uint32_t envReg =
        loadEnvRegForDepth(curCapturedState_.newTargetSlot.envDepth, envIsTemp);
    emitLoadFromEnv(dst, envReg, curCapturedState_.newTargetSlot.slot);
    if (envIsTemp)
      freeTemp(envReg);
  } else {
    emitLoadConstUndefined(dst);
  }
}

uint32_t DirectFuncEmitter::emitLoadSuperObject() {
  assert(
      curCapturedState_.homeObjectSlot.isValid() &&
      "super property access requires valid homeObjectSlot");
  bool envIsTemp = false;
  uint32_t envReg =
      loadEnvRegForDepth(curCapturedState_.homeObjectSlot.envDepth, envIsTemp);
  uint32_t homeObj = allocTemp();
  emitLoadFromEnv(homeObj, envReg, curCapturedState_.homeObjectSlot.slot);
  if (envIsTemp)
    freeTemp(envReg);
  emitLoadParentNoTraps(homeObj, homeObj);
  return homeObj;
}

void DirectFuncEmitter::emitSuperMemberCalleeAndThis(
    ESTree::MemberExpressionNode *mem,
    uint32_t &outCalleeReg,
    bool &outCalleeIsTemp,
    uint32_t &outThisReg,
    bool &outThisIsTemp) {
  // ECMA-262 §13.3.7.1 (ES2024): GetThisBinding() precedes key evaluation, and
  // key is evaluated before LoadParentNoTraps (matching ES2024, Node, and
  // Hermes IR). ToPropertyKey is deferred to GetByValWithReceiver (matching
  // Hermes IR, while Node does it before it reads the prototype).
  ExprVal thisVal = genThisExpr(kNoReg);
  outThisReg = materializeToReg(thisVal, outThisIsTemp);

  if (!mem->_computed) {
    uint32_t superObj = emitLoadSuperObject();
    outCalleeReg = allocTemp();
    outCalleeIsTemp = true;
    auto *propId = llvh::cast<ESTree::IdentifierNode>(mem->_property);
    emitGetByIdWithReceiverLong(
        outCalleeReg,
        superObj,
        outThisReg,
        modCtx_.getOrAddIdentifierID(propId->_name));
    freeTemp(superObj);
  } else {
    ExprVal propVal = genExpr(mem->_property);
    bool keyIsTemp = false;
    uint32_t keyReg = materializeToReg(propVal, keyIsTemp);
    uint32_t superObj = emitLoadSuperObject();
    outCalleeReg = allocTemp();
    outCalleeIsTemp = true;
    emitGetByValWithReceiver(outCalleeReg, superObj, keyReg, outThisReg);
    freeTemp(superObj);
    if (keyIsTemp)
      freeTemp(keyReg);
  }
}

uint32_t DirectFuncEmitter::emitLoadPrivateFieldSym(const sema::Decl *decl) {
  assert(
      decl && decl->kind == sema::Decl::Kind::PrivateField &&
      "emitLoadPrivateFieldSym requires PrivateField Decl");
  uint32_t symReg = allocTemp();
  auto it = declStorage_.find(decl);
  if (it != declStorage_.end()) {
    const DeclStorage &st = it->second;
    assert(
        st.kind == DeclStorage::Kind::EnvSlot &&
        "PrivateField must live in a class Environment slot");
    bool envIsTemp = false;
    uint32_t envReg = loadEnvRegForScope(st.scopeID, st.envDepth, envIsTemp);
    emitLoadFromEnv(symReg, envReg, st.index);
    if (envIsTemp)
      freeTemp(envReg);
    return symReg;
  }
  EnvSlotRef ref = lookupOuterDecl(decl);
  bool envIsTemp = false;
  uint32_t envReg = loadEnvRegForDepth(ref.envDepth, envIsTemp);
  emitLoadFromEnv(symReg, envReg, ref.slot);
  if (envIsTemp)
    freeTemp(envReg);
  return symReg;
}

uint32_t DirectFuncEmitter::emitLoadPrivateNameOrBrand(const sema::Decl *decl) {
  assert(
      decl && sema::Decl::isKindPrivateName(decl->kind) &&
      "emitLoadPrivateNameOrBrand requires private Decl");
  if (decl->kind == sema::Decl::Kind::PrivateField) {
    return emitLoadPrivateFieldSym(decl);
  }
  DirectPrivateSlotInfo info = lookupPrivateSlotInfo(decl);
  bool envIsTemp = false;
  uint32_t envReg = loadEnvRegForDepth(info.brandSlot.envDepth, envIsTemp);
  uint32_t brandReg = allocTemp();
  emitLoadFromEnv(brandReg, envReg, info.brandSlot.slot);
  if (envIsTemp)
    freeTemp(envReg);
  return brandReg;
}

void DirectFuncEmitter::emitPrivateBrandCheck(
    uint32_t objReg,
    EnvSlotRef brandSlot) {
  bool envIsTemp = false;
  uint32_t envReg = loadEnvRegForDepth(brandSlot.envDepth, envIsTemp);
  uint32_t brandReg = allocTemp();
  emitLoadFromEnv(brandReg, envReg, brandSlot.slot);
  if (envIsTemp)
    freeTemp(envReg);
  uint32_t hasBrandReg = allocTemp();
  emitPrivateIsIn(hasBrandReg, brandReg, objReg);
  freeTemp(brandReg);
  DirectLabel okLabel;
  emitCondJmp1(JmpTrueOp, JmpTrueLongOp, okLabel, hasBrandReg);
  freeTemp(hasBrandReg);
  emitThrowTypeError("Private element not found");
  bindLabel(okLabel);
}

ExprVal DirectFuncEmitter::emitPrivateLoad(
    uint32_t objReg,
    const sema::Decl *decl,
    uint32_t dstReg) {
  assert(
      decl && sema::Decl::isKindPrivateName(decl->kind) &&
      "emitPrivateLoad requires private Decl");
  switch (decl->kind) {
    case sema::Decl::Kind::PrivateField: {
      uint32_t symReg = emitLoadPrivateFieldSym(decl);
      bool dstIsTemp = false;
      uint32_t dst = chooseDst(dstReg, dstIsTemp);
      emitGetOwnPrivateBySym(dst, objReg, symReg);
      freeTemp(symReg);
      return ExprVal::makeReg(dst, dstIsTemp);
    }
    case sema::Decl::Kind::PrivateMethod: {
      DirectPrivateSlotInfo info = lookupPrivateSlotInfo(decl);
      emitPrivateBrandCheck(objReg, info.brandSlot);
      bool envIsTemp = false;
      uint32_t envReg =
          loadEnvRegForDepth(info.funcOrGetterSlot.envDepth, envIsTemp);
      bool dstIsTemp = false;
      uint32_t dst = chooseDst(dstReg, dstIsTemp);
      emitLoadFromEnv(dst, envReg, info.funcOrGetterSlot.slot);
      if (envIsTemp)
        freeTemp(envReg);
      return ExprVal::makeReg(dst, dstIsTemp);
    }
    case sema::Decl::Kind::PrivateSetter: {
      DirectPrivateSlotInfo info = lookupPrivateSlotInfo(decl);
      emitPrivateBrandCheck(objReg, info.brandSlot);
      emitThrowTypeError("No field, method or getter with this name");
      if (dstReg != kNoReg) {
        return ExprVal::makeReg(dstReg, /* isTemp */ false);
      }
      return ExprVal::makeUndefined();
    }
    case sema::Decl::Kind::PrivateGetter:
    case sema::Decl::Kind::PrivateGetterSetter: {
      DirectPrivateSlotInfo info = lookupPrivateSlotInfo(decl);
      emitPrivateBrandCheck(objReg, info.brandSlot);
      bool envIsTemp = false;
      uint32_t envReg =
          loadEnvRegForDepth(info.funcOrGetterSlot.envDepth, envIsTemp);
      uint32_t getterReg = allocTemp();
      emitLoadFromEnv(getterReg, envReg, info.funcOrGetterSlot.slot);
      if (envIsTemp)
        freeTemp(envReg);
      bool dstIsTemp = false;
      uint32_t dst = chooseDst(dstReg, dstIsTemp);
      emitCallSequenceVals(dst, getterReg, objReg, {});
      freeTemp(getterReg);
      return ExprVal::makeReg(dst, dstIsTemp);
    }
    default:
      llvm_unreachable("unhandled private Decl kind in emitPrivateLoad");
  }
}

void DirectFuncEmitter::emitPrivateStore(
    uint32_t objReg,
    const sema::Decl *decl,
    uint32_t valReg) {
  assert(
      decl && sema::Decl::isKindPrivateName(decl->kind) &&
      "emitPrivateStore requires private Decl");
  switch (decl->kind) {
    case sema::Decl::Kind::PrivateField: {
      uint32_t symReg = emitLoadPrivateFieldSym(decl);
      emitPutOwnPrivateBySym(objReg, valReg, symReg);
      freeTemp(symReg);
      return;
    }
    case sema::Decl::Kind::PrivateMethod: {
      DirectPrivateSlotInfo info = lookupPrivateSlotInfo(decl);
      emitPrivateBrandCheck(objReg, info.brandSlot);
      emitThrowTypeError("Cannot overwrite a private method.");
      return;
    }
    case sema::Decl::Kind::PrivateGetter: {
      DirectPrivateSlotInfo info = lookupPrivateSlotInfo(decl);
      emitPrivateBrandCheck(objReg, info.brandSlot);
      emitThrowTypeError("No field or setter with this name");
      return;
    }
    case sema::Decl::Kind::PrivateSetter:
    case sema::Decl::Kind::PrivateGetterSetter: {
      DirectPrivateSlotInfo info = lookupPrivateSlotInfo(decl);
      emitPrivateBrandCheck(objReg, info.brandSlot);
      // Standalone PrivateSetter stores its closure in funcOrGetterSlot (P2);
      // PrivateGetterSetter stores its setter in setterSlot.
      const EnvSlotRef setterSlot =
          (decl->kind == sema::Decl::Kind::PrivateSetter)
          ? info.funcOrGetterSlot
          : info.setterSlot;
      bool envIsTemp = false;
      uint32_t envReg = loadEnvRegForDepth(setterSlot.envDepth, envIsTemp);
      uint32_t setterReg = allocTemp();
      emitLoadFromEnv(setterReg, envReg, setterSlot.slot);
      if (envIsTemp)
        freeTemp(envReg);
      uint32_t callRet = allocTemp();
      ExprVal argVal = ExprVal::makeReg(valReg, /* isTemp */ false);
      emitCallSequenceVals(callRet, setterReg, objReg, argVal);
      freeTemp(callRet);
      freeTemp(setterReg);
      return;
    }
    default:
      llvm_unreachable("unhandled private Decl kind in emitPrivateStore");
  }
}

ExprVal DirectFuncEmitter::genMetaProperty(
    ESTree::MetaPropertyNode *mp,
    uint32_t dstReg) {
  auto *meta = llvh::cast<ESTree::IdentifierNode>(mp->_meta);
  auto *prop = llvh::cast<ESTree::IdentifierNode>(mp->_property);
  assert(
      meta->_name == kw_.identNew && prop->_name == kw_.identTarget &&
      "only new.target MetaProperty is supported");
  (void)meta;
  (void)prop;

  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);
  emitLoadNewTarget(dst);
  return ExprVal::makeReg(dst, dstIsTemp);
}

ExprVal DirectFuncEmitter::genUnaryExpr(
    ESTree::UnaryExpressionNode *u,
    uint32_t dstReg) {
  // Constant folding peephole for pure literal unary expressions.
  ExprVal folded;
  if (tryEvalConstExpr(u, folded)) {
    if (dstReg != kNoReg) {
      emitMaterializeInto(folded, dstReg);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
    return folded;
  }

  UniqueString *oper = u->_operator;

  if (oper == kw_.identDelete) {
    if (auto *mem =
            llvh::dyn_cast<ESTree::MemberExpressionNode>(u->_argument)) {
      if (llvh::isa<ESTree::SuperNode>(mem->_object)) {
        // ECMA-262 §13.3.7.1 & §13.5.1.2: evaluate `this` and the key
        // expression, then throw ReferenceError without calling ToPropertyKey.
        releaseVal(genThisExpr(kNoReg));
        if (mem->_computed) {
          releaseVal(genExpr(mem->_property));
        }
        emitThrowReferenceError("Cannot delete a super property.");
        ExprVal v = ExprVal::makeUndefined();
        if (dstReg != kNoReg) {
          emitMaterializeInto(v, dstReg);
          return ExprVal::makeReg(dstReg, /* isTemp */ false);
        }
        return v;
      }

      ExprVal objVal = genExpr(mem->_object);
      if (mem->_computed && laterMayClobber(objVal, mem->_property)) {
        objVal = copyToTemp(objVal);
      }
      bool objIsTemp = false;
      uint32_t objReg = materializeToReg(objVal, objIsTemp);

      bool propIsTemp = false;
      uint32_t propReg = kInvalidReg;
      if (!mem->_computed) {
        auto *propId = llvh::cast<ESTree::IdentifierNode>(mem->_property);
        propReg = allocTemp();
        propIsTemp = true;
        emitLoadConstStringByID(
            propReg, modCtx_.getOrAddStringID(propId->_name));
      } else {
        ExprVal propVal = genExpr(mem->_property);
        propReg = materializeToReg(propVal, propIsTemp);
      }

      bool dstIsTemp = false;
      uint32_t dst = chooseDst(dstReg, dstIsTemp);
      emitDelByVal(dst, objReg, propReg, strictMode_ ? 1 : 0);
      if (propIsTemp)
        freeTemp(propReg);
      if (objIsTemp)
        freeTemp(objReg);
      return ExprVal::makeReg(dst, dstIsTemp);
    }

    if (auto *ome = llvh::dyn_cast<ESTree::OptionalMemberExpressionNode>(
            u->_argument)) {
      return genOptionalMemberExpr(
          ome,
          /* shortCircuit */ nullptr,
          /* isDelete */ true,
          /* outBaseReg */ nullptr,
          /* outBaseIsTemp */ nullptr,
          dstReg);
    }

    if (auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(u->_argument)) {
      const sema::Decl *decl = semCtx_.getExpressionDecl(id);
      assert(decl && "delete identifier must have resolved Decl");
      if (LLVM_UNLIKELY(id->isBehindWith())) {
        uint32_t withReg = emitWithResolve(id);
        uint32_t resReg = allocTemp();
        uint32_t propReg = allocTemp();
        emitLoadConstStringByID(propReg, modCtx_.getOrAddStringID(id->_name));
        DirectLabel directLabel;
        DirectLabel doneLabel;
        emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, directLabel, withReg);
        emitDelByVal(resReg, withReg, propReg, /* strict */ 0);
        emitJmpTo(doneLabel);
        bindLabel(directLabel);
        if (sema::Decl::isKindGlobal(decl->kind)) {
          bool globIsTemp = false;
          uint32_t globReg = getGlobalObjectReg(globIsTemp);
          emitDelByVal(resReg, globReg, propReg, /* strict */ 0);
          if (globIsTemp)
            freeTemp(globReg);
        } else {
          emitMaterializeInto(ExprVal::makeBool(false), resReg);
        }
        bindLabel(doneLabel);
        freeTemp(propReg);
        if (dstReg != kNoReg) {
          emitMov(dstReg, resReg);
          freeTemp(resReg);
          freeTemp(withReg);
          return ExprVal::makeReg(dstReg, /* isTemp */ false);
        }
        freeTemp(withReg);
        return ExprVal::makeReg(resReg, /* isTemp */ true);
      }
      if (sema::Decl::isKindGlobal(decl->kind)) {
        bool globIsTemp = false;
        uint32_t globReg = getGlobalObjectReg(globIsTemp);
        uint32_t propReg = allocTemp();
        emitLoadConstStringByID(
            propReg,
            modCtx_.getOrAddStringID(decl->name.getUnderlyingPointer()));
        bool dstIsTemp = false;
        uint32_t dst = chooseDst(dstReg, dstIsTemp);
        emitDelByVal(dst, globReg, propReg, /* strict */ 0);
        freeTemp(propReg);
        if (globIsTemp)
          freeTemp(globReg);
        return ExprVal::makeReg(dst, dstIsTemp);
      }
      ExprVal v = ExprVal::makeBool(false);
      if (dstReg != kNoReg) {
        emitMaterializeInto(v, dstReg);
        return ExprVal::makeReg(dstReg, /* isTemp */ false);
      }
      return v;
    }

    genExprVoid(u->_argument);
    ExprVal v = ExprVal::makeBool(true);
    if (dstReg != kNoReg) {
      emitMaterializeInto(v, dstReg);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
    return v;
  }

  if (oper == kw_.identTypeof) {
    ExprVal argVal;
    if (auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(u->_argument)) {
      argVal = genIdentifierExpr(id, /* inhibitThrow */ true, kNoReg);
    } else {
      argVal = genExpr(u->_argument);
    }
    bool argIsTemp = false;
    uint32_t argReg = materializeToReg(argVal, argIsTemp);
    bool dstIsTemp = false;
    uint32_t dst = chooseDst(dstReg, dstIsTemp);
    emitTypeOf(dst, argReg);
    if (argIsTemp)
      freeTemp(argReg);
    return ExprVal::makeReg(dst, dstIsTemp);
  }

  if (oper->str() == "void") {
    genExprVoid(u->_argument);
    ExprVal v = ExprVal::makeUndefined();
    if (dstReg != kNoReg) {
      emitMaterializeInto(v, dstReg);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
    return v;
  }

  ExprVal argVal = genExpr(u->_argument);
  bool argIsTemp = false;
  uint32_t argReg = materializeToReg(argVal, argIsTemp);
  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);

  if (oper == kw_.identMinus) {
    emitNegate(dst, argReg);
  } else if (oper == kw_.identPlus) {
    emitToNumber(dst, argReg);
  } else if (oper == kw_.identBang) {
    emitNot(dst, argReg);
  } else if (oper == kw_.identTilde) {
    emitBitNot(dst, argReg);
  } else {
    llvm_unreachable("Unknown unary operator");
  }

  if (argIsTemp)
    freeTemp(argReg);
  return ExprVal::makeReg(dst, dstIsTemp);
}

void DirectFuncEmitter::emitBinaryOp(
    llvh::StringRef op,
    uint32_t dst,
    uint32_t lhs,
    uint32_t rhs) {
  assert(!op.empty() && "Empty binary operator");
  uint32_t spec = UINT32_MAX;
  switch (op[0]) {
    case '+':
      assert(op == "+");
      spec = packOpSpec(AddOp, kDbgThrowForce);
      break;
    case '-':
      assert(op == "-");
      spec = packOpSpec(SubOp, kDbgThrowForce);
      break;
    case '*':
      if (op.size() == 2) {
        assert(op == "**");
        uint32_t args[2] = {lhs, rhs};
        emitBuiltinCall(
            dst, BuiltinMethod::HermesBuiltin_exponentiationOperator, args);
        return;
      }
      assert(op == "*");
      spec = packOpSpec(MulOp, kDbgThrowForce);
      break;
    case '/':
      assert(op == "/");
      spec = packOpSpec(DivOp, kDbgThrowForce);
      break;
    case '%':
      assert(op == "%");
      spec = packOpSpec(ModOp, kDbgThrowForce);
      break;
    case '&':
      assert(op == "&");
      spec = packOpSpec(BitAndOp, kDbgThrowForce);
      break;
    case '|':
      assert(op == "|");
      spec = packOpSpec(BitOrOp, kDbgThrowForce);
      break;
    case '^':
      assert(op == "^");
      spec = packOpSpec(BitXorOp, kDbgThrowForce);
      break;
    case '<':
      if (op.size() == 1) {
        spec = packOpSpec(LessOp, kDbgThrowForce);
      } else if (op[1] == '=') {
        assert(op == "<=");
        spec = packOpSpec(LessEqOp, kDbgThrowForce);
      } else {
        assert(op == "<<");
        spec = packOpSpec(LShiftOp, kDbgThrowForce);
      }
      break;
    case '>':
      if (op.size() == 1) {
        spec = packOpSpec(GreaterOp, kDbgThrowForce);
      } else if (op[1] == '=') {
        assert(op == ">=");
        spec = packOpSpec(GreaterEqOp, kDbgThrowForce);
      } else if (op.size() == 2) {
        assert(op == ">>");
        spec = packOpSpec(RShiftOp, kDbgThrowForce);
      } else {
        assert(op == ">>>");
        spec = packOpSpec(URshiftOp, kDbgThrowForce);
      }
      break;
    case '=':
      assert(op == "==" || op == "===");
      spec = (op.size() == 3) ? packOpSpec(StrictEqOp, kDbgNone)
                              : packOpSpec(EqOp, kDbgThrowForce);
      break;
    case '!':
      assert(op == "!=" || op == "!==");
      spec = (op.size() == 3) ? packOpSpec(StrictNeqOp, kDbgNone)
                              : packOpSpec(NeqOp, kDbgThrowForce);
      break;
    case 'i':
      assert(op == "in" || op == "instanceof");
      spec = (op.size() == 2) ? packOpSpec(IsInOp, kDbgThrowForce)
                              : packOpSpec(InstanceOfOp, kDbgThrowForce);
      break;
    default:
      llvm_unreachable("Unknown binary operator");
  }
  emitOut1In2(spec, dst, lhs, rhs);
}

ExprVal DirectFuncEmitter::genBinaryExpr(
    ESTree::BinaryExpressionNode *bin,
    uint32_t dstReg) {
  // 0. Brand/private-field existence check: `#x in obj`.
  if (auto *pn = llvh::dyn_cast<ESTree::PrivateNameNode>(bin->_left)) {
    assert(
        bin->_operator == kw_.identIn &&
        "PrivateNameNode on binary LHS must use 'in'");
    auto *pnId = llvh::cast<ESTree::IdentifierNode>(pn->_id);
    const sema::Decl *decl = semCtx_.getExpressionDecl(pnId);
    assert(decl && sema::Decl::isKindPrivateName(decl->kind));
    ExprVal rhsVal = genExpr(bin->_right);
    bool rhsIsTemp = false;
    uint32_t rhsReg = materializeToReg(rhsVal, rhsIsTemp);
    uint32_t symOrBrandReg = emitLoadPrivateNameOrBrand(decl);
    bool dstIsTemp = false;
    uint32_t dst = chooseDst(dstReg, dstIsTemp);
    emitPrivateIsIn(dst, symOrBrandReg, rhsReg);
    freeTemp(symOrBrandReg);
    if (rhsIsTemp)
      freeTemp(rhsReg);
    return ExprVal::makeReg(dst, dstIsTemp);
  }

  // 1. Constant folding peephole for pure literal binary expressions.
  ExprVal folded;
  if (tryEvalConstExpr(bin, folded)) {
    if (dstReg != kNoReg) {
      emitMaterializeInto(folded, dstReg);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
    return folded;
  }

  // 2. AST peepholes: `x | 0` / `0 | x` -> ToInt32, `x >>> 0` -> ToUint32.
  llvh::StringRef opStr = bin->_operator->str();
  if (opStr == "|") {
    ESTree::Node *other = nullptr;
    if (isConstZeroNumber(bin->_right)) {
      other = bin->_left;
    } else if (isConstZeroNumber(bin->_left)) {
      other = bin->_right;
    }
    if (other) {
      ExprVal val = genExpr(other);
      bool valIsTemp = false;
      uint32_t valReg = materializeToReg(val, valIsTemp);
      bool dstIsTemp = false;
      uint32_t dst = chooseDst(dstReg, dstIsTemp);
      emitToInt32(dst, valReg);
      if (valIsTemp)
        freeTemp(valReg);
      return ExprVal::makeReg(dst, dstIsTemp);
    }
  } else if (opStr == ">>>" && isConstZeroNumber(bin->_right)) {
    ExprVal val = genExpr(bin->_left);
    bool valIsTemp = false;
    uint32_t valReg = materializeToReg(val, valIsTemp);
    bool dstIsTemp = false;
    uint32_t dst = chooseDst(dstReg, dstIsTemp);
    emitToUint32(dst, valReg);
    if (valIsTemp)
      freeTemp(valReg);
    return ExprVal::makeReg(dst, dstIsTemp);
  }

  // 3. Handle long left-associative +/- chains iteratively to avoid stack
  //    overflow.
  if (bin->_operator == kw_.identPlus || bin->_operator == kw_.identMinus) {
    auto list = ESTree::linearizeLeft(bin, {"+", "-"});
    ExprVal lhsVal = genExpr(list[0]->_left);
    for (size_t i = 0, e = list.size(); i < e; ++i) {
      ESTree::BinaryExpressionNode *cur = list[i];
      if (laterMayClobber(lhsVal, cur->_right)) {
        lhsVal = copyToTemp(lhsVal);
      }
      bool lhsIsTemp = false;
      uint32_t lhsReg = materializeToReg(lhsVal, lhsIsTemp);

      ExprVal rhsVal = genExpr(cur->_right);
      bool rhsIsTemp = false;
      uint32_t rhsReg = materializeToReg(rhsVal, rhsIsTemp);

      const bool isLast = (i + 1 == e);
      uint32_t outReg = kInvalidReg;
      bool outIsTemp = false;
      if (isLast && dstReg != kNoReg) {
        outReg = dstReg;
        outIsTemp = false;
      } else if (lhsIsTemp) {
        outReg = lhsReg;
        outIsTemp = true;
      } else {
        outReg = allocTemp();
        outIsTemp = true;
      }

      emitOut1In2(
          cur->_operator == kw_.identPlus ? packOpSpec(AddOp, kDbgThrowForce)
                                          : packOpSpec(SubOp, kDbgThrowForce),
          outReg,
          lhsReg,
          rhsReg);

      if (rhsIsTemp)
        freeTemp(rhsReg);
      if (lhsIsTemp && lhsReg != outReg)
        freeTemp(lhsReg);
      lhsVal = ExprVal::makeReg(outReg, outIsTemp);
    }
    return lhsVal;
  }

  ExprVal lhsVal = genExpr(bin->_left);
  if (laterMayClobber(lhsVal, bin->_right)) {
    lhsVal = copyToTemp(lhsVal);
  }
  bool lhsIsTemp = false;
  uint32_t lhsReg = materializeToReg(lhsVal, lhsIsTemp);

  ExprVal rhsVal = genExpr(bin->_right);
  bool rhsIsTemp = false;
  uint32_t rhsReg = materializeToReg(rhsVal, rhsIsTemp);

  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);
  emitBinaryOp(opStr, dst, lhsReg, rhsReg);

  if (rhsIsTemp)
    freeTemp(rhsReg);
  if (lhsIsTemp)
    freeTemp(lhsReg);
  return ExprVal::makeReg(dst, dstIsTemp);
}

ExprVal DirectFuncEmitter::genLogicalExpr(
    ESTree::LogicalExpressionNode *log,
    uint32_t dstReg) {
  // Avoid writing directly into a user local register before evaluating RHS,
  // because RHS might still read that local (e.g. `x = y && (f(x), 2)`).
  const bool useTempRes = (dstReg == kNoReg || isUserLocalReg(dstReg));
  uint32_t resReg = useTempRes ? allocTemp() : dstReg;

  const uint32_t operandDst = isGeneratorInner() ? kNoReg : resReg;
  {
    ScopedExcludeFromSpill excludeRes(*this, resReg);
    ExprVal lhsVal = genExpr(log->_left, operandDst);
    if (lhsVal.kind != ExprVal::Kind::Reg || lhsVal.reg != resReg) {
      emitMaterializeInto(lhsVal, resReg);
      releaseVal(lhsVal);
    }
  }

  TdzStateMap preRhsTdz = curTdzState_;
  DirectLabel endLabel;
  if (log->_operator == kw_.identLogicalAnd) {
    emitCondJmp1(JmpFalseOp, JmpFalseLongOp, endLabel, resReg);
  } else if (log->_operator == kw_.identLogicalOr) {
    emitCondJmp1(JmpTrueOp, JmpTrueLongOp, endLabel, resReg);
  } else if (log->_operator == kw_.identNullishCoalesce) {
    bool nullIsTemp = false;
    uint32_t nullReg = getConstReg(ExprVal::makeNull(), nullIsTemp);
    emitCondJmp2(JNotEqualOp, JNotEqualLongOp, endLabel, resReg, nullReg);
    if (nullIsTemp)
      freeTemp(nullReg);
  } else {
    llvm_unreachable("Unknown logical operator");
  }

  {
    ScopedExcludeFromSpill excludeRes(*this, resReg);
    ExprVal rhsVal = genExpr(log->_right, operandDst);
    if (rhsVal.kind != ExprVal::Kind::Reg || rhsVal.reg != resReg) {
      emitMaterializeInto(rhsVal, resReg);
      releaseVal(rhsVal);
    }
  }

  joinTdzState(curTdzState_, preRhsTdz);
  bindLabel(endLabel);

  if (dstReg != kNoReg && resReg != dstReg) {
    emitMov(dstReg, resReg);
    freeTemp(resReg);
    return ExprVal::makeReg(dstReg, /* isTemp */ false);
  }
  return ExprVal::makeReg(resReg, useTempRes);
}

ExprVal DirectFuncEmitter::genConditionalExpr(
    ESTree::ConditionalExpressionNode *cond,
    uint32_t dstReg) {
  DirectLabel thenLabel;
  DirectLabel elseLabel;
  DirectLabel endLabel;
  genCondBranch(cond->_test, thenLabel, elseLabel, /* fallthroughTrue */ true);

  TdzStateMap preBranchTdz = curTdzState_;

  const bool useTempRes = (dstReg == kNoReg || isUserLocalReg(dstReg));
  uint32_t resReg = useTempRes ? allocTemp() : dstReg;
  const uint32_t operandDst = isGeneratorInner() ? kNoReg : resReg;

  bindLabel(thenLabel);
  {
    ScopedExcludeFromSpill excludeRes(*this, resReg);
    ExprVal consVal = genExpr(cond->_consequent, operandDst);
    if (consVal.kind != ExprVal::Kind::Reg || consVal.reg != resReg) {
      emitMaterializeInto(consVal, resReg);
      releaseVal(consVal);
    }
  }
  TdzStateMap thenTdz = curTdzState_;
  emitJmpTo(endLabel);

  curTdzState_ = std::move(preBranchTdz);
  bindLabel(elseLabel);
  {
    ScopedExcludeFromSpill excludeRes(*this, resReg);
    ExprVal altVal = genExpr(cond->_alternate, operandDst);
    if (altVal.kind != ExprVal::Kind::Reg || altVal.reg != resReg) {
      emitMaterializeInto(altVal, resReg);
      releaseVal(altVal);
    }
  }

  joinTdzState(curTdzState_, thenTdz);
  bindLabel(endLabel);

  if (dstReg != kNoReg && resReg != dstReg) {
    emitMov(dstReg, resReg);
    freeTemp(resReg);
    return ExprVal::makeReg(dstReg, /* isTemp */ false);
  }
  return ExprVal::makeReg(resReg, useTempRes);
}

ExprVal DirectFuncEmitter::genSequenceExpr(
    ESTree::SequenceExpressionNode *seq,
    uint32_t dstReg) {
  ExprVal res = ExprVal::makeUndefined();
  auto it = seq->_expressions.begin();
  auto end = seq->_expressions.end();
  while (it != end) {
    ESTree::Node *elem = &*it;
    ++it;
    if (it == end) {
      res = genExpr(elem, dstReg);
    } else {
      genExprVoid(elem);
    }
  }
  return res;
}

ExprVal DirectFuncEmitter::genMemberExpr(
    ESTree::MemberExpressionNode *mem,
    uint32_t dstReg) {
  if (llvh::isa<ESTree::SuperNode>(mem->_object)) {
    // ECMA-262 §13.3.7.1 (ES2024): GetThisBinding() precedes key evaluation,
    // and key is evaluated before LoadParentNoTraps (matching ES2024, Node, and
    // Hermes IR). ToPropertyKey is deferred to GetByValWithReceiver (matching
    // Hermes IR, while Node does it before it reads the prototype).
    ExprVal thisVal = genThisExpr(kNoReg);
    bool thisIsTemp = false;
    uint32_t thisReg = materializeToReg(thisVal, thisIsTemp);

    bool dstIsTemp = false;
    uint32_t dst = kInvalidReg;
    if (!mem->_computed) {
      uint32_t superObj = emitLoadSuperObject();
      auto *propId = llvh::cast<ESTree::IdentifierNode>(mem->_property);
      uint32_t propStrID = modCtx_.getOrAddIdentifierID(propId->_name);
      dst = chooseDst(dstReg, dstIsTemp);
      emitGetByIdWithReceiverLong(dst, superObj, thisReg, propStrID);
      freeTemp(superObj);
    } else {
      ExprVal propVal = genExpr(mem->_property);
      bool keyIsTemp = false;
      uint32_t keyReg = materializeToReg(propVal, keyIsTemp);
      uint32_t superObj = emitLoadSuperObject();
      dst = chooseDst(dstReg, dstIsTemp);
      emitGetByValWithReceiver(dst, superObj, keyReg, thisReg);
      freeTemp(superObj);
      if (keyIsTemp)
        freeTemp(keyReg);
    }

    if (thisIsTemp)
      freeTemp(thisReg);
    return ExprVal::makeReg(dst, dstIsTemp);
  }

  // Fast path for `arguments.length` and `arguments[i]` when backed by local
  // `argsReg_` rather than a captured `argumentsSlot`.
  if (auto *objId = llvh::dyn_cast<ESTree::IdentifierNode>(mem->_object)) {
    const sema::Decl *decl = semCtx_.getExpressionDecl(objId);
    if (decl && decl->special == sema::Decl::Special::Arguments &&
        !objId->isBehindWith()) {
      if (!useCapturedArguments(decl)) {
        assert(argsReg_ != kInvalidReg && "argsReg_ must be allocated");
        if (!mem->_computed) {
          if (auto *propId =
                  llvh::dyn_cast<ESTree::IdentifierNode>(mem->_property);
              propId && propId->_name == kw_.identLength) {
            bool dstIsTemp = false;
            uint32_t dst =
                chooseDst(dstReg == argsReg_ ? kNoReg : dstReg, dstIsTemp);
            emitGetArgumentsLength(dst, argsReg_);
            return ExprVal::makeReg(dst, dstIsTemp);
          }
        } else {
          ExprVal idxVal = genExpr(mem->_property);
          bool idxIsTemp = false;
          uint32_t idxReg = materializeToReg(idxVal, idxIsTemp);
          bool dstIsTemp = false;
          uint32_t dst =
              chooseDst(dstReg == argsReg_ ? kNoReg : dstReg, dstIsTemp);
          if (strictMode_) {
            emitGetArgumentsPropByValStrict(dst, idxReg, argsReg_);
          } else {
            emitGetArgumentsPropByValLoose(dst, idxReg, argsReg_);
          }
          if (idxIsTemp)
            freeTemp(idxReg);
          return ExprVal::makeReg(dst, dstIsTemp);
        }
      }
    }
  }

  ExprVal objVal = genExpr(mem->_object);
  if (mem->_computed && laterMayClobber(objVal, mem->_property)) {
    objVal = copyToTemp(objVal);
  }
  bool objIsTemp = false;
  uint32_t objReg = materializeToReg(objVal, objIsTemp);

  if (!mem->_computed) {
    if (auto *pn = llvh::dyn_cast<ESTree::PrivateNameNode>(mem->_property)) {
      auto *pnId = llvh::cast<ESTree::IdentifierNode>(pn->_id);
      const sema::Decl *decl = semCtx_.getExpressionDecl(pnId);
      assert(decl && sema::Decl::isKindPrivateName(decl->kind));
      ExprVal res = emitPrivateLoad(objReg, decl, dstReg);
      if (objIsTemp)
        freeTemp(objReg);
      return res;
    }
  }

  bool dstIsTemp = false;
  uint32_t dst = kInvalidReg;

  if (!mem->_computed) {
    dst = chooseDst(dstReg, dstIsTemp);
    auto *propId = llvh::cast<ESTree::IdentifierNode>(mem->_property);
    uint32_t propStrID = modCtx_.getOrAddIdentifierID(propId->_name);
    emitPropGetById(dst, objReg, propStrID, /* tryGet */ false);
  } else {
    ExprVal constProp;
    uint8_t idx = 0;
    if (tryEvalConstExpr(mem->_property, constProp) &&
        constProp.constKind == ExprVal::ConstKind::Number &&
        isUInt8Index(constProp.numVal, idx)) {
      dst = chooseDst(dstReg, dstIsTemp);
      emitGetByIndex(dst, objReg, idx);
    } else {
      ExprVal propVal = genExpr(mem->_property);
      bool propIsTemp = false;
      uint32_t propReg = materializeToReg(propVal, propIsTemp);
      dst = chooseDst(dstReg, dstIsTemp);
      emitGetByVal(dst, objReg, propReg);
      if (propIsTemp)
        freeTemp(propReg);
    }
  }

  if (objIsTemp)
    freeTemp(objReg);
  return ExprVal::makeReg(dst, dstIsTemp);
}

ExprVal DirectFuncEmitter::genOptionalMemberExpr(
    ESTree::OptionalMemberExpressionNode *mem,
    DirectLabel *shortCircuit,
    bool isDelete,
    uint32_t *outBaseReg,
    bool *outBaseIsTemp,
    uint32_t dstReg) {
  const bool isFirstOptional = (shortCircuit == nullptr);
  DirectLabel localSC;
  DirectLabel endLabel;
  uint32_t outBaseTemp = kInvalidReg;
  TdzStateMap preChainTdz = curTdzState_;
  if (isFirstOptional) {
    shortCircuit = &localSC;
    if (outBaseReg) {
      assert(outBaseIsTemp && "outBaseIsTemp required with outBaseReg");
      outBaseTemp = allocTemp();
    }
  }

  ExprVal baseVal;
  {
    ScopedExcludeFromSpill excludeOutBase(*this, outBaseTemp);
    if (auto *ome = llvh::dyn_cast<ESTree::OptionalMemberExpressionNode>(
            mem->_object)) {
      baseVal = genOptionalMemberExpr(
          ome,
          shortCircuit,
          /* isDelete */ false,
          /* outBaseReg */ nullptr,
          /* outBaseIsTemp */ nullptr,
          kNoReg);
    } else if (
        auto *oce =
            llvh::dyn_cast<ESTree::OptionalCallExpressionNode>(mem->_object)) {
      baseVal = genOptionalCallExpr(oce, shortCircuit, kNoReg);
    } else {
      baseVal = genExpr(mem->_object);
    }
  }

  if ((mem->_computed && laterMayClobber(baseVal, mem->_property)) ||
      (baseVal.isMutableLocal() && outBaseReg &&
       llvh::isa<ESTree::PrivateNameNode>(mem->_property))) {
    baseVal = copyToTemp(baseVal);
  }

  bool baseIsTemp = false;
  uint32_t baseReg = materializeToReg(baseVal, baseIsTemp);

  if (mem->_optional) {
    bool nullIsTemp = false;
    uint32_t nullReg = getConstReg(ExprVal::makeNull(), nullIsTemp);
    emitCondJmp2(JEqualOp, JEqualLongOp, *shortCircuit, baseReg, nullReg);
    if (nullIsTemp)
      freeTemp(nullReg);
  }

  const bool useTempRes =
      !isFirstOptional || dstReg == kNoReg || isUserLocalReg(dstReg);
  uint32_t resReg = useTempRes ? allocTemp() : dstReg;

  {
    ScopedExcludeFromSpill excludeRes(*this, resReg);
    ScopedExcludeFromSpill excludeOutBase(*this, outBaseTemp);
    if (isDelete) {
      bool propIsTemp = false;
      uint32_t propReg = kInvalidReg;
      if (!mem->_computed) {
        auto *propId = llvh::cast<ESTree::IdentifierNode>(mem->_property);
        propReg = allocTemp();
        propIsTemp = true;
        emitLoadConstStringByID(
            propReg, modCtx_.getOrAddStringID(propId->_name));
      } else {
        ExprVal propVal = genExpr(mem->_property);
        propReg = materializeToReg(propVal, propIsTemp);
      }
      emitDelByVal(resReg, baseReg, propReg, strictMode_ ? 1 : 0);
      if (propIsTemp)
        freeTemp(propReg);
    } else if (!mem->_computed) {
      if (auto *pn = llvh::dyn_cast<ESTree::PrivateNameNode>(mem->_property)) {
        auto *pnId = llvh::cast<ESTree::IdentifierNode>(pn->_id);
        const sema::Decl *decl = semCtx_.getExpressionDecl(pnId);
        assert(decl && sema::Decl::isKindPrivateName(decl->kind));
        ExprVal pv = emitPrivateLoad(baseReg, decl, resReg);
        if (pv.kind != ExprVal::Kind::Reg || pv.reg != resReg) {
          emitMaterializeInto(pv, resReg);
          releaseVal(pv);
        }
      } else {
        auto *propId = llvh::cast<ESTree::IdentifierNode>(mem->_property);
        uint32_t propStrID = modCtx_.getOrAddIdentifierID(propId->_name);
        emitPropGetById(resReg, baseReg, propStrID, /* tryGet */ false);
      }
    } else {
      ExprVal constProp;
      uint8_t idx = 0;
      if (tryEvalConstExpr(mem->_property, constProp) &&
          constProp.constKind == ExprVal::ConstKind::Number &&
          isUInt8Index(constProp.numVal, idx)) {
        emitGetByIndex(resReg, baseReg, idx);
      } else {
        ExprVal propVal = genExpr(mem->_property);
        bool propIsTemp = false;
        uint32_t propReg = materializeToReg(propVal, propIsTemp);
        emitGetByVal(resReg, baseReg, propReg);
        if (propIsTemp)
          freeTemp(propReg);
      }
    }
  }

  if (isFirstOptional && outBaseReg) {
    emitMov(outBaseTemp, baseReg);
    if (baseIsTemp)
      freeTemp(baseReg);
    *outBaseReg = outBaseTemp;
    *outBaseIsTemp = true;
  } else if (outBaseReg) {
    *outBaseReg = baseReg;
    *outBaseIsTemp = baseIsTemp;
  } else if (baseIsTemp) {
    freeTemp(baseReg);
  }

  if (isFirstOptional) {
    emitJmpTo(endLabel);
    bindLabel(localSC);
    if (isDelete) {
      emitLoadConstTrue(resReg);
    } else {
      emitLoadConstUndefined(resReg);
    }
    if (outBaseReg) {
      emitLoadConstUndefined(outBaseTemp);
    }
    joinTdzState(curTdzState_, preChainTdz);
    bindLabel(endLabel);

    if (dstReg != kNoReg && resReg != dstReg) {
      emitMov(dstReg, resReg);
      freeTemp(resReg);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
  }

  return ExprVal::makeReg(resReg, useTempRes);
}

ExprVal DirectFuncEmitter::genOptionalCallExpr(
    ESTree::OptionalCallExpressionNode *call,
    DirectLabel *shortCircuit,
    uint32_t dstReg) {
  const bool isFirstOptional = (shortCircuit == nullptr);
  DirectLabel localSC;
  DirectLabel endLabel;
  TdzStateMap preChainTdz = curTdzState_;
  if (isFirstOptional) {
    shortCircuit = &localSC;
  }

  const bool hasSpread = hasSpreadElement(call->_arguments);
  llvh::SmallVector<ESTree::Node *, 4> argNodes;
  for (ESTree::Node &arg : call->_arguments) {
    argNodes.push_back(&arg);
  }
  llvh::SmallVector<LocalMutationSet, 4> suffixMutations;
  collectSuffixMutations(argNodes, suffixMutations);
  const LocalMutationSet &argMutations = suffixMutations[0];

  ExprVal calleeVal;
  uint32_t thisReg = kInvalidReg;
  bool thisIsTemp = false;

  if (auto *me = llvh::dyn_cast<ESTree::MemberExpressionNode>(call->_callee)) {
    if (llvh::isa<ESTree::SuperNode>(me->_object)) {
      uint32_t tmpCallee = kInvalidReg;
      bool tmpCalleeIsTemp = false;
      emitSuperMemberCalleeAndThis(
          me, tmpCallee, tmpCalleeIsTemp, thisReg, thisIsTemp);
      calleeVal = ExprVal::makeReg(tmpCallee, tmpCalleeIsTemp);
    } else {
      const bool isPrivProp =
          !me->_computed && llvh::isa<ESTree::PrivateNameNode>(me->_property);
      ExprVal objVal = genExpr(me->_object);
      if ((objVal.isMutableLocal() && isPrivProp) ||
          (me->_computed && laterMayClobber(objVal, me->_property)) ||
          argMutations.mayClobber(objVal)) {
        objVal = copyToTemp(objVal);
      }
      thisReg = materializeToReg(objVal, thisIsTemp);
      uint32_t tmpCallee = kInvalidReg;
      if (!me->_computed) {
        tmpCallee = allocTemp();
        if (auto *pn = llvh::dyn_cast<ESTree::PrivateNameNode>(me->_property)) {
          auto *pnId = llvh::cast<ESTree::IdentifierNode>(pn->_id);
          const sema::Decl *decl = semCtx_.getExpressionDecl(pnId);
          assert(decl && sema::Decl::isKindPrivateName(decl->kind));
          ExprVal pv = emitPrivateLoad(thisReg, decl, tmpCallee);
          if (pv.kind != ExprVal::Kind::Reg || pv.reg != tmpCallee) {
            emitMaterializeInto(pv, tmpCallee);
            releaseVal(pv);
          }
        } else {
          auto *propId = llvh::cast<ESTree::IdentifierNode>(me->_property);
          emitPropGetById(
              tmpCallee,
              thisReg,
              modCtx_.getOrAddIdentifierID(propId->_name),
              /* tryGet */ false);
        }
      } else {
        ExprVal propVal = genExpr(me->_property);
        bool propIsTemp = false;
        uint32_t propReg = materializeToReg(propVal, propIsTemp);
        tmpCallee = allocTemp();
        emitGetByVal(tmpCallee, thisReg, propReg);
        if (propIsTemp)
          freeTemp(propReg);
      }
      calleeVal = ExprVal::makeReg(tmpCallee, /* isTemp */ true);
    }
  } else if (
      auto *ome =
          llvh::dyn_cast<ESTree::OptionalMemberExpressionNode>(call->_callee)) {
    calleeVal = genOptionalMemberExpr(
        ome,
        shortCircuit,
        /* isDelete */ false,
        &thisReg,
        &thisIsTemp,
        kNoReg);
    if (!thisIsTemp && isUserLocalReg(thisReg) &&
        argMutations.mayMutate(thisReg)) {
      uint32_t tmpThis = allocTemp();
      emitMov(tmpThis, thisReg);
      thisReg = tmpThis;
      thisIsTemp = true;
    }
  } else if (
      auto *oce =
          llvh::dyn_cast<ESTree::OptionalCallExpressionNode>(call->_callee)) {
    calleeVal = genOptionalCallExpr(oce, shortCircuit, kNoReg);
    thisReg = getConstReg(ExprVal::makeUndefined(), thisIsTemp);
  } else if (tryGenWithCallee(call->_callee, calleeVal, thisReg)) {
    thisIsTemp = true;
  } else {
    calleeVal = genExpr(call->_callee);
    thisReg = getConstReg(ExprVal::makeUndefined(), thisIsTemp);
  }

  if (argMutations.mayClobber(calleeVal)) {
    calleeVal = copyToTemp(calleeVal);
  }
  bool calleeIsTemp = false;
  uint32_t calleeReg = materializeToReg(calleeVal, calleeIsTemp);

  if (call->_optional) {
    bool nullIsTemp = false;
    uint32_t nullReg = getConstReg(ExprVal::makeNull(), nullIsTemp);
    emitCondJmp2(JEqualOp, JEqualLongOp, *shortCircuit, calleeReg, nullReg);
    if (nullIsTemp)
      freeTemp(nullReg);
  }

  const bool useTempRes =
      !isFirstOptional || dstReg == kNoReg || isUserLocalReg(dstReg);
  uint32_t resReg = useTempRes ? allocTemp() : dstReg;

  {
    ScopedExcludeFromSpill excludeRes(*this, resReg);
    if (hasSpread) {
      bool arrIsTemp = false;
      uint32_t argsArr =
          genArrayFromNodeList(call->_arguments, kNoReg, arrIsTemp);
      uint32_t applyArgs[3] = {calleeReg, argsArr, thisReg};
      emitBuiltinCall(resReg, BuiltinMethod::HermesBuiltin_apply, applyArgs);
      if (arrIsTemp)
        freeTemp(argsArr);
    } else {
      llvh::SmallVector<ExprVal, 4> argVals;
      argVals.reserve(argNodes.size());
      for (size_t i = 0; i < argNodes.size(); ++i) {
        ExprVal av = genExpr(argNodes[i]);
        if (suffixMutations[i + 1].mayClobber(av)) {
          av = copyToTemp(av);
        }
        argVals.push_back(av);
      }
      emitCallSequenceVals(resReg, calleeReg, thisReg, argVals);
      for (size_t i = argVals.size(); i > 0; --i) {
        releaseVal(argVals[i - 1]);
      }
    }
  }

  if (calleeIsTemp)
    freeTemp(calleeReg);
  if (thisIsTemp)
    freeTemp(thisReg);

  if (isFirstOptional) {
    emitJmpTo(endLabel);
    bindLabel(localSC);
    emitLoadConstUndefined(resReg);
    joinTdzState(curTdzState_, preChainTdz);
    bindLabel(endLabel);

    if (dstReg != kNoReg && resReg != dstReg) {
      emitMov(dstReg, resReg);
      freeTemp(resReg);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
  }

  return ExprVal::makeReg(resReg, useTempRes);
}

DirectFuncEmitter::DirectLRef DirectFuncEmitter::createLRef(
    ESTree::Node *target,
    const LocalMutationSet &later) {
  ScopedLocChange slc(curLoc_, target->getDebugLoc());
  DirectLRef lref{};
  if (auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(target)) {
    lref.kind = DirectLRef::Kind::Ident;
    lref.decl = resolveIdentDecl(id);
    lref.identName = id->_name;
    lref.loc =
        id->getDebugLoc().isValid() ? id->getDebugLoc() : id->getStartLoc();
    assert(lref.decl && "LRef identifier must have resolved Decl");
    if (LLVM_UNLIKELY(id->isBehindWith())) {
      lref.kind = DirectLRef::Kind::WithIdent;
      lref.objReg = emitWithResolve(id);
      lref.objIsTemp = true;
    }
    return lref;
  }

  auto *mem = llvh::cast<ESTree::MemberExpressionNode>(target);
  lref.loc = mem->getDebugLoc();
  if (llvh::isa<ESTree::SuperNode>(mem->_object)) {
    // ECMA-262 §13.3.7.1 (ES2024): GetThisBinding() precedes key evaluation,
    // and key is evaluated before LoadParentNoTraps (matching ES2024, Node, and
    // Hermes IR). ToPropertyKey is deferred to GetByValWithReceiver /
    // PutByValWithReceiver (matching Hermes IR, while Node does it before
    // reading the prototype).
    ExprVal thisVal = genThisExpr(kNoReg);
    lref.thisReg = materializeToReg(thisVal, lref.thisIsTemp);

    if (!mem->_computed) {
      lref.objReg = emitLoadSuperObject();
      lref.objIsTemp = true;
      auto *propId = llvh::cast<ESTree::IdentifierNode>(mem->_property);
      lref.kind = DirectLRef::Kind::SuperPropById;
      lref.propName = propId->_name;
      lref.propId = modCtx_.getOrAddIdentifierID(propId->_name);
    } else {
      lref.kind = DirectLRef::Kind::SuperPropByVal;
      ExprVal propVal = genExpr(mem->_property);
      if (later.mayClobber(propVal)) {
        propVal = copyToTemp(propVal);
      }
      lref.propReg = materializeToReg(propVal, lref.propIsTemp);
      lref.objReg = emitLoadSuperObject();
      lref.objIsTemp = true;
    }
    return lref;
  }

  if (!mem->_computed) {
    if (auto *pn = llvh::dyn_cast<ESTree::PrivateNameNode>(mem->_property)) {
      ExprVal objVal = genExpr(mem->_object);
      if (objVal.isMutableLocal()) {
        objVal = copyToTemp(objVal);
      }
      lref.kind = DirectLRef::Kind::PrivateProp;
      lref.objReg = materializeToReg(objVal, lref.objIsTemp);
      auto *pnId = llvh::cast<ESTree::IdentifierNode>(pn->_id);
      lref.decl = semCtx_.getExpressionDecl(pnId);
      assert(lref.decl && sema::Decl::isKindPrivateName(lref.decl->kind));
      return lref;
    }
  }

  ExprVal objVal = genExpr(mem->_object);
  if (later.mayClobber(objVal) ||
      (mem->_computed && laterMayClobber(objVal, mem->_property))) {
    objVal = copyToTemp(objVal);
  }
  lref.objReg = materializeToReg(objVal, lref.objIsTemp);

  if (!mem->_computed) {
    auto *propId = llvh::cast<ESTree::IdentifierNode>(mem->_property);
    lref.kind = DirectLRef::Kind::MemberById;
    lref.propId = modCtx_.getOrAddIdentifierID(propId->_name);
  } else {
    lref.kind = DirectLRef::Kind::MemberByVal;
    ExprVal propVal = genExpr(mem->_property);
    if (later.mayClobber(propVal)) {
      propVal = copyToTemp(propVal);
    }
    lref.propReg = materializeToReg(propVal, lref.propIsTemp);
  }
  return lref;
}

ExprVal DirectFuncEmitter::loadLRef(const DirectLRef &lref, uint32_t dstReg) {
  ScopedLocChange slc(curLoc_, lref.loc);
  switch (lref.kind) {
    case DirectLRef::Kind::Ident:
      return emitDeclLoad(lref.decl, /* inhibitThrow */ false, dstReg);
    case DirectLRef::Kind::WithIdent:
      return emitWithLoad(
          lref.objReg,
          lref.identName,
          lref.decl,
          /* inhibitThrow */ false,
          dstReg);
    case DirectLRef::Kind::MemberById: {
      bool dstIsTemp = false;
      uint32_t dst = chooseDst(dstReg, dstIsTemp);
      emitPropGetById(dst, lref.objReg, lref.propId, /* tryGet */ false);
      return ExprVal::makeReg(dst, dstIsTemp);
    }
    case DirectLRef::Kind::MemberByVal: {
      bool dstIsTemp = false;
      uint32_t dst = chooseDst(dstReg, dstIsTemp);
      emitGetByVal(dst, lref.objReg, lref.propReg);
      return ExprVal::makeReg(dst, dstIsTemp);
    }
    case DirectLRef::Kind::SuperPropById: {
      bool dstIsTemp = false;
      uint32_t dst = chooseDst(dstReg, dstIsTemp);
      emitGetByIdWithReceiverLong(dst, lref.objReg, lref.thisReg, lref.propId);
      return ExprVal::makeReg(dst, dstIsTemp);
    }
    case DirectLRef::Kind::SuperPropByVal: {
      bool dstIsTemp = false;
      uint32_t dst = chooseDst(dstReg, dstIsTemp);
      emitGetByValWithReceiver(dst, lref.objReg, lref.propReg, lref.thisReg);
      return ExprVal::makeReg(dst, dstIsTemp);
    }
    case DirectLRef::Kind::PrivateProp:
      return emitPrivateLoad(lref.objReg, lref.decl, dstReg);
  }
  llvm_unreachable("invalid DirectLRef::Kind");
}

void DirectFuncEmitter::storeLRef(
    const DirectLRef &lref,
    uint32_t valReg,
    bool isDeclInit) {
  switch (lref.kind) {
    case DirectLRef::Kind::Ident:
      emitDeclStore(lref.decl, valReg, isDeclInit);
      return;
    case DirectLRef::Kind::WithIdent:
      emitWithStore(lref.objReg, lref.identName, lref.decl, valReg, isDeclInit);
      return;
    case DirectLRef::Kind::MemberById:
      emitPropPutById(lref.objReg, valReg, lref.propId, /* tryPut */ false);
      return;
    case DirectLRef::Kind::MemberByVal:
      if (strictMode_) {
        emitPutByValStrict(lref.objReg, lref.propReg, valReg);
      } else {
        emitPutByValLoose(lref.objReg, lref.propReg, valReg);
      }
      return;
    case DirectLRef::Kind::SuperPropById: {
      uint32_t keyReg = allocTemp();
      emitLoadConstStringByID(keyReg, modCtx_.getOrAddStringID(lref.propName));
      emitPutByValWithReceiver(
          lref.objReg, keyReg, valReg, lref.thisReg, strictMode_);
      freeTemp(keyReg);
      return;
    }
    case DirectLRef::Kind::SuperPropByVal:
      emitPutByValWithReceiver(
          lref.objReg, lref.propReg, valReg, lref.thisReg, strictMode_);
      return;
    case DirectLRef::Kind::PrivateProp:
      emitPrivateStore(lref.objReg, lref.decl, valReg);
      return;
  }
}

void DirectFuncEmitter::releaseLRef(const DirectLRef &lref) {
  if (lref.propIsTemp && lref.propReg != kInvalidReg) {
    freeTemp(lref.propReg);
  }
  if (lref.objIsTemp && lref.objReg != kInvalidReg) {
    freeTemp(lref.objReg);
  }
  if (lref.thisIsTemp && lref.thisReg != kInvalidReg) {
    freeTemp(lref.thisReg);
  }
}

uint32_t DirectFuncEmitter::directStoreLocalReg(const sema::Decl *decl) {
  auto it = declStorage_.find(decl);
  if (it == declStorage_.end() ||
      it->second.kind != DeclStorage::Kind::LocalReg ||
      sema::Decl::getKindConstness(decl->kind) !=
          sema::Decl::Constness::Never) {
    return kInvalidReg;
  }
  if (declObeysTDZ(decl)) {
    auto tdzIt = curTdzState_.find(packPhysicalBindingID(it->second));
    if (tdzIt == curTdzState_.end() || tdzIt->second != TdzState::DefInit)
      return kInvalidReg;
  }
  return it->second.index;
}

ExprVal DirectFuncEmitter::genLongAssignmentChain(
    ESTree::AssignmentExpressionNode *ae,
    uint32_t dstReg) {
  auto chain = ESTree::linearizeRight(ae, {"="});
  bool hasNonIdentTarget = false;
  bool hasPatternTarget = false;
  for (ESTree::AssignmentExpressionNode *e : chain) {
    if (llvh::isa<ESTree::PatternNode>(e->_left)) {
      hasNonIdentTarget = true;
      hasPatternTarget = true;
      break;
    }
    if (!llvh::isa<ESTree::IdentifierNode>(e->_left)) {
      hasNonIdentTarget = true;
    }
  }

  LocalMutationSet chainMut;
  if (hasPatternTarget) {
    chainMut = LocalMutationSet::all();
  } else if (hasNonIdentTarget) {
    chainMut = collectLocalMutations(ae);
  }

  struct ChainTarget {
    ESTree::Node *pattern{nullptr};
    DirectLRef lref{};
  };
  llvh::SmallVector<ChainTarget, 16> targets;
  targets.reserve(chain.size());
  for (ESTree::AssignmentExpressionNode *e : chain) {
    ScopedLocChange slc(curLoc_, e->getDebugLoc());
    if (llvh::isa<ESTree::PatternNode>(e->_left)) {
      targets.push_back(ChainTarget{e->_left, {}});
    } else {
      targets.push_back(
          ChainTarget{
              nullptr,
              createLRef(
                  e->_left,
                  llvh::isa<ESTree::IdentifierNode>(e->_left)
                      ? LocalMutationSet{}
                      : chainMut)});
    }
  }

  // An anonymous function gets the name of the innermost target.
  Identifier nameHint = Identifier::getFromPointer(
      ESTree::getNameForAssignedFunction(chain.back()->_left));

  ExprVal rhsVal = genExpr(chain.back()->_right, kNoReg, nameHint);
  if (rhsVal.isMutableLocal()) {
    rhsVal = copyToTemp(rhsVal);
  }
  bool rhsIsTemp = false;
  uint32_t rhsReg = materializeToReg(rhsVal, rhsIsTemp);

  for (size_t i = chain.size(); i > 0; --i) {
    ScopedLocChange slc(curLoc_, chain[i - 1]->getDebugLoc());
    const ChainTarget &t = targets[i - 1];
    if (t.pattern) {
      emitDestructuringStore(t.pattern, rhsReg, /* isDeclInit */ false);
    } else {
      storeLRef(t.lref, rhsReg, /* isDeclInit */ false);
      releaseLRef(t.lref);
    }
  }

  if (dstReg != kNoReg && rhsReg != dstReg) {
    emitMov(dstReg, rhsReg);
    if (rhsIsTemp)
      freeTemp(rhsReg);
    return ExprVal::makeReg(dstReg, /* isTemp */ false);
  }
  return ExprVal::makeReg(rhsReg, rhsIsTemp);
}

ExprVal DirectFuncEmitter::genAssignmentExpr(
    ESTree::AssignmentExpressionNode *ae,
    uint32_t dstReg) {
  llvh::StringRef opStr = ae->_operator->str();
  auto rhsMutationsFor = [&]() -> LocalMutationSet {
    return llvh::isa<ESTree::IdentifierNode>(ae->_left)
        ? LocalMutationSet{}
        : collectLocalMutations(ae->_right);
  };

  if (opStr == "=") {
    // Keep the destination-driven fast path for short chains within a
    // cumulative 64-frame budget; switch to iterative lowering for deeper or
    // nested chains so 30,000-link `=` chains stay O(1) C++ stack depth.
    constexpr uint32_t kMaxRecursiveAssignBudget = 64;
    if (auto *rhsAssign =
            llvh::dyn_cast<ESTree::AssignmentExpressionNode>(ae->_right);
        rhsAssign && rhsAssign->_operator == kw_.identAssign) {
      uint32_t probeLen = 2;
      for (ESTree::Node *cur = rhsAssign->_right;
           assignRecursionDepth_ + probeLen <= kMaxRecursiveAssignBudget;
           ++probeLen) {
        auto *nextAssign =
            llvh::dyn_cast_or_null<ESTree::AssignmentExpressionNode>(cur);
        if (!nextAssign || nextAssign->_operator != kw_.identAssign)
          break;
        cur = nextAssign->_right;
      }
      if (assignRecursionDepth_ + probeLen > kMaxRecursiveAssignBudget) {
        return genLongAssignmentChain(ae, dstReg);
      }
    }

    struct AssignDepthGuard {
      uint32_t &depth;
      explicit AssignDepthGuard(uint32_t &d) : depth(d) {
        ++depth;
      }
      ~AssignDepthGuard() {
        --depth;
      }
    } assignDepthGuard{assignRecursionDepth_};

    // Destructuring assignment: `[a, b] = rhs` or `({a, b} = rhs)`.
    if (llvh::isa<ESTree::PatternNode>(ae->_left)) {
      // Hold RHS in a dedicated temp so destructuring stores cannot overwrite
      // the assignment expression's result value (e.g. `[x] = [1]` or `x = ([x]
      // = [1])`).
      ExprVal rhsVal = genExpr(ae->_right);
      if (rhsVal.isMutableLocal()) {
        rhsVal = copyToTemp(rhsVal);
      }
      bool rhsIsTemp = false;
      uint32_t rhsReg = materializeToReg(rhsVal, rhsIsTemp);
      emitDestructuringStore(ae->_left, rhsReg, /* isDeclInit */ false);
      if (dstReg != kNoReg && rhsReg != dstReg) {
        emitMov(dstReg, rhsReg);
        if (rhsIsTemp)
          freeTemp(rhsReg);
        return ExprVal::makeReg(dstReg, /* isTemp */ false);
      }
      return ExprVal::makeReg(rhsReg, rhsIsTemp);
    }

    // Fast destination-driven path when assigning directly to a mutable,
    // already-initialized local register (`x = a + b` -> `Add r_x, r_a, r_b`).
    if (auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(ae->_left)) {
      const sema::Decl *decl = semCtx_.getExpressionDecl(id);
      assert(decl && "assignment LHS identifier must have resolved Decl");
      Identifier nameHint =
          Identifier::getFromPointer(ESTree::getNameForAssignedFunction(id));

      const uint32_t localReg =
          id->isBehindWith() ? kInvalidReg : directStoreLocalReg(decl);
      if (localReg != kInvalidReg) {
        ExprVal rhsVal = genExpr(ae->_right, localReg, nameHint);
        if (rhsVal.kind != ExprVal::Kind::Reg || rhsVal.reg != localReg) {
          emitMaterializeInto(rhsVal, localReg);
          releaseVal(rhsVal);
        }
        if (dstReg != kNoReg && dstReg != localReg) {
          emitMov(dstReg, localReg);
          return ExprVal::makeReg(dstReg, /* isTemp */ false);
        }
        return ExprVal::makeReg(localReg, /* isTemp */ false);
      }
    }

    DirectLRef lref = createLRef(ae->_left, rhsMutationsFor());
    Identifier nameHint = Identifier::getFromPointer(
        ESTree::getNameForAssignedFunction(ae->_left));
    const uint32_t rhsDst =
        (dstReg != kNoReg && !isUserLocalReg(dstReg)) ? dstReg : kNoReg;
    ExprVal rhsVal = genExpr(ae->_right, rhsDst, nameHint);
    bool rhsIsTemp = false;
    uint32_t rhsReg = materializeToReg(rhsVal, rhsIsTemp, rhsDst);
    storeLRef(lref, rhsReg, /* isDeclInit */ false);
    releaseLRef(lref);
    if (dstReg != kNoReg && rhsReg != dstReg) {
      emitMov(dstReg, rhsReg);
      if (rhsIsTemp)
        freeTemp(rhsReg);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
    return ExprVal::makeReg(rhsReg, rhsIsTemp);
  }

  // Logical assignment: &&=, ||=, ??=.
  if (opStr == "&&=" || opStr == "||=" || opStr == "\?\?=") {
    DirectLRef lref = createLRef(ae->_left, rhsMutationsFor());
    Identifier nameHint = Identifier::getFromPointer(
        ESTree::getNameForAssignedFunction(ae->_left));

    const bool useTempRes = (dstReg == kNoReg || isUserLocalReg(dstReg));
    uint32_t resReg = useTempRes ? allocTemp() : dstReg;

    ExprVal lhsVal = loadLRef(lref, resReg);
    if (lhsVal.kind != ExprVal::Kind::Reg || lhsVal.reg != resReg) {
      emitMaterializeInto(lhsVal, resReg);
      releaseVal(lhsVal);
    }

    TdzStateMap preRhsTdz = curTdzState_;
    DirectLabel endLabel;
    if (opStr == "&&=") {
      emitCondJmp1(JmpFalseOp, JmpFalseLongOp, endLabel, resReg);
    } else if (opStr == "||=") {
      emitCondJmp1(JmpTrueOp, JmpTrueLongOp, endLabel, resReg);
    } else {
      bool nullIsTemp = false;
      uint32_t nullReg = getConstReg(ExprVal::makeNull(), nullIsTemp);
      emitCondJmp2(JNotEqualOp, JNotEqualLongOp, endLabel, resReg, nullReg);
      if (nullIsTemp)
        freeTemp(nullReg);
    }

    ExprVal rhsVal = genExpr(ae->_right, resReg, nameHint);
    if (rhsVal.kind != ExprVal::Kind::Reg || rhsVal.reg != resReg) {
      emitMaterializeInto(rhsVal, resReg);
      releaseVal(rhsVal);
    }
    storeLRef(lref, resReg, /* isDeclInit */ false);
    joinTdzState(curTdzState_, preRhsTdz);
    bindLabel(endLabel);
    releaseLRef(lref);

    if (dstReg != kNoReg && resReg != dstReg) {
      emitMov(dstReg, resReg);
      freeTemp(resReg);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
    return ExprVal::makeReg(resReg, useTempRes);
  }

  // Compound arithmetic/bitwise assignment (`+=`, `-=`, etc.).
  DirectLRef lref = createLRef(ae->_left, rhsMutationsFor());
  ExprVal oldVal = loadLRef(lref);
  if (laterMayClobber(oldVal, ae->_right)) {
    oldVal = copyToTemp(oldVal);
  }
  bool oldIsTemp = false;
  uint32_t oldReg = materializeToReg(oldVal, oldIsTemp);

  ExprVal rhsVal = genExpr(ae->_right);
  bool rhsIsTemp = false;
  uint32_t rhsReg = materializeToReg(rhsVal, rhsIsTemp);

  // A register local that is already initialized takes the result directly:
  // the operator reads its operands before writing, and a throwing operator
  // leaves the register unchanged.
  const uint32_t localReg = lref.kind == DirectLRef::Kind::Ident
      ? directStoreLocalReg(lref.decl)
      : kInvalidReg;
  const bool useTempRes =
      localReg == kInvalidReg && (dstReg == kNoReg || isUserLocalReg(dstReg));
  uint32_t resReg = localReg != kInvalidReg ? localReg
      : useTempRes                          ? allocTemp()
                                            : dstReg;
  emitBinaryOp(compoundAssignToBinaryOp(opStr), resReg, oldReg, rhsReg);

  if (rhsIsTemp)
    freeTemp(rhsReg);
  if (oldIsTemp)
    freeTemp(oldReg);

  if (localReg == kInvalidReg)
    storeLRef(lref, resReg, /* isDeclInit */ false);
  releaseLRef(lref);
  if (dstReg != kNoReg && resReg != dstReg) {
    emitMov(dstReg, resReg);
    if (useTempRes)
      freeTemp(resReg);
    return ExprVal::makeReg(dstReg, /* isTemp */ false);
  }
  return ExprVal::makeReg(resReg, useTempRes);
}

ExprVal DirectFuncEmitter::genUpdateExpr(
    ESTree::UpdateExpressionNode *ue,
    uint32_t dstReg,
    bool resultUnused) {
  const bool isInc = (ue->_operator == kw_.identPlusPlus);
  const bool isPrefix = ue->_prefix;

  DirectLRef lref = createLRef(ue->_argument, LocalMutationSet{});

  // Fast path when updating a mutable, TDZ-ready same-function LocalReg
  // directly: emit Inc/Dec straight into localReg without a redundant temp +
  // Mov (and when resultUnused is true, postfix behaves identically to prefix).
  const uint32_t directLocalReg = lref.kind == DirectLRef::Kind::Ident
      ? directStoreLocalReg(lref.decl)
      : kInvalidReg;

  if (directLocalReg != kInvalidReg) {
    if (isPrefix || resultUnused) {
      // Inc/Dec reads src before writing dst in both interpreter fast/slow
      // paths and wide-mode spilling, so in-place update is safe.
      if (isInc) {
        emitInc(directLocalReg, directLocalReg);
      } else {
        emitDec(directLocalReg, directLocalReg);
      }
      if (resultUnused) {
        return ExprVal::makeVoid();
      }
      if (dstReg != kNoReg && dstReg != directLocalReg) {
        emitMov(dstReg, directLocalReg);
        return ExprVal::makeReg(dstReg, /* isTemp */ false);
      }
      return ExprVal::makeReg(directLocalReg, /* isTemp */ false);
    }

    // Postfix with used result: ToNumeric saves the old numeric value into
    // retOldReg (guaranteed != directLocalReg because isUserLocalReg is true
    // for directLocalReg), then Inc/Dec updates directLocalReg directly.
    const bool useTempOld = (dstReg == kNoReg || isUserLocalReg(dstReg));
    uint32_t retOldReg = useTempOld ? allocTemp() : dstReg;
    assert(
        (hitWideModeLimit_ || retOldReg != directLocalReg) &&
        "postfix retOldReg must not alias directLocalReg");
    emitToNumeric(retOldReg, directLocalReg);
    if (isInc) {
      emitInc(directLocalReg, retOldReg);
    } else {
      emitDec(directLocalReg, retOldReg);
    }
    if (dstReg != kNoReg && retOldReg != dstReg) {
      emitMov(dstReg, retOldReg);
      freeTemp(retOldReg);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
    return ExprVal::makeReg(retOldReg, useTempOld);
  }

  ExprVal oldVal = loadLRef(lref);
  bool oldIsTemp = false;
  uint32_t oldReg = materializeToReg(oldVal, oldIsTemp);

  if (isPrefix || resultUnused) {
    const bool useTempRes = (dstReg == kNoReg || isUserLocalReg(dstReg));
    uint32_t resReg = useTempRes ? allocTemp() : dstReg;
    if (isInc) {
      emitInc(resReg, oldReg);
    } else {
      emitDec(resReg, oldReg);
    }
    if (oldIsTemp)
      freeTemp(oldReg);
    storeLRef(lref, resReg, /* isDeclInit */ false);
    releaseLRef(lref);
    if (resultUnused) {
      if (useTempRes)
        freeTemp(resReg);
      return ExprVal::makeVoid();
    }
    if (dstReg != kNoReg && resReg != dstReg) {
      emitMov(dstReg, resReg);
      freeTemp(resReg);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
    return ExprVal::makeReg(resReg, useTempRes);
  }

  // Postfix: convert original value via ToNumeric into a separate register so
  // storing the updated value cannot overwrite the returned old value.
  const bool useTempOld = (dstReg == kNoReg || isUserLocalReg(dstReg));
  uint32_t retOldReg = useTempOld ? allocTemp() : dstReg;
  emitToNumeric(retOldReg, oldReg);
  if (oldIsTemp)
    freeTemp(oldReg);

  uint32_t updatedReg = allocTemp();
  if (isInc) {
    emitInc(updatedReg, retOldReg);
  } else {
    emitDec(updatedReg, retOldReg);
  }
  storeLRef(lref, updatedReg, /* isDeclInit */ false);
  freeTemp(updatedReg);
  releaseLRef(lref);

  if (dstReg != kNoReg && retOldReg != dstReg) {
    emitMov(dstReg, retOldReg);
    freeTemp(retOldReg);
    return ExprVal::makeReg(dstReg, /* isTemp */ false);
  }
  return ExprVal::makeReg(retOldReg, useTempOld);
}

ExprVal DirectFuncEmitter::genSuperCallExpr(
    ESTree::CallExpressionNode *call,
    uint32_t dstReg) {
  assert(
      llvh::isa<ESTree::SuperNode>(call->_callee) &&
      "genSuperCallExpr requires SuperNode callee");
  assert(
      curCapturedState_.clsConstructorSlot.isValid() &&
      "super() requires valid clsConstructorSlot");
  assert(
      curCapturedState_.thisSlot.isValid() &&
      "super() requires valid thisSlot");

  // 1. Capture new.target and resolve parent constructor via LoadParentNoTraps.
  uint32_t ntReg = allocTemp();
  emitLoadNewTarget(ntReg);

  bool ctorEnvIsTemp = false;
  uint32_t ctorEnvReg = loadEnvRegForDepth(
      curCapturedState_.clsConstructorSlot.envDepth, ctorEnvIsTemp);
  uint32_t ctorReg = allocTemp();
  emitLoadFromEnv(
      ctorReg, ctorEnvReg, curCapturedState_.clsConstructorSlot.slot);
  if (ctorEnvIsTemp)
    freeTemp(ctorEnvReg);

  uint32_t calleeReg = allocTemp();
  emitLoadParentNoTraps(calleeReg, ctorReg);
  freeTemp(ctorReg);

  // Hold superRes in a temp when dstReg is a user-local register so a throwing
  // ThrowIfThisInitialized or field initializer cannot corrupt that local.
  const bool useTempRes = (dstReg == kNoReg || isUserLocalReg(dstReg));
  uint32_t superResReg = useTempRes ? allocTemp() : dstReg;

  // 2. Evaluate arguments BEFORE CreateThisForSuper (ES spec 13.3.7.1).
  if (hasSpreadElement(call->_arguments)) {
    bool arrIsTemp = false;
    uint32_t argsArr = kInvalidReg;
    {
      ScopedExcludeFromSpill excludeRes(*this, superResReg);
      argsArr = genArrayFromNodeList(call->_arguments, kNoReg, arrIsTemp);
    }
    uint32_t createdThis = allocTemp();
    emitCreateThisForSuper(createdThis, calleeReg, ntReg);
    uint32_t applyArgs[4] = {calleeReg, argsArr, createdThis, ntReg};
    emitBuiltinCall(
        superResReg,
        BuiltinMethod::HermesBuiltin_applyWithNewTarget,
        applyArgs);
    freeTemp(createdThis);
    if (arrIsTemp)
      freeTemp(argsArr);
  } else {
    llvh::SmallVector<ESTree::Node *, 4> argNodes;
    for (ESTree::Node &arg : call->_arguments) {
      argNodes.push_back(&arg);
    }
    llvh::SmallVector<LocalMutationSet, 4> suffixMutations;
    collectSuffixMutations(argNodes, suffixMutations);
    llvh::SmallVector<ExprVal, 4> argVals;
    argVals.reserve(argNodes.size());
    {
      ScopedExcludeFromSpill excludeRes(*this, superResReg);
      for (size_t i = 0; i < argNodes.size(); ++i) {
        ExprVal av = genExpr(argNodes[i]);
        if (suffixMutations[i + 1].mayClobber(av)) {
          av = copyToTemp(av);
        }
        argVals.push_back(av);
      }
    }

    uint32_t createdThis = allocTemp();
    emitCreateThisForSuper(createdThis, calleeReg, ntReg);

    const uint32_t argCount = 1 + static_cast<uint32_t>(argVals.size());
    if (argCount > maxCallArgs_) {
      maxCallArgs_ = argCount;
    }
    {
      offset_t loc = emitMovLong(0, createdThis);
      callArgFixups_.push_back({loc + 1, 0});
    }
    uint32_t constScratch = kInvalidReg;
    for (uint32_t i = 0; i < argVals.size(); ++i) {
      uint32_t srcReg = kInvalidReg;
      if (argVals[i].kind == ExprVal::Kind::Reg ||
          argVals[i].kind == ExprVal::Kind::This) {
        srcReg = argVals[i].reg;
      } else if (uint32_t cached = tryGetCachedConstReg(argVals[i]);
                 cached != kInvalidReg) {
        srcReg = cached;
      } else {
        if (constScratch == kInvalidReg)
          constScratch = allocTemp();
        emitMaterializeInto(argVals[i], constScratch);
        srcReg = constScratch;
      }
      offset_t loc = emitMovLong(0, srcReg);
      callArgFixups_.push_back({loc + 1, i + 1});
    }
    if (constScratch != kInvalidReg) {
      freeTemp(constScratch);
    }

    uint32_t callRes = allocTemp();
    emitCallWithNewTarget(callRes, calleeReg, ntReg, argCount);
    emitSelectObject(superResReg, createdThis, callRes);

    freeTemp(callRes);
    freeTemp(createdThis);
    for (size_t i = argVals.size(); i > 0; --i) {
      releaseVal(argVals[i - 1]);
    }
  }

  freeTemp(calleeReg);
  freeTemp(ntReg);

  // 3. Guard double super() initialization and bind `this`.
  bool thisEnvIsTemp = false;
  uint32_t thisEnvReg =
      loadEnvRegForDepth(curCapturedState_.thisSlot.envDepth, thisEnvIsTemp);
  uint32_t curThis = allocTemp();
  emitLoadFromEnv(curThis, thisEnvReg, curCapturedState_.thisSlot.slot);
  emitThrowIfThisInitialized(curThis);
  freeTemp(curThis);
  emitStoreToEnv(thisEnvReg, curCapturedState_.thisSlot.slot, superResReg);
  if (thisEnvIsTemp)
    freeTemp(thisEnvReg);

  // 4. Run instance elements initializer if the class declares instance fields
  //    or private methods/accessors.
  if (curCapturedState_.clsInstElemInitSlot.isValid()) {
    emitCallInstanceElementsInit(superResReg);
  }

  if (dstReg != kNoReg && superResReg != dstReg) {
    emitMov(dstReg, superResReg);
    freeTemp(superResReg);
    return ExprVal::makeReg(dstReg, /* isTemp */ false);
  }
  return ExprVal::makeReg(superResReg, useTempRes);
}

bool DirectFuncEmitter::tryGenStaticMathImul(
    ESTree::CallExpressionNode *call,
    uint32_t dstReg,
    ExprVal &outVal) {
  if (!context_.getOptimizationSettings().staticBuiltins)
    return false;
  if (hasSpreadElement(call->_arguments))
    return false;

  auto *mem = llvh::dyn_cast<ESTree::MemberExpressionNode>(call->_callee);
  if (!mem || mem->_computed)
    return false;
  auto *mathId = llvh::dyn_cast<ESTree::IdentifierNode>(mem->_object);
  auto *propId = llvh::dyn_cast<ESTree::IdentifierNode>(mem->_property);
  if (!mathId || !propId || mathId->isBehindWith() ||
      mathId->_name != modCtx_.identMath ||
      propId->_name != modCtx_.identImul) {
    return false;
  }

  const sema::Decl *mathDecl = semCtx_.getExpressionDecl(mathId);
  if (!mathDecl ||
      (mathDecl->kind != sema::Decl::Kind::UndeclaredGlobalProperty &&
       mathDecl->kind != sema::Decl::Kind::GlobalProperty)) {
    return false;
  }

  llvh::SmallVector<ESTree::Node *, 4> argNodes;
  for (ESTree::Node &arg : call->_arguments) {
    argNodes.push_back(&arg);
  }

  if (argNodes.empty()) {
    if (dstReg != kNoReg) {
      emitLoadConstZero(dstReg);
      outVal = ExprVal::makeReg(dstReg, /* isTemp */ false);
    } else {
      outVal = ExprVal::makeNumber(0.0);
    }
    return true;
  }

  llvh::SmallVector<LocalMutationSet, 4> suffixMutations;
  collectSuffixMutations(argNodes, suffixMutations);

  ExprVal lhsVal = genExpr(argNodes[0]);
  if (suffixMutations[1].mayClobber(lhsVal)) {
    lhsVal = copyToTemp(lhsVal);
  }

  ExprVal rhsVal = ExprVal::makeNumber(0.0);
  if (argNodes.size() >= 2) {
    rhsVal = genExpr(argNodes[1]);
    if (suffixMutations[2].mayClobber(rhsVal)) {
      rhsVal = copyToTemp(rhsVal);
    }
    for (size_t i = 2; i < argNodes.size(); ++i) {
      genExprVoid(argNodes[i]);
    }
  }

  bool lhsIsTemp = false;
  uint32_t lhsReg = materializeToReg(lhsVal, lhsIsTemp);
  bool rhsIsTemp = false;
  uint32_t rhsReg = materializeToReg(rhsVal, rhsIsTemp);

  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);
  emitImul(dst, lhsReg, rhsReg);

  if (rhsIsTemp)
    freeTemp(rhsReg);
  if (lhsIsTemp)
    freeTemp(lhsReg);
  outVal = ExprVal::makeReg(dst, dstIsTemp);
  return true;
}

ExprVal DirectFuncEmitter::genSHBuiltin(
    ESTree::CallExpressionNode *call,
    ESTree::IdentifierNode *builtin,
    uint32_t dstReg) {
  if (builtin->_name == kw_.identCall) {
    if (call->_arguments.size() < 2) {
      stageError(
          call->getSourceRange(),
          "SH builtin 'call' requires at least 2 arguments");
      return ExprVal::makeUndefined();
    }
    llvh::SmallVector<ESTree::Node *, 4> argNodes;
    argNodes.reserve(call->_arguments.size());
    for (ESTree::Node &arg : call->_arguments) {
      if (llvh::isa<ESTree::SpreadElementNode>(&arg)) {
        stageError(
            call->getSourceRange(),
            "unsupported spread argument in $SHBuiltin.call");
        return ExprVal::makeUndefined();
      }
      argNodes.push_back(&arg);
    }

    llvh::SmallVector<LocalMutationSet, 4> suffixMutations;
    collectSuffixMutations(argNodes, suffixMutations);

    ExprVal calleeVal = genExpr(argNodes[0]);
    if (suffixMutations[1].mayClobber(calleeVal)) {
      calleeVal = copyToTemp(calleeVal);
    }
    bool calleeIsTemp = false;
    uint32_t calleeReg = materializeToReg(calleeVal, calleeIsTemp);

    ExprVal thisVal = genExpr(argNodes[1]);
    if (suffixMutations[2].mayClobber(thisVal)) {
      thisVal = copyToTemp(thisVal);
    }
    bool thisIsTemp = false;
    uint32_t thisReg = materializeToReg(thisVal, thisIsTemp);

    llvh::SmallVector<ExprVal, 4> callArgs;
    callArgs.reserve(argNodes.size() - 2);
    for (size_t i = 2; i < argNodes.size(); ++i) {
      ExprVal av = genExpr(argNodes[i]);
      if (suffixMutations[i + 1].mayClobber(av)) {
        av = copyToTemp(av);
      }
      callArgs.push_back(av);
    }

    // Allocate dst strictly after evaluating all operands so an unwritten temp
    // never spans a yield/await suspension point inside arguments.
    bool dstIsTemp = false;
    uint32_t dst = chooseDst(dstReg, dstIsTemp);
    emitCallSequenceVals(dst, calleeReg, thisReg, callArgs);
    for (size_t i = callArgs.size(); i > 0; --i) {
      releaseVal(callArgs[i - 1]);
    }
    if (thisIsTemp)
      freeTemp(thisReg);
    if (calleeIsTemp)
      freeTemp(calleeReg);
    return ExprVal::makeReg(dst, dstIsTemp);
  }
  if (builtin->_name == kw_.identCNull) {
    ExprVal v = ExprVal::makeNumber(0.0);
    if (dstReg != kNoReg) {
      emitMaterializeInto(v, dstReg);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
    return v;
  }
  if (builtin->_name == kw_.identExternC) {
    stageError(
        call->getSourceRange(), "extern_c cannot be used in legacy mode");
    return ExprVal::makeUndefined();
  }
  if (builtin->_name == kw_.identModuleFactory) {
    assert(
        call->_arguments.size() == 2 &&
        "Ensured by checks in SemanticResolver.");
    auto it = call->_arguments.begin();
    ++it;
    return genExpr(&*it, dstReg);
  }
  if (builtin->_name == kw_.identExport) {
    return ExprVal::makeUndefined();
  }
  if (builtin->_name == kw_.identImport) {
    if (call->_arguments.size() != 3) {
      stageError(
          call->getSourceRange(),
          "$SHBuiltin.import with two arguments is only allowed inside "
          "$SHBuiltin.export");
      return ExprVal::makeUndefined();
    }
    auto it = call->_arguments.begin();
    ++it;
    ++it;
    return genExpr(&*it, dstReg);
  }
  if (builtin->_name == kw_.identFastArrayPop) {
    if (call->_arguments.size() != 2) {
      stageError(
          call->getSourceRange(),
          "fastArrayPop requires exactly two arguments");
    } else {
      stageError(
          call->getSourceRange(),
          "fastArrayPop cannot be used in untyped mode");
    }
    return ExprVal::makeUndefined();
  }
  if (builtin->_name == kw_.identFastArrayLength ||
      builtin->_name == kw_.identObjectKeys ||
      builtin->_name == kw_.identObjectValues ||
      builtin->_name == kw_.identObjectEntries) {
    llvh::StringRef name = builtin->_name->str();
    if (call->_arguments.size() != 1) {
      stageError(
          call->getSourceRange(),
          llvh::Twine(name) + " requires exactly one argument");
    } else {
      stageError(
          call->getSourceRange(),
          llvh::Twine(name) + " cannot be used in untyped mode");
    }
    return ExprVal::makeUndefined();
  }

  if (builtin->_name == kw_.identGetAsyncGeneratorPrototype) {
    // The builtin uses the function that calls it.
    if (!semInfo_->isAsyncGenerator) {
      stageError(
          call->getSourceRange(),
          "getAsyncGeneratorPrototype must be called by an async generator "
          "function");
      return ExprVal::makeUndefined();
    }
    if (!call->_arguments.empty()) {
      stageError(
          call->getSourceRange(),
          "getAsyncGeneratorPrototype takes no arguments");
      return ExprVal::makeUndefined();
    }
    bool dstIsTemp = false;
    uint32_t dst = chooseDst(dstReg, dstIsTemp);
    emitBuiltinCallVals(
        dst, BuiltinMethod::HermesBuiltin_getAsyncGeneratorPrototype, {});
    return ExprVal::makeReg(dst, dstIsTemp);
  }

  if (builtin->_name == kw_.identCreateSuppressedError) {
    if (call->_arguments.size() != 2) {
      stageError(
          call->getSourceRange(),
          "createSuppressedError requires exactly two arguments");
      return ExprVal::makeUndefined();
    }
    // Copy the first argument if the second one could change it.
    ExprVal errorVal = genExpr(&call->_arguments.front());
    if (errorVal.isMutableLocal())
      errorVal = copyToTemp(errorVal);
    ExprVal suppressedVal = genExpr(&call->_arguments.back());
    bool dstIsTemp = false;
    uint32_t dst = chooseDst(dstReg, dstIsTemp);
    emitBuiltinCallVals(
        dst,
        BuiltinMethod::HermesBuiltin_createSuppressedError,
        {errorVal, suppressedVal});
    releaseVal(suppressedVal);
    releaseVal(errorVal);
    return ExprVal::makeReg(dst, dstIsTemp);
  }

  stageError(call->getSourceRange(), "unknown SH builtin call");
  return ExprVal::makeUndefined();
}

ExprVal DirectFuncEmitter::genCallExpr(
    ESTree::CallExpressionNode *call,
    uint32_t dstReg) {
  if (llvh::isa<ESTree::SuperNode>(call->_callee)) {
    return genSuperCallExpr(call, dstReg);
  }

  // Check for $SHBuiltin.<name>(...) rewritten by SemanticResolver.
  if (auto *mem = llvh::dyn_cast<ESTree::MemberExpressionNode>(call->_callee);
      mem && !mem->_computed &&
      llvh::isa<ESTree::SHBuiltinNode>(mem->_object)) {
    return genSHBuiltin(
        call, llvh::cast<ESTree::IdentifierNode>(mem->_property), dstReg);
  }

  // Check for direct eval(...) call.
  if (auto *identNode = llvh::dyn_cast<ESTree::IdentifierNode>(call->_callee)) {
    if (identNode->_name == kw_.identEval) {
      return genCallEvalExpr(call, dstReg);
    }
  }

  // Static-builtin Math.imul(...) fast path (elides Math & .imul lookups).
  ExprVal imulVal;
  if (tryGenStaticMathImul(call, dstReg, imulVal)) {
    return imulVal;
  }

  const bool hasSpread = hasSpreadElement(call->_arguments);
  llvh::SmallVector<ESTree::Node *, 4> argNodes;
  for (ESTree::Node &arg : call->_arguments) {
    argNodes.push_back(&arg);
  }
  llvh::SmallVector<LocalMutationSet, 4> suffixMutations;
  collectSuffixMutations(argNodes, suffixMutations);
  const LocalMutationSet &argMutations = suffixMutations[0];

  uint32_t thisReg = kInvalidReg;
  bool thisIsTemp = false;
  uint32_t calleeReg = kInvalidReg;
  bool calleeIsTemp = false;
  ESTree::IdentifierNode *plainMemberPropId = nullptr;

  if (auto *mem = llvh::dyn_cast<ESTree::MemberExpressionNode>(call->_callee)) {
    if (llvh::isa<ESTree::SuperNode>(mem->_object)) {
      emitSuperMemberCalleeAndThis(
          mem, calleeReg, calleeIsTemp, thisReg, thisIsTemp);
    } else {
      const bool isPrivProp =
          !mem->_computed && llvh::isa<ESTree::PrivateNameNode>(mem->_property);
      ExprVal objVal = genExpr(mem->_object);
      if ((objVal.isMutableLocal() && isPrivProp) ||
          (mem->_computed && laterMayClobber(objVal, mem->_property)) ||
          argMutations.mayClobber(objVal)) {
        objVal = copyToTemp(objVal);
      }
      thisReg = materializeToReg(objVal, thisIsTemp);

      calleeIsTemp = true;
      if (!mem->_computed) {
        calleeReg = allocTemp();
        if (auto *pn =
                llvh::dyn_cast<ESTree::PrivateNameNode>(mem->_property)) {
          auto *pnId = llvh::cast<ESTree::IdentifierNode>(pn->_id);
          const sema::Decl *decl = semCtx_.getExpressionDecl(pnId);
          assert(decl && sema::Decl::isKindPrivateName(decl->kind));
          ExprVal pv = emitPrivateLoad(thisReg, decl, calleeReg);
          if (pv.kind != ExprVal::Kind::Reg || pv.reg != calleeReg) {
            emitMaterializeInto(pv, calleeReg);
            releaseVal(pv);
          }
        } else {
          auto *propId = llvh::cast<ESTree::IdentifierNode>(mem->_property);
          plainMemberPropId = propId;
          emitPropGetById(
              calleeReg,
              thisReg,
              modCtx_.getOrAddIdentifierID(propId->_name),
              /* tryGet */ false);
        }
      } else {
        ExprVal constProp;
        uint8_t idx = 0;
        if (tryEvalConstExpr(mem->_property, constProp) &&
            constProp.constKind == ExprVal::ConstKind::Number &&
            isUInt8Index(constProp.numVal, idx)) {
          calleeReg = allocTemp();
          emitGetByIndex(calleeReg, thisReg, idx);
        } else {
          ExprVal propVal = genExpr(mem->_property);
          bool propIsTemp = false;
          uint32_t propReg = materializeToReg(propVal, propIsTemp);
          calleeReg = allocTemp();
          emitGetByVal(calleeReg, thisReg, propReg);
          if (propIsTemp)
            freeTemp(propReg);
        }
      }
    }
  } else if (
      auto *ome =
          llvh::dyn_cast<ESTree::OptionalMemberExpressionNode>(call->_callee)) {
    ExprVal calleeVal = genOptionalMemberExpr(
        ome,
        /* shortCircuit */ nullptr,
        /* isDelete */ false,
        &thisReg,
        &thisIsTemp,
        kNoReg);
    if (!thisIsTemp && isUserLocalReg(thisReg) &&
        argMutations.mayMutate(thisReg)) {
      uint32_t tmpThis = allocTemp();
      emitMov(tmpThis, thisReg);
      thisReg = tmpThis;
      thisIsTemp = true;
    }
    if (argMutations.mayClobber(calleeVal)) {
      calleeVal = copyToTemp(calleeVal);
    }
    calleeReg = materializeToReg(calleeVal, calleeIsTemp);
  } else if (ExprVal withCallee;
             tryGenWithCallee(call->_callee, withCallee, thisReg)) {
    thisIsTemp = true;
    calleeReg = materializeToReg(withCallee, calleeIsTemp);
  } else {
    ExprVal calleeVal = genExpr(call->_callee);
    if (argMutations.mayClobber(calleeVal)) {
      calleeVal = copyToTemp(calleeVal);
    }
    calleeReg = materializeToReg(calleeVal, calleeIsTemp);
    thisReg = getConstReg(ExprVal::makeUndefined(), thisIsTemp);
  }

  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);

  if (hasSpread) {
    bool arrIsTemp = false;
    uint32_t argsArr = kInvalidReg;
    {
      ScopedExcludeFromSpill excludeDst(*this, dst);
      argsArr = genArrayFromNodeList(call->_arguments, kNoReg, arrIsTemp);
    }
    uint32_t applyArgs[3] = {calleeReg, argsArr, thisReg};
    emitBuiltinCall(dst, BuiltinMethod::HermesBuiltin_apply, applyArgs);
    if (arrIsTemp)
      freeTemp(argsArr);
  } else if (
      plainMemberPropId && plainMemberPropId->_name == modCtx_.identApply &&
      argNodes.size() == 2 && !isArrowLike_ && !isGeneratorInner() &&
      !isGlobalProgram_ && !isEval_ && funcKind_ == DirectFuncKind::Regular &&
      !debugMode_ && !semInfo_->containsArrowFunctionsUsingArguments &&
      !(semInfo_->getParameterScope() &&
        semInfo_->getParameterScope()->localEval) &&
      !(semInfo_->getFunctionBodyScope() &&
        semInfo_->getFunctionBodyScope()->localEval) &&
      llvh::isa<ESTree::IdentifierNode>(argNodes[1]) && [&]() {
        auto *arg1Id = llvh::cast<ESTree::IdentifierNode>(argNodes[1]);
        const sema::Decl *arg1Decl = semCtx_.getExpressionDecl(arg1Id);
        return arg1Decl && !arg1Id->isBehindWith() &&
            arg1Decl->special == sema::Decl::Special::Arguments &&
            !useCapturedArguments(arg1Decl) && arg1Decl->scope &&
            arg1Decl->scope->parentFunction == semInfo_;
      }()) {
    assert(argsReg_ != kInvalidReg && "argsReg_ must be allocated");
    // Syntactic fn.apply(thisVal, arguments) fast path: evaluate arg0 once
    // before branching, avoiding arguments reification when argsReg_ is still
    // undefined and callee is Function.prototype.apply.
    ExprVal arg0Val = genExpr(argNodes[0]);
    bool arg0IsTemp = false;
    uint32_t arg0Reg = materializeToReg(arg0Val, arg0IsTemp);

    bool undefIsTemp = false;
    uint32_t undefReg = getConstReg(ExprVal::makeUndefined(), undefIsTemp);

    DirectLabel slowLabel;
    DirectLabel doneLabel;
    emitJStrictNotEqualTo(slowLabel, argsReg_, undefReg);
    if (undefIsTemp)
      freeTemp(undefReg);
    emitJmpBuiltinIsNotTo(
        slowLabel,
        BuiltinMethod::HermesBuiltin_functionPrototypeApply,
        calleeReg);

    uint32_t applyArgs[2] = {thisReg, arg0Reg};
    emitBuiltinCall(
        dst, BuiltinMethod::HermesBuiltin_applyArguments, applyArgs);
    emitJmpTo(doneLabel);

    bindLabel(slowLabel);
    if (strictMode_) {
      emitReifyArgumentsStrict(argsReg_);
    } else {
      emitReifyArgumentsLoose(argsReg_);
    }
    ExprVal slowArgs[2] = {
        ExprVal::makeReg(arg0Reg, /* isTemp */ false),
        ExprVal::makeReg(argsReg_, /* isTemp */ false)};
    emitCallSequenceVals(dst, calleeReg, thisReg, slowArgs);

    bindLabel(doneLabel);
    if (arg0IsTemp)
      freeTemp(arg0Reg);
  } else if (
      !debugMode_ && plainMemberPropId &&
      plainMemberPropId->_name == modCtx_.identCall) {
    // Syntactic fn.call(arg0, ...) fast path: evaluate all arguments once,
    // then invoke thisReg directly when callee is Function.prototype.call.
    llvh::SmallVector<ExprVal, 4> argVals;
    argVals.reserve(argNodes.size());
    {
      ScopedExcludeFromSpill excludeDst(*this, dst);
      for (size_t i = 0; i < argNodes.size(); ++i) {
        ExprVal av = genExpr(argNodes[i]);
        if (suffixMutations[i + 1].mayClobber(av)) {
          av = copyToTemp(av);
        }
        argVals.push_back(av);
      }
    }

    DirectLabel slowLabel;
    DirectLabel doneLabel;
    emitJmpBuiltinIsNotTo(
        slowLabel,
        BuiltinMethod::HermesBuiltin_functionPrototypeCall,
        calleeReg);

    if (argVals.empty()) {
      bool fastThisIsTemp = false;
      uint32_t fastThis = getConstReg(ExprVal::makeUndefined(), fastThisIsTemp);
      emitCallSequenceVals(dst, thisReg, fastThis, {});
      if (fastThisIsTemp)
        freeTemp(fastThis);
    } else {
      bool fastThisIsTemp = false;
      uint32_t fastThis = materializeToReg(argVals[0], fastThisIsTemp);
      emitCallSequenceVals(
          dst,
          thisReg,
          fastThis,
          llvh::ArrayRef<ExprVal>(argVals).drop_front(1));
      if (fastThisIsTemp && !argVals[0].isTemp)
        freeTemp(fastThis);
    }
    emitJmpTo(doneLabel);

    bindLabel(slowLabel);
    emitCallSequenceVals(dst, calleeReg, thisReg, argVals);

    bindLabel(doneLabel);
    for (size_t i = argVals.size(); i > 0; --i) {
      releaseVal(argVals[i - 1]);
    }
  } else {
    llvh::SmallVector<ExprVal, 4> argVals;
    argVals.reserve(argNodes.size());
    {
      ScopedExcludeFromSpill excludeDst(*this, dst);
      for (size_t i = 0; i < argNodes.size(); ++i) {
        ExprVal av = genExpr(argNodes[i]);
        if (suffixMutations[i + 1].mayClobber(av)) {
          av = copyToTemp(av);
        }
        argVals.push_back(av);
      }
    }
    emitCallSequenceVals(dst, calleeReg, thisReg, argVals);
    for (size_t i = argVals.size(); i > 0; --i) {
      releaseVal(argVals[i - 1]);
    }
  }

  if (calleeIsTemp)
    freeTemp(calleeReg);
  if (thisIsTemp)
    freeTemp(thisReg);
  return ExprVal::makeReg(dst, dstIsTemp);
}

ExprVal DirectFuncEmitter::genCallEvalExpr(
    ESTree::CallExpressionNode *call,
    uint32_t dstReg) {
  const bool hasSpread = hasSpreadElement(call->_arguments);
  llvh::SmallVector<ESTree::Node *, 4> argNodes;
  for (ESTree::Node &arg : call->_arguments) {
    argNodes.push_back(&arg);
  }
  llvh::SmallVector<LocalMutationSet, 4> suffixMutations;
  collectSuffixMutations(argNodes, suffixMutations);
  const LocalMutationSet &argMutations = suffixMutations[0];

  // `this` if the callee is found in the object of a `with`.
  uint32_t withThisReg = kInvalidReg;
  ExprVal calleeVal;
  if (!tryGenWithCallee(call->_callee, calleeVal, withThisReg))
    calleeVal = genExpr(call->_callee);
  auto freeWithThis = llvh::make_scope_exit([this, &withThisReg]() {
    if (withThisReg != kInvalidReg)
      freeTemp(withThisReg);
  });
  auto getThisReg = [this, &withThisReg](bool &isTemp) {
    if (withThisReg == kInvalidReg)
      return getConstReg(ExprVal::makeUndefined(), isTemp);
    isTemp = false;
    return withThisReg;
  };
  if (argMutations.mayClobber(calleeVal)) {
    calleeVal = copyToTemp(calleeVal);
  }
  bool calleeIsTemp = false;
  uint32_t calleeReg = materializeToReg(calleeVal, calleeIsTemp);

  if (hasSpread) {
    bool arrIsTemp = false;
    uint32_t argsArr =
        genArrayFromNodeList(call->_arguments, kNoReg, arrIsTemp);

    bool dstIsTemp = false;
    uint32_t dst = chooseDst(dstReg, dstIsTemp);

    uint32_t builtinEvalReg = allocTemp();
    emitGetBuiltinClosure(builtinEvalReg, BuiltinMethod::globalThis_eval);

    DirectLabel callLabel;
    DirectLabel endLabel;
    emitCondJmp2(
        JStrictNotEqualOp,
        JStrictNotEqualLongOp,
        callLabel,
        calleeReg,
        builtinEvalReg);
    freeTemp(builtinEvalReg);

    // Direct eval with spread arguments: extract args[0] if length > 0, else
    // undefined (avoiding Array.prototype[0] lookup on empty spread).
    uint32_t arg0Reg = allocTemp();
    emitLoadConstUndefined(arg0Reg);
    uint32_t lenReg = allocTemp();
    emitPropGetById(
        lenReg,
        argsArr,
        modCtx_.getOrAddIdentifierID(kw_.identLength),
        /* tryGet */ false);
    bool zeroIsTemp = false;
    uint32_t zeroReg = getConstReg(ExprVal::makeNumber(0.0), zeroIsTemp);
    DirectLabel doDirectEval;
    emitCondJmp2(
        JStrictEqualOp, JStrictEqualLongOp, doDirectEval, lenReg, zeroReg);
    if (zeroIsTemp)
      freeTemp(zeroReg);
    freeTemp(lenReg);
    emitGetByIndex(arg0Reg, argsArr, 0);
    bindLabel(doDirectEval);
    emitDirectEval(dst, arg0Reg, strictMode_ ? 1 : 0);
    freeTemp(arg0Reg);
    emitJmpTo(endLabel);

    // Shadowed/replaced eval: call via HermesBuiltin_apply.
    bindLabel(callLabel);
    bool undefThisIsTemp = false;
    uint32_t undefThis = getThisReg(undefThisIsTemp);
    uint32_t applyArgs[3] = {calleeReg, argsArr, undefThis};
    emitBuiltinCall(dst, BuiltinMethod::HermesBuiltin_apply, applyArgs);
    if (undefThisIsTemp)
      freeTemp(undefThis);

    bindLabel(endLabel);
    if (arrIsTemp)
      freeTemp(argsArr);
    if (calleeIsTemp)
      freeTemp(calleeReg);
    return ExprVal::makeReg(dst, dstIsTemp);
  }

  llvh::SmallVector<ExprVal, 4> argVals;
  argVals.reserve(argNodes.size());
  for (size_t i = 0; i < argNodes.size(); ++i) {
    ExprVal av = genExpr(argNodes[i]);
    if (suffixMutations[i + 1].mayClobber(av)) {
      av = copyToTemp(av);
    }
    argVals.push_back(av);
  }

  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);

  // Runtime identity check against globalThis.eval matching ESTreeIRGen.
  uint32_t builtinEvalReg = allocTemp();
  emitGetBuiltinClosure(builtinEvalReg, BuiltinMethod::globalThis_eval);

  DirectLabel callLabel;
  DirectLabel endLabel;
  emitCondJmp2(
      JStrictNotEqualOp,
      JStrictNotEqualLongOp,
      callLabel,
      calleeReg,
      builtinEvalReg);
  freeTemp(builtinEvalReg);

  // Direct eval path.
  if (argVals.empty()) {
    bool undefIsTemp = false;
    uint32_t undefReg = getConstReg(ExprVal::makeUndefined(), undefIsTemp);
    emitDirectEval(dst, undefReg, strictMode_ ? 1 : 0);
    if (undefIsTemp)
      freeTemp(undefReg);
  } else {
    bool arg0IsTemp = false;
    uint32_t arg0Reg = materializeToReg(argVals[0], arg0IsTemp);
    emitDirectEval(dst, arg0Reg, strictMode_ ? 1 : 0);
    if (arg0IsTemp && !argVals[0].isTemp)
      freeTemp(arg0Reg);
  }
  emitJmpTo(endLabel);

  // Shadowed/replaced eval: perform a normal call.
  bindLabel(callLabel);
  bool thisIsTemp = false;
  uint32_t thisReg = getThisReg(thisIsTemp);
  emitCallSequenceVals(dst, calleeReg, thisReg, argVals);
  if (thisIsTemp)
    freeTemp(thisReg);

  bindLabel(endLabel);

  for (size_t i = argVals.size(); i > 0; --i) {
    releaseVal(argVals[i - 1]);
  }
  if (calleeIsTemp)
    freeTemp(calleeReg);
  return ExprVal::makeReg(dst, dstIsTemp);
}

ExprVal DirectFuncEmitter::genNewExpr(
    ESTree::NewExpressionNode *ne,
    uint32_t dstReg) {
  const bool hasSpread = hasSpreadElement(ne->_arguments);
  llvh::SmallVector<ESTree::Node *, 4> argNodes;
  for (ESTree::Node &arg : ne->_arguments) {
    argNodes.push_back(&arg);
  }
  llvh::SmallVector<LocalMutationSet, 4> suffixMutations;
  collectSuffixMutations(argNodes, suffixMutations);
  const LocalMutationSet &argMutations = suffixMutations[0];

  ExprVal calleeVal = genExpr(ne->_callee);
  if (argMutations.mayClobber(calleeVal)) {
    calleeVal = copyToTemp(calleeVal);
  }
  bool calleeIsTemp = false;
  uint32_t calleeReg = materializeToReg(calleeVal, calleeIsTemp);

  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);

  if (hasSpread) {
    // Spread `new C(...args)` -> HermesBuiltin_apply(callee, args) (2 explicit
    // args signals construct mode in hermesBuiltinApply).
    bool arrIsTemp = false;
    uint32_t argsArr = kInvalidReg;
    {
      ScopedExcludeFromSpill excludeDst(*this, dst);
      argsArr = genArrayFromNodeList(ne->_arguments, kNoReg, arrIsTemp);
    }
    uint32_t applyArgs[2] = {calleeReg, argsArr};
    emitBuiltinCall(dst, BuiltinMethod::HermesBuiltin_apply, applyArgs);
    if (arrIsTemp)
      freeTemp(argsArr);
    if (calleeIsTemp)
      freeTemp(calleeReg);
    return ExprVal::makeReg(dst, dstIsTemp);
  }

  // Non-spread `new C(a, b)`:
  // 1. Evaluate all explicit args BEFORE CreateThisForNew so side effects in
  //    arguments (e.g. mutating C.prototype) take effect before prototype read.
  llvh::SmallVector<ExprVal, 4> argVals;
  argVals.reserve(argNodes.size());
  {
    ScopedExcludeFromSpill excludeDst(*this, dst);
    for (size_t i = 0; i < argNodes.size(); ++i) {
      ExprVal av = genExpr(argNodes[i]);
      if (suffixMutations[i + 1].mayClobber(av)) {
        av = copyToTemp(av);
      }
      argVals.push_back(av);
    }
  }

  // 2. Create `this` object for construction.
  uint32_t thisObj = allocTemp();
  uint8_t protoCacheIdx = acquireReadCacheIdx();
  uint32_t shapeIdx = modCtx_.bm.addEmptyObjectShape();
  emitCreateThisForNew(thisObj, calleeReg, protoCacheIdx, shapeIdx);

  // 3. Copy outgoing args (`arg[0] = thisObj`, `arg[1..N] = explicitArgs`).
  const uint32_t argCount = 1 + static_cast<uint32_t>(argVals.size());
  if (argCount > maxCallArgs_) {
    maxCallArgs_ = argCount;
  }
  {
    offset_t loc = emitMovLong(0, thisObj);
    callArgFixups_.push_back({loc + 1, 0});
  }
  uint32_t constScratch = kInvalidReg;
  for (uint32_t i = 0; i < argVals.size(); ++i) {
    uint32_t srcReg = kInvalidReg;
    if (argVals[i].kind == ExprVal::Kind::Reg ||
        argVals[i].kind == ExprVal::Kind::This) {
      srcReg = argVals[i].reg;
    } else if (uint32_t cached = tryGetCachedConstReg(argVals[i]);
               cached != kInvalidReg) {
      srcReg = cached;
    } else {
      if (constScratch == kInvalidReg)
        constScratch = allocTemp();
      emitMaterializeInto(argVals[i], constScratch);
      srcReg = constScratch;
    }
    offset_t loc = emitMovLong(0, srcReg);
    callArgFixups_.push_back({loc + 1, i + 1});
  }
  if (constScratch != kInvalidReg) {
    freeTemp(constScratch);
  }

  // 4. Construct / CallWithNewTargetLong + SelectObject.
  uint32_t retVal = allocTemp();
  if (argCount <= UINT8_MAX) {
    emitConstruct(retVal, calleeReg, argCount);
  } else {
    uint32_t argCountReg = allocTemp();
    emitLoadConstNumber(argCountReg, static_cast<double>(argCount));
    emitCallWithNewTargetLong(retVal, calleeReg, calleeReg, argCountReg);
    freeTemp(argCountReg);
  }
  emitSelectObject(dst, thisObj, retVal);

  freeTemp(retVal);
  freeTemp(thisObj);
  for (size_t i = argVals.size(); i > 0; --i) {
    releaseVal(argVals[i - 1]);
  }
  if (calleeIsTemp)
    freeTemp(calleeReg);
  return ExprVal::makeReg(dst, dstIsTemp);
}

uint32_t DirectFuncEmitter::genArrayFromNodeList(
    ESTree::NodeList &list,
    uint32_t dstReg,
    bool &outIsTemp) {
  uint32_t minElements = 0;
  for (ESTree::Node &e : list) {
    if (!llvh::isa<ESTree::SpreadElementNode>(&e)) {
      ++minElements;
    }
  }

  // Collect the leading prefix of serializable constant elements (stopping at
  // EmptyNode, SpreadElement, undefined, BigInt, non-literal, or UINT16_MAX).
  llvh::SmallVector<DirectLiteralElem, 8> prefixElems;
  auto it = list.begin();
  auto end = list.end();
  while (it != end && prefixElems.size() < UINT16_MAX) {
    ESTree::Node *elemNode = &*it;
    if (llvh::isa<ESTree::EmptyNode>(elemNode) ||
        llvh::isa<ESTree::SpreadElementNode>(elemNode)) {
      break;
    }
    ExprVal cv;
    DirectLiteralElem litElem{};
    if (!tryEvalConstExpr(elemNode, cv) ||
        !constValToLiteralElem(cv, /* allowUndefined */ false, litElem)) {
      break;
    }
    prefixElems.push_back(litElem);
    ++it;
  }

  // Allocate array into an owned register (never directly into a user local
  // until all elements finish evaluating so `a = [1, a]` stays alias-safe!).
  const bool useTempArr = (dstReg == kNoReg || isUserLocalReg(dstReg));
  uint32_t arrReg = useTempArr ? allocTemp() : dstReg;
  const uint32_t sizeHint = std::min<uint32_t>(UINT16_MAX, minElements);

  if (prefixElems.empty()) {
    emitNewArray(arrReg, sizeHint);
  } else {
    uint32_t valOff = modCtx_.bm.appendArrayLiteralBuffer(prefixElems);
    if (valOff <= UINT16_MAX) {
      emitNewArrayWithBuffer(
          arrReg,
          sizeHint,
          static_cast<uint16_t>(prefixElems.size()),
          static_cast<uint16_t>(valOff));
    } else {
      emitNewArrayWithBufferLong(
          arrReg, sizeHint, static_cast<uint16_t>(prefixElems.size()), valOff);
    }
  }

  uint32_t count = static_cast<uint32_t>(prefixElems.size());
  bool seenSpread = false;
  uint32_t nextIdxReg = kInvalidReg;

  for (; it != end; ++it) {
    ESTree::Node *elemNode = &*it;
    if (auto *spread = llvh::dyn_cast<ESTree::SpreadElementNode>(elemNode)) {
      if (!seenSpread) {
        seenSpread = true;
        nextIdxReg = allocTemp();
        emitLoadConstNumber(nextIdxReg, static_cast<double>(count));
      }
      ExprVal argVal = genExpr(spread->_argument);
      bool argIsTemp = false;
      uint32_t argReg = materializeToReg(argVal, argIsTemp);
      uint32_t spreadArgs[3] = {arrReg, argReg, nextIdxReg};
      emitBuiltinCall(
          nextIdxReg, BuiltinMethod::HermesBuiltin_arraySpread, spreadArgs);
      if (argIsTemp)
        freeTemp(argReg);
      continue;
    }

    if (!llvh::isa<ESTree::EmptyNode>(elemNode)) {
      ExprVal elemVal = genExpr(elemNode);
      bool elemIsTemp = false;
      uint32_t elemReg = materializeToReg(elemVal, elemIsTemp);
      if (!seenSpread) {
        if (count <= UINT8_MAX) {
          emitDefineOwnInDenseArray(arrReg, elemReg, count);
        } else if (count < UINT16_MAX) {
          emitDefineOwnInDenseArrayL(arrReg, elemReg, count);
        } else {
          emitDefineOwnByIndex(arrReg, elemReg, count);
        }
      } else {
        emitDefineOwnByVal(arrReg, elemReg, nextIdxReg, /* enumerable */ 1);
      }
      if (elemIsTemp)
        freeTemp(elemReg);
    }

    if (seenSpread) {
      emitInc(nextIdxReg, nextIdxReg);
    }
    ++count;
  }

  // Trailing elision: explicitly set `.length` if last element is a hole and
  // VM couldn't derive length from NewArray (variableLength or count > 65535).
  if (!list.empty() && llvh::isa<ESTree::EmptyNode>(&list.back())) {
    if (seenSpread) {
      emitPropPutById(
          arrReg,
          nextIdxReg,
          modCtx_.getOrAddIdentifierID(kw_.identLength),
          /* tryPut */ false);
    } else if (count > UINT16_MAX) {
      uint32_t lenReg = allocTemp();
      emitLoadConstNumber(lenReg, static_cast<double>(count));
      emitPropPutById(
          arrReg,
          lenReg,
          modCtx_.getOrAddIdentifierID(kw_.identLength),
          /* tryPut */ false);
      freeTemp(lenReg);
    }
  }

  if (nextIdxReg != kInvalidReg) {
    freeTemp(nextIdxReg);
  }

  if (dstReg != kNoReg && arrReg != dstReg) {
    emitMov(dstReg, arrReg);
    freeTemp(arrReg);
    outIsTemp = false;
    return dstReg;
  }
  outIsTemp = useTempArr;
  return arrReg;
}

ExprVal DirectFuncEmitter::genArrayExpr(
    ESTree::ArrayExpressionNode *arr,
    uint32_t dstReg) {
  bool isTemp = false;
  uint32_t reg = genArrayFromNodeList(arr->_elements, dstReg, isTemp);
  return ExprVal::makeReg(reg, isTemp);
}

ExprVal DirectFuncEmitter::genObjectExpr(
    ESTree::ObjectExpressionNode *obj,
    uint32_t dstReg) {
  struct PropInfo {
    bool isAccessor{false};
    enum class State : uint8_t {
      None,
      Placeholder,
      Emitted
    } state{State::None};
    ESTree::Node *valueNode{nullptr};
    ESTree::FunctionExpressionNode *getterNode{nullptr};
    ESTree::PropertyNode *getterProp{nullptr};
    ESTree::FunctionExpressionNode *setterNode{nullptr};
    ESTree::PropertyNode *setterProp{nullptr};
    uint32_t occurrences{0};

    struct DiscardedAccessor {
      ESTree::FunctionExpressionNode *fn;
      ESTree::PropertyNode *prop;
      std::string keyStr;
      bool isGetter;
    };

    static void recordIfEager(
        ESTree::FunctionExpressionNode *fn,
        ESTree::PropertyNode *prop,
        llvh::StringRef keyStr,
        bool isGetter,
        llvh::SmallVectorImpl<DiscardedAccessor> &discarded) {
      if (!fn)
        return;
      auto *blk = ESTree::getBlockStatement(fn);
      if (blk && blk->isLazyFunctionBody)
        return;
      discarded.push_back(DiscardedAccessor{fn, prop, keyStr.str(), isGetter});
    }

    void setValue(
        ESTree::Node *val,
        llvh::StringRef keyStr,
        llvh::SmallVectorImpl<DiscardedAccessor> &discarded) {
      if (isAccessor) {
        recordIfEager(getterNode, getterProp, keyStr, true, discarded);
        recordIfEager(setterNode, setterProp, keyStr, false, discarded);
      }
      isAccessor = false;
      valueNode = val;
      getterNode = setterNode = nullptr;
      getterProp = setterProp = nullptr;
      ++occurrences;
    }
    void setGetter(
        ESTree::FunctionExpressionNode *get,
        ESTree::PropertyNode *prop,
        llvh::StringRef keyStr,
        llvh::SmallVectorImpl<DiscardedAccessor> &discarded) {
      if (!isAccessor) {
        valueNode = nullptr;
        setterNode = nullptr;
        setterProp = nullptr;
        isAccessor = true;
      } else {
        recordIfEager(getterNode, getterProp, keyStr, true, discarded);
      }
      getterNode = get;
      getterProp = prop;
      ++occurrences;
    }
    void setSetter(
        ESTree::FunctionExpressionNode *set,
        ESTree::PropertyNode *prop,
        llvh::StringRef keyStr,
        llvh::SmallVectorImpl<DiscardedAccessor> &discarded) {
      if (!isAccessor) {
        valueNode = nullptr;
        getterNode = nullptr;
        getterProp = nullptr;
        isAccessor = true;
      } else {
        recordIfEager(setterNode, setterProp, keyStr, false, discarded);
      }
      setterNode = set;
      setterProp = prop;
      ++occurrences;
    }
  };

  // Partition static properties into barrier-free segments separated by
  // computed properties or spreads so static accessors and duplicate static
  // properties never coalesce across a barrier that may overwrite them.
  llvh::SmallVector<llvh::StringMap<PropInfo>, 2> segmentMaps;
  segmentMaps.emplace_back();
  llvh::SmallVector<PropInfo::DiscardedAccessor, 4> discardedAccessors;
  llvh::StringMap<SMRange> firstLocMap;
  llvh::SmallVector<char, 32> stringStorage;
  ESTree::PropertyNode *protoProperty = nullptr;
  auto isProtoSetter = [&](ESTree::PropertyNode *prop,
                           llvh::StringRef propName) -> bool {
    return !prop->_computed && prop->_kind == kw_.identInit &&
        propName == "__proto__" && !prop->_method && !prop->_shorthand;
  };

  for (ESTree::Node &p : obj->_properties) {
    if (llvh::isa<ESTree::SpreadElementNode>(&p)) {
      segmentMaps.emplace_back();
      continue;
    }
    stringStorage.clear();
    auto *prop = llvh::cast<ESTree::PropertyNode>(&p);
    if (prop->_computed) {
      segmentMaps.emplace_back();
      continue;
    }

    llvh::StringRef propName = propertyKeyAsString(stringStorage, prop->_key);
    if (isProtoSetter(prop, propName)) {
      if (!protoProperty) {
        protoProperty = prop;
      } else {
        stageError(
            prop->getSourceRange(),
            "__proto__ was set multiple times in the object definition.");
        stageNote(
            protoProperty->getSourceRange(), "The first definition was here.");
      }
      continue;
    }

    PropInfo &info = segmentMaps.back()[propName];
    if (prop->_kind == kw_.identGet) {
      info.setGetter(
          llvh::cast<ESTree::FunctionExpressionNode>(prop->_value),
          prop,
          propName,
          discardedAccessors);
    } else if (prop->_kind == kw_.identSet) {
      info.setSetter(
          llvh::cast<ESTree::FunctionExpressionNode>(prop->_value),
          prop,
          propName,
          discardedAccessors);
    } else {
      info.setValue(prop->_value, propName, discardedAccessors);
    }

    std::string dupKey = (prop->_kind->str() + propName).str();
    auto [it, inserted] =
        firstLocMap.try_emplace(dupKey, prop->getSourceRange());
    if (!inserted) {
      stageWarning(
          prop->getSourceRange(),
          llvh::Twine("the property \"") + propName +
              "\" was set multiple times in the object definition.");
      stageNote(it->second, "The first definition was here.");
    }
  }

  // Evaluate __proto__ up front as parentReg if it is first or a pure constant.
  uint32_t parentReg = kInvalidReg;
  bool parentIsTemp = false;
  ExprVal protoConst;
  if (protoProperty &&
      (&obj->_properties.front() == protoProperty ||
       tryEvalConstExpr(protoProperty->_value, protoConst))) {
    ExprVal pv = genExpr(protoProperty->_value);
    parentReg = materializeToReg(pv, parentIsTemp);
  }

  // Collect the leading prefix of unique, non-computed `init` properties
  // eligible for NewObjectWithBuffer[Long] / NewObjectWithBufferAndParent.
  struct BufferPatch {
    ESTree::PropertyNode *prop{nullptr};
    std::string keyStr{};
    uint32_t slotIdx{0};
    bool hasSeenNumeric{false};
    bool isNumericKey{false};
    uint32_t numIdx{0};
  };
  llvh::SmallVector<DirectLiteralElem, 8> bufKeys;
  llvh::SmallVector<DirectLiteralElem, 8> bufVals;
  llvh::SmallVector<BufferPatch, 4> bufPatches;
  bool hasSeenNumericKey = false;

  auto it = obj->_properties.begin();
  auto end = obj->_properties.end();
  for (; it != end; ++it) {
    ESTree::Node *p = &*it;
    if (llvh::isa<ESTree::SpreadElementNode>(p))
      break;
    auto *prop = llvh::cast<ESTree::PropertyNode>(p);
    if (prop->_computed || prop->_kind != kw_.identInit)
      break;

    stringStorage.clear();
    llvh::StringRef keyStr = propertyKeyAsString(stringStorage, prop->_key);
    if (isProtoSetter(prop, keyStr)) {
      if (prop == protoProperty && parentReg == kInvalidReg)
        break;
      continue;
    }
    auto pmIt = segmentMaps[0].find(keyStr);
    assert(pmIt != segmentMaps[0].end());
    if (pmIt->second.occurrences > 1 || pmIt->second.isAccessor)
      break;

    bool isNumKey = false;
    uint32_t numIdx = 0;
    DirectLiteralElem keyElem =
        makeObjectKeyElem(keyStr, modCtx_, isNumKey, numIdx);
    hasSeenNumericKey |= isNumKey;

    uint32_t slotIdx = static_cast<uint32_t>(bufKeys.size());
    bufKeys.push_back(keyElem);

    ExprVal cv;
    DirectLiteralElem valElem{};
    if (!prop->_method && tryEvalConstExpr(prop->_value, cv) &&
        constValToLiteralElem(cv, /* allowUndefined */ true, valElem)) {
      bufVals.push_back(valElem);
    } else {
      bufVals.push_back(DirectLiteralElem::makeNull());
      bufPatches.push_back(
          BufferPatch{
              prop,
              keyStr.str(),
              slotIdx,
              hasSeenNumericKey,
              isNumKey,
              numIdx});
    }
    pmIt->second.state = PropInfo::State::Emitted;
  }

  // Allocate the object into an owned register so evaluating property values
  // cannot clobber dstReg if dstReg is a user local (e.g. `o = { a: o }`).
  const bool useTempObj = (dstReg == kNoReg || isUserLocalReg(dstReg));
  uint32_t objReg = useTempObj ? allocTemp() : dstReg;

  if (!bufKeys.empty()) {
    auto [shapeIdx, valOff] =
        modCtx_.bm.appendObjectLiteralBuffer(bufKeys, bufVals);
    if (parentReg != kInvalidReg) {
      emitNewObjectWithBufferAndParent(objReg, parentReg, shapeIdx, valOff);
    } else if (shapeIdx <= UINT16_MAX && valOff <= UINT16_MAX) {
      emitNewObjectWithBuffer(objReg, shapeIdx, valOff);
    } else {
      emitNewObjectWithBufferLong(objReg, shapeIdx, valOff);
    }
  } else if (parentReg != kInvalidReg) {
    emitNewObjectWithParent(
        objReg, parentReg, modCtx_.bm.addEmptyObjectShape());
  } else {
    emitNewObject(objReg);
  }

  if (parentIsTemp) {
    freeTemp(parentReg);
  }

  // Store the newly constructed object literal into its pre-reserved hidden
  // homeObject slot whenever any ES6 method/accessor needs it (Debug ALL,
  // lazy methods, or methods/arrows using `super`).
  EnvSlotRef homeObjectSlot{};
  {
    auto hoIt = objHomeObjectSlots_.find(obj);
    if (hoIt != objHomeObjectSlots_.end()) {
      homeObjectSlot = hoIt->second;
      bool hoEnvIsTemp = false;
      uint32_t hoEnvReg =
          loadEnvRegForDepth(homeObjectSlot.envDepth, hoEnvIsTemp);
      emitStoreToEnv(hoEnvReg, homeObjectSlot.slot, objReg);
      if (hoEnvIsTemp) {
        freeTemp(hoEnvReg);
      }
    }
  }

  // Matching ESTreeIRGen (hasComputedOrSpread), when the object contains any
  // computed key or spread (`segmentMaps.size() > 1`), compile overwritten
  // eager accessors so their bodies undergo full validation without emitting a
  // dead CreateClosure instruction. Plain objects (`segmentMaps.size() == 1`)
  // continue skipping overwritten accessors.
  if (segmentMaps.size() > 1 && !discardedAccessors.empty()) {
    uint32_t childIncomingDepth = 0;
    DirectScopeID childParentScopeID = kInvalidDirectScopeID;
    const DirectScopeTable *childParentTable = nullptr;
    getClosureParentEnvMetadata(
        childIncomingDepth, childParentScopeID, childParentTable);
    for (const PropInfo::DiscardedAccessor &da : discardedAccessors) {
      Identifier accName =
          context_.getIdentifier((da.isGetter ? "get " : "set ") + da.keyStr);
      reserveChildForNode(
          da.fn,
          accName,
          homeObjectSlot,
          da.prop,
          childIncomingDepth,
          childParentScopeID,
          childParentTable);
    }
  }

  // Patch non-literal values in the buffer prefix in source order.
  for (const BufferPatch &patch : bufPatches) {
    Identifier nameHint = context_.getIdentifier(patch.keyStr);
    ExprVal v = patch.prop->_method
        ? genFunctionExpr(
              llvh::cast<ESTree::FunctionExpressionNode>(patch.prop->_value),
              kNoReg,
              nameHint,
              homeObjectSlot,
              patch.prop)
        : genExpr(patch.prop->_value, kNoReg, nameHint);
    bool vIsTemp = false;
    uint32_t vReg = materializeToReg(v, vIsTemp);
    if (!patch.hasSeenNumeric) {
      if (patch.slotIdx <= UINT8_MAX) {
        emitPutOwnBySlotIdx(objReg, vReg, patch.slotIdx);
      } else {
        emitPutOwnBySlotIdxLong(objReg, vReg, patch.slotIdx);
      }
    } else if (patch.isNumericKey) {
      emitDefineOwnByIndex(objReg, vReg, patch.numIdx);
    } else {
      emitPropPutById(
          objReg,
          vReg,
          modCtx_.getOrAddIdentifierID(patch.keyStr),
          /* tryPut */ false);
    }
    if (vIsTemp)
      freeTemp(vReg);
  }

  // Emit any remaining properties in source order (spreads, computed keys,
  // getters/setters, duplicate keys, late __proto__).
  size_t segIdx = 0;
  for (; it != end; ++it) {
    ESTree::Node *p = &*it;
    if (auto *spread = llvh::dyn_cast<ESTree::SpreadElementNode>(p)) {
      ExprVal argVal = genExpr(spread->_argument);
      bool argIsTemp = false;
      uint32_t argReg = materializeToReg(argVal, argIsTemp);
      uint32_t tmpDst = allocTemp();
      uint32_t args[2] = {objReg, argReg};
      emitBuiltinCall(
          tmpDst, BuiltinMethod::HermesBuiltin_copyDataProperties, args);
      freeTemp(tmpDst);
      if (argIsTemp)
        freeTemp(argReg);
      ++segIdx;
      continue;
    }

    auto *prop = llvh::cast<ESTree::PropertyNode>(p);

    if (prop->_computed) {
      bool needsSetName = false;
      int prefix = 0;
      ESTree::ClassExpressionNode *anonClass = nullptr;
      if (prop->_method) {
        needsSetName = true;
      } else if (prop->_kind == kw_.identGet || prop->_kind == kw_.identSet) {
        needsSetName = true;
        prefix = (prop->_kind == kw_.identGet) ? 1 : 2;
      } else if (
          auto *fe =
              llvh::dyn_cast<ESTree::FunctionExpressionNode>(prop->_value)) {
        needsSetName = !fe->_id;
      } else if (llvh::isa<ESTree::ArrowFunctionExpressionNode>(prop->_value)) {
        needsSetName = true;
      } else if (
          auto *ce =
              llvh::dyn_cast<ESTree::ClassExpressionNode>(prop->_value)) {
        if (!ce->_id) {
          anonClass = ce;
        }
      }

      // ES spec ComputedPropertyName: coerce key via ToPropertyKey BEFORE
      // evaluating the property value, holding the coerced key in an owned
      // temp register.
      ExprVal keyVal = genExpr(prop->_key);
      bool rawKeyIsTemp = false;
      uint32_t rawKeyReg = materializeToReg(keyVal, rawKeyIsTemp);
      uint32_t keyReg = rawKeyIsTemp ? rawKeyReg : allocTemp();
      emitToPropertyKey(keyReg, rawKeyReg);

      ExprVal val = (prop->_method || prop->_kind == kw_.identGet ||
                     prop->_kind == kw_.identSet)
          ? genFunctionExpr(
                llvh::cast<ESTree::FunctionExpressionNode>(prop->_value),
                kNoReg,
                Identifier{},
                homeObjectSlot,
                prop)
          : (anonClass
                 ? genClassExpression(anonClass, kNoReg, Identifier{}, keyReg)
                 : genExpr(prop->_value, kNoReg, Identifier{}));
      bool valIsTemp = false;
      uint32_t valReg = materializeToReg(val, valIsTemp);

      if (needsSetName) {
        uint32_t prefReg = allocTemp();
        emitLoadConstNumber(prefReg, static_cast<double>(prefix));
        uint32_t tmpDst = allocTemp();
        uint32_t sfnArgs[3] = {valReg, keyReg, prefReg};
        emitBuiltinCall(
            tmpDst, BuiltinMethod::HermesBuiltin_setFunctionName, sfnArgs);
        freeTemp(tmpDst);
        freeTemp(prefReg);
      }

      if (prop->_kind == kw_.identGet) {
        uint32_t undefReg = allocTemp();
        emitLoadConstUndefined(undefReg);
        emitDefineOwnGetterSetterByVal(
            objReg, keyReg, valReg, undefReg, /* enumerable */ 1);
        freeTemp(undefReg);
      } else if (prop->_kind == kw_.identSet) {
        uint32_t undefReg = allocTemp();
        emitLoadConstUndefined(undefReg);
        emitDefineOwnGetterSetterByVal(
            objReg, keyReg, undefReg, valReg, /* enumerable */ 1);
        freeTemp(undefReg);
      } else {
        emitDefineOwnByVal(objReg, valReg, keyReg, /* enumerable */ 1);
      }

      if (valIsTemp)
        freeTemp(valReg);
      freeTemp(keyReg);
      ++segIdx;
      continue;
    }

    stringStorage.clear();
    llvh::StringRef keyStr = propertyKeyAsString(stringStorage, prop->_key);

    if (isProtoSetter(prop, keyStr)) {
      if (prop == protoProperty && parentReg == kInvalidReg) {
        ExprVal pv = genExpr(prop->_value);
        bool pvIsTemp = false;
        uint32_t pvReg = materializeToReg(pv, pvIsTemp);
        uint32_t tmpDst = allocTemp();
        uint32_t spArgs[2] = {objReg, pvReg};
        emitBuiltinCall(
            tmpDst, BuiltinMethod::HermesBuiltin_silentSetPrototypeOf, spArgs);
        freeTemp(tmpDst);
        if (pvIsTemp)
          freeTemp(pvReg);
      }
      continue;
    }

    PropInfo &info = segmentMaps[segIdx][keyStr];
    auto defineOwnKey = [&](uint32_t vReg) {
      if (auto arrIdx = toArrayIndex(keyStr)) {
        emitDefineOwnByIndex(objReg, vReg, *arrIdx);
      } else {
        emitPropDefineOwnById(
            objReg, vReg, modCtx_.getOrAddIdentifierID(keyStr));
      }
    };
    auto maybeInsertPlaceholder = [&]() {
      if (info.state == PropInfo::State::None) {
        uint32_t nullReg = allocTemp();
        emitLoadConstNull(nullReg);
        defineOwnKey(nullReg);
        freeTemp(nullReg);
        info.state = PropInfo::State::Placeholder;
      }
    };

    if (prop->_kind == kw_.identGet || prop->_kind == kw_.identSet) {
      if (info.state == PropInfo::State::Emitted)
        continue;
      if (!info.isAccessor) {
        maybeInsertPlaceholder();
        continue;
      }
      uint32_t getterReg = allocTemp();
      uint32_t setterReg = allocTemp();
      if (info.getterNode) {
        Identifier gName = context_.getIdentifier("get " + keyStr.str());
        genFunctionExpr(
            info.getterNode, getterReg, gName, homeObjectSlot, info.getterProp);
      } else {
        emitLoadConstUndefined(getterReg);
      }
      if (info.setterNode) {
        Identifier sName = context_.getIdentifier("set " + keyStr.str());
        genFunctionExpr(
            info.setterNode, setterReg, sName, homeObjectSlot, info.setterProp);
      } else {
        emitLoadConstUndefined(setterReg);
      }
      uint32_t keyReg = allocTemp();
      emitLoadConstStringByID(keyReg, modCtx_.getOrAddStringID(keyStr));
      emitDefineOwnGetterSetterByVal(
          objReg, keyReg, getterReg, setterReg, /* enumerable */ 1);
      freeTemp(keyReg);
      freeTemp(setterReg);
      freeTemp(getterReg);
      info.state = PropInfo::State::Emitted;
      continue;
    }

    Identifier nameHint = context_.getIdentifier(keyStr);
    ExprVal val = prop->_method
        ? genFunctionExpr(
              llvh::cast<ESTree::FunctionExpressionNode>(prop->_value),
              kNoReg,
              nameHint,
              homeObjectSlot,
              prop)
        : genExpr(prop->_value, kNoReg, nameHint);
    if (!info.isAccessor && info.valueNode == prop->_value) {
      bool valIsTemp = false;
      uint32_t valReg = materializeToReg(val, valIsTemp);
      defineOwnKey(valReg);
      if (valIsTemp)
        freeTemp(valReg);
      info.state = PropInfo::State::Emitted;
    } else {
      releaseVal(val);
      maybeInsertPlaceholder();
    }
  }

  if (dstReg != kNoReg && objReg != dstReg) {
    emitMov(dstReg, objReg);
    freeTemp(objReg);
    return ExprVal::makeReg(dstReg, /* isTemp */ false);
  }
  return ExprVal::makeReg(objReg, useTempObj);
}

ExprVal DirectFuncEmitter::genRegExpLiteral(
    ESTree::RegExpLiteralNode *re,
    uint32_t dstReg) {
  auto &regexp = context_.getCompiledRegExp(re->_pattern, re->_flags);
  uint32_t reBytecodeID = modCtx_.bm.addRegExp(&regexp);
  uint32_t patStrID = modCtx_.getOrAddStringID(re->_pattern);
  uint32_t flagsStrID = modCtx_.getOrAddStringID(re->_flags);

  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);
  emitCreateRegExp(dst, patStrID, flagsStrID, reBytecodeID);

  // Named capture groups (including duplicate mutually-exclusive group arrays),
  // matching ESTreeIRGen::genRegExpLiteral (ESTreeIRGen-expr.cpp:3142-3177).
  const auto &mapping = regexp.getMapping();
  if (!mapping.empty()) {
    uint32_t nullReg = allocTemp();
    emitLoadConstNull(nullReg);
    uint32_t mapObj = allocTemp();
    emitNewObjectWithParent(mapObj, nullReg, modCtx_.bm.addEmptyObjectShape());
    freeTemp(nullReg);

    for (const auto &identifier : regexp.getOrderedGroupNames()) {
      std::string converted;
      convertUTF16ToUTF8WithSingleSurrogates(converted, identifier);
      auto groupIt = mapping.find(identifier);
      assert(
          groupIt != mapping.end() && "identifier not found in named groups");
      const regex::GroupNums &groupIdxs = groupIt->second;

      uint32_t valReg = allocTemp();
      if (LLVM_LIKELY(groupIdxs.size() == 1)) {
        emitLoadConstNumber(valReg, static_cast<double>(groupIdxs.front()));
      } else {
        llvh::SmallVector<DirectLiteralElem, 4> arrElems;
        arrElems.reserve(groupIdxs.size());
        for (uint32_t idx : groupIdxs) {
          arrElems.push_back(
              DirectLiteralElem::makeInteger(static_cast<int32_t>(idx)));
        }
        uint32_t valOff = modCtx_.bm.appendArrayLiteralBuffer(arrElems);
        uint16_t sz = static_cast<uint16_t>(arrElems.size());
        if (valOff <= UINT16_MAX) {
          emitNewArrayWithBuffer(valReg, sz, sz, static_cast<uint16_t>(valOff));
        } else {
          emitNewArrayWithBufferLong(valReg, sz, sz, valOff);
        }
      }

      if (auto arrIdx = toArrayIndex(converted)) {
        emitDefineOwnByIndex(mapObj, valReg, *arrIdx);
      } else {
        emitPropDefineOwnById(
            mapObj, valReg, modCtx_.getOrAddIdentifierID(converted));
      }
      freeTemp(valReg);
    }

    uint32_t tmpDst = allocTemp();
    uint32_t args[2] = {dst, mapObj};
    emitBuiltinCall(
        tmpDst, BuiltinMethod::HermesBuiltin_initRegexNamedGroups, args);
    freeTemp(tmpDst);
    freeTemp(mapObj);
  }

  return ExprVal::makeReg(dst, dstIsTemp);
}

ExprVal DirectFuncEmitter::genBigIntLiteral(
    ESTree::BigIntLiteralNode *bi,
    uint32_t dstReg) {
  auto parsedBigInt =
      bigint::ParsedBigInt::parsedBigIntFromNumericValue(bi->_bigint->str());
  assert(parsedBigInt && "BigInt literal should be valid");
  if (bigint::tooManyBytes(parsedBigInt->getBytes().size())) {
    std::string sizeStr;
    {
      llvh::raw_string_ostream os(sizeStr);
      os << parsedBigInt->getBytes().size();
    }
    stageWarning(
        bi->getStartLoc(),
        llvh::Twine("BigInt literal has too many bytes (") + sizeStr +
            ") and a RangeError will be raised at runtime time if it "
            "is referenced.");
  }
  uint32_t idx = modCtx_.bm.addBigInt(std::move(*parsedBigInt));
  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);
  emitLoadConstBigInt(dst, idx);
  return ExprVal::makeReg(dst, dstIsTemp);
}

ExprVal DirectFuncEmitter::genTemplateLiteral(
    ESTree::TemplateLiteralNode *tl,
    uint32_t dstReg) {
  assert(
      tl->_quasis.size() == tl->_expressions.size() + 1 &&
      "quasis count must equal expressions count + 1");

  auto quasiIt = tl->_quasis.begin();
  auto *firstQuasi = llvh::cast<ESTree::TemplateElementNode>(&*quasiIt);
  ++quasiIt;

  if (quasiIt == tl->_quasis.end()) {
    ExprVal v = ExprVal::makeString(firstQuasi->_cooked);
    if (dstReg != kNoReg) {
      emitMaterializeInto(v, dstReg);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
    return v;
  }

  // Evaluate substitutions in order and concatenate using HermesInternal.concat
  // (which performs ES-spec ToString with PreferredType::STRING). When there
  // are 2+ substitutions, coerce each sub_i (0 <= i < n - 1) immediately via
  // HermesInternal.concat("", sub_i) BEFORE evaluating sub_{i + 1} so side
  // effects and errors happen in ES-spec order.
  llvh::SmallVector<ESTree::Node *, 4> exprNodes;
  for (ESTree::Node &e : tl->_expressions) {
    exprNodes.push_back(&e);
  }

  auto loadHermesInternalConcat = [&]() -> uint32_t {
    bool globIsTemp = false;
    uint32_t globReg = getGlobalObjectReg(globIsTemp);
    uint32_t hiReg = allocTemp();
    emitPropGetById(
        hiReg,
        globReg,
        modCtx_.getOrAddIdentifierID("HermesInternal"),
        /* tryGet */ true);
    if (globIsTemp)
      freeTemp(globReg);

    uint32_t fnReg = allocTemp();
    emitPropGetById(
        fnReg,
        hiReg,
        modCtx_.getOrAddIdentifierID("concat"),
        /* tryGet */ false);
    freeTemp(hiReg);
    return fnReg;
  };

  uint32_t concatFnReg =
      (exprNodes.size() >= 2) ? loadHermesInternalConcat() : kInvalidReg;

  llvh::SmallVector<ExprVal, 8> concatArgs;
  for (size_t i = 0; i < exprNodes.size(); ++i, ++quasiIt) {
    ExprVal subVal = genExpr(exprNodes[i]);
    if (i + 1 < exprNodes.size() && subVal.kind != ExprVal::Kind::Const) {
      uint32_t emptyStrReg = allocTemp();
      emitLoadConstStringByID(emptyStrReg, modCtx_.getOrAddStringID(""));
      uint32_t coercedReg = allocTemp();
      emitCallSequenceVals(
          coercedReg,
          concatFnReg,
          emptyStrReg,
          llvh::ArrayRef<ExprVal>(subVal));
      freeTemp(emptyStrReg);
      releaseVal(subVal);
      subVal = ExprVal::makeReg(coercedReg, /* isTemp */ true);
    }
    concatArgs.push_back(subVal);

    auto *q = llvh::cast<ESTree::TemplateElementNode>(&*quasiIt);
    if (!q->_cooked->str().empty()) {
      concatArgs.push_back(ExprVal::makeString(q->_cooked));
    }
  }

  if (concatFnReg == kInvalidReg) {
    concatFnReg = loadHermesInternalConcat();
  }

  uint32_t firstStrReg = allocTemp();
  emitLoadConstStringByID(
      firstStrReg, modCtx_.getOrAddStringID(firstQuasi->_cooked));

  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);
  emitCallSequenceVals(dst, concatFnReg, firstStrReg, concatArgs);

  freeTemp(firstStrReg);
  freeTemp(concatFnReg);
  for (size_t i = concatArgs.size(); i > 0; --i) {
    releaseVal(concatArgs[i - 1]);
  }
  return ExprVal::makeReg(dst, dstIsTemp);
}

ExprVal DirectFuncEmitter::genTaggedTemplateExpr(
    ESTree::TaggedTemplateExpressionNode *tt,
    uint32_t dstReg) {
  auto *templateLit = llvh::cast<ESTree::TemplateLiteralNode>(tt->_quasi);

  llvh::SmallVector<ESTree::Node *, 4> subNodes;
  for (ESTree::Node &sub : templateLit->_expressions) {
    subNodes.push_back(&sub);
  }
  llvh::SmallVector<LocalMutationSet, 4> suffixMutations;
  collectSuffixMutations(subNodes, suffixMutations);
  const LocalMutationSet &subMutations = suffixMutations[0];

  // ES spec evaluation order: evaluate tag (and receiver for MemberExpression)
  // into owned temps BEFORE evaluating substitutions so `obj.tag`${obj =
  // other}`` preserves the original receiver and tag.
  uint32_t thisReg = kInvalidReg;
  bool thisIsTemp = false;
  uint32_t calleeReg = kInvalidReg;
  bool calleeIsTemp = false;

  if (auto *mem = llvh::dyn_cast<ESTree::MemberExpressionNode>(tt->_tag)) {
    if (llvh::isa<ESTree::SuperNode>(mem->_object)) {
      emitSuperMemberCalleeAndThis(
          mem, calleeReg, calleeIsTemp, thisReg, thisIsTemp);
    } else {
      const bool isPrivProp =
          !mem->_computed && llvh::isa<ESTree::PrivateNameNode>(mem->_property);
      ExprVal objVal = genExpr(mem->_object);
      if ((objVal.isMutableLocal() && isPrivProp) ||
          (mem->_computed && laterMayClobber(objVal, mem->_property)) ||
          subMutations.mayClobber(objVal)) {
        objVal = copyToTemp(objVal);
      }
      thisReg = materializeToReg(objVal, thisIsTemp);

      calleeIsTemp = true;
      if (!mem->_computed) {
        calleeReg = allocTemp();
        if (auto *pn =
                llvh::dyn_cast<ESTree::PrivateNameNode>(mem->_property)) {
          auto *pnId = llvh::cast<ESTree::IdentifierNode>(pn->_id);
          const sema::Decl *decl = semCtx_.getExpressionDecl(pnId);
          assert(decl && sema::Decl::isKindPrivateName(decl->kind));
          ExprVal pv = emitPrivateLoad(thisReg, decl, calleeReg);
          if (pv.kind != ExprVal::Kind::Reg || pv.reg != calleeReg) {
            emitMaterializeInto(pv, calleeReg);
            releaseVal(pv);
          }
        } else {
          auto *propId = llvh::cast<ESTree::IdentifierNode>(mem->_property);
          emitPropGetById(
              calleeReg,
              thisReg,
              modCtx_.getOrAddIdentifierID(propId->_name),
              /* tryGet */ false);
        }
      } else {
        ExprVal propVal = genExpr(mem->_property);
        bool propIsTemp = false;
        uint32_t propReg = materializeToReg(propVal, propIsTemp);
        calleeReg = allocTemp();
        emitGetByVal(calleeReg, thisReg, propReg);
        if (propIsTemp)
          freeTemp(propReg);
      }
    }
  } else if (
      auto *ome =
          llvh::dyn_cast<ESTree::OptionalMemberExpressionNode>(tt->_tag)) {
    ExprVal calleeVal = genOptionalMemberExpr(
        ome,
        /* shortCircuit */ nullptr,
        /* isDelete */ false,
        &thisReg,
        &thisIsTemp,
        kNoReg);
    if (!thisIsTemp && isUserLocalReg(thisReg) &&
        subMutations.mayMutate(thisReg)) {
      uint32_t tmpThis = allocTemp();
      emitMov(tmpThis, thisReg);
      thisReg = tmpThis;
      thisIsTemp = true;
    }
    if (subMutations.mayClobber(calleeVal)) {
      calleeVal = copyToTemp(calleeVal);
    }
    calleeReg = materializeToReg(calleeVal, calleeIsTemp);
  } else if (ExprVal withCallee;
             tryGenWithCallee(tt->_tag, withCallee, thisReg)) {
    thisIsTemp = true;
    calleeReg = materializeToReg(withCallee, calleeIsTemp);
  } else {
    ExprVal calleeVal = genExpr(tt->_tag);
    if (subMutations.mayClobber(calleeVal)) {
      calleeVal = copyToTemp(calleeVal);
    }
    calleeReg = materializeToReg(calleeVal, calleeIsTemp);
    thisReg = getConstReg(ExprVal::makeUndefined(), thisIsTemp);
  }

  // Obtain per-site template object via HermesBuiltin_getTemplateObject, keyed
  // on templateLit's opening backtick so chained tagged templates (t`a``b`)
  // get distinct IDs.
  uint32_t templateObjID = modCtx_.bm.getOrCreateDirectTemplateObjectID(
      templateLit->getStartLoc().getPointer());
  bool dup = true;
  for (ESTree::Node &q : templateLit->_quasis) {
    auto *el = llvh::cast<ESTree::TemplateElementNode>(&q);
    if (el->_cooked != el->_raw) {
      dup = false;
      break;
    }
  }

  llvh::SmallVector<ExprVal, 8> gtoArgs;
  gtoArgs.push_back(ExprVal::makeNumber(static_cast<double>(templateObjID)));
  gtoArgs.push_back(ExprVal::makeBool(dup));
  for (ESTree::Node &q : templateLit->_quasis) {
    auto *el = llvh::cast<ESTree::TemplateElementNode>(&q);
    gtoArgs.push_back(ExprVal::makeString(el->_raw));
  }
  if (!dup) {
    for (ESTree::Node &q : templateLit->_quasis) {
      auto *el = llvh::cast<ESTree::TemplateElementNode>(&q);
      if (el->_cooked) {
        gtoArgs.push_back(ExprVal::makeString(el->_cooked));
      } else {
        gtoArgs.push_back(ExprVal::makeUndefined());
      }
    }
  }

  uint32_t templateObjReg = allocTemp();
  emitBuiltinCallVals(
      templateObjReg, BuiltinMethod::HermesBuiltin_getTemplateObject, gtoArgs);

  // Evaluate substitutions left-to-right.
  llvh::SmallVector<ExprVal, 4> callArgs;
  callArgs.reserve(1 + subNodes.size());
  callArgs.push_back(ExprVal::makeReg(templateObjReg, /* isTemp */ false));
  for (size_t i = 0; i < subNodes.size(); ++i) {
    ExprVal sv = genExpr(subNodes[i]);
    if (suffixMutations[i + 1].mayClobber(sv)) {
      sv = copyToTemp(sv);
    }
    callArgs.push_back(sv);
  }

  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);
  emitCallSequenceVals(dst, calleeReg, thisReg, callArgs);

  for (size_t i = callArgs.size(); i > 1; --i) {
    releaseVal(callArgs[i - 1]);
  }
  freeTemp(templateObjReg);
  if (calleeIsTemp)
    freeTemp(calleeReg);
  if (thisIsTemp)
    freeTemp(thisReg);
  return ExprVal::makeReg(dst, dstIsTemp);
}

void DirectFuncEmitter::emitCallSequenceVals(
    uint32_t dst,
    uint32_t calleeReg,
    uint32_t thisReg,
    llvh::ArrayRef<ExprVal> explicitArgs) {
  const uint32_t argCount = 1 + static_cast<uint32_t>(explicitArgs.size());
  // Every call (including Call1..4) writes outgoing args in the caller frame.
  if (argCount > maxCallArgs_) {
    maxCallArgs_ = argCount;
  }

  // Fast path: Call1..Call4 (Call4 avoided in wide mode).
  if (argCount <= 3 || (argCount == 4 && !wideMode_)) {
    uint32_t argRegs[3] = {kInvalidReg, kInvalidReg, kInvalidReg};
    bool argOwned[3] = {false, false, false};
    for (size_t i = 0; i < explicitArgs.size(); ++i) {
      bool tmp = false;
      argRegs[i] = materializeToReg(explicitArgs[i], tmp);
      argOwned[i] = tmp && !explicitArgs[i].isTemp;
    }
    if (argCount == 1) {
      emitCall1(dst, calleeReg, thisReg);
    } else if (argCount == 2) {
      emitCall2(dst, calleeReg, thisReg, argRegs[0]);
    } else if (argCount == 3) {
      emitCall3(dst, calleeReg, thisReg, argRegs[0], argRegs[1]);
    } else {
      emitCall4(dst, calleeReg, thisReg, argRegs[0], argRegs[1], argRegs[2]);
    }
    for (size_t i = explicitArgs.size(); i > 0; --i) {
      if (argOwned[i - 1])
        freeTemp(argRegs[i - 1]);
    }
    return;
  }

  // General path: copy arguments into outgoing slots at the top of the frame
  // using MovLong with deferred fixups, materializing Const values through one
  // reused scratch temp so >255-arg plain calls stay under 256 body registers.
  {
    offset_t loc = emitMovLong(0, thisReg);
    callArgFixups_.push_back({loc + 1, 0});
  }
  uint32_t constScratch = kInvalidReg;
  for (uint32_t i = 0; i < explicitArgs.size(); ++i) {
    uint32_t srcReg = kInvalidReg;
    if (explicitArgs[i].kind == ExprVal::Kind::Reg ||
        explicitArgs[i].kind == ExprVal::Kind::This) {
      srcReg = explicitArgs[i].reg;
    } else if (uint32_t cached = tryGetCachedConstReg(explicitArgs[i]);
               cached != kInvalidReg) {
      srcReg = cached;
    } else {
      if (constScratch == kInvalidReg)
        constScratch = allocTemp();
      emitMaterializeInto(explicitArgs[i], constScratch);
      srcReg = constScratch;
    }
    offset_t loc = emitMovLong(0, srcReg);
    callArgFixups_.push_back({loc + 1, i + 1});
  }
  if (constScratch != kInvalidReg) {
    freeTemp(constScratch);
  }

  if (argCount <= UINT8_MAX) {
    emitCall(dst, calleeReg, argCount);
  } else {
    uint32_t newTargetReg = allocTemp();
    emitLoadConstUndefined(newTargetReg);
    uint32_t argCountReg = allocTemp();
    emitLoadConstNumber(argCountReg, static_cast<double>(argCount));
    emitCallWithNewTargetLong(dst, calleeReg, newTargetReg, argCountReg);
    freeTemp(argCountReg);
    freeTemp(newTargetReg);
  }
}

void DirectFuncEmitter::emitBuiltinCall(
    uint32_t dst,
    BuiltinMethod::Enum builtin,
    llvh::ArrayRef<uint32_t> explicitArgs) {
  // CallBuiltin reserves implicit `this = undefined` at index 0.
  const uint32_t argCount = 1 + static_cast<uint32_t>(explicitArgs.size());
  if (argCount > maxCallArgs_) {
    maxCallArgs_ = argCount;
  }

  // Skip i == 0 (implicit `this`), copy explicit args at indices 1..N.
  for (uint32_t i = 0; i < explicitArgs.size(); ++i) {
    offset_t loc = emitMovLong(0, explicitArgs[i]);
    callArgFixups_.push_back({loc + 1, i + 1});
  }

  if (argCount <= UINT8_MAX) {
    emitCallBuiltin(dst, builtin, argCount);
  } else {
    emitCallBuiltinLong(dst, builtin, argCount);
  }
}

void DirectFuncEmitter::emitBuiltinCallVals(
    uint32_t dst,
    BuiltinMethod::Enum builtin,
    llvh::ArrayRef<ExprVal> explicitArgs) {
  const uint32_t argCount = 1 + static_cast<uint32_t>(explicitArgs.size());
  if (argCount > maxCallArgs_) {
    maxCallArgs_ = argCount;
  }

  uint32_t constScratch = kInvalidReg;
  for (uint32_t i = 0; i < explicitArgs.size(); ++i) {
    uint32_t srcReg = kInvalidReg;
    if (explicitArgs[i].kind == ExprVal::Kind::Reg ||
        explicitArgs[i].kind == ExprVal::Kind::This) {
      srcReg = explicitArgs[i].reg;
    } else if (uint32_t cached = tryGetCachedConstReg(explicitArgs[i]);
               cached != kInvalidReg) {
      srcReg = cached;
    } else {
      if (constScratch == kInvalidReg)
        constScratch = allocTemp();
      emitMaterializeInto(explicitArgs[i], constScratch);
      srcReg = constScratch;
    }
    offset_t loc = emitMovLong(0, srcReg);
    callArgFixups_.push_back({loc + 1, i + 1});
  }
  if (constScratch != kInvalidReg) {
    freeTemp(constScratch);
  }

  if (argCount <= UINT8_MAX) {
    emitCallBuiltin(dst, builtin, argCount);
  } else {
    emitCallBuiltinLong(dst, builtin, argCount);
  }
}

// === Destructuring ===

void DirectFuncEmitter::emitDestructuringStore(
    ESTree::Node *target,
    uint32_t srcReg,
    bool isDeclInit) {
  if (auto *apn = llvh::dyn_cast<ESTree::ArrayPatternNode>(target)) {
    emitDestructuringArray(apn, srcReg, isDeclInit);
    return;
  }
  if (auto *opn = llvh::dyn_cast<ESTree::ObjectPatternNode>(target)) {
    emitDestructuringObject(opn, srcReg, isDeclInit);
    return;
  }
  DirectLRef lref = createLRef(target, LocalMutationSet{});
  storeLRef(lref, srcReg, isDeclInit);
  releaseLRef(lref);
}

void DirectFuncEmitter::emitDestructuringArray(
    ESTree::ArrayPatternNode *pat,
    uint32_t srcReg,
    bool isDeclInit) {
  // 1. Acquire iterator OUTSIDE this pattern's handler (keeping any enclosing
  //    outer ArrayPattern's handler active on nested patterns!).
  uint32_t srcOrNextReg = allocTemp();
  emitMov(srcOrNextReg, srcReg);
  uint32_t iterReg = allocTemp();
  emitIteratorBegin(iterReg, srcOrNextReg);

  // 2. Open this pattern's SurroundingTry.
  SurroundingTry patTry{};
  DirectLabel finBodyLabel;
  DirectLabel genReturnLabel;
  if (isGeneratorInner()) {
    enterGenCleanupTry(patTry, pat, finBodyLabel, genReturnLabel);
  } else {
    enterTry(
        patTry,
        [this, iterReg, srcOrNextReg](ControlFlowChange cfc, DirectLabel *) {
          if (cfc == ControlFlowChange::Break) {
            emitGuardedIteratorClose(
                iterReg, srcOrNextReg, /* ignoreInnerException */ false);
          }
        });
  }

  // Helper to temporarily close ONLY this pattern's span around IteratorNext,
  // keeping any outer ArrayPattern handler open!
  auto emitUnprotectedNext = [&](uint32_t outValReg) {
    uint32_t preNext = getCurrentLocation();
    if (patTry.rangeOpen && preNext > patTry.curRangeStart) {
      patTry.ranges.push_back({patTry.curRangeStart, preNext});
    }
    patTry.rangeOpen = false;
    surroundingTry_ = patTry.outer;
    emitIteratorNext(outValReg, iterReg, srcOrNextReg);
    surroundingTry_ = &patTry;
    patTry.curRangeStart = getCurrentLocation();
    patTry.rangeOpen = true;
  };

  bool emittedRest = false;
  for (ESTree::Node &elem : pat->_elements) {
    ESTree::Node *target = &elem;

    if (llvh::isa<ESTree::EmptyNode>(target)) {
      uint32_t discardReg = allocTemp();
      emitUnprotectedNext(discardReg);
      freeTemp(discardReg);
      continue;
    }

    if (auto *rest = llvh::dyn_cast<ESTree::RestElementNode>(target)) {
      // Evaluate side-effectful member lvalue inside patTry before exhausting.
      bool hasMemberLRef = targetHasSideEffects(rest->_argument);
      DirectLRef memberLRef{};
      if (hasMemberLRef) {
        memberLRef = createLRef(rest->_argument, LocalMutationSet::all());
      }

      uint32_t restArr = allocTemp();
      emitNewArray(restArr, 0);
      uint32_t idxReg = allocTemp();
      emitLoadConstZero(idxReg);
      uint32_t stepVal = allocTemp();

      DirectLabel restLoop;
      DirectLabel restDone;
      bindLabel(restLoop);
      emitUnprotectedNext(stepVal);
      emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, restDone, iterReg);
      emitDefineOwnByVal(restArr, stepVal, idxReg, /* enumerable */ 1);
      emitInc(idxReg, idxReg);
      emitJmpTo(restLoop);
      bindLabel(restDone);

      freeTemp(stepVal);
      freeTemp(idxReg);

      if (hasMemberLRef) {
        storeLRef(memberLRef, restArr, isDeclInit);
        releaseLRef(memberLRef);
      } else {
        emitDestructuringStore(rest->_argument, restArr, isDeclInit);
      }
      freeTemp(restArr);
      emittedRest = true;
      break;
    }

    ESTree::Node *init = nullptr;
    if (auto *assign = llvh::dyn_cast<ESTree::AssignmentPatternNode>(target)) {
      target = assign->_left;
      init = assign->_right;
    }

    // Evaluate side-effectful member lvalues (`obj[prop]`) inside patTry BEFORE
    // closing this pattern's span around IteratorNext.
    bool hasMemberLRef = targetHasSideEffects(target);
    DirectLRef memberLRef{};
    if (hasMemberLRef) {
      memberLRef = createLRef(target, LocalMutationSet::all());
    }

    uint32_t valReg = allocTemp();
    emitUnprotectedNext(valReg);

    if (init) {
      Identifier nameHint = Identifier::getFromPointer(
          ESTree::getNameForAssignedFunction(target));
      emitOptionalInit(valReg, init, nameHint);
    }

    if (hasMemberLRef) {
      storeLRef(memberLRef, valReg, isDeclInit);
      releaseLRef(memberLRef);
    } else {
      emitDestructuringStore(target, valReg, isDeclInit);
    }
    freeTemp(valReg);
  }

  // 3. Close this pattern's handler and handle normal vs exceptional exit.
  leaveTry(patTry);

  if (isGeneratorInner()) {
    TdzStateMap normalExitTdz = curTdzState_;
    DirectLabel afterTry;
    // Normal completion: bypass cleanup completely when exhausted (`iterReg ===
    // undefined` or rest already exhausted it); otherwise store finKind = 0 and
    // enter the single cleanup body.
    if (emittedRest) {
      emitJmpTo(afterTry);
    } else {
      emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, afterTry, iterReg);
      mergeFinEntryTdz(patTry);
      emitStoreConstNumToGenEnv(patTry.finKindSlot, 0.0);
      emitJmpTo(finBodyLabel);
    }

    // Cleanup body: guard EVERY completion kind (`Normal`, `Throw`, `Return`,
    // `Jump`) with `JmpUndefined skipClose, iterReg`, then call native
    // IteratorClose with ignoreInnerException = (finKind == 1).
    emitGenLoopCloseCleanup(
        patTry,
        afterTry,
        iterReg,
        srcOrNextReg,
        /* isAsync */ false,
        /* needsOverloadYield */ false,
        /* guardUndefined */ true);
    bindLabel(afterTry);
    // afterTry is reachable only on normal completion, so restore post-pattern
    // DefInit states instead of leaving degraded finEntryTdz.
    curTdzState_ = std::move(normalExitTdz);
  } else {
    if (!emittedRest) {
      emitGuardedIteratorClose(
          iterReg, srcOrNextReg, /* ignoreInnerException */ false);
    }

    DirectLabel afterCatch;
    emitJmpTo(afterCatch);

    bindLabel(patTry.catchLabel);
    uint32_t exReg = allocTemp();
    emitCatch(exReg);
    emitGuardedIteratorClose(
        iterReg, srcOrNextReg, /* ignoreInnerException */ true);
    emitThrow(exReg);
    freeTemp(exReg);

    bindLabel(afterCatch);
    finalizeTryHandlers(patTry);
  }

  freeTemp(iterReg);
  freeTemp(srcOrNextReg);
}

void DirectFuncEmitter::emitDestructuringObject(
    ESTree::ObjectPatternNode *pat,
    uint32_t srcReg,
    bool isDeclInit) {
  // Always perform RequireObjectCoercible before evaluating any computed
  // property key or assignment target.
  {
    DirectLabel okLabel;
    bool nullIsTemp = false;
    uint32_t nullReg = getConstReg(ExprVal::makeNull(), nullIsTemp);
    emitCondJmp2(JNotEqualOp, JNotEqualLongOp, okLabel, srcReg, nullReg);
    if (nullIsTemp)
      freeTemp(nullReg);

    uint32_t msgReg = allocTemp();
    emitLoadConstStringByID(
        msgReg,
        modCtx_.getOrAddStringID("Cannot destructure 'undefined' or 'null'."));
    uint32_t tmpDst = allocTemp();
    emitBuiltinCall(
        tmpDst, BuiltinMethod::HermesBuiltin_throwTypeError, {msgReg});
    freeTemp(tmpDst);
    freeTemp(msgReg);
    bindLabel(okLabel);
  }

  bool hasRest = !pat->_properties.empty() &&
      llvh::isa<ESTree::RestElementNode>(&pat->_properties.back());

  struct ExcludedKey {
    bool isStatic{true};
    std::string staticStr{};
    uint32_t dynReg{kInvalidReg};
  };
  llvh::SmallVector<ExcludedKey, 4> excludedKeys;
  llvh::SmallVector<char, 32> stringStorage;

  for (ESTree::Node &elem : pat->_properties) {
    if (auto *rest = llvh::dyn_cast<ESTree::RestElementNode>(&elem)) {
      bool hasMemberLRef = targetHasSideEffects(rest->_argument);
      DirectLRef memberLRef{};
      if (hasMemberLRef) {
        memberLRef = createLRef(rest->_argument, LocalMutationSet::all());
      }

      uint32_t excludedObj = allocTemp();
      if (excludedKeys.empty()) {
        emitLoadConstUndefined(excludedObj);
      } else {
        uint32_t nullReg = allocTemp();
        emitLoadConstNull(nullReg);
        emitNewObjectWithParent(
            excludedObj, nullReg, modCtx_.bm.addEmptyObjectShape());
        freeTemp(nullReg);

        uint32_t zeroReg = allocTemp();
        emitLoadConstZero(zeroReg);
        for (const ExcludedKey &ek : excludedKeys) {
          if (ek.isStatic) {
            if (auto arrIdx = toArrayIndex(ek.staticStr)) {
              emitDefineOwnByIndex(excludedObj, zeroReg, *arrIdx);
            } else {
              emitPropDefineOwnById(
                  excludedObj,
                  zeroReg,
                  modCtx_.getOrAddIdentifierID(ek.staticStr));
            }
          } else {
            emitPutByValStrict(excludedObj, ek.dynReg, zeroReg);
          }
        }
        freeTemp(zeroReg);
      }

      uint32_t targetObj = allocTemp();
      emitNewObject(targetObj);
      uint32_t restObj = allocTemp();
      uint32_t cdpArgs[3] = {targetObj, srcReg, excludedObj};
      emitBuiltinCall(
          restObj, BuiltinMethod::HermesBuiltin_copyDataProperties, cdpArgs);
      freeTemp(targetObj);
      freeTemp(excludedObj);

      if (hasMemberLRef) {
        storeLRef(memberLRef, restObj, isDeclInit);
        releaseLRef(memberLRef);
      } else {
        emitDestructuringStore(rest->_argument, restObj, isDeclInit);
      }
      freeTemp(restObj);
      break;
    }

    auto *prop = llvh::cast<ESTree::PropertyNode>(&elem);
    ESTree::Node *valueTarget = prop->_value;
    ESTree::Node *init = nullptr;
    if (auto *assign =
            llvh::dyn_cast<ESTree::AssignmentPatternNode>(valueTarget)) {
      valueTarget = assign->_left;
      init = assign->_right;
    }

    Identifier nameHint = Identifier::getFromPointer(
        ESTree::getNameForAssignedFunction(valueTarget));

    if (!prop->_computed) {
      stringStorage.clear();
      llvh::StringRef keyStr = propertyKeyAsString(stringStorage, prop->_key);
      if (hasRest) {
        excludedKeys.push_back(ExcludedKey{true, keyStr.str(), kInvalidReg});
      }

      bool hasMemberLRef = targetHasSideEffects(valueTarget);
      DirectLRef memberLRef{};
      if (hasMemberLRef) {
        memberLRef = createLRef(valueTarget, LocalMutationSet::all());
      }

      uint32_t valReg = allocTemp();
      if (auto arrIdx = toArrayIndex(keyStr)) {
        if (*arrIdx <= UINT8_MAX) {
          emitGetByIndex(valReg, srcReg, static_cast<uint8_t>(*arrIdx));
        } else {
          uint32_t idxReg = allocTemp();
          emitLoadConstNumber(idxReg, static_cast<double>(*arrIdx));
          emitGetByVal(valReg, srcReg, idxReg);
          freeTemp(idxReg);
        }
      } else {
        emitPropGetById(
            valReg,
            srcReg,
            modCtx_.getOrAddIdentifierID(keyStr),
            /* tryGet */ false);
      }

      if (init) {
        emitOptionalInit(valReg, init, nameHint);
      }

      if (hasMemberLRef) {
        storeLRef(memberLRef, valReg, isDeclInit);
        releaseLRef(memberLRef);
      } else {
        emitDestructuringStore(valueTarget, valReg, isDeclInit);
      }
      freeTemp(valReg);
    } else {
      ExprVal keyVal = genExpr(prop->_key);
      uint32_t keyReg = allocTemp();
      if (hasRest) {
        bool kvIsTemp = false;
        uint32_t kvReg = materializeToReg(keyVal, kvIsTemp);
        emitToPropertyKey(keyReg, kvReg);
        if (kvIsTemp)
          freeTemp(kvReg);
        excludedKeys.push_back(ExcludedKey{false, {}, keyReg});
      } else {
        emitMaterializeInto(keyVal, keyReg);
        releaseVal(keyVal);
      }

      bool hasMemberLRef = targetHasSideEffects(valueTarget);
      DirectLRef memberLRef{};
      if (hasMemberLRef) {
        memberLRef = createLRef(valueTarget, LocalMutationSet::all());
      }

      uint32_t valReg = allocTemp();
      emitGetByVal(valReg, srcReg, keyReg);
      if (!hasRest) {
        freeTemp(keyReg);
      }

      if (init) {
        emitOptionalInit(valReg, init, nameHint);
      }

      if (hasMemberLRef) {
        storeLRef(memberLRef, valReg, isDeclInit);
        releaseLRef(memberLRef);
      } else {
        emitDestructuringStore(valueTarget, valReg, isDeclInit);
      }
      freeTemp(valReg);
    }
  }

  for (auto it = excludedKeys.rbegin(), e = excludedKeys.rend(); it != e;
       ++it) {
    if (!it->isStatic && it->dynReg != kInvalidReg) {
      freeTemp(it->dynReg);
    }
  }
}

ExprVal DirectFuncEmitter::genFunctionExpr(
    ESTree::FunctionExpressionNode *fe,
    uint32_t dstReg,
    Identifier nameHint,
    EnvSlotRef homeObjectSlot,
    ESTree::Node *parentNode) {
  auto *idNode = llvh::cast_or_null<ESTree::IdentifierNode>(fe->_id);
  Identifier name =
      idNode ? Identifier::getFromPointer(idNode->_name) : nameHint;

  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);
  emitClosureForNode(dst, fe, name, homeObjectSlot, parentNode);

  if (idNode) {
    if (const sema::Decl *decl = semCtx_.getDeclarationDecl(idNode)) {
      emitDeclStore(decl, dst, /* isDeclInit */ true);
    }
  }
  return ExprVal::makeReg(dst, dstIsTemp);
}

ExprVal DirectFuncEmitter::genArrowFunctionExpr(
    ESTree::ArrowFunctionExpressionNode *af,
    uint32_t dstReg,
    Identifier nameHint) {
  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);
  emitClosureForNode(dst, af, nameHint);
  return ExprVal::makeReg(dst, dstIsTemp);
}

} // namespace hbc
} // namespace hermes

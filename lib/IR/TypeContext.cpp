/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/IR/TypeContext.h"
#include "hermes/Support/HermesSafeMath.h"

#include "hermes/IR/IR.h"
#include "hermes/Platform/Unicode/CharacterProperties.h"

#include "llvh/ADT/DenseSet.h"
#include "llvh/ADT/STLExtras.h"
#include "llvh/ADT/SmallString.h"
#include "llvh/Support/MathExtras.h"
#include "llvh/Support/raw_ostream.h"

#include <algorithm>
#include <cassert>

namespace hermes {

using namespace type_internal;

namespace {

/// Number-family join (union / least-upper-bound), indexed [a][b].
constexpr uint8_t kNumberJoin[6][6] = {
    /*None  */ {0, 1, 2, 3, 4, 5},
    /*UInt31*/ {1, 1, 2, 3, 4, 5},
    /*Int32 */ {2, 2, 2, 4, 4, 5},
    /*Uint32*/ {3, 3, 4, 3, 4, 5},
    /*I∪U   */ {4, 4, 4, 4, 4, 5},
    /*Number*/ {5, 5, 5, 5, 5, 5},
};

/// Number-family meet (intersection / greatest-lower-bound), indexed [a][b].
constexpr uint8_t kNumberMeet[6][6] = {
    /*None  */ {0, 0, 0, 0, 0, 0},
    /*UInt31*/ {0, 1, 1, 1, 1, 1},
    /*Int32 */ {0, 1, 2, 1, 2, 2},
    /*Uint32*/ {0, 1, 1, 3, 3, 3},
    /*I∪U   */ {0, 1, 2, 3, 4, 4},
    /*Number*/ {0, 1, 2, 3, 4, 5},
};

/// Number-family subtract (a − b, tightest representable superset),
/// indexed [a][b].
constexpr uint8_t kNumberSub[6][6] = {
    /*None  */ {0, 0, 0, 0, 0, 0},
    /*UInt31*/ {1, 0, 0, 0, 0, 0},
    /*Int32 */ {2, 2, 0, 2, 0, 0},
    /*Uint32*/ {3, 3, 3, 0, 0, 0},
    /*I∪U   */ {4, 4, 3, 2, 0, 0},
    /*Number*/ {5, 5, 5, 5, 5, 0},
};

/// \return the primMask for a leaf \p k, or kNotMaskable if \p k is a
/// refined/compiler-internal kind that never participates in inference algebra
/// (Environment, PrivateName, FunctionCode, Bits32, refined object kinds,
/// Union).
constexpr uint16_t leafKindToMask(TypeKind k) {
  switch (k) {
    case TypeKind::NoType:
      return 0;
    case TypeKind::Undefined:
      return MB_Undefined;
    case TypeKind::Null:
      return MB_Null;
    case TypeKind::Boolean:
      return MB_Boolean;
    case TypeKind::BigInt:
      return MB_BigInt;
    case TypeKind::String:
      return MB_String;
    case TypeKind::Symbol:
      return MB_Symbol;
    case TypeKind::Object:
      return MB_Object;
    case TypeKind::Empty:
      return MB_Empty;
    case TypeKind::Uninit:
      return MB_Uninit;
    case TypeKind::Number:
      return NC_Number;
    case TypeKind::Int32:
      return NC_Int32;
    case TypeKind::Uint32:
      return NC_Uint32;
    case TypeKind::UInt31:
      return NC_UInt31;
    default:
      // Environment, PrivateName, FunctionCode, Bits32, refined kinds, Union.
      return kNotMaskable;
  }
}

/// \return true if \p k is a number kind (including subtypes).
bool isNumberKind(TypeKind k) {
  return k == TypeKind::Number || k == TypeKind::Int32 ||
      k == TypeKind::Uint32 || k == TypeKind::UInt31;
}

/// \return true if \p k is a refined object kind that carries payload data.
bool isRefinedKind(TypeKind k) {
  return k >= TypeKind::_RefinedFirst && k <= TypeKind::_RefinedLast;
}

/// \return true if \p k is an object kind (including refinements).
bool isObjectKind(TypeKind k) {
  switch (k) {
    case TypeKind::Object:
    case TypeKind::ClassInstance:
    case TypeKind::Array:
    case TypeKind::Tuple:
    case TypeKind::Function:
    case TypeKind::ExactObject:
    case TypeKind::UntypedFunction:
    case TypeKind::ClassConstructor:
      return true;
    default:
      return false;
  }
}

/// \return true if \p k is a primitive kind (including number subtypes).
bool isPrimitiveKind(TypeKind k) {
  switch (k) {
    case TypeKind::Number:
    case TypeKind::Int32:
    case TypeKind::Uint32:
    case TypeKind::UInt31:
    case TypeKind::String:
    case TypeKind::BigInt:
    case TypeKind::Null:
    case TypeKind::Undefined:
    case TypeKind::Boolean:
    case TypeKind::Symbol:
      return true;
    default:
      return false;
  }
}

/// \return true if \p k is a non-pointer kind (including number subtypes).
bool isNonPtrKind(TypeKind k) {
  switch (k) {
    case TypeKind::Number:
    case TypeKind::Int32:
    case TypeKind::Uint32:
    case TypeKind::UInt31:
    case TypeKind::Boolean:
    case TypeKind::Null:
    case TypeKind::Undefined:
    case TypeKind::Bits32:
      return true;
    default:
      return false;
  }
}

/// \return true if non-refined leaf kind \p a is a subtype of \p b.
/// Refined kinds are handled by TypeContext::isLeafSubtypeById.
bool isLeafSubtype(TypeKind a, TypeKind b) {
  assert(
      !isRefinedKind(a) && !isRefinedKind(b) &&
      "refined kinds are handled by TypeContext::isLeafSubtypeById");
  if (a == b)
    return true;
  // Int32, Uint32, UInt31 are subtypes of Number.
  if (b == TypeKind::Number &&
      (a == TypeKind::Int32 || a == TypeKind::Uint32 || a == TypeKind::UInt31))
    return true;
  // UInt31 is a subtype of both Int32 and Uint32.
  if (a == TypeKind::UInt31 && (b == TypeKind::Int32 || b == TypeKind::Uint32))
    return true;
  return false;
}

/// \return true if non-refined leaf kinds \p a and \p b have no values in
/// common. Refined kinds are handled by TypeContext::areLeafTypesDisjointById.
bool areLeafKindsDisjoint(TypeKind a, TypeKind b) {
  // If one is a subtype of the other, not disjoint.
  if (isLeafSubtype(a, b) || isLeafSubtype(b, a))
    return false;
  // Number family (Number, Int32, Uint32, UInt31) overlap pairwise.
  if (isNumberKind(a) && isNumberKind(b))
    return false;
  // All other pairs of different kinds are disjoint.
  return true;
}

/// Print the exact-object field name \p name: as is if it is an ASCII
/// identifier, otherwise as a double-quoted string with backslash escapes
/// (e.g. a key 'a-b' prints as "a-b").
void printFieldName(llvh::raw_ostream &OS, llvh::StringRef name) {
  bool isIdentifier = !name.empty() &&
      isASCIIIdentifierStart((unsigned char)name.front()) &&
      llvh::all_of(name.drop_front(), [](char c) {
        return isASCIIIdentifierContinue((unsigned char)c);
      });
  if (isIdentifier) {
    OS << name;
    return;
  }
  OS << '"';
  OS.write_escaped(name, /* UseHexEscapes */ true);
  OS << '"';
}

/// \return the display name of a leaf kind. Matches the strings used by
/// the old Type::print().
llvh::StringRef kindName(TypeKind k) {
  switch (k) {
    case TypeKind::NoType:
      return "notype";
    case TypeKind::Empty:
      return "empty";
    case TypeKind::Uninit:
      return "uninit";
    case TypeKind::Undefined:
      return "undefined";
    case TypeKind::Null:
      return "null";
    case TypeKind::Boolean:
      return "boolean";
    case TypeKind::Number:
      return "number";
    case TypeKind::BigInt:
      return "bigint";
    case TypeKind::String:
      return "string";
    case TypeKind::Symbol:
      return "symbol";
    case TypeKind::Environment:
      return "environment";
    case TypeKind::PrivateName:
      return "privateName";
    case TypeKind::FunctionCode:
      return "functionCode";
    case TypeKind::Object:
      return "object";
    case TypeKind::Bits32:
      return "bits32";
    case TypeKind::Int32:
      return "int32";
    case TypeKind::Uint32:
      return "uint32";
    case TypeKind::UInt31:
      return "uint31";
    case TypeKind::ClassInstance:
      return "classInstance";
    case TypeKind::Array:
      return "array";
    case TypeKind::Tuple:
      return "tuple";
    case TypeKind::Function:
      return "function";
    case TypeKind::ExactObject:
      return "exactObject";
    case TypeKind::UntypedFunction:
      return "untypedFunction";
    case TypeKind::ClassConstructor:
      return "classConstructor";
    case TypeKind::Union:
      return "union";
  }
  llvm_unreachable("unknown TypeKind");
}

} // anonymous namespace

TypeEntry TypeEntry::createLeaf(TypeKind k) {
  TypeEntry e{};
  e.kind = k;
  e.primMask = leafKindToMask(k);
  return e;
}

TypeEntry TypeEntry::createFunctionCode(uint32_t sigTypeId, bool isUntyped) {
  TypeEntry e = createLeaf(TypeKind::FunctionCode);
  e.functionCode.sigTypeId = sigTypeId;
  e.functionCode.isUntyped = isUntyped;
  return e;
}

TypeKind TypeContext::getKind(Type t) const {
  assert(t.id_ < entries_.size() && "Type ID out of range");
  return entries_[t.id_].kind;
}

llvh::ArrayRef<Type> TypeContext::getUnionArms(Type t) const {
  assert(t.id_ < entries_.size() && "Type ID out of range");
  const auto &entry = entries_[t.id_];
  assert(entry.kind == TypeKind::Union && "Not a union type");
  return llvh::ArrayRef<Type>(
      typeArrays_.data() + entry.union_.armOffset, entry.union_.armCount);
}

Type TypeContext::reserveClassInstance(Type superClass) {
  uint32_t id = entries_.size();
  TypeEntry e{}; // primMask defaults to kNotMaskable
  e.kind = TypeKind::ClassInstance;
  e.classInstance.superClassTypeId = superClass.id_;
  e.classInstance.className = Identifier{};
  e.classInstance.fieldOffset = 0;
  e.classInstance.fieldCount = 0;
  entries_.push_back(e);
  return Type{id};
}

void TypeContext::fillClassInstance(
    Type t,
    Identifier className,
    llvh::ArrayRef<ExactObjectField> fields) {
  assert(t.id_ < entries_.size() && "Type ID out of range");
  TypeEntry &e = entries_[t.id_];
  assert(e.kind == TypeKind::ClassInstance && "Not a ClassInstance entry");
  assert(
      llvh::all_of(
          fields,
          [](const ExactObjectField &f) {
            return f.variance == ObjectFieldVariance::Invariant;
          }) &&
      "class fields are invariant");
  // Copy first: fields may point into fieldArrays_, which the append below
  // can reallocate.
  llvh::SmallVector<ExactObjectField, 8> copy(fields.begin(), fields.end());
  e.classInstance.className = className;
  e.classInstance.fieldOffset = safePossiblyNarrowingCast<uint32_t>(
      fieldArrays_.size(), "field array offset overflow");
  e.classInstance.fieldCount =
      safePossiblyNarrowingCast<uint16_t>(copy.size(), "too many class fields");
  fieldArrays_.insert(fieldArrays_.end(), copy.begin(), copy.end());
}

Type TypeContext::createClassInstance(
    Type superClass,
    Identifier className,
    llvh::ArrayRef<ExactObjectField> fields) {
  Type t = reserveClassInstance(superClass);
  fillClassInstance(t, className, fields);
  return t;
}

Type TypeContext::getClassSuperType(Type t) const {
  assert(getKind(t) == TypeKind::ClassInstance && "Not a ClassInstance");
  return Type{entries_[t.id_].classInstance.superClassTypeId};
}

Identifier TypeContext::getClassName(Type t) const {
  assert(getKind(t) == TypeKind::ClassInstance && "Not a ClassInstance");
  return entries_[t.id_].classInstance.className;
}

llvh::ArrayRef<ExactObjectField> TypeContext::getClassFields(Type t) const {
  assert(getKind(t) == TypeKind::ClassInstance && "Not a ClassInstance");
  const auto &ci = entries_[t.id_].classInstance;
  return llvh::ArrayRef<ExactObjectField>(
      fieldArrays_.data() + ci.fieldOffset, ci.fieldCount);
}

Type TypeContext::reserveArray() {
  uint32_t id = entries_.size();
  TypeEntry e{}; // primMask defaults to kNotMaskable
  e.kind = TypeKind::Array;
  e.unfilled = true;
  e.array.elemTypeId = kNoTypeId;
  entries_.push_back(e);
  return Type{id};
}

void TypeContext::fillArray(Type t, Type elem) {
  assert(t.id_ < entries_.size() && "Type ID out of range");
  TypeEntry &e = entries_[t.id_];
  assert(e.kind == TypeKind::Array && "not an Array entry");
  assert(e.unfilled && "an Array entry is filled once");
  e.array.elemTypeId = elem.id_;
  e.unfilled = false;
}

Type TypeContext::createArray(Type elem) {
  auto it = arrayInternTable_.find(elem.id_);
  if (it != arrayInternTable_.end())
    return Type{it->second};
  Type t = reserveArray();
  fillArray(t, elem);
  arrayInternTable_[elem.id_] = t.id_;
  return t;
}

Type TypeContext::getArrayElementType(Type t) const {
  assert(getKind(t) == TypeKind::Array && "not an Array");
  return Type{entries_[t.id_].array.elemTypeId};
}

Type TypeContext::reserveTuple() {
  uint32_t id = entries_.size();
  TypeEntry e{}; // primMask defaults to kNotMaskable
  e.kind = TypeKind::Tuple;
  e.unfilled = true;
  e.tuple.elemOffset = 0;
  e.tuple.elemCount = 0;
  entries_.push_back(e);
  return Type{id};
}

void TypeContext::fillTuple(Type t, llvh::ArrayRef<Type> elems) {
  assert(t.id_ < entries_.size() && "Type ID out of range");
  TypeEntry &e = entries_[t.id_];
  assert(e.kind == TypeKind::Tuple && "not a Tuple entry");
  assert(e.unfilled && "a Tuple entry is filled once");
  // Copy first: elems may point into typeArrays_, which the append below can
  // reallocate.
  llvh::SmallVector<Type, 8> copy(elems.begin(), elems.end());
  e.tuple.elemOffset = safePossiblyNarrowingCast<uint32_t>(
      typeArrays_.size(), "type array offset overflow");
  e.tuple.elemCount = safePossiblyNarrowingCast<uint16_t>(
      copy.size(), "too many tuple elements");
  typeArrays_.insert(typeArrays_.end(), copy.begin(), copy.end());
  e.unfilled = false;
}

Type TypeContext::createTuple(llvh::ArrayRef<Type> elems) {
  TupleInternKey key;
  for (Type elem : elems)
    key.elems.push_back(elem.id_);

  auto it = tupleInternTable_.find(key);
  if (it != tupleInternTable_.end())
    return Type{it->second};

  Type t = reserveTuple();
  fillTuple(t, elems);
  tupleInternTable_[std::move(key)] = t.id_;
  return t;
}

llvh::ArrayRef<Type> TypeContext::getTupleElements(Type t) const {
  assert(getKind(t) == TypeKind::Tuple && "not a Tuple");
  const auto &tup = entries_[t.id_].tuple;
  return llvh::ArrayRef<Type>(
      typeArrays_.data() + tup.elemOffset, tup.elemCount);
}

Type TypeContext::reserveExactObject() {
  uint32_t id = entries_.size();
  TypeEntry e{}; // primMask defaults to kNotMaskable
  e.kind = TypeKind::ExactObject;
  e.unfilled = true;
  e.exactObject.fieldOffset = 0;
  e.exactObject.fieldCount = 0;
  entries_.push_back(e);
  return Type{id};
}

void TypeContext::fillExactObject(
    Type t,
    llvh::ArrayRef<ExactObjectField> fields) {
  assert(t.id_ < entries_.size() && "Type ID out of range");
  TypeEntry &e = entries_[t.id_];
  assert(e.kind == TypeKind::ExactObject && "not an ExactObject entry");
  assert(e.unfilled && "an ExactObject entry is filled once");
  // Copy first: fields may point into fieldArrays_, which the append below
  // can reallocate.
  llvh::SmallVector<ExactObjectField, 8> copy(fields.begin(), fields.end());
  e.exactObject.fieldOffset = safePossiblyNarrowingCast<uint32_t>(
      fieldArrays_.size(), "field array offset overflow");
  e.exactObject.fieldCount = safePossiblyNarrowingCast<uint16_t>(
      copy.size(), "too many exact object fields");
  fieldArrays_.insert(fieldArrays_.end(), copy.begin(), copy.end());
  e.unfilled = false;
}

Type TypeContext::createExactObject(llvh::ArrayRef<ExactObjectField> fields) {
  ExactObjectInternKey key;
  for (const ExactObjectField &f : fields)
    key.fields.push_back({f.name, f.type.id_, f.variance});

  auto it = exactObjectInternTable_.find(key);
  if (it != exactObjectInternTable_.end())
    return Type{it->second};

  Type t = reserveExactObject();
  fillExactObject(t, fields);
  exactObjectInternTable_[std::move(key)] = t.id_;
  return t;
}

llvh::ArrayRef<ExactObjectField> TypeContext::getExactObjectFields(
    Type t) const {
  assert(getKind(t) == TypeKind::ExactObject && "not an ExactObject");
  const auto &obj = entries_[t.id_].exactObject;
  return llvh::ArrayRef<ExactObjectField>(
      fieldArrays_.data() + obj.fieldOffset, obj.fieldCount);
}

Type TypeContext::reserveFunction() {
  uint32_t id = entries_.size();
  TypeEntry e{}; // primMask defaults to kNotMaskable
  e.kind = TypeKind::Function;
  e.unfilled = true;
  e.function.returnTypeId = kNoTypeId;
  e.function.thisTypeId = kNoTypeId;
  e.function.restTypeId = kNoTypeId;
  e.function.paramOffset = 0;
  e.function.paramCount = 0;
  e.function.isAsync = false;
  e.function.isGenerator = false;
  entries_.push_back(e);
  return Type{id};
}

void TypeContext::flagOmittableParamsOptional(
    llvh::MutableArrayRef<FunctionParam> params) const {
  for (FunctionParam &p : params)
    p.isOptional = p.isOptional || canBeUndefined(Type{p.typeId});
}

void TypeContext::fillFunction(
    Type t,
    Type ret,
    Type thisTy,
    Type restTy,
    llvh::ArrayRef<FunctionParam> params,
    bool isAsync,
    bool isGenerator) {
  assert(t.id_ < entries_.size() && "Type ID out of range");
  TypeEntry &e = entries_[t.id_];
  assert(e.kind == TypeKind::Function && "not a Function entry");
  assert(e.unfilled && "a Function entry is filled once");
  // Copy first: params may point into paramArrays_, which the append below
  // can reallocate.
  llvh::SmallVector<FunctionParam, 8> copy(params.begin(), params.end());
  flagOmittableParamsOptional(copy);
  e.function.returnTypeId = ret.id_;
  e.function.thisTypeId = thisTy.id_;
  e.function.restTypeId = restTy.id_;
  e.function.paramOffset = safePossiblyNarrowingCast<uint32_t>(
      paramArrays_.size(), "param array offset overflow");
  e.function.paramCount =
      safePossiblyNarrowingCast<uint16_t>(copy.size(), "too many params");
  e.function.isAsync = isAsync;
  e.function.isGenerator = isGenerator;
  paramArrays_.insert(paramArrays_.end(), copy.begin(), copy.end());
  e.unfilled = false;
}

Type TypeContext::createFunction(
    Type ret,
    Type thisTy,
    Type restTy,
    llvh::ArrayRef<FunctionParam> params,
    bool isAsync,
    bool isGenerator) {
  FunctionInternKey key;
  key.returnTypeId = ret.id_;
  key.thisTypeId = thisTy.id_;
  key.restTypeId = restTy.id_;
  key.isAsync = isAsync;
  key.isGenerator = isGenerator;
  key.params.assign(params.begin(), params.end());
  flagOmittableParamsOptional(key.params);

  auto it = functionInternTable_.find(key);
  if (it != functionInternTable_.end())
    return Type{it->second};

  Type t = reserveFunction();
  fillFunction(t, ret, thisTy, restTy, params, isAsync, isGenerator);
  functionInternTable_[std::move(key)] = t.id_;
  return t;
}

Type TypeContext::getFunctionReturn(Type t) const {
  assert(getKind(t) == TypeKind::Function && "not a Function");
  return Type{entries_[t.id_].function.returnTypeId};
}

Type TypeContext::getFunctionThis(Type t) const {
  assert(getKind(t) == TypeKind::Function && "not a Function");
  return Type{entries_[t.id_].function.thisTypeId};
}

Type TypeContext::getFunctionRest(Type t) const {
  assert(getKind(t) == TypeKind::Function && "not a Function");
  return Type{entries_[t.id_].function.restTypeId};
}

llvh::ArrayRef<FunctionParam> TypeContext::getFunctionParams(Type t) const {
  assert(getKind(t) == TypeKind::Function && "not a Function");
  const auto &fn = entries_[t.id_].function;
  return llvh::ArrayRef<FunctionParam>(
      paramArrays_.data() + fn.paramOffset, fn.paramCount);
}

Type TypeContext::getFunctionParamType(Type t, size_t i) const {
  llvh::ArrayRef<FunctionParam> params = getFunctionParams(t);
  assert(i < params.size() && "parameter index out of range");
  return Type{params[i].typeId};
}

bool TypeContext::getFunctionIsAsync(Type t) const {
  assert(getKind(t) == TypeKind::Function && "not a Function");
  return entries_[t.id_].function.isAsync;
}

bool TypeContext::getFunctionIsGenerator(Type t) const {
  assert(getKind(t) == TypeKind::Function && "not a Function");
  return entries_[t.id_].function.isGenerator;
}

Type TypeContext::createFunctionCode(Type sig) {
  assert(getKind(sig) == TypeKind::Function && "not a Function");
  auto it = functionCodeInternTable_.find(sig.id_);
  if (it != functionCodeInternTable_.end())
    return Type{it->second};

  uint32_t id = entries_.size();
  entries_.push_back(TypeEntry::createFunctionCode(sig.id_, false));
  functionCodeInternTable_[sig.id_] = id;
  return Type{id};
}

Type TypeContext::createUntypedFunctionCode() {
  if (untypedFunctionCodeId_ != kNoTypeId)
    return Type{untypedFunctionCodeId_};

  untypedFunctionCodeId_ = entries_.size();
  entries_.push_back(TypeEntry::createFunctionCode(kNoTypeId, true));
  return Type{untypedFunctionCodeId_};
}

llvh::Optional<Type> TypeContext::getFunctionCodeSignature(Type t) const {
  assert(getKind(t) == TypeKind::FunctionCode && "not a FunctionCode");
  uint32_t sig = entries_[t.id_].functionCode.sigTypeId;
  if (sig == kNoTypeId)
    return llvh::None;
  return Type{sig};
}

bool TypeContext::isUntypedFunctionCode(Type t) const {
  assert(getKind(t) == TypeKind::FunctionCode && "not a FunctionCode");
  return entries_[t.id_].functionCode.isUntyped;
}

Type TypeContext::createUntypedFunction(bool isAsync, bool isGenerator) {
  uint32_t &id = untypedFunctionIds_[isAsync * 2 + isGenerator];
  if (id != kNoTypeId)
    return Type{id};

  id = entries_.size();
  TypeEntry e = TypeEntry::createLeaf(TypeKind::UntypedFunction);
  e.untypedFunction.isAsync = isAsync;
  e.untypedFunction.isGenerator = isGenerator;
  entries_.push_back(e);
  return Type{id};
}

llvh::Optional<Type> TypeContext::findUntypedFunction(
    bool isAsync,
    bool isGenerator) const {
  uint32_t id = untypedFunctionIds_[isAsync * 2 + isGenerator];
  if (id == kNoTypeId)
    return llvh::None;
  return Type{id};
}

bool TypeContext::getUntypedFunctionIsAsync(Type t) const {
  assert(getKind(t) == TypeKind::UntypedFunction && "not an UntypedFunction");
  return entries_[t.id_].untypedFunction.isAsync;
}

bool TypeContext::getUntypedFunctionIsGenerator(Type t) const {
  assert(getKind(t) == TypeKind::UntypedFunction && "not an UntypedFunction");
  return entries_[t.id_].untypedFunction.isGenerator;
}

Type TypeContext::createClassConstructor(Type instance) {
  assert(
      (getKind(instance) == TypeKind::ClassInstance ||
       getKind(instance) == TypeKind::Array) &&
      "not a ClassInstance or an Array");
  auto it = classConstructorInternTable_.find(instance.id_);
  if (it != classConstructorInternTable_.end())
    return Type{it->second};

  uint32_t id = entries_.size();
  TypeEntry e = TypeEntry::createLeaf(TypeKind::ClassConstructor);
  e.classConstructor.instanceTypeId = instance.id_;
  entries_.push_back(e);
  classConstructorInternTable_[instance.id_] = id;
  return Type{id};
}

Type TypeContext::getClassConstructorInstance(Type t) const {
  assert(getKind(t) == TypeKind::ClassConstructor && "not a ClassConstructor");
  return Type{entries_[t.id_].classConstructor.instanceTypeId};
}

bool TypeContext::isSubclass(Type a, Type b) const {
  assert(getKind(a) == TypeKind::ClassInstance && "a is not a class");
  assert(getKind(b) == TypeKind::ClassInstance && "b is not a class");
  uint32_t cur = a.id_;
  while (cur != kNoTypeId) {
    if (cur == b.id_)
      return true;
    if (entries_[cur].kind != TypeKind::ClassInstance)
      break;
    cur = entries_[cur].classInstance.superClassTypeId;
  }
  return false;
}

Type TypeContext::arrayChainEnd(Type k) const {
  assert(
      (getKind(k) == TypeKind::ClassInstance ||
       getKind(k) == TypeKind::Array) &&
      "not a ClassInstance or an Array");
  uint32_t cur = k.id_;
  while (entries_[cur].kind == TypeKind::ClassInstance)
    cur = entries_[cur].classInstance.superClassTypeId;
  return Type{cur};
}

bool TypeContext::isLeafSubtypeById(uint32_t a, uint32_t b) const {
  if (llvh::Optional<bool> shallow = shallowLeafSubtype(a, b))
    return *shallow;
  return deepLeafSubtype(a, b).holds;
}

llvh::Optional<bool> TypeContext::shallowLeafSubtype(uint32_t a, uint32_t b)
    const {
  if (a == b)
    return true;
  TypeKind ak = entries_[a].kind;
  TypeKind bk = entries_[b].kind;
  // Every FunctionCode form is a subset of the plain one, the top of the kind,
  // and of no other form.
  if (ak == TypeKind::FunctionCode && bk == TypeKind::FunctionCode)
    return b == kFunctionCodeId;
  if (isRefinedKind(ak) || isRefinedKind(bk)) {
    // Every refinement is a subtype of unrefined Object.
    if (isRefinedKind(ak) && bk == TypeKind::Object)
      return true;
    // Nominal class subtyping via the superclass chain.
    if (ak == TypeKind::ClassInstance && bk == TypeKind::ClassInstance)
      return isSubclass(Type{a}, Type{b});
    // A class whose superclass chain ends at an array is a subtype of every
    // array equivalent to that one (DS7): comparing the two arrays needs
    // their payloads.
    if (ak == TypeKind::ClassInstance && bk == TypeKind::Array) {
      if (getKind(arrayChainEnd(Type{a})) == TypeKind::Array)
        return llvh::None;
      return false;
    }
    if (ak == TypeKind::ClassConstructor && bk == TypeKind::ClassConstructor)
      return shallowClassConstructorSubtype(a, b);
    // Two arrays, tuples, functions or exact objects compare their payloads
    // (DS5-DS7).
    if (ak == bk &&
        (ak == TypeKind::Array || ak == TypeKind::Tuple ||
         ak == TypeKind::Function || ak == TypeKind::ExactObject))
      return llvh::None;
    // All other refined relationships -- different categories, refined vs
    // primitive -- are not subtypes.
    return false;
  }
  return isLeafSubtype(ak, bk);
}

bool TypeContext::areLeafTypesDisjointById(uint32_t a, uint32_t b) const {
  TypeKind ak = entries_[a].kind;
  TypeKind bk = entries_[b].kind;
  // Code has exactly one signature (or is untyped), so distinct FunctionCode
  // forms other than the plain one share no value.
  if (ak == TypeKind::FunctionCode && bk == TypeKind::FunctionCode)
    return a != b && a != kFunctionCodeId && b != kFunctionCodeId;
  if (isRefinedKind(ak) || isRefinedKind(bk)) {
    if (ak == TypeKind::ClassConstructor && bk == TypeKind::ClassConstructor)
      return areClassConstructorsDisjoint(a, b);
    // Subtype either way => overlap.
    if (isLeafSubtypeById(a, b) || isLeafSubtypeById(b, a))
      return false;
    // Two classes with no inheritance relation are disjoint.
    if (ak == TypeKind::ClassInstance && bk == TypeKind::ClassInstance)
      return true;
    // Exactly one is refined: disjoint unless the other is Object (which the
    // subtype check above already resolved as overlap).
    if (isRefinedKind(ak) != isRefinedKind(bk)) {
      TypeKind other = isRefinedKind(ak) ? bk : ak;
      return other != TypeKind::Object;
    }
    // Two distinct structural refined types, class vs structural, an untyped
    // function vs any other refined type, or a class constructor vs a refined
    // type of another kind: conservatively NOT disjoint (D5).
    return false;
  }
  return areLeafKindsDisjoint(ak, bk);
}

llvh::Optional<bool> TypeContext::shallowClassConstructorSubtype(
    uint32_t a,
    uint32_t b) const {
  Type aKey = getClassConstructorInstance(Type{a});
  Type bKey = getClassConstructorInstance(Type{b});
  if (getKind(bKey) == TypeKind::Array) {
    // The array at the end of aKey's chain against bKey: comparing two
    // arrays needs their payloads.
    if (getKind(arrayChainEnd(aKey)) == TypeKind::Array)
      return llvh::None;
    return false;
  }
  return getKind(aKey) == TypeKind::ClassInstance && isSubclass(aKey, bKey);
}

bool TypeContext::areClassConstructorsDisjoint(uint32_t a, uint32_t b) const {
  // Two array keys always overlap, whatever their element types: separately
  // specialized Array<T> classes can have equivalent element types, so the IR
  // cannot reliably tell their constructors apart (DS8).
  if (getKind(getClassConstructorInstance(Type{a})) == TypeKind::Array &&
      getKind(getClassConstructorInstance(Type{b})) == TypeKind::Array)
    return false;
  // A subtype pair overlaps. Where the subtype rule compares two arrays, they
  // are established as unrelated only by a false answer that is resolved: an
  // answer by id on an unfilled entry establishes nothing (DS10). Elsewhere
  // the superclass chains decide.
  auto notSubtype = [this](uint32_t x, uint32_t y) {
    if (llvh::Optional<bool> shallow = shallowLeafSubtype(x, y))
      return !*shallow;
    DeepAnswer d = deepLeafSubtype(x, y);
    return d.resolved && !d.holds;
  };
  return notSubtype(a, b) && notSubtype(b, a);
}

bool TypeContext::isNoType(Type t) const {
  return entries_[t.id_].kind == TypeKind::NoType;
}

template <typename Pred>
bool TypeContext::containsMatchingKind(uint32_t id, Pred pred) const {
  assert(id < entries_.size() && "Type ID out of range");
  const auto &entry = entries_[id];
  if (entry.kind != TypeKind::Union)
    return pred(entry.kind);
  auto arms = getUnionArms(Type{id});
  for (Type arm : arms) {
    assert(entries_[arm.id_].kind != TypeKind::Union && "Nested unions");
    if (pred(entries_[arm.id_].kind))
      return true;
  }
  return false;
}

template <typename Pred>
bool TypeContext::allMatchKind(uint32_t id, Pred pred) const {
  assert(id < entries_.size() && "Type ID out of range");
  const auto &entry = entries_[id];
  if (entry.kind == TypeKind::NoType)
    return false;
  if (entry.kind != TypeKind::Union)
    return pred(entry.kind);
  auto arms = getUnionArms(Type{id});
  for (Type arm : arms) {
    if (!pred(entries_[arm.id_].kind))
      return false;
  }
  return true;
}

unsigned TypeContext::countKinds(Type t) const {
  assert(t.id_ < entries_.size() && "Type ID out of range");
  const auto &entry = entries_[t.id_];
  if (entry.kind == TypeKind::NoType)
    return 0;
  if (entry.kind == TypeKind::Union)
    return entry.union_.armCount;
  return 1;
}

TypeKind TypeContext::getFirstKind(Type t) const {
  assert(t.id_ < entries_.size() && "Type ID out of range");
  const auto &entry = entries_[t.id_];
  if (entry.kind != TypeKind::Union)
    return entry.kind;
  // For unions, return the kind of the first arm.
  auto arms = getUnionArms(t);
  assert(!arms.empty() && "Union with no arms");
  return entries_[arms[0].id_].kind;
}

/// The state of one call to TypeContext::print(). print() walks the type
/// twice in the same order: the first walk finds the types reached again
/// after their first occurrence has finished printing (reused), and the
/// second labels them and prints references to them. A type without such
/// sharing needs only the first walk, whose output is then kept.
class TypeContext::PrintState {
 public:
  /// The ids of the structural types (arrays, functions, tuples and exact
  /// objects) whose payload is currently being printed, and of the
  /// signatures that FunctionCode types are printing, outermost first. Used
  /// to print back-references.
  llvh::SmallVector<uint32_t, 8> enclosing{};
  /// The ids of the types whose first occurrence has started printing.
  llvh::DenseSet<uint32_t> started{};
  /// The ids of the types whose first occurrence has finished printing.
  llvh::DenseSet<uint32_t> finished{};
  /// The ids of the types reached again after their first occurrence has
  /// finished printing. Filled by the first walk, read by the second.
  llvh::DenseSet<uint32_t> reused{};
  /// The label number of each labeled type printed so far by the second
  /// walk.
  llvh::DenseMap<uint32_t, unsigned> labels{};
  /// Whether this is the second walk, which prints labels and references.
  bool labeling = false;

  /// Prepare for the second walk: keep reused and forget the rest.
  void startLabeling() {
    assert(enclosing.empty() && "walk did not finish");
    started.clear();
    finished.clear();
    labeling = true;
  }

  /// Refer to the type with id \p id, whose first occurrence has finished
  /// printing: append "#K" to \p OS in the second walk, and record the type
  /// as reused in the first.
  void printLabelReference(llvh::raw_ostream &OS, uint32_t id);
};

void TypeContext::PrintState::printLabelReference(
    llvh::raw_ostream &OS,
    uint32_t id) {
  assert(finished.count(id) && "not printed yet");
  if (!labeling) {
    // The output of this walk is discarded once a type is reused.
    reused.insert(id);
    return;
  }
  auto it = labels.find(id);
  assert(it != labels.end() && "reused type was not labeled");
  OS << '#' << it->second;
}

void TypeContext::printLeaf(llvh::raw_ostream &OS, uint32_t id, PrintState &st)
    const {
  TypeKind k = entries_[id].kind;
  if (k == TypeKind::ClassInstance) {
    OS << "classInstance(";
    printClassName(OS, id);
    OS << ')';
    return;
  }
  if (k == TypeKind::ClassConstructor) {
    uint32_t instance = entries_[id].classConstructor.instanceTypeId;
    OS << "classConstructor(";
    if (entries_[instance].kind == TypeKind::ClassInstance)
      printClassName(OS, instance);
    else
      printType(OS, instance, st);
    OS << ')';
    return;
  }
  if (k == TypeKind::Array || k == TypeKind::Function || k == TypeKind::Tuple ||
      k == TypeKind::ExactObject) {
    if (printReference(OS, id, st))
      return;
    printOccurrence(OS, id, st, false, [&]() {
      st.enclosing.push_back(id);
      OS << kindName(k) << '(';
      printStructuralPayload(OS, id, st);
      OS << ')';
      st.enclosing.pop_back();
    });
    return;
  }
  OS << kindName(k);
  if (k == TypeKind::UntypedFunction) {
    const auto &fn = entries_[id].untypedFunction;
    if (fn.isAsync && fn.isGenerator)
      OS << "(async generator)";
    else if (fn.isAsync)
      OS << "(async)";
    else if (fn.isGenerator)
      OS << "(generator)";
    return;
  }
  if (k != TypeKind::FunctionCode)
    return;
  if (isUntypedFunctionCode(Type{id})) {
    OS << "(untyped)";
    return;
  }
  if (auto sig = getFunctionCodeSignature(Type{id})) {
    uint32_t sigId = sig->id_;
    OS << '(';
    if (!printReference(OS, sigId, st)) {
      printOccurrence(OS, sigId, st, false, [&]() {
        st.enclosing.push_back(sigId);
        printSignature(OS, sigId, st);
        st.enclosing.pop_back();
      });
    }
    OS << ')';
  }
}

void TypeContext::printClassName(llvh::raw_ostream &OS, uint32_t id) const {
  assert(entries_[id].kind == TypeKind::ClassInstance && "not a ClassInstance");
  Identifier name = entries_[id].classInstance.className;
  if (name.isValid())
    OS << name.str();
}

bool TypeContext::printBackReference(
    llvh::raw_ostream &OS,
    uint32_t id,
    llvh::ArrayRef<uint32_t> enclosing) const {
  auto it = std::find(enclosing.rbegin(), enclosing.rend(), id);
  if (it == enclosing.rend())
    return false;
  OS << '^' << (it - enclosing.rbegin()) + 1;
  return true;
}

bool TypeContext::printReference(
    llvh::raw_ostream &OS,
    uint32_t id,
    PrintState &st) const {
  if (printBackReference(OS, id, st.enclosing))
    return true;
  if (!st.finished.count(id))
    return false;
  st.printLabelReference(OS, id);
  return true;
}

void TypeContext::printOccurrence(
    llvh::raw_ostream &OS,
    uint32_t id,
    PrintState &st,
    bool parenthesize,
    llvh::function_ref<void()> printBody) const {
  bool first = st.started.insert(id).second;
  assert(
      (first || entries_[id].kind == TypeKind::Union) &&
      "a structural type is printed again while it is being printed");
  bool labeled = first && st.labeling && st.reused.count(id);
  if (labeled) {
    unsigned label = st.labels.size() + 1;
    st.labels[id] = label;
    OS << '#' << label << '=';
    if (parenthesize)
      OS << '(';
  }
  printBody();
  if (labeled && parenthesize)
    OS << ')';
  if (first)
    st.finished.insert(id);
}

bool TypeContext::printsPayloadType(uint32_t id) const {
  const TypeEntry &entry = entries_[id];
  switch (entry.kind) {
    case TypeKind::Array:
    case TypeKind::Function:
    case TypeKind::Tuple:
    case TypeKind::ExactObject:
      return true;
    case TypeKind::ClassConstructor:
      return entries_[entry.classConstructor.instanceTypeId].kind !=
          TypeKind::ClassInstance;
    case TypeKind::FunctionCode:
      return getFunctionCodeSignature(Type{id}).hasValue();
    default:
      return false;
  }
}

void TypeContext::printSignature(
    llvh::raw_ostream &OS,
    uint32_t id,
    PrintState &st) const {
  const auto &fn = entries_[id].function;
  if (fn.isAsync)
    OS << "async ";
  if (fn.isGenerator)
    OS << "generator ";
  OS << '(';
  bool first = true;
  auto separate = [&]() {
    if (!first)
      OS << ", ";
    first = false;
  };
  if (fn.thisTypeId != kNoTypeId) {
    separate();
    OS << "this: ";
    printType(OS, fn.thisTypeId, st);
  }
  for (const FunctionParam &param : getFunctionParams(Type{id})) {
    separate();
    printType(OS, param.typeId, st);
    if (param.isOptional)
      OS << '=';
  }
  if (fn.restTypeId != kNoTypeId) {
    separate();
    OS << "...";
    printType(OS, fn.restTypeId, st);
  }
  OS << ") => ";
  printType(OS, fn.returnTypeId, st);
}

void TypeContext::printStructuralPayload(
    llvh::raw_ostream &OS,
    uint32_t id,
    PrintState &st) const {
  const TypeEntry &entry = entries_[id];
  switch (entry.kind) {
    case TypeKind::Array:
      printType(OS, entry.array.elemTypeId, st);
      return;
    case TypeKind::Function:
      printSignature(OS, id, st);
      return;
    case TypeKind::Tuple: {
      bool first = true;
      for (Type elem : getTupleElements(Type{id})) {
        if (!first)
          OS << ", ";
        first = false;
        printType(OS, elem.id_, st);
      }
      return;
    }
    case TypeKind::ExactObject: {
      bool first = true;
      for (const ExactObjectField &field : getExactObjectFields(Type{id})) {
        if (!first)
          OS << ", ";
        first = false;
        if (field.variance == ObjectFieldVariance::ReadOnly)
          OS << '+';
        else if (field.variance == ObjectFieldVariance::WriteOnly)
          OS << '-';
        if (field.name.isValid())
          printFieldName(OS, field.name.str());
        OS << ": ";
        printType(OS, field.type.id_, st);
      }
      return;
    }
    default:
      llvm_unreachable("not a structural refined kind");
  }
}

void TypeContext::printType(llvh::raw_ostream &OS, uint32_t id, PrintState &st)
    const {
  assert(id < entries_.size() && "Type ID out of range");
  Type t{id};
  const auto &entry = entries_[id];

  if (entry.kind == TypeKind::NoType) {
    OS << "notype";
    return;
  }

  if (entry.kind != TypeKind::Union) {
    printLeaf(OS, id, st);
    return;
  }

  // A finished union is a shareable one already printed: refer to it before
  // scanning its arms. No union is ever enclosing.
  if (st.finished.count(id)) {
    st.printLabelReference(OS, id);
    return;
  }

  // The "any" shorthand: a superset of AnyType prints "any" and then its arms
  // outside AnyType (empty, uninit, ...). Otherwise every arm is printed,
  // pipe-separated.
  auto arms = getUnionArms(t);
  bool anyForm = isSubsetOf(Type{kAnyTypeId}, t);
  auto isPrinted = [&](Type arm) {
    return !anyForm || !isSubsetOf(arm, Type{kAnyTypeId});
  };
  auto printArms = [&]() {
    bool first = !anyForm;
    if (anyForm)
      OS << "any";
    for (Type arm : arms) {
      if (!isPrinted(arm))
        continue;
      if (!first)
        OS << '|';
      first = false;
      printLeaf(OS, arm.id_, st);
    }
  };
  bool shareable = llvh::any_of(arms, [&](Type arm) {
    return isPrinted(arm) && printsPayloadType(arm.id_);
  });
  if (!shareable) {
    printArms();
    return;
  }
  printOccurrence(OS, id, st, true, printArms);
}

void TypeContext::print(llvh::raw_ostream &OS, Type t) const {
  PrintState st{};
  // The first walk keeps its text in memory, so that a type without sharing
  // is walked once, at the cost of a copy of the printed text.
  llvh::SmallString<128> plain{};
  llvh::raw_svector_ostream plainOS{plain};
  printType(plainOS, t.id_, st);
  if (st.reused.empty()) {
    OS << plain;
    return;
  }
  st.startLabeling();
  printType(OS, t.id_, st);
}

bool TypeContext::isKnownPrimitiveType(Type t) const {
  uint16_t m = entries_[t.id_].primMask;
  // Every JavaScript primitive -- including each number subtype -- is maskable,
  // so a non-maskable type necessarily contains a non-primitive component and
  // cannot be a single primitive.
  if (m == kNotMaskable)
    return false;
  // Object/Empty/Uninit are not JavaScript primitives.
  if (m & (MB_Object | MB_Empty | MB_Uninit))
    return false;
  // Count distinct JavaScript primitive types. The number family
  // (Number/Int32/Uint32/UInt31, and any union of them) is the single
  // primitive "number", so a non-empty number code contributes exactly one
  // regardless of which subtypes it covers.
  unsigned disCount = llvh::countPopulation((uint16_t)(m & ~kNumCodeMask));
  unsigned numCount = (m & kNumCodeMask) != NC_None ? 1 : 0;
  return disCount + numCount == 1;
}

bool TypeContext::canBeAny(Type t) const {
  return isSubsetOf(Type{kAnyTypeId}, t);
}

bool TypeContext::canBeType(Type a, Type b) const {
  return isSubsetOf(b, a);
}

bool TypeContext::isProperSubsetOf(Type a, Type b) const {
  return isSubsetOf(a, b) && !isSubsetOf(b, a);
}

bool TypeContext::equivalent(Type a, Type b) const {
  return a == b || (isSubsetOf(a, b) && isSubsetOf(b, a));
}

llvh::iterator_range<Type::iterator> TypeContext::arms(Type t) const {
  return {t.begin(*this), t.end(*this)};
}

bool TypeContext::canBeNumber(Type t) const {
  uint16_t m = entries_[t.id_].primMask;
  if (m != kNotMaskable)
    return (m & kNumCodeMask) != NC_None;
  return containsMatchingKind(t.id_, isNumberKind);
}

bool TypeContext::canBeBits32(Type t) const {
  if (entries_[t.id_].primMask != kNotMaskable)
    return false;
  return containsMatchingKind(
      t.id_, [](TypeKind k) { return k == TypeKind::Bits32; });
}

bool TypeContext::canBeString(Type t) const {
  uint16_t m = entries_[t.id_].primMask;
  if (m != kNotMaskable)
    return (m & MB_String) != 0;
  return containsMatchingKind(
      t.id_, [](TypeKind k) { return k == TypeKind::String; });
}

bool TypeContext::canBeObject(Type t) const {
  uint16_t m = entries_[t.id_].primMask;
  if (m != kNotMaskable)
    return (m & MB_Object) != 0;
  return containsMatchingKind(t.id_, isObjectKind);
}

bool TypeContext::canBeNull(Type t) const {
  uint16_t m = entries_[t.id_].primMask;
  if (m != kNotMaskable)
    return (m & MB_Null) != 0;
  return containsMatchingKind(
      t.id_, [](TypeKind k) { return k == TypeKind::Null; });
}

bool TypeContext::canBeUndefined(Type t) const {
  uint16_t m = entries_[t.id_].primMask;
  if (m != kNotMaskable)
    return (m & MB_Undefined) != 0;
  return containsMatchingKind(
      t.id_, [](TypeKind k) { return k == TypeKind::Undefined; });
}

bool TypeContext::canBeEmpty(Type t) const {
  uint16_t m = entries_[t.id_].primMask;
  if (m != kNotMaskable)
    return (m & MB_Empty) != 0;
  return containsMatchingKind(
      t.id_, [](TypeKind k) { return k == TypeKind::Empty; });
}

bool TypeContext::canBeUninit(Type t) const {
  uint16_t m = entries_[t.id_].primMask;
  if (m != kNotMaskable)
    return (m & MB_Uninit) != 0;
  return containsMatchingKind(
      t.id_, [](TypeKind k) { return k == TypeKind::Uninit; });
}

bool TypeContext::canBeBigInt(Type t) const {
  uint16_t m = entries_[t.id_].primMask;
  if (m != kNotMaskable)
    return (m & MB_BigInt) != 0;
  return containsMatchingKind(
      t.id_, [](TypeKind k) { return k == TypeKind::BigInt; });
}

bool TypeContext::canBeBoolean(Type t) const {
  uint16_t m = entries_[t.id_].primMask;
  if (m != kNotMaskable)
    return (m & MB_Boolean) != 0;
  return containsMatchingKind(
      t.id_, [](TypeKind k) { return k == TypeKind::Boolean; });
}

bool TypeContext::canBeSymbol(Type t) const {
  uint16_t m = entries_[t.id_].primMask;
  if (m != kNotMaskable)
    return (m & MB_Symbol) != 0;
  return containsMatchingKind(
      t.id_, [](TypeKind k) { return k == TypeKind::Symbol; });
}

bool TypeContext::isPrimitive(Type t) const {
  {
    uint16_t m = entries_[t.id_].primMask;
    if (m != kNotMaskable)
      return m != 0 && (m & (MB_Object | MB_Empty | MB_Uninit)) == 0;
  }
  return allMatchKind(t.id_, isPrimitiveKind);
}

bool TypeContext::canBePrimitive(Type t) const {
  {
    uint16_t m = entries_[t.id_].primMask;
    if (m != kNotMaskable)
      return (m & kNumCodeMask) != NC_None ||
          (m &
           (MB_Undefined | MB_Null | MB_Boolean | MB_BigInt | MB_String |
            MB_Symbol)) != 0;
  }
  return containsMatchingKind(t.id_, isPrimitiveKind);
}

bool TypeContext::isIDZType(Type t) const {
  // A field needs IDZ unless it can hold a non-symbol primitive or raw bits,
  // which provide a representable literal default (0/""/false/0n/undefined/
  // null). Object types and symbol have no such default and must be
  // IDZ-checked.
  {
    uint16_t m = entries_[t.id_].primMask;
    if (m != kNotMaskable)
      return (m & kNumCodeMask) == NC_None &&
          (m & (MB_Undefined | MB_Null | MB_Boolean | MB_BigInt | MB_String)) ==
          0;
  }
  return !containsMatchingKind(t.id_, [](TypeKind k) {
    return (isPrimitiveKind(k) && k != TypeKind::Symbol) ||
        k == TypeKind::Bits32;
  });
}

bool TypeContext::isNonPtr(Type t) const {
  {
    uint16_t m = entries_[t.id_].primMask;
    if (m != kNotMaskable)
      return m != 0 &&
          (m &
           (MB_BigInt | MB_String | MB_Symbol | MB_Object | MB_Empty |
            MB_Uninit)) == 0;
  }
  return allMatchKind(t.id_, isNonPtrKind);
}

llvh::Optional<bool> TypeContext::leafMaskSubset(Type a, Type b) const {
  uint16_t ma = entries_[a.id_].primMask;
  uint16_t mb = entries_[b.id_].primMask;
  if (ma == kNotMaskable || mb == kNotMaskable)
    return llvh::None;
  uint16_t aDis = (uint16_t)(ma & ~kNumCodeMask);
  uint16_t bDis = (uint16_t)(mb & ~kNumCodeMask);
  if ((aDis & bDis) != aDis)
    return false;
  // a_num <: b_num  iff  meet(a_num,b_num) == a_num
  uint16_t na = ma & kNumCodeMask, nb = mb & kNumCodeMask;
  return kNumberMeet[na][nb] == na;
}

bool TypeContext::isSubsetOf(Type a, Type b) const {
  if (llvh::Optional<bool> fast = subsetFastPath(a, b))
    return *fast;
  return subsetByArms(a, b);
}

bool TypeContext::subsetByArms(Type a, Type b) const {
  ArmWalk walk{*this, a, b};
  uint32_t x;
  uint32_t y;
  while (walk.next(*this, x, y))
    walk.answer(isLeafSubtypeById(x, y));
  return walk.result();
}

bool TypeContext::areDisjoint(Type a, Type b) const {
  if (a.id_ == kNoTypeId || b.id_ == kNoTypeId)
    return true;
  if (a.id_ == b.id_)
    return false;

  uint16_t ma = entries_[a.id_].primMask;
  uint16_t mb = entries_[b.id_].primMask;
  if (ma != kNotMaskable && mb != kNotMaskable) {
    if ((ma & ~kNumCodeMask) & (mb & ~kNumCodeMask))
      return false; // shared disjoint kind
    return kNumberMeet[ma & kNumCodeMask][mb & kNumCodeMask] == NC_None;
  }

  TypeKind aKind = entries_[a.id_].kind;
  TypeKind bKind = entries_[b.id_].kind;

  // Union on left: disjoint iff all arms are disjoint from b.
  if (aKind == TypeKind::Union) {
    for (Type arm : getUnionArms(a)) {
      if (!areDisjoint(arm, b))
        return false;
    }
    return true;
  }

  // Union on right: disjoint iff a is disjoint from all arms.
  if (bKind == TypeKind::Union) {
    for (Type arm : getUnionArms(b)) {
      if (!areDisjoint(a, arm))
        return false;
    }
    return true;
  }

  // Both leaf types (id-aware, conservative for refined kinds).
  return areLeafTypesDisjointById(a.id_, b.id_);
}

uint32_t TypeContext::createUnionImpl(uint32_t a, uint32_t b) {
  llvh::SmallVector<GroupedArm, 16> arms;
  uint32_t nextGroup = 0;
  addUnionOperand(arms, a, nextGroup);
  addUnionOperand(arms, b, nextGroup);
  return createUnionFromGroupedArms(arms);
}

Type TypeContext::unionTy(Type a, Type b) {
  if (a.id_ == b.id_)
    return a;
  if (a.id_ == kNoTypeId)
    return b;
  if (b.id_ == kNoTypeId)
    return a;
  uint16_t ma = entries_[a.id_].primMask;
  uint16_t mb = entries_[b.id_].primMask;
  if (ma != kNotMaskable && mb != kNotMaskable) {
    uint16_t dis = (uint16_t)((ma | mb) & ~kNumCodeMask);
    uint16_t nc = kNumberJoin[ma & kNumCodeMask][mb & kNumCodeMask];
    return lookupPrimMask((uint16_t)(dis | nc));
  }
  // When one operand is a subset of the other, the union is the other one,
  // unless it is a stale union or holds an arm equivalent to an arm of the
  // subset by a larger id (absorbsSubset): then the union is built, so the
  // result does not depend on the order of the operands (DS9).
  if (isSubsetOf(a, b) && absorbsSubset(b, a))
    return b;
  if (isSubsetOf(b, a) && absorbsSubset(a, b))
    return a;
  return Type{createUnionImpl(a.id_, b.id_)};
}

bool TypeContext::absorbsSubset(Type sup, Type sub) const {
  const TypeEntry &supEntry = entries_[sup.id_];
  // The arms of a stale union may have become related since it was built
  // (DS10), so it is not known to be a normalized union.
  if (supEntry.kind == TypeKind::Union && supEntry.union_.mayBeStale)
    return false;
  llvh::ArrayRef<Type> supArms = supEntry.kind == TypeKind::Union
      ? getUnionArms(sup)
      : llvh::ArrayRef<Type>(sup);
  llvh::ArrayRef<Type> subArms = entries_[sub.id_].kind == TypeKind::Union
      ? getUnionArms(sub)
      : llvh::ArrayRef<Type>(sub);
  // The arms of a union are in id order.
  auto byId = [](Type x, Type y) { return x.id_ < y.id_; };
  for (Type y : subArms) {
    const Type *larger =
        std::upper_bound(supArms.begin(), supArms.end(), y, byId);
    if (larger != supArms.begin() && larger[-1] == y)
      continue;
    // y is a subset of an arm of sup. An arm of sup with a larger id that is
    // a subset of y is then equivalent to y, the arms of sup being pairwise
    // unrelated, and the union keeps y instead.
    for (const Type *x = larger; x != supArms.end(); ++x) {
      if (isLeafSubtypeById(x->id_, y.id_))
        return false;
    }
  }
  return true;
}

Type TypeContext::unionOf(llvh::ArrayRef<Type> types, bool *resolved) {
  uint16_t dis = 0;
  uint16_t nc = NC_None;
  bool maskable = true;
  for (Type t : types) {
    uint16_t m = entries_[t.id_].primMask;
    if (m == kNotMaskable) {
      maskable = false;
      break;
    }
    dis |= (uint16_t)(m & ~kNumCodeMask);
    nc = kNumberJoin[nc][m & kNumCodeMask];
  }
  if (maskable) {
    if (resolved)
      *resolved = true;
    return lookupPrimMask((uint16_t)(dis | nc));
  }
  llvh::SmallVector<GroupedArm, 16> arms;
  uint32_t nextGroup = 0;
  for (Type t : types)
    addUnionOperand(arms, t.id_, nextGroup);
  return Type{createUnionFromGroupedArms(arms, resolved)};
}

uint32_t TypeContext::intersectLeafTy(uint32_t a, uint32_t b) const {
  assert(a != kNoTypeId && b != kNoTypeId && "NoType must be handled first");
  TypeKind aKind = entries_[a].kind;
  TypeKind bKind = entries_[b].kind;
  assert(aKind != TypeKind::Union && bKind != TypeKind::Union);

  // Of two equivalent leaves, keep the smaller id (DS9).
  if (isLeafSubtypeById(a, b))
    return b < a && isLeafSubtypeById(b, a) ? b : a;
  if (isLeafSubtypeById(b, a))
    return b;

  // The only non-subset overlap in the number family is Int32 ∩ Uint32 =
  // UInt31. All other number-family pairs are handled by the subtype checks
  // above.
  if (isNumberKind(aKind) && isNumberKind(bKind))
    return kUInt31Id;
  if (areLeafTypesDisjointById(a, b))
    return kNoTypeId;

  // The leaves overlap, but neither contains the other: two refined leaves
  // that the relation does not relate in either direction and that D5 does
  // not declare disjoint, such as two functions of different arity, a class
  // and a structural refined type, two class constructors keyed by arrays
  // that are not equivalent, or the constructor of a class whose chain ends
  // at an array and one keyed by another array while an unfilled entry keeps
  // the two arrays from being established as unrelated. Their exact meet is
  // not expressible, and NoType would claim that no value has both types.
  // Return a, which contains the meet (D9). This makes the result a subtype
  // of a but not necessarily of b.
  assert(
      isRefinedKind(aKind) && isRefinedKind(bKind) &&
      "only refined leaves can overlap without a subtype relation");
  return a;
}

void TypeContext::addUnionOperand(
    llvh::SmallVectorImpl<GroupedArm> &arms,
    uint32_t id,
    uint32_t &nextGroup) const {
  if (id == kNoTypeId)
    return;
  const TypeEntry &e = entries_[id];
  if (e.kind != TypeKind::Union) {
    arms.push_back(GroupedArm{id, nextGroup++});
    return;
  }
  // The arms of a union that is not stale are pairwise unrelated (DS9); those
  // of a stale one may have become related since (DS10).
  bool oneGroup = !e.union_.mayBeStale;
  uint32_t group = nextGroup++;
  for (Type arm : getUnionArms(Type{id})) {
    arms.push_back(GroupedArm{arm.id_, group});
    if (!oneGroup)
      group = nextGroup++;
  }
}

uint32_t TypeContext::createUnionFromGroupedArms(
    llvh::ArrayRef<GroupedArm> arms,
    bool *resolved) {
  assert(
      std::is_sorted(
          arms.begin(),
          arms.end(),
          [](const GroupedArm &x, const GroupedArm &y) {
            return x.group < y.group;
          }) &&
      "the arms come group by group");
  bool allResolved = true;
  auto leafSubtype = [this, &allResolved](uint32_t x, uint32_t y) {
    ++unionLeafChecks_;
    if (llvh::Optional<bool> shallow = shallowLeafSubtype(x, y))
      return *shallow;
    DeepAnswer d = deepLeafSubtype(x, y);
    allResolved &= d.resolved;
    return d.holds;
  };

  // Keep an id that is in several groups once, in the first of them: in the
  // others it is unrelated to the other arms, so comparing it there would
  // only cost checks. The arms of one group are distinct, so an arm is looked
  // for only in the earlier groups.
  llvh::SmallVector<GroupedArm, 16> unique;
  unique.reserve(arms.size());
  size_t groupStart = 0;
  for (size_t i = 0, e = arms.size(); i != e; ++i) {
    if (i != 0 && arms[i].group != arms[i - 1].group)
      groupStart = unique.size();
    uint32_t x = arms[i].id;
    assert(x != kNoTypeId && "NoType is not an arm");
    if (std::none_of(
            unique.begin(),
            unique.begin() + groupStart,
            [x](const GroupedArm &o) { return o.id == x; }))
      unique.push_back(arms[i]);
  }

  // Keep one arm per maximal class: drop an arm that another arm contains
  // strictly, or that is equivalent to an arm with a smaller id (DS9). The
  // arms come group by group, and the arms of one group are pairwise
  // unrelated, so an arm's group holds no such arm: compare it only with the
  // arms of the other groups, and skip its own group without visiting it.
  llvh::SmallVector<uint32_t, 16> kept;
  kept.reserve(unique.size());
  for (size_t begin = 0, size = unique.size(); begin != size;) {
    size_t end = begin + 1;
    while (end != size && unique[end].group == unique[begin].group)
      ++end;
    for (size_t i = begin; i != end; ++i) {
      uint32_t x = unique[i].id;
      auto containsX = [this, x, &leafSubtype](const GroupedArm &o) {
        ++unionCandidateVisits_;
        return leafSubtype(x, o.id) && (o.id < x || !leafSubtype(o.id, x));
      };
      if (std::none_of(unique.begin(), unique.begin() + begin, containsX) &&
          std::none_of(unique.begin() + end, unique.end(), containsX))
        kept.push_back(x);
    }
    begin = end;
  }
  if (resolved)
    *resolved = allResolved;
  // The intern key lists the arms by id.
  std::sort(kept.begin(), kept.end());

  if (kept.empty())
    return kNoTypeId;
  if (kept.size() == 1)
    return kept[0];

  UnionInternKey key(kept);
  auto it = internTable_.find(key);
  if (it != internTable_.end()) {
    // A normalization that used only resolved answers established that the
    // arms are pairwise unrelated, for good.
    if (allResolved)
      entries_[it->second].union_.mayBeStale = false;
    return it->second;
  }

  uint32_t id = addUnionEntry(kept, !allResolved);
  internTable_[std::move(key)] = id;
  return id;
}

uint32_t TypeContext::createUnionFromLeafArms(llvh::ArrayRef<uint32_t> arms) {
  llvh::SmallVector<GroupedArm, 16> grouped;
  grouped.reserve(arms.size());
  uint32_t nextGroup = 0;
  for (uint32_t arm : arms) {
    assert(entries_[arm].kind != TypeKind::Union && "arms are not unions");
    addUnionOperand(grouped, arm, nextGroup);
  }
  return createUnionFromGroupedArms(grouped);
}

Type TypeContext::materializePrimMask(uint16_t m) {
  assert(m != kNotMaskable && "cannot materialize a non-maskable mask");
  llvh::SmallVector<uint32_t, 12> arms;
  if (m & MB_Undefined)
    arms.push_back(kUndefinedId);
  if (m & MB_Null)
    arms.push_back(kNullId);
  if (m & MB_Boolean)
    arms.push_back(kBooleanId);
  if (m & MB_BigInt)
    arms.push_back(kBigIntId);
  if (m & MB_String)
    arms.push_back(kStringId);
  if (m & MB_Symbol)
    arms.push_back(kSymbolId);
  if (m & MB_Object)
    arms.push_back(kObjectId);
  if (m & MB_Empty)
    arms.push_back(kEmptyId);
  if (m & MB_Uninit)
    arms.push_back(kUninitId);
  switch (m & kNumCodeMask) {
    case NC_None:
      break;
    case NC_UInt31:
      arms.push_back(kUInt31Id);
      break;
    case NC_Int32:
      arms.push_back(kInt32Id);
      break;
    case NC_Uint32:
      arms.push_back(kUint32Id);
      break;
    case NC_Int32OrUint32:
      arms.push_back(kInt32Id);
      arms.push_back(kUint32Id);
      break;
    case NC_Number:
      arms.push_back(kNumberId);
      break;
    default:
      assert(false && "invalid number code in primMask");
      break;
  }
  // createUnionFromLeafArms returns NoType for empty, the leaf id for one arm,
  // or an interned union otherwise -- the same canonical id the slow path uses.
  return Type{createUnionFromLeafArms(arms)};
}

Type TypeContext::lookupPrimMask(uint16_t m) {
  assert(m < kNumPrimMasks && "mask out of range (kNotMaskable passed?)");
  auto it = primCache_.find(m);
  if (it != primCache_.end())
    return it->second;
  Type t = materializePrimMask(m);
  primCache_.insert({m, t});
  return t;
}

Type TypeContext::widenToNumber(Type t) {
  return canBeNumber(t) ? unionTy(t, Type::createNumber()) : t;
}

Type TypeContext::numberToBits32(Type t) {
  if (!canBeNumber(t))
    return t;
  return unionTy(subtractTy(t, Type::createNumber()), Type::createBits32());
}

Type TypeContext::bits32ToNumber(Type t, Type numberTy) {
  assert(numberTy.isNumberType() && "not a type of numbers");
  if (!canBeBits32(t))
    return t;
  return unionTy(subtractTy(t, Type::createBits32()), numberTy);
}

Type TypeContext::intersectTy(Type a, Type b) {
  if (a.id_ == b.id_)
    return a;
  if (a.id_ == kNoTypeId || b.id_ == kNoTypeId)
    return Type{kNoTypeId};
  uint16_t ma = entries_[a.id_].primMask;
  uint16_t mb = entries_[b.id_].primMask;
  if (ma != kNotMaskable && mb != kNotMaskable) {
    uint16_t dis = (uint16_t)((ma & mb) & ~kNumCodeMask);
    uint16_t nc = kNumberMeet[ma & kNumCodeMask][mb & kNumCodeMask];
    return lookupPrimMask((uint16_t)(dis | nc));
  }
  TypeKind aKind = entries_[a.id_].kind;
  TypeKind bKind = entries_[b.id_].kind;

  if (aKind != TypeKind::Union && bKind != TypeKind::Union)
    return Type{intersectLeafTy(a.id_, b.id_)};

  // If one operand is a subset of the other, it is the exact meet, and of
  // two equivalent operands the smaller id (DS9). The arm-by-arm meet below
  // would not find it when an arm of a overlaps an arm of b without a subtype
  // relation: that arm of a is kept, as in
  // (array(number)|function(number)) ∩ array(number).
  if (isSubsetOf(a, b))
    return b.id_ < a.id_ && isSubsetOf(b, a) ? b : a;
  if (isSubsetOf(b, a))
    return b;

  llvh::SmallVector<uint32_t, 16> intersections;

  if (aKind == TypeKind::Union && bKind == TypeKind::Union) {
    auto aArms = getUnionArms(a);
    auto bArms = getUnionArms(b);
    intersections.reserve(aArms.size() * bArms.size());
    for (Type aArm : aArms) {
      for (Type bArm : bArms) {
        uint32_t intersection = intersectLeafTy(aArm.id_, bArm.id_);
        if (intersection != kNoTypeId)
          intersections.push_back(intersection);
      }
    }
    return Type{createUnionFromLeafArms(intersections)};
  }

  // Exactly one operand is a union. Keep a's leaves first in every
  // intersectLeafTy call, so the result stays a subtype of a (D9).
  auto unionArms = aKind == TypeKind::Union ? getUnionArms(a) : getUnionArms(b);
  intersections.reserve(unionArms.size());
  for (Type arm : unionArms) {
    uint32_t intersection = aKind == TypeKind::Union
        ? intersectLeafTy(arm.id_, b.id_)
        : intersectLeafTy(a.id_, arm.id_);
    if (intersection != kNoTypeId)
      intersections.push_back(intersection);
  }
  return Type{createUnionFromLeafArms(intersections)};
}

Type TypeContext::subtractTy(Type a, Type b) {
  if (a.id_ == kNoTypeId)
    return Type{kNoTypeId};
  if (b.id_ == kNoTypeId)
    return a;
  uint16_t ma = entries_[a.id_].primMask;
  uint16_t mb = entries_[b.id_].primMask;
  if (ma != kNotMaskable && mb != kNotMaskable) {
    uint16_t aDis = (uint16_t)(ma & ~kNumCodeMask);
    uint16_t bDis = (uint16_t)(mb & ~kNumCodeMask);
    uint16_t dis = (uint16_t)(aDis & ~bDis);
    uint16_t nc = kNumberSub[ma & kNumCodeMask][mb & kNumCodeMask];
    return lookupPrimMask((uint16_t)(dis | nc));
  }
  if (isSubsetOf(a, b))
    return Type{kNoTypeId};
  if (areDisjoint(a, b))
    return a;

  // Distribute over unions in a. Copy arms first because subtractTy may
  // reallocate typeArrays_, invalidating the ArrayRef from getUnionArms.
  if (entries_[a.id_].kind == TypeKind::Union) {
    llvh::SmallVector<Type, 16> arms;
    for (Type arm : getUnionArms(a))
      arms.push_back(arm);
    // The arms that survive whole are a subset of a's arms, so they are
    // pairwise unrelated if a's arms are: they form one group.
    uint32_t keptGroup = 0;
    uint32_t nextGroup = 1;
    bool oneGroup = !entries_[a.id_].union_.mayBeStale;
    llvh::SmallVector<GroupedArm, 16> survivors;
    llvh::SmallVector<Type, 16> rests;
    for (Type arm : arms) {
      Type rest = subtractTy(arm, b);
      if (rest == arm && oneGroup)
        survivors.push_back(GroupedArm{arm.id_, keptGroup});
      else
        rests.push_back(rest);
    }
    // The other operands follow the group of the whole survivors.
    for (Type rest : rests)
      addUnionOperand(survivors, rest.id_, nextGroup);
    return Type{createUnionFromGroupedArms(survivors)};
  }

  // a is a leaf, not subset of b, not disjoint from b.
  // Conservative: return a.
  return a;
}

uint32_t TypeContext::addUnionEntry(
    llvh::ArrayRef<uint32_t> arms,
    bool mayBeStale) {
  assert(arms.size() >= 2 && "Union must have at least 2 arms");
  // Raw bits have the tag of a number, so the two cannot be told apart.
  assert(
      (!llvh::is_contained(arms, kBits32Id) ||
       llvh::none_of(
           arms,
           [this](uint32_t armId) {
             TypeKind kind = entries_[armId].kind;
             return isNumberKind(kind) || kind == TypeKind::Empty ||
                 kind == TypeKind::Uninit;
           })) &&
      "bits32 in a union with a number, empty or uninit");
  // Fold arm masks: OR the disjoint bits, join the number codes; any
  // non-maskable arm makes the union non-maskable.
  uint16_t disjoint = 0;
  uint16_t numCode = NC_None;
  bool maskable = true;
  for (uint32_t armId : arms) {
    uint16_t m = entries_[armId].primMask;
    if (m == kNotMaskable) {
      maskable = false;
      break;
    }
    disjoint |= (m & ~kNumCodeMask);
    numCode = kNumberJoin[numCode][m & kNumCodeMask];
  }
  uint32_t offset = safePossiblyNarrowingCast<uint32_t>(
      typeArrays_.size(), "type array offset overflow");
  for (uint32_t armId : arms)
    typeArrays_.push_back(Type(armId));
  uint32_t id = entries_.size();
  entries_.push_back(
      TypeEntry::createUnion(
          offset,
          safePossiblyNarrowingCast<uint16_t>(
              arms.size(), "too many union arms"),
          mayBeStale));
  entries_[id].primMask =
      maskable ? (uint16_t)(disjoint | numCode) : kNotMaskable;
  return id;
}

TypeContext::TypeContext() {
  // Reserve space for well-known entries.
  entries_.reserve(kFirstDynamicId);

  // Pre-allocate leaf type entries. The order must match the well-known ID
  // constants exactly.

  // 0: NoType
  entries_.push_back(TypeEntry::createLeaf(TypeKind::NoType));
  assert(entries_.size() - 1 == kNoTypeId);

  // 1: Empty
  entries_.push_back(TypeEntry::createLeaf(TypeKind::Empty));
  assert(entries_.size() - 1 == kEmptyId);

  // 2: Uninit
  entries_.push_back(TypeEntry::createLeaf(TypeKind::Uninit));
  assert(entries_.size() - 1 == kUninitId);

  // 3: Undefined
  entries_.push_back(TypeEntry::createLeaf(TypeKind::Undefined));
  assert(entries_.size() - 1 == kUndefinedId);

  // 4: Null
  entries_.push_back(TypeEntry::createLeaf(TypeKind::Null));
  assert(entries_.size() - 1 == kNullId);

  // 5: Boolean
  entries_.push_back(TypeEntry::createLeaf(TypeKind::Boolean));
  assert(entries_.size() - 1 == kBooleanId);

  // 6: String
  entries_.push_back(TypeEntry::createLeaf(TypeKind::String));
  assert(entries_.size() - 1 == kStringId);

  // 7: Number
  entries_.push_back(TypeEntry::createLeaf(TypeKind::Number));
  assert(entries_.size() - 1 == kNumberId);

  // 8: BigInt
  entries_.push_back(TypeEntry::createLeaf(TypeKind::BigInt));
  assert(entries_.size() - 1 == kBigIntId);

  // 9: Symbol
  entries_.push_back(TypeEntry::createLeaf(TypeKind::Symbol));
  assert(entries_.size() - 1 == kSymbolId);

  // 10: Environment
  entries_.push_back(TypeEntry::createLeaf(TypeKind::Environment));
  assert(entries_.size() - 1 == kEnvironmentId);

  // 11: PrivateName
  entries_.push_back(TypeEntry::createLeaf(TypeKind::PrivateName));
  assert(entries_.size() - 1 == kPrivateNameId);

  // 12: FunctionCode, the plain form.
  entries_.push_back(TypeEntry::createFunctionCode(kNoTypeId, false));
  assert(entries_.size() - 1 == kFunctionCodeId);

  // 13: Object
  entries_.push_back(TypeEntry::createLeaf(TypeKind::Object));
  assert(entries_.size() - 1 == kObjectId);

  // 14: Bits32
  entries_.push_back(TypeEntry::createLeaf(TypeKind::Bits32));
  assert(entries_.size() - 1 == kBits32Id);

  // 15: Int32
  entries_.push_back(TypeEntry::createLeaf(TypeKind::Int32));
  assert(entries_.size() - 1 == kInt32Id);

  // 16: Uint32
  entries_.push_back(TypeEntry::createLeaf(TypeKind::Uint32));
  assert(entries_.size() - 1 == kUint32Id);

  // 17: UInt31 (Int32 ∩ Uint32)
  entries_.push_back(TypeEntry::createLeaf(TypeKind::UInt31));
  assert(entries_.size() - 1 == kUInt31Id);

  // 18: AnyType — union of all JS-observable types (matching TYPE_ANY_MASK).
  // Primitives + Object, excludes Empty, Uninit, Environment, PrivateName,
  // FunctionCode, Bits32.
  {
    uint32_t anyArms[] = {
        kUndefinedId,
        kNullId,
        kBooleanId,
        kStringId,
        kNumberId,
        kBigIntId,
        kSymbolId,
        kObjectId};
    uint32_t id = addUnionEntry(anyArms, false);
    (void)id;
    assert(id == kAnyTypeId);
  }

  // 19: Numeric — Number | BigInt.
  {
    uint32_t numericArms[] = {kNumberId, kBigIntId};
    uint32_t id = addUnionEntry(numericArms, false);
    (void)id;
    assert(id == kNumericId);
  }

  // 20: AnyEmptyUninit — any | Empty | Uninit.
  // This is a union of all the AnyType arms plus Empty and Uninit.
  {
    uint32_t aeuArms[] = {
        kEmptyId,
        kUninitId,
        kUndefinedId,
        kNullId,
        kBooleanId,
        kStringId,
        kNumberId,
        kBigIntId,
        kSymbolId,
        kObjectId};
    uint32_t id = addUnionEntry(aeuArms, false);
    (void)id;
    assert(id == kAnyEmptyUninitId);
  }

  // 21: NullOrUndef — Null | Undefined.
  {
    uint32_t nuArms[] = {kUndefinedId, kNullId};
    uint32_t id = addUnionEntry(nuArms, false);
    (void)id;
    assert(id == kNullOrUndefId);
  }

  // 22: StringOrSymbol — String | Symbol.
  {
    uint32_t arms[] = {kStringId, kSymbolId};
    uint32_t id = addUnionEntry(arms, false);
    (void)id;
    assert(id == kStringOrSymbolId);
  }

  // 23: EmptyOrUninit — Empty | Uninit.
  {
    uint32_t arms[] = {kEmptyId, kUninitId};
    uint32_t id = addUnionEntry(arms, false);
    (void)id;
    assert(id == kEmptyOrUninitId);
  }

  // 24: ObjectOrNull — Null | Object (sorted by ID).
  {
    uint32_t arms[] = {kNullId, kObjectId};
    uint32_t id = addUnionEntry(arms, false);
    (void)id;
    assert(id == kObjectOrNullId);
  }

  // 25: ObjectOrUndef — Undefined | Object (sorted by ID).
  {
    uint32_t arms[] = {kUndefinedId, kObjectId};
    uint32_t id = addUnionEntry(arms, false);
    (void)id;
    assert(id == kObjectOrUndefId);
  }

  // 26: Int32OrUint32 — Int32 | Uint32.
  {
    uint32_t arms[] = {kInt32Id, kUint32Id};
    uint32_t id = addUnionEntry(arms, false);
    (void)id;
    assert(id == kInt32OrUint32Id);
  }

  // Pre-populate intern table with well-known unions.
  // TypeContext is a friend of Type, so we can access Type::id_.
  for (uint32_t id = _kFirstUnionId; id <= _kLastUnionId; ++id) {
    auto arms = getUnionArms(Type{id});
    UnionInternKey key;
    key.arms.reserve(arms.size());
    for (Type t : arms)
      key.arms.push_back(t.id_);
    internTable_[std::move(key)] = id;
  }

  // Pad remaining entries up to kFirstDynamicId with NoType placeholders.
  while (entries_.size() < kFirstDynamicId) {
    entries_.push_back(TypeEntry::createLeaf(TypeKind::NoType));
  }
  assert(entries_.size() == kFirstDynamicId);
}

// All Type operations now go through TypeContext explicitly. The only
// out-of-line Type method that remains here is the trivial print fallback,
// which is used by the operator<<(raw_ostream &, Type) overload in IR.cpp
// for diagnostic streams that do not have a TypeContext available.

void Type::print(llvh::raw_ostream &OS) const {
  OS << "type#" << id_;
}

Type Type::iterator::operator*() const {
  if (ctx_->entries_[type_.id_].kind != TypeKind::Union) {
    // Non-union: yield the type itself.
    return type_;
  }
  return ctx_->getUnionArms(type_)[index_];
}

Type::iterator Type::begin(const TypeContext &ctx) const {
  if (isNoType())
    return end(ctx);
  return iterator(ctx, *this, 0);
}

Type::iterator Type::end(const TypeContext &ctx) const {
  if (ctx.entries_[id_].kind == TypeKind::Union)
    return iterator(ctx, *this, ctx.getUnionArms(*this).size());
  return iterator(ctx, *this, isNoType() ? 0 : 1);
}

} // namespace hermes

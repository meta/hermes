/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_IR_TYPECONTEXT_H
#define HERMES_IR_TYPECONTEXT_H

#include "hermes/Support/StringTable.h"

#include "llvh/ADT/ArrayRef.h"
#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/FoldingSet.h"
#include "llvh/ADT/Hashing.h"
#include "llvh/ADT/Optional.h"
#include "llvh/ADT/STLExtras.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/ADT/iterator_range.h"
#include "llvh/Support/Compiler.h"

#include <cassert>
#include <cstdint>
#include <vector>

namespace llvh {
class raw_ostream;
} // namespace llvh

namespace hermes {

/// Kinds of types in the IR type system.
enum class TypeKind : uint8_t {
  // --- Leaf kinds (no sub-type data, except FunctionCode's signature) ---
  NoType, ///< Empty set, bottom.
  Undefined,
  Null,
  Boolean,
  Number, ///< Unrefined fp64.
  BigInt,
  String,
  Symbol,
  Empty, ///< TDZ.
  Uninit, ///< Declared, not initialized.
  Environment,
  PrivateName,
  FunctionCode,
  Object, ///< Unrefined JS object.
  Bits32, ///< Physical 32-bit integer, signless.

  // --- Number subtypes (still fp64, value constrained) ---
  Int32, ///< Integer in [-2^31, 2^31 - 1].
  Uint32, ///< Integer in [0, 2^32 - 1].
  UInt31, ///< Integer in [0, 2^31 - 1] (Int32 ∩ Uint32).

  // --- Refined object types (payload-bearing subtypes of Object) ---
  _RefinedFirst,
  ClassInstance = _RefinedFirst, ///< Nominal class instance.
  Array, ///< Array with known element type.
  Tuple, ///< Fixed-length positional types.
  Function, ///< Callable with known signature.
  ExactObject, ///< Known exact field set.
  UntypedFunction, ///< Closure of untyped code.
  ClassConstructor, ///< Constructor closure of a class.
  _RefinedLast = ClassConstructor,

  // --- Composite ---
  Union, ///< Union of two or more types.
};

/// Primitive-mask fast path.
///
/// In legacy untyped JavaScript -- which is what this fast path targets --
/// most types are built only from JavaScript primitives (number, string,
/// boolean, bigint, symbol, null, undefined) plus the unrefined Object and the
/// internal Empty/Uninit markers. (Typed programs lean on refined object types,
/// which are not maskable and take the general path. So do closures of untyped
/// code, which are the refined untypedFunction, and unions containing them,
/// such as untypedFunction|undefined for a hoisted `var`; on large untyped
/// inputs this costs no measurable `hermesc -O` compile time.) For such a type,
/// TypeContext caches a compact bitmask -- its "primMask" -- in the type table
/// entry, encoding the whole type as a set of bits. When both operands of a
/// type operation (unionTy/intersectTy/subtractTy, isSubsetOf/areDisjoint, the
/// canBe* queries, the isPrimitive/isNonPtr predicates, ...) are maskable, the
/// operation is computed with a handful of bit operations plus a small
/// number-family lookup table, instead of walking and re-interning union arms;
/// the result is then mapped back to its canonical interned Type through a
/// cache. Refined object types and compiler-internal kinds (Environment,
/// FunctionCode, ...) cannot be encoded this way: their entries are tagged
/// kNotMaskable and always take the general, slower path. The mask is a pure
/// accelerator -- it never changes which Type an operation yields, only how
/// quickly it is found.
///
/// A primMask is kPrimMaskBits wide, in two parts:
///   - the low kNumCodeBits bits hold one code from the number-family lattice
///     (None < UInt31 < {Int32, Uint32} < Int32|Uint32 < Number), because the
///     numeric subtypes overlap and so cannot be independent bits; and
///   - the upper kKindBits bits are independent one-per-kind flags, one for
///     each non-numeric primitive plus Object/Empty/Uninit.
///
/// The encoding constants below live in a nested namespace so they do not leak
/// into the public `hermes` namespace; they sit in the header only because
/// TypeEntry and the white-box unit tests reference them. The lattice tables
/// and the leaf->mask mapping that operate on the encoding are private to
/// TypeContext.cpp.
namespace type_internal {

/// Width of the number-family lattice code, in the low bits of a primMask.
static constexpr unsigned kNumCodeBits = 3;
/// Number of independent one-per-kind bits above the number code.
static constexpr unsigned kKindBits = 9;
/// Total width of a primMask.
static constexpr unsigned kPrimMaskBits = kNumCodeBits + kKindBits;

/// Sentinel primMask for a type that cannot be represented as a mask: the
/// first value past the valid kPrimMaskBits-wide range, so it never collides
/// with a real mask.
static constexpr uint16_t kNotMaskable = 1u << kPrimMaskBits;

/// Selects the number-family lattice code (the low kNumCodeBits bits).
static constexpr uint16_t kNumCodeMask = (1u << kNumCodeBits) - 1;

/// Number-family lattice element codes (subsets of Number).
enum NumCode : uint16_t {
  NC_None = 0, ///< no number
  NC_UInt31 = 1, ///< [0, 2^31)        = Int32 ∩ Uint32
  NC_Int32 = 2, ///< [-2^31, 2^31)
  NC_Uint32 = 3, ///< [0, 2^32)
  NC_Int32OrUint32 = 4, ///< [-2^31, 2^32) = Int32 ∪ Uint32
  NC_Number = 5, ///< all fp64
};

/// Disjoint per-kind mask bits (MB), one per kind, occupying the kKindBits
/// bits above the number code.
enum MaskBit : uint16_t {
  MB_Undefined = 1u << (kNumCodeBits + 0),
  MB_Null = 1u << (kNumCodeBits + 1),
  MB_Boolean = 1u << (kNumCodeBits + 2),
  MB_BigInt = 1u << (kNumCodeBits + 3),
  MB_String = 1u << (kNumCodeBits + 4),
  MB_Symbol = 1u << (kNumCodeBits + 5),
  MB_Object = 1u << (kNumCodeBits + 6),
  MB_Empty = 1u << (kNumCodeBits + 7),
  MB_Uninit = 1u << (kNumCodeBits + 8),
};

static_assert(
    kPrimMaskBits < 16,
    "a primMask and its kNotMaskable sentinel must fit in uint16_t");
static_assert(
    NC_Number <= kNumCodeMask,
    "number-family codes must fit in kNumCodeBits");
static_assert(
    MB_Uninit == (1u << (kPrimMaskBits - 1)),
    "the disjoint kind bits must exactly fill kKindBits above the number code");

} // namespace type_internal

/// An entry in the TypeContext type table.
struct TypeEntry {
  TypeKind kind;
  /// True for a reserved Array, Tuple, Function or ExactObject entry that is
  /// not filled yet: its payload must not be read, and the subtype relation
  /// answers a comparison that needs the payload by id (DS10).
  bool unfilled{false};
  /// Compact primitive-mask encoding of this type, or kNotMaskable if the type
  /// cannot be represented as a mask. See the type_internal namespace above for
  /// the layout and how the fast path uses it.
  uint16_t primMask{type_internal::kNotMaskable};

  union {
    /// ClassInstance payload. Classes are nominal: each class declaration
    /// produces a unique type entry, not interned by structure.
    struct {
      /// Type ID of parent ClassInstance, or kNoTypeId if no parent.
      uint32_t superClassTypeId;
      /// Class name for runtime type descriptors and error messages.
      Identifier className;
      /// Offset into fieldArrays_.
      uint32_t fieldOffset;
      /// Number of fields.
      uint16_t fieldCount;
    } classInstance;

    /// Array payload.
    struct {
      uint32_t elemTypeId;
    } array;

    /// Tuple payload.
    struct {
      uint32_t elemOffset; ///< into typeArrays_
      uint16_t elemCount;
    } tuple;

    /// Function payload.
    struct {
      uint32_t returnTypeId;
      uint32_t thisTypeId;
      uint32_t restTypeId;
      uint32_t paramOffset; ///< into paramArrays_
      uint16_t paramCount;
      bool isAsync;
      bool isGenerator;
    } function;

    /// FunctionCode payload. The plain form (kFunctionCodeId), the top of the
    /// kind, has sigTypeId == kNoTypeId and isUntyped == false.
    struct {
      /// Type ID of the Function signature, or kNoTypeId if none.
      uint32_t sigTypeId;
      /// True for the untyped form, functionCode(untyped).
      bool isUntyped;
    } functionCode;

    /// ExactObject payload.
    struct {
      uint32_t fieldOffset; ///< into fieldArrays_
      uint16_t fieldCount;
    } exactObject;

    /// UntypedFunction payload.
    struct {
      bool isAsync;
      bool isGenerator;
    } untypedFunction;

    /// ClassConstructor payload.
    struct {
      /// Type ID of the class's instance type: a ClassInstance, or an Array
      /// for an Array<T> specialization.
      uint32_t instanceTypeId;
    } classConstructor;

    /// Union payload.
    struct {
      uint32_t armOffset; ///< into typeArrays_
      uint16_t armCount; ///< >= 2
      /// True if the arms may not be normalized: an answer the normalization
      /// used read the payload of an unfilled entry (DS10), so two arms may
      /// have become related since. False if they are pairwise unrelated
      /// (DS9), which stays true: entries are filled once.
      bool mayBeStale;
    } union_;
  };

  /// Construct a leaf type entry with no payload.
  static TypeEntry createLeaf(TypeKind k);

  /// Construct a FunctionCode entry with signature id \p sigTypeId
  /// (kNoTypeId for none) and untyped flag \p isUntyped.
  static TypeEntry createFunctionCode(uint32_t sigTypeId, bool isUntyped);

  /// Construct a union type entry whose arms may be stale iff \p mayBeStale.
  static TypeEntry
  createUnion(uint32_t armOffset, uint16_t armCount, bool mayBeStale) {
    assert(armCount >= 2 && "Union must have at least 2 arms");
    TypeEntry e{};
    e.kind = TypeKind::Union;
    e.union_.armOffset = armOffset;
    e.union_.armCount = armCount;
    e.union_.mayBeStale = mayBeStale;
    return e;
  }
};

/// Side array element for function parameters.
struct FunctionParam {
  /// The id of the parameter's type.
  uint32_t typeId;
  /// Whether a caller may leave the argument out: the parameter is
  /// omittable (DS4). In a stored signature the flag is canonical: it is set
  /// iff the parameter was declared optional or its type includes undefined
  /// (see TypeContext::createFunction).
  bool isOptional;
};

/// The variance of an exact-object field, Flow's FieldVariance: what code may
/// do with the field, and so how the field takes part in subtyping (DS6 in
/// doc/plans/ir-type/deep-structural-subtyping-design.md).
enum class ObjectFieldVariance : uint8_t {
  /// Read and written: invariant in the field type.
  Invariant,
  /// Read only, Flow's `+x`: covariant in the field type.
  ReadOnly,
  /// Written only, Flow's `-x`: contravariant in the field type.
  WriteOnly,
};

/// Pre-allocated type IDs (assigned by TypeContext constructor).
/// These are constants, valid for any TypeContext instance.
/// The well-known ID assignment is frozen: IDs are never removed or reordered.
/// New well-known IDs are only appended before kFirstDynamicId.
enum : uint32_t {
  kNoTypeId,
  kEmptyId,
  kUninitId,
  kUndefinedId,
  kNullId,
  kBooleanId,
  kStringId,
  kNumberId,
  kBigIntId,
  kSymbolId,
  kEnvironmentId,
  kPrivateNameId,
  kFunctionCodeId,
  kObjectId,
  kBits32Id,
  kInt32Id,
  kUint32Id,
  /// Int32 ∩ Uint32: integer in [0, 2^31 - 1].
  kUInt31Id,
  _kFirstUnionId,
  /// Union of all JS-observable types.
  kAnyTypeId = _kFirstUnionId,
  /// Number | BigInt.
  kNumericId,
  /// any | Empty | Uninit.
  kAnyEmptyUninitId,
  /// Null | Undefined.
  kNullOrUndefId,
  /// String | Symbol (property keys after ToPropertyKey).
  kStringOrSymbolId,
  /// Empty | Uninit (TDZ check input set).
  kEmptyOrUninitId,
  /// Object | Null (LoadParent result).
  kObjectOrNullId,
  /// Object | Undefined (ES5 new.target).
  kObjectOrUndefId,
  /// Int32 | Uint32.
  kInt32OrUint32Id,
  _kLastUnionId = kInt32OrUint32Id,

  /// IDs below this are reserved for well-known types.
  kFirstDynamicId = 32,
};

/// Hashable key for interning union types. Contains sorted arm IDs.
/// TODO: This is inefficient. DenseMap stores a full SmallVector in every
/// bucket, including empty and tombstone slots (~56 bytes each), and the arm
/// data duplicates what is already in typeArrays_.
struct UnionInternKey {
  llvh::SmallVector<uint32_t, 8> arms;

  UnionInternKey() = default;
  explicit UnionInternKey(llvh::ArrayRef<uint32_t> a)
      : arms(a.begin(), a.end()) {}
};

/// DenseMap info for UnionInternKey.
struct UnionInternKeyInfo {
  static UnionInternKey getEmptyKey() {
    UnionInternKey k;
    k.arms.push_back(UINT32_MAX);
    return k;
  }
  static UnionInternKey getTombstoneKey() {
    UnionInternKey k;
    k.arms.push_back(UINT32_MAX - 1);
    return k;
  }
  static unsigned getHashValue(const UnionInternKey &k) {
    return llvh::hash_combine_range(k.arms.begin(), k.arms.end());
  }
  static bool isEqual(const UnionInternKey &a, const UnionInternKey &b) {
    return a.arms == b.arms;
  }
};

/// Hashable key for interning tuple types: the element type ids, in order.
/// Unlike UnionInternKey, the ids are neither sorted nor deduplicated, since
/// the position and the count of the elements are part of a tuple type.
struct TupleInternKey {
  llvh::SmallVector<uint32_t, 4> elems;
};

/// DenseMap info for TupleInternKey.
struct TupleInternKeyInfo {
  static TupleInternKey getEmptyKey() {
    TupleInternKey k;
    k.elems.push_back(UINT32_MAX);
    return k;
  }
  static TupleInternKey getTombstoneKey() {
    TupleInternKey k;
    k.elems.push_back(UINT32_MAX - 1);
    return k;
  }
  static unsigned getHashValue(const TupleInternKey &k) {
    return llvh::hash_combine_range(k.elems.begin(), k.elems.end());
  }
  static bool isEqual(const TupleInternKey &a, const TupleInternKey &b) {
    return a.elems == b.elems;
  }
};

/// Hashable key for interning exact object types: the name, the type id and
/// the variance of every field, in order. Field order is significant, so
/// {x, y} and {y, x} have different keys, and so is field variance (DS6), so
/// {x: number}, {+x: number} and {-x: number} have different keys.
struct ExactObjectInternKey {
  /// One field of the key.
  struct Field {
    Identifier name;
    uint32_t typeId;
    ObjectFieldVariance variance;
  };
  llvh::SmallVector<Field, 4> fields;
};

/// DenseMap info for ExactObjectInternKey.
struct ExactObjectInternKeyInfo {
  static ExactObjectInternKey getEmptyKey() {
    ExactObjectInternKey k;
    k.fields.push_back(
        {Identifier{}, UINT32_MAX, ObjectFieldVariance::Invariant});
    return k;
  }
  static ExactObjectInternKey getTombstoneKey() {
    ExactObjectInternKey k;
    k.fields.push_back(
        {Identifier{}, UINT32_MAX - 1, ObjectFieldVariance::Invariant});
    return k;
  }
  static unsigned getHashValue(const ExactObjectInternKey &k) {
    llvh::hash_code h = llvh::hash_value(k.fields.size());
    for (const ExactObjectInternKey::Field &f : k.fields) {
      h = llvh::hash_combine(
          h, f.name.getUnderlyingPointer(), f.typeId, f.variance);
    }
    return (unsigned)h;
  }
  static bool isEqual(
      const ExactObjectInternKey &a,
      const ExactObjectInternKey &b) {
    if (a.fields.size() != b.fields.size())
      return false;
    for (size_t i = 0, e = a.fields.size(); i < e; ++i) {
      if (a.fields[i].name != b.fields[i].name ||
          a.fields[i].typeId != b.fields[i].typeId ||
          a.fields[i].variance != b.fields[i].variance)
        return false;
    }
    return true;
  }
};

/// Hashable key for interning function types. Captures the whole shallow
/// signature: return/this/rest ids, the ordered params (id + optional), and
/// the async/generator flags.
struct FunctionInternKey {
  uint32_t returnTypeId;
  uint32_t thisTypeId;
  uint32_t restTypeId;
  bool isAsync;
  bool isGenerator;
  llvh::SmallVector<FunctionParam, 4> params;
};

/// DenseMap info for FunctionInternKey.
struct FunctionInternKeyInfo {
  static FunctionInternKey getEmptyKey() {
    FunctionInternKey k;
    k.returnTypeId = UINT32_MAX;
    k.thisTypeId = 0;
    k.restTypeId = 0;
    k.isAsync = false;
    k.isGenerator = false;
    return k;
  }
  static FunctionInternKey getTombstoneKey() {
    FunctionInternKey k;
    k.returnTypeId = UINT32_MAX - 1;
    k.thisTypeId = 0;
    k.restTypeId = 0;
    k.isAsync = false;
    k.isGenerator = false;
    return k;
  }
  static unsigned getHashValue(const FunctionInternKey &k) {
    llvh::hash_code h = llvh::hash_combine(
        k.returnTypeId, k.thisTypeId, k.restTypeId, k.isAsync, k.isGenerator);
    for (const FunctionParam &p : k.params)
      h = llvh::hash_combine(h, p.typeId, p.isOptional);
    return (unsigned)h;
  }
  static bool isEqual(const FunctionInternKey &a, const FunctionInternKey &b) {
    if (a.returnTypeId != b.returnTypeId || a.thisTypeId != b.thisTypeId ||
        a.restTypeId != b.restTypeId || a.isAsync != b.isAsync ||
        a.isGenerator != b.isGenerator || a.params.size() != b.params.size())
      return false;
    for (size_t i = 0, e = a.params.size(); i < e; ++i) {
      if (a.params[i].typeId != b.params[i].typeId ||
          a.params[i].isOptional != b.params[i].isOptional)
        return false;
    }
    return true;
  }
};

class TypeContext;
class TypeContextTest;

/// Representation of a type in the IR. A Type is an opaque 4-byte handle
/// (index) into the type table owned by a TypeContext. Only trivial,
/// constexpr identity operations live on Type itself (well-known ID
/// factories, id-equality checks, hashing); every non-trivial query or
/// operation requires an explicit TypeContext (typically reached via the
/// owning Module, e.g. `inst->getModule()->getTypeContext()`).
class Type {
  friend class TypeContext;
  /// Test fixture is a friend so it can construct Type from a raw
  /// well-known ID for refined-kind tests that have no public factory.
  friend class TypeContextTest;

  /// Index into TypeContext's type table.
  uint32_t id_{kNoTypeId};

  /// Private constructor from a type ID.
  constexpr explicit Type(uint32_t id) : id_(id) {}

 public:
  /// \name Static well-known constructors (constexpr, no context needed).
  /// @{
  static constexpr Type createNoType() {
    return Type(kNoTypeId);
  }
  static constexpr Type createAnyEmptyUninit() {
    return Type(kAnyEmptyUninitId);
  }
  static constexpr Type createAnyType() {
    return Type(kAnyTypeId);
  }
  /// Create an uninitialized TDZ type.
  static constexpr Type createEmpty() {
    return Type(kEmptyId);
  }
  static constexpr Type createUninit() {
    return Type(kUninitId);
  }
  static constexpr Type createUndefined() {
    return Type(kUndefinedId);
  }
  static constexpr Type createNull() {
    return Type(kNullId);
  }
  static constexpr Type createBoolean() {
    return Type(kBooleanId);
  }
  static constexpr Type createString() {
    return Type(kStringId);
  }
  static constexpr Type createSymbol() {
    return Type(kSymbolId);
  }
  static constexpr Type createObject() {
    return Type(kObjectId);
  }
  static constexpr Type createNumber() {
    return Type(kNumberId);
  }
  /// The integer types are subsets of number. -0, NaN and the infinities are in
  /// none of them. They say what the value is, not how it is represented: an
  /// integer is a double like every other number. An instruction must have an
  /// integer type only because of its operation and operands, never because of
  /// its place, e.g. after a branch that tests the value (see
  /// replaceWithIdentical()).
  /// \return the integers in [-2^31, 2^31 - 1].
  static constexpr Type createInt32() {
    return Type(kInt32Id);
  }
  /// \return the integers in [0, 2^32 - 1]. See createInt32().
  static constexpr Type createUint32() {
    return Type(kUint32Id);
  }
  /// \return the integers in [0, 2^31 - 1], which are in both int32 and
  ///   uint32. See createInt32().
  static constexpr Type createUInt31() {
    return Type(kUInt31Id);
  }
  /// 32 raw bits, for example an unboxed integer. They are not a JavaScript
  /// value and have no sign: an instruction for which that matters says how it
  /// reads them. In a union they are extended with zeros to 64 bits, which
  /// gives them the tag of a number. So bits32 cannot be in a union with a
  /// number. Neither can it be in one with empty or uninit, which nothing
  /// needs, because raw bits always have a value.
  static constexpr Type createBits32() {
    return Type(kBits32Id);
  }
  static constexpr Type createBigInt() {
    return Type(kBigIntId);
  }
  static constexpr Type createNumeric() {
    return Type(kNumericId);
  }
  static constexpr Type createEnvironment() {
    return Type(kEnvironmentId);
  }
  static constexpr Type createPrivateName() {
    return Type(kPrivateNameId);
  }
  /// \return the plain FunctionCode type, the top of the kind. The forms
  /// with a payload are created by TypeContext::createFunctionCode() and
  /// TypeContext::createUntypedFunctionCode().
  static constexpr Type createFunctionCode() {
    return Type(kFunctionCodeId);
  }
  static constexpr Type createNullOrUndef() {
    return Type(kNullOrUndefId);
  }
  static constexpr Type createStringOrSymbol() {
    return Type(kStringOrSymbolId);
  }
  static constexpr Type createEmptyOrUninit() {
    return Type(kEmptyOrUninitId);
  }
  static constexpr Type createObjectOrNull() {
    return Type(kObjectOrNullId);
  }
  static constexpr Type createObjectOrUndef() {
    return Type(kObjectOrUndefId);
  }
  /// @}

  /// \name Instance type checks (compare against well-known IDs, no context).
  /// @{
  constexpr bool isNoType() const {
    return id_ == kNoTypeId;
  }
  constexpr bool isAnyEmptyUninitType() const {
    return id_ == kAnyEmptyUninitId;
  }
  constexpr bool isAnyType() const {
    return id_ == kAnyTypeId;
  }
  constexpr bool isEmptyType() const {
    return id_ == kEmptyId;
  }
  constexpr bool isUninitType() const {
    return id_ == kUninitId;
  }
  constexpr bool isUndefinedType() const {
    return id_ == kUndefinedId;
  }
  constexpr bool isNullType() const {
    return id_ == kNullId;
  }
  constexpr bool isBooleanType() const {
    return id_ == kBooleanId;
  }
  constexpr bool isStringType() const {
    return id_ == kStringId;
  }
  constexpr bool isObjectType() const {
    return id_ == kObjectId;
  }
  /// \return whether this is number or one of the other types that hold only
  ///   numbers: int32, uint32, uint31 and int32|uint32.
  constexpr bool isNumberType() const {
    return id_ == kNumberId || id_ == kInt32Id || id_ == kUint32Id ||
        id_ == kUInt31Id || id_ == kInt32OrUint32Id;
  }
  /// \return whether this is exactly bits32, and not a union with it.
  constexpr bool isBits32Type() const {
    return id_ == kBits32Id;
  }
  constexpr bool isBigIntType() const {
    return id_ == kBigIntId;
  }
  constexpr bool isSymbolType() const {
    return id_ == kSymbolId;
  }
  constexpr bool isEnvironmentType() const {
    return id_ == kEnvironmentId;
  }
  constexpr bool isPrivateNameType() const {
    return id_ == kPrivateNameId;
  }
  /// @}

  /// \return the raw type id. Used by lowering to populate side-array entries
  /// that store raw ids (e.g. FunctionParam.typeId).
  uint32_t getRawId() const {
    return id_;
  }

  /// Diagnostic placeholder used by streams that have no TypeContext
  /// available; prints `type#<id>`. For pretty names use
  /// `TypeContext::print(OS, t)` or `tc.fmt(t)` in a chained stream.
  void print(llvh::raw_ostream &OS) const;

  /// The hash of a Type is the hash of its opaque value.
  llvh::hash_code hash() const {
    return llvh::hash_value(id_);
  }

  constexpr bool operator==(Type RHS) const {
    return id_ == RHS.id_;
  }
  constexpr bool operator!=(Type RHS) const {
    return !(*this == RHS);
  }

  class iterator;

  /// Return an iterator over the types in this Type, using \p ctx for
  /// arm lookup.
  iterator begin(const TypeContext &ctx) const;
  /// Return an "end" iterator using \p ctx for arm lookup.
  iterator end(const TypeContext &ctx) const;

  /// Allow Type to be used as a llvh::FoldingSet.
  void Profile(llvh::FoldingSetNodeID &ID) const {
    ID.AddInteger(id_);
  }
};

static_assert(sizeof(Type) == 4, "Type must be 4 bytes");

/// Side array element for exact object fields (and class fields).
struct ExactObjectField {
  Identifier name;
  Type type;
  /// The variance of an exact-object field. Class fields are invariant.
  ObjectFieldVariance variance{ObjectFieldVariance::Invariant};
};

/// An iterator over the types in a Type. For non-union types, yields
/// the type itself as the single element. For unions, fetches arms fresh
/// from a TypeContext on each dereference. Safe under TypeContext
/// mutation because typeArrays_ is append-only and a union's
/// armOffset/armCount are immutable once the union entry is created.
class Type::iterator {
  friend class Type;

  /// TypeContext for arm lookup. Always non-null.
  const TypeContext *ctx_;
  /// The type being iterated.
  Type type_;
  /// For non-union types: 0 = "this element", 1 = end.
  /// For union types: index into the arm array.
  unsigned index_;

  iterator(const TypeContext &ctx, Type type, unsigned index)
      : ctx_(&ctx), type_(type), index_(index) {}

 public:
  bool operator==(const iterator &RHS) const {
    return type_ == RHS.type_ && index_ == RHS.index_;
  }
  bool operator!=(const iterator &RHS) const {
    return !(*this == RHS);
  }

  iterator &operator++() {
    ++index_;
    return *this;
  }
  iterator operator++(int) {
    auto copy = *this;
    ++*this;
    return copy;
  }

  Type operator*() const;
};

/// A streamable wrapper around a Type that pretty-prints through a
/// TypeContext. Produced by `TypeContext::fmt(t)`. Lets chained `<<`
/// expressions format a Type by pretty name without splitting the
/// expression. Holds the context by pointer and the Type by value;
/// the referenced TypeContext must outlive the wrapper (which is
/// normally just a temporary in a single streaming expression).
struct PrintedType {
  const TypeContext *tc;
  Type t;
};

/// Owns the type table for a Module and provides type operations.
///
/// The constructor pre-allocates entries for all well-known types (primitives
/// and common unions). Well-known IDs have fixed values that are the same
/// across all TypeContext instances.
class TypeContext {
 public:
  TypeContext();

  /// Return the kind of the type entry for \p t.
  TypeKind getKind(Type t) const;

  /// Return the arm types of a union type entry. Asserts that \p t is a
  /// Union.
  /// \warning The returned ArrayRef points into an internal vector. It is
  /// invalidated by any operation that creates a new union type (e.g.
  /// unionTy, intersectTy, subtractTy) and by any later tuple creation or
  /// fill, since they may reallocate the underlying typeArrays_. Copy the arms
  /// into a local container before calling such operations during iteration.
  llvh::ArrayRef<Type> getUnionArms(Type t) const;

  /// Create a nominal class instance type. NOT interned: each call returns a
  /// fresh entry, so two structurally identical class declarations are
  /// different types. \p superClass is the parent ClassInstance, or NoType for
  /// a root class. Class fields are invariant: no field of \p fields may have
  /// another variance.
  Type createClassInstance(
      Type superClass,
      Identifier className,
      llvh::ArrayRef<ExactObjectField> fields);

  /// Reserve a ClassInstance entry whose superclass is \p superClass (the IR
  /// type of the parent class, or NoType for a root class) and return its
  /// Type. Used together with fillClassInstance to break self/mutual
  /// recursion when lowering a class whose fields reference the class itself.
  /// Between reserve and fill, only the kind, the id and the superclass of
  /// the entry are valid. They are all the type algebra reads from a class,
  /// so subtyping, union, intersection and disjointness involving the entry
  /// are already exact. Its name and fields (getClassName, getClassFields,
  /// printing) are valid only after fill.
  Type reserveClassInstance(Type superClass);

  /// Fill a previously reserved ClassInstance entry with its name and fields.
  /// \p t must come from reserveClassInstance. \p fields may point into this
  /// context (e.g. come from getClassFields). Class fields are invariant: no
  /// field of \p fields may have another variance.
  void fillClassInstance(
      Type t,
      Identifier className,
      llvh::ArrayRef<ExactObjectField> fields);

  /// \return the superclass of class \p t, or NoType if it is a root class.
  Type getClassSuperType(Type t) const;
  /// \return the name of class \p t.
  Identifier getClassName(Type t) const;
  /// \return the fields of class \p t.
  /// \warning The returned ArrayRef points into an internal vector. It is
  /// invalidated by any later class or exact object creation or fill, since
  /// that may reallocate the underlying fieldArrays_. Copy the fields into a
  /// local container before creating more such types during iteration.
  llvh::ArrayRef<ExactObjectField> getClassFields(Type t) const;

  /// \return true if class \p a is the same as or a subclass of class \p b.
  /// Both must be ClassInstance types.
  bool isSubclass(Type a, Type b) const;

  /// Create an Array type with element type \p elem. Interned: two calls with
  /// the same element type return the same Type. Allocates an entry only on a
  /// cache miss.
  Type createArray(Type elem);

  /// Reserve an empty Array entry and return its Type. Used with fillArray to
  /// break cycles when lowering a recursive array type. The entry is NOT
  /// interned. Its kind and id are valid immediately, so it may be passed to
  /// the type algebra (unionTy, isSubsetOf, areDisjoint, ...) before it is
  /// filled. Until then the subtype relation answers a comparison that needs
  /// its payload by id (it holds only against the same id), and such an
  /// answer is not memoized (DS10); the deep answer appears after the fill.
  /// A union built before the fill may therefore keep an arm that a union
  /// built after it drops; the two are equivalent. Its payload (the element
  /// type) is valid only after fillArray, so accessors and printing must not
  /// be applied to it before then.
  Type reserveArray();

  /// Fill a previously reserved Array entry. \p t must come from reserveArray
  /// and must not be filled yet: an entry is filled once.
  void fillArray(Type t, Type elem);

  /// \return the element type of Array \p t.
  Type getArrayElementType(Type t) const;

  /// Create a Tuple type with element types \p elems, in order. Interned: two
  /// calls with the same element types in the same order return the same
  /// Type. Allocates an entry only on a cache miss.
  Type createTuple(llvh::ArrayRef<Type> elems);

  /// Reserve an empty Tuple entry and return its Type. Used with fillTuple to
  /// break cycles when lowering a recursive tuple type. The entry is NOT
  /// interned. Its kind and id are valid immediately, so it may be passed to
  /// the type algebra (unionTy, isSubsetOf, areDisjoint, ...) before it is
  /// filled; until then the subtype relation answers a comparison that needs
  /// its payload by id, without memoizing the answer, as for reserveArray.
  /// Its payload (the element types) is valid only after fillTuple, so
  /// accessors and printing must not be applied to it before then.
  Type reserveTuple();

  /// Fill a previously reserved Tuple entry with element types \p elems, in
  /// order. \p t must come from reserveTuple and must not be filled yet.
  /// \p elems may point into this context (e.g. come from getTupleElements).
  void fillTuple(Type t, llvh::ArrayRef<Type> elems);

  /// \return the element types of Tuple \p t, in order.
  /// \warning The returned ArrayRef points into an internal vector. It is
  /// invalidated by any later tuple creation or fill and by any operation that
  /// creates a new union type (e.g. unionTy, intersectTy, subtractTy), since
  /// that may reallocate the underlying typeArrays_. Copy the elements into a
  /// local container before calling such operations during iteration.
  llvh::ArrayRef<Type> getTupleElements(Type t) const;

  /// Create an ExactObject type with fields \p fields, in order. Interned by
  /// the ordered list of (name, type id, variance) triples: two calls with the
  /// same field names, types and variances in the same order return the same
  /// Type. Field order is significant, so {x: number, y: string} and
  /// {y: string, x: number} are different types, and so is field variance, so
  /// {x: number}, {+x: number} and {-x: number} are three types. Allocates an
  /// entry only on a cache miss. \p fields may point into this context.
  ///
  /// An ExactObject is a closed field list; a Flow exact object with an
  /// indexer is not represented by one (D7).
  ///
  /// The subtype relation relates two exact objects with the same field names
  /// in the same order, field by field (DS6 in
  /// deep-structural-subtyping-design.md). A read-only or write-only field of
  /// the subtype matches only a field of the same variance. Against an
  /// invariant field the two field types must be equivalent, against a
  /// read-only one the subtype's must be a subtype (covariance), and against
  /// a write-only one a supertype (contravariance). There is no width
  /// subtyping. So the type of an invariant or read-only field is an upper
  /// bound on what the field holds, and the type of a write-only field is
  /// not: Flow lets {x: number | string} flow into {-x: number}. Code that
  /// bounds a field's value by the field's type must leave write-only fields
  /// out. IRGen does so for the nonPointer flag of a PrStoreInst (the old and
  /// the new value are both non-pointers): it is never set for a write-only
  /// field. IRGen types a field read from the Flow field type.
  Type createExactObject(llvh::ArrayRef<ExactObjectField> fields);

  /// Reserve an empty ExactObject entry and return its Type. Used with
  /// fillExactObject to break cycles when lowering a recursive object type.
  /// The entry is NOT interned. Its kind and id are valid immediately, so it
  /// may be passed to the type algebra (unionTy, isSubsetOf, areDisjoint, ...)
  /// before it is filled; until then a comparison that needs its payload
  /// answers by id, as for reserveArray. Its payload (the fields) is valid
  /// only after fillExactObject, so accessors and printing must not be
  /// applied to it before then.
  Type reserveExactObject();

  /// Fill a previously reserved ExactObject entry with fields \p fields, in
  /// order. \p t must come from reserveExactObject and must not be filled
  /// yet. \p fields may point into this context (e.g. come from
  /// getExactObjectFields or getClassFields).
  void fillExactObject(Type t, llvh::ArrayRef<ExactObjectField> fields);

  /// \return the fields of ExactObject \p t, in order.
  /// \warning The returned ArrayRef points into an internal vector. It is
  /// invalidated by any later class or exact object creation or fill, since
  /// that may reallocate the underlying fieldArrays_. Copy the fields into a
  /// local container before creating more such types during iteration.
  llvh::ArrayRef<ExactObjectField> getExactObjectFields(Type t) const;

  /// Create a Function type. Interned: two calls with an identical signature
  /// return the same Type. Allocates an entry only on a cache miss. \p thisTy
  /// and \p restTy may be NoType when absent.
  ///
  /// A parameter's optional flag means that a caller may leave its argument
  /// out: the parameter is omittable. The stored signature is canonical: a
  /// required parameter whose type includes undefined is flagged optional,
  /// and its type is kept, so it gives the same signature as when it is
  /// declared optional.
  ///
  /// \p ret is the type of a call. When \p isAsync or \p isGenerator is set,
  /// a call returns a promise or a generator object, so \p ret is 'object'
  /// until the type system has promise and generator types; the annotation
  /// (the promise's value type, or the generator's return value) stays in
  /// Flow. So two async (or two generator) signatures are related by the
  /// subtype relation regardless of their annotations, which Flow compares:
  /// a recorded merge (DS13 in deep-structural-subtyping-design.md) that must
  /// go, with dz 01a1cb5b-f083, before any precise runtime check of such a
  /// signature exists.
  Type createFunction(
      Type ret,
      Type thisTy,
      Type restTy,
      llvh::ArrayRef<FunctionParam> params,
      bool isAsync,
      bool isGenerator);

  /// Reserve an empty Function entry. Used with fillFunction to break cycles
  /// when lowering a recursive function type. The entry is NOT interned. Its
  /// kind and id are valid immediately, so it may be passed to the type
  /// algebra (unionTy, isSubsetOf, areDisjoint, ...) before it is filled;
  /// until then a comparison that needs its signature answers by id, as for
  /// reserveArray. Its payload (the signature) is valid only after
  /// fillFunction, so accessors and printing must not be applied to it before
  /// then.
  Type reserveFunction();

  /// Fill a previously reserved Function entry. \p t must come from
  /// reserveFunction and must not be filled yet. \p params may point into
  /// this context (e.g. come from getFunctionParams). The stored parameters
  /// are canonical, as in createFunction.
  void fillFunction(
      Type t,
      Type ret,
      Type thisTy,
      Type restTy,
      llvh::ArrayRef<FunctionParam> params,
      bool isAsync,
      bool isGenerator);

  /// \return the return type of Function \p t.
  Type getFunctionReturn(Type t) const;
  /// \return the "this" param type of Function \p t (NoType if absent).
  Type getFunctionThis(Type t) const;
  /// \return the rest param type of Function \p t (NoType if absent).
  Type getFunctionRest(Type t) const;
  /// \return the params of Function \p t, in order.
  /// \warning The returned ArrayRef points into an internal vector. It is
  /// invalidated by any later function creation or fill, since that may
  /// reallocate the underlying paramArrays_. Copy the params into a local
  /// container before creating more function types during iteration.
  llvh::ArrayRef<FunctionParam> getFunctionParams(Type t) const;
  /// \return the type of parameter \p i of Function \p t.
  Type getFunctionParamType(Type t, size_t i) const;
  /// \return whether Function \p t is async.
  bool getFunctionIsAsync(Type t) const;
  /// \return whether Function \p t is a generator.
  bool getFunctionIsGenerator(Type t) const;

  /// Create the FunctionCode type of code whose signature is the Function
  /// \p sig, functionCode(sig). Interned by the id of \p sig, which may be a
  /// reserved, not yet filled Function: only its id is stored. Allocates an
  /// entry only on a cache miss. functionCode(sig) is a subset of the plain
  /// Type::createFunctionCode(), and is disjoint from functionCode(sig2) for
  /// sig2 != sig and from createUntypedFunctionCode().
  Type createFunctionCode(Type sig);
  /// \return the FunctionCode type of untyped code, functionCode(untyped).
  /// There is one such entry per context, allocated on first use. It is a
  /// subset of the plain Type::createFunctionCode() and is disjoint from
  /// every functionCode(sig).
  Type createUntypedFunctionCode();
  /// \return the signature of FunctionCode \p t, or None for the plain and
  /// the untyped forms.
  llvh::Optional<Type> getFunctionCodeSignature(Type t) const;
  /// \return true if FunctionCode \p t is the untyped form.
  bool isUntypedFunctionCode(Type t) const;

  /// Create the type of closures of untyped code, untypedFunction, with the
  /// async and generator flags of Flow's untyped function type. Interned by
  /// the flags. It is a subtype of object, not a subtype or supertype of any
  /// Function, and not disjoint from any Function (FC6).
  Type createUntypedFunction(bool isAsync, bool isGenerator);
  /// \return the type createUntypedFunction(\p isAsync, \p isGenerator)
  /// returns, or None if it has not been created yet. Creates no type.
  llvh::Optional<Type> findUntypedFunction(bool isAsync, bool isGenerator)
      const;
  /// \return whether UntypedFunction \p t is async.
  bool getUntypedFunctionIsAsync(Type t) const;
  /// \return whether UntypedFunction \p t is a generator.
  bool getUntypedFunctionIsGenerator(Type t) const;

  /// Create classConstructor(C), the type of the constructor closure of the
  /// class C whose instance type is \p instance: a ClassInstance, or an Array
  /// for an Array<T> specialization (DS8). Interned by the id of
  /// \p instance, which may be a reserved, not yet filled entry: only its id
  /// is stored. Allocates an entry only on a cache miss.
  ///
  /// It holds the constructors of C and of its subclasses, so it is a subtype
  /// of object and is covariant in the class: classConstructor(B) is a
  /// subtype of classConstructor(A) iff B's instance type is a subclass of
  /// A's, where an Array key matches an equivalent Array at the end of a
  /// superclass chain (DS7). Two class constructors that are not related are
  /// disjoint, except in two cases, which overlap:
  /// - two Array keys, whatever their element types: separately specialized
  ///   Array<T> classes can have equivalent element types (the recursive
  ///   array merge of DS9), so the IR cannot reliably tell their
  ///   constructors apart, and treating them as overlapping is always sound;
  /// - an Array key and a class whose chain ends at a different Array, until
  ///   the relation establishes that the two Arrays are unrelated: an answer
  ///   by id on an unfilled entry does not (DS10).
  /// Against a refined type of another kind it is neither a subtype nor
  /// disjoint (D5).
  Type createClassConstructor(Type instance);
  /// \return the instance type of ClassConstructor \p t.
  Type getClassConstructorInstance(Type t) const;

  /// \return true if \p t is NoType (empty set).
  bool isNoType(Type t) const;

  /// \return true if \p t can represent a Number value.
  bool canBeNumber(Type t) const;

  /// \return true if \p t is bits32 or a union with it.
  bool canBeBits32(Type t) const;
  /// \return true if \p t can represent a String value.
  bool canBeString(Type t) const;
  /// \return true if \p t can represent an Object value.
  bool canBeObject(Type t) const;
  /// \return true if \p t can represent a Null value.
  bool canBeNull(Type t) const;
  /// \return true if \p t can represent an Undefined value.
  bool canBeUndefined(Type t) const;
  /// \return true if \p t can represent an Empty value.
  bool canBeEmpty(Type t) const;
  /// \return true if \p t can represent an Uninit value.
  bool canBeUninit(Type t) const;
  /// \return true if \p t can represent a BigInt value.
  bool canBeBigInt(Type t) const;
  /// \return true if \p t can represent a Boolean value.
  bool canBeBoolean(Type t) const;
  /// \return true if \p t can represent a Symbol value.
  bool canBeSymbol(Type t) const;

  /// \return true if \p t represents only primitive types
  /// (Number, String, BigInt, Null, Undefined, Boolean, Symbol).
  /// Returns false for NoType.
  bool isPrimitive(Type t) const;

  /// \return true if any of the types in \p t are primitive.
  bool canBePrimitive(Type t) const;

  /// \return true if a class field or typed variable of type \p t must be
  /// stored uninitialized and IDZ-checked on load because it has no
  /// representable literal default. True for object types and symbol; false for
  /// non-symbol primitives (which default to 0/""/false/0n/undefined/null), for
  /// bits32 (defaults to 0) and for any (defaults to undefined).
  bool isIDZType(Type t) const;

  /// \return true if \p t is not referenced by a pointer
  /// (Number, Boolean, Null, Undefined, Bits32 only). Returns false for NoType.
  bool isNonPtr(Type t) const;

  /// \return true if \p t is statically known to be exactly one JavaScript
  /// primitive type: number, string, boolean, bigint, symbol, null, or
  /// undefined. "Primitive" is meant in the JavaScript sense, not the
  /// representation sense: the number subtypes Int32/Uint32/UInt31 -- and any
  /// union of them, e.g. Int32|Uint32 -- all count as the single primitive
  /// "number". Returns false for NoType, for Object, and for any type that
  /// mixes more than one primitive or contains a non-primitive component.
  bool isKnownPrimitiveType(Type t) const;

  /// \return true if \p t is a superset of AnyType (i.e. it can hold "any"
  /// JS-observable value).
  bool canBeAny(Type t) const;

  /// \return true if all values of type \p a are also values of type \p b.
  /// The relation is set inclusion: nominal for classes and class
  /// constructors, structural and co-inductive for functions (DS5), exact
  /// objects (DS6, by field variance, see createExactObject), arrays and
  /// tuples (DS7, invariant elements compared with equivalent()). A class
  /// whose superclass chain ends at an array is a subtype of every array
  /// equivalent to that one (DS7), and its class constructor of every class
  /// constructor keyed by such an array (DS8). Several ids can denote the
  /// same set (DS9). Creates no type.
  bool isSubsetOf(Type a, Type b) const;

  /// \return true if \p a and \p b denote the same set of values: the same id,
  /// or each a subset of the other (DS9). Code that means "the same type"
  /// compares with this rather than with ==.
  bool equivalent(Type a, Type b) const;

  /// \return true if every value of \p b is a possible value of \p a.
  /// Equivalent to `isSubsetOf(b, a)`.
  bool canBeType(Type a, Type b) const;

  /// \return true if \p a is a proper subset of \p b: a subset of \p b, and
  /// \p b is not a subset of \p a. False for equivalent ids.
  bool isProperSubsetOf(Type a, Type b) const;

  /// \return true if types \p a and \p b have no values in common.
  bool areDisjoint(Type a, Type b) const;

  /// \return the union of types \p a and \p b. May create and intern a new
  /// union type. The union keeps one arm per maximal class of its arms: an
  /// arm that is a subset of another is dropped, and of equivalent arms (or
  /// operands) the smallest id is kept (DS9). When the operands are the same
  /// id, or one is NoType, the other is returned as it is, even a stale
  /// union.
  Type unionTy(Type a, Type b);

  /// \return the union of all of \p types, normalized once, as unionTy does
  /// for two operands: one arm per maximal class of all their arms, the
  /// smallest id of equivalent arms. A union of n leaves costs one
  /// normalization, O(n^2) leaf subtype checks, and no intermediate unions.
  /// If \p resolved is not null, set it to whether every answer the
  /// normalization used was resolved (DS10): then the result is final, and
  /// the same \p types give the same Type later, after any fill.
  Type unionOf(llvh::ArrayRef<Type> types, bool *resolved = nullptr);

  /// \return the intersection of types \p a and \p b, or, where that is not
  /// expressible, a type that contains it and is a subset of \p a.
  ///
  /// The result is exact, and symmetric, except when neither operand is a
  /// subset of the other and a leaf of \p a and a leaf of \p b overlap
  /// without either being a subtype of the other: two refined leaves that
  /// the relation does not relate in either direction and that are not
  /// disjoint (D5), e.g. two function types of different arity or with
  /// incompatible parts, two exact objects with different field names or
  /// incompatible fields, two arrays or tuples with non-equivalent
  /// elements, a class and a structural refined type, an untyped function and
  /// any other refined type (including an untyped function with other flags),
  /// a class constructor and a refined type of another kind, two class
  /// constructors keyed by Arrays that are not equivalent, or the constructor
  /// of a class whose chain ends at an Array and one keyed by another Array
  /// until the relation establishes that the two Arrays are unrelated (see
  /// createClassConstructor). Their meet is not expressible, so the leaf of
  /// \p a stands in for it (decision D9 in
  /// doc/plans/ir-type/phase3-5-design.md). The result is therefore always a
  /// subset of \p a, but not necessarily of \p b. When each operand is a
  /// subset of the other, the result is the smaller id (DS9).
  ///
  /// Argument-order contract: pass the type whose shape the caller keeps (the
  /// target type of a cast or a narrow, a declared type that bounds an
  /// inferred one) as \p a. Whether the result is NoType does not depend on
  /// the order, so callers that only test for NoType may pass either order.
  Type intersectTy(Type a, Type b);

  /// \return type \p a minus type \p b (conservative approximation).
  Type subtractTy(Type a, Type b);

  /// \return the number of kinds in the type: 0 for NoType, arm count for
  /// unions, 1 for leaf types.
  unsigned countKinds(Type t) const;

  /// \return the TypeKind of the type. For unions, returns the kind of the
  /// first arm. For NoType, returns TypeKind::NoType.
  TypeKind getFirstKind(Type t) const;

  /// \return \p t with its number part, if it has one, replaced by all of
  ///   number, e.g. undefined|number for undefined|uint31. For code that must
  ///   not depend on which numbers a value can be.
  Type widenToNumber(Type t);

  /// \return \p t with bits32 instead of its number part, or \p t if it has
  ///   none, e.g. undefined|bits32 for undefined|int32.
  Type numberToBits32(Type t);

  /// \return \p t with \p numberTy instead of bits32, or \p t if it does not
  ///   contain bits32, e.g. undefined|uint32 for undefined|bits32.
  /// \param numberTy a type that contains only numbers.
  Type bits32ToNumber(Type t, Type numberTy);

  /// Print the human-readable type name to \p OS. Leaf kinds print their name
  /// (e.g. "number"). Unions print pipe-separated arms (e.g. "number|string").
  /// NoType prints "notype". AnyType prints "any". A class instance prints
  /// "classInstance(<name>)". A class constructor prints
  /// "classConstructor(<name>)" with the name of its class, or, for an
  /// Array<T> specialization, "classConstructor(<array>)", e.g.
  /// "classConstructor(array(number))". The structural kinds print their
  /// payload:
  /// - an array prints "array(<element>)";
  /// - a function prints "function(<signature>)";
  /// - a tuple prints "tuple(<e1>, <e2>, ...)", and the empty tuple "tuple()";
  /// - an exact object prints "exactObject(<name1>: <t1>, <name2>: <t2>, ...)"
  ///   in field order, and the empty object "exactObject()"; the name of a
  ///   read-only field is preceded by "+" and that of a write-only field by
  ///   "-", e.g. "exactObject(+x: number, -y: string)".
  /// A signature prints as "<flags>(<params>) => <return>": the flags are
  /// empty, "async ", "generator " or "async generator "; the params, joined
  /// by ", ", are "this: <this>" if there is a `this` type, each fixed
  /// parameter's type followed by "=" if it is optional, and "...<rest>" for
  /// the rest type, e.g. "function((this: number, number, string=,
  /// ...array(number)) => undefined)" or "function(async () => number)".
  /// FunctionCode prints "functionCode(<signature>)" when it has one,
  /// "functionCode(untyped)" for untyped code, and "functionCode" for the
  /// plain form.
  /// An untyped function prints "untypedFunction", followed by its flags in
  /// parentheses if it has any: "untypedFunction(async)",
  /// "untypedFunction(generator)" or "untypedFunction(async generator)".
  /// Each payload type is printed recursively by these same rules, so a union
  /// payload prints its arms (e.g. "array(string|number)",
  /// "tuple(string|number, null)").
  ///
  /// Printing terminates on recursive types. A structural type (array,
  /// function, tuple or exact object) that is reached again while its own
  /// payload is being printed prints as the back-reference "^N", where N
  /// counts the enclosing structural types, of all four kinds, from the
  /// innermost one (N = 1) outwards to the one being referenced. While a
  /// FunctionCode prints its signature, the signature counts as enclosing, and
  /// a FunctionCode whose signature is already enclosing prints
  /// "functionCode(^N)". For example, `type A = A[]` prints "array(^1)",
  /// `type F = () => F | null` prints "function(() => null|^1)" and its code
  /// "functionCode(() => null|^1)",
  /// `type M = M[][]` prints "array(array(^2))", which differs from the
  /// "array(array(^1))" of `N[]` with `type N = N[]`,
  /// `type T = [number, T[]]` prints "tuple(number, array(^2))", and a
  /// signature that returns its own code prints
  /// "function(() => functionCode(^1))".
  ///
  /// Within one printed type, a shared type prints in full only once. A
  /// structural type, or a union that prints an arm whose payload is a type
  /// (a structural type, a FunctionCode with a signature, or the class
  /// constructor of an Array<T> specialization; with the "any" shorthand,
  /// only the arms after "any" count), that is reached again after
  /// its first occurrence has finished printing prints as the reference "#K"
  /// to that occurrence. The first occurrence is then labeled "#K=", and a
  /// labeled union is parenthesized; K numbers the labels of the printed type
  /// from 1, in the order they appear. A FunctionCode whose signature has
  /// already been printed prints "functionCode(#K)", and a signature printed
  /// first by a FunctionCode is labeled inside it, as in
  /// "functionCode(#1=() => number)". A type that is not reached again, or
  /// is reached again only while its first occurrence is still printing, has
  /// no label, so a type without sharing prints as described above. For
  /// example, `[[number], [number]]` prints
  /// "tuple(#1=tuple(number), #1)", and with `type Tree = null | {left:
  /// Tree, right: Tree}` the object prints
  /// "exactObject(left: #1=(null|^1), right: #1)". A label names a type, not
  /// text: a back-reference "^N" inside a labeled occurrence is resolved at
  /// that occurrence. A union reached again while its first occurrence is
  /// still printing, through one of its arms, is printed again, each arm by
  /// these same rules.
  void print(llvh::raw_ostream &OS, Type t) const;

  /// \return a range over the component types of \p t, suitable for
  /// range-for. For non-union types, yields the type itself as a single
  /// element. For unions, yields each arm. For NoType, yields nothing.
  /// The TypeContext must outlive the returned range.
  llvh::iterator_range<Type::iterator> arms(Type t) const;

  /// Wrap \p t as a streamable value that pretty-prints through this
  /// context. Lets chained `<<` expressions format Types by pretty name:
  ///   `OS << "x = " << tc.fmt(t) << "\n";`
  PrintedType fmt(Type t) const;

#ifdef UNIT_TEST
  /// Expose the stored primMask for a type.
  uint16_t testPrimMask(Type t) const {
    return entries_[t.id_].primMask;
  }
  /// Drive the mask->Type cache directly.
  Type testLookupPrimMask(uint16_t m) {
    return lookupPrimMask(m);
  }
  /// \return the number of pairs the deep relation has walked so far: the
  /// pairs whose rule ran, in every query of this context.
  uint64_t testDeepWalks() const {
    return deepWalks_;
  }
  /// \return the number of leaf subtype checks that union normalization has
  /// made so far in this context.
  uint64_t testUnionLeafChecks() const {
    return unionLeafChecks_;
  }
  /// \return the number of arms that union normalization has visited so far
  /// in this context as candidates to contain another arm.
  uint64_t testUnionCandidateVisits() const {
    return unionCandidateVisits_;
  }
  /// \return the number of pairs the deep relation has given to the
  /// pre-filter (prefilterRejects) so far in this context, at the top of a
  /// query and within one.
  uint64_t testPrefilterChecks() const {
    return prefilterChecks_;
  }
  /// \return whether the arms of the union \p t may be stale (see
  /// TypeEntry::union_).
  bool testUnionMayBeStale(Type t) const {
    assert(getKind(t) == TypeKind::Union && "not a Union");
    return entries_[t.id_].union_.mayBeStale;
  }
#endif

 private:
  friend class Type;
  friend class SubtypeQuery;

  /// The state of one call to print(), shared by the printing helpers: the
  /// types being printed, the types already printed, and the labels of the
  /// shared ones. Defined in TypeContext.cpp.
  class PrintState;

  /// Append the printed form of the type with id \p id, in the format
  /// documented at print(), to \p OS, updating \p st.
  void printType(llvh::raw_ostream &OS, uint32_t id, PrintState &st) const;

  /// Append the printed form of the single non-union, non-NoType type with id
  /// \p id to \p OS, in the format documented at print(): a reference if it
  /// is a structural type that is being printed or has been printed (see
  /// printReference()), and likewise the signature of a FunctionCode.
  /// Otherwise a structural type is pushed onto the enclosing types of \p st
  /// while its payload is printed, and so is the signature of a FunctionCode
  /// while the signature is printed.
  void printLeaf(llvh::raw_ostream &OS, uint32_t id, PrintState &st) const;

  /// Append the name of the ClassInstance with id \p id to \p OS, or nothing
  /// if it has none (e.g. it is reserved and not filled yet).
  void printClassName(llvh::raw_ostream &OS, uint32_t id) const;

  /// If the type with id \p id is in \p enclosing, the ids of the types
  /// being printed (see PrintState), append the back-reference "^N" that
  /// refers to it to \p OS. \return whether it was there.
  bool printBackReference(
      llvh::raw_ostream &OS,
      uint32_t id,
      llvh::ArrayRef<uint32_t> enclosing) const;

  /// If the type with id \p id is one of the enclosing types of \p st,
  /// append the back-reference "^N" to it to \p OS; otherwise, if its first
  /// occurrence in \p st has finished printing, append the reference "#K"
  /// to that occurrence. \return whether either was appended.
  bool printReference(llvh::raw_ostream &OS, uint32_t id, PrintState &st) const;

  /// Print an occurrence of the type with id \p id that is not printed as a
  /// reference, to \p OS by calling \p printBody. If it is the first
  /// occurrence in \p st and the type is reached again after it, precede it
  /// with its label "#K=", and enclose it in parentheses if \p parenthesize.
  void printOccurrence(
      llvh::raw_ostream &OS,
      uint32_t id,
      PrintState &st,
      bool parenthesize,
      llvh::function_ref<void()> printBody) const;

  /// \return whether the single non-union type with id \p id prints a type
  /// in its payload: it is a structural type, a FunctionCode with a
  /// signature, or the class constructor of an Array<T> specialization.
  bool printsPayloadType(uint32_t id) const;

  /// Append the signature of the Function with id \p id to \p OS, in the
  /// format documented at print(). \p id must already be the innermost
  /// enclosing type of \p st.
  void printSignature(llvh::raw_ostream &OS, uint32_t id, PrintState &st) const;

  /// Append the payload of the array, function, tuple or exact object with id
  /// \p id to \p OS: the text between the parentheses in the format
  /// documented at print(). \p id must already be the innermost enclosing
  /// type of \p st.
  void printStructuralPayload(
      llvh::raw_ostream &OS,
      uint32_t id,
      PrintState &st) const;

  /// Id-aware leaf subtype test for two non-union types, the leaf rule of
  /// isSubsetOf: the shallow answer (shallowLeafSubtype) where there is one,
  /// else the deep relation (deepLeafSubtype).
  bool isLeafSubtypeById(uint32_t a, uint32_t b) const;

  /// The answer of a deep subtype query (deepLeafSubtype, SubtypeQuery::run).
  struct DeepAnswer {
    /// Whether the first type is a subtype of the second.
    bool holds;
    /// False if the answer read the payload of an unfilled entry on some
    /// path and answered that comparison by id: it may change after the fill
    /// and is not memoized, and it never establishes that two types are
    /// unrelated (DS10).
    bool resolved;
  };

  /// The checks at the top of isSubsetOf, which need no leaf rule: identity,
  /// NoType and the mask fast path (leafMaskSubset). \return None if they do
  /// not decide whether \p a is a subset of \p b. They are the common case of
  /// isSubsetOf, so they are inlined into it; the deep relation asks them
  /// first too.
  LLVM_ATTRIBUTE_ALWAYS_INLINE llvh::Optional<bool> subsetFastPath(
      Type a,
      Type b) const;

  /// The union rules of isSubsetOf, as a walk that asks for the answers of
  /// leaf pairs one at a time and can be suspended between them: a union on
  /// the left is a subset iff each of its arms is, and a leaf is a subset of
  /// a union on the right iff it is a subset of some arm; for two leaves the
  /// walk asks for the pair itself. An arm takes the checks of subsetFastPath
  /// before any of its pairs is asked for. subsetByArms answers each pair
  /// with isLeafSubtypeById at once; the deep relation keeps a suspended walk
  /// on its work stack while it decides the pair the walk asked for
  /// (SubtypeQuery), so both use these rules (DS10). A walk reads the arm
  /// lists of its unions, which stay valid: the relation creates no type.
  class ArmWalk {
   public:
    /// A walk that asks for nothing and answers false.
    ArmWalk() = default;
    /// Start the walk deciding whether \p a is a subset of \p b in \p tc, two
    /// types that subsetFastPath does not decide.
    ArmWalk(const TypeContext &tc, Type a, Type b);
    /// Advance to the next leaf pair whose answer the walk needs. \return
    /// true and set \p x and \p y to it, or false if the walk is decided
    /// (result()). Always inlined, so that the walk of isSubsetOf keeps its
    /// state in registers.
    LLVM_ATTRIBUTE_ALWAYS_INLINE bool
    next(const TypeContext &tc, uint32_t &x, uint32_t &y);
    /// Record \p holds, the answer for the pair the last next() returned:
    /// whether its first leaf is a subtype of its second.
    LLVM_ATTRIBUTE_ALWAYS_INLINE void answer(bool holds);
    /// \return whether a is a subset of b, once next() returned false.
    bool result() const {
      return result_;
    }

   private:
    /// The candidate subset.
    uint32_t a_ = kNoTypeId;
    /// The candidate superset.
    uint32_t b_ = kNoTypeId;
    /// If a is a union, the offset of its arms in typeArrays_.
    uint32_t aOffset_ = 0;
    /// If b is a union, the offset of its arms in typeArrays_.
    uint32_t bOffset_ = 0;
    /// The number of arms of a; 1 for a leaf, which is its own only arm.
    uint32_t aCount_ = 0;
    /// The number of arms of b; 1 for a leaf.
    uint32_t bCount_ = 0;
    /// The arm of a being decided.
    uint32_t aPos_ = 0;
    /// The arm of b being tried for it, if b is a union.
    uint32_t bPos_ = 0;
    /// Whether the arm of a being decided has taken the checks of
    /// subsetFastPath against all of b.
    bool armChecked_ = false;
    /// Whether the walk is decided.
    bool decided_ = true;
    /// The answer, once decided.
    bool result_ = false;

    /// Move on to the next arm of a: the current one is a subset of b.
    void nextArm() {
      ++aPos_;
      bPos_ = 0;
      armChecked_ = false;
    }
    /// Decide the walk: \p holds is the answer.
    void decide(bool holds) {
      decided_ = true;
      result_ = holds;
    }
  };

  /// The union rules and the leaf rule of isSubsetOf, for \p a and \p b that
  /// subsetFastPath does not decide: an ArmWalk answered by
  /// isLeafSubtypeById. Out of line, so that the checks of subsetFastPath,
  /// the common case, are inlined into isSubsetOf.
  LLVM_ATTRIBUTE_NOINLINE bool subsetByArms(Type a, Type b) const;

  /// The mask fast path of subsetFastPath. \return None unless the entries of
  /// \p a and \p b are both maskable, else whether \p a is a subset of \p b.
  llvh::Optional<bool> leafMaskSubset(Type a, Type b) const;

  /// \return the Type with id \p id, for SubtypeQuery, which is a friend of
  /// TypeContext but not of Type.
  static Type typeOf(uint32_t id) {
    return Type(id);
  }

  /// \return whether the entry with id \p id is a reserved structural entry
  /// that is not filled yet.
  bool isUnfilled(uint32_t id) const {
    return entries_[id].unfilled;
  }

  /// The leaf subtype rules that walk no payload, for two non-union types:
  /// identity, the FunctionCode forms, every refined kind a subtype of
  /// object, class chains, class constructors (see createClassConstructor)
  /// and the rules between non-refined kinds. \return None where the answer
  /// needs payloads (deepLeafSubtype): for two distinct leaves of the same
  /// kind among Array, Tuple, Function and ExactObject, for a class whose
  /// superclass chain ends at an Array against an Array, and for two class
  /// constructors whose rule compares two Arrays
  /// (shallowClassConstructorSubtype); false for every other pair of refined
  /// leaves.
  llvh::Optional<bool> shallowLeafSubtype(uint32_t a, uint32_t b) const;

  /// The deep relation for two leaves \p a and \p b whose shallow answer is
  /// None (shallowLeafSubtype). Two leaves of one structural kind answer
  /// first by id if either is unfilled (DS10) and by the pre-filter
  /// (prefilterRejects); neither answer is memoized. Otherwise \return the
  /// memoized answer of an earlier top-level query, else the answer of a new
  /// query (SubtypeQuery), memoized only if it is resolved. Defined in
  /// TypeContextSubtype.cpp.
  DeepAnswer deepLeafSubtype(uint32_t a, uint32_t b) const;

  /// \return whether the cheap header predicates rule out a subtype relation
  ///   between \p a and \p b, two filled leaves of the same kind: for
  ///   functions, the non-rest parameter count, the presence of a rest
  ///   parameter and the async and generator flags; for tuples, the length;
  ///   for exact objects, the field count and the field names in order. The
  ///   rules do not repeat these checks, they assert them. Defined in
  ///   TypeContextSubtype.cpp.
  bool prefilterRejects(uint32_t a, uint32_t b) const;

  /// Id-aware disjointness test for two non-union types. Conservative for
  /// structural refined kinds and untyped functions (D5): only unrelated
  /// classes, unrelated class constructors (see createClassConstructor) and
  /// refined-vs-primitive are declared disjoint. Distinct FunctionCode forms
  /// other than the plain one are disjoint.
  bool areLeafTypesDisjointById(uint32_t a, uint32_t b) const;

  /// \return whether ClassConstructor \p a is a subtype of ClassConstructor
  ///   \p b (see createClassConstructor) where the superclass chains decide
  ///   it, or None where the rule compares two Arrays: \p b's key is an Array
  ///   and the chain of \p a's key ends at one.
  llvh::Optional<bool> shallowClassConstructorSubtype(uint32_t a, uint32_t b)
      const;

  /// \return true if ClassConstructors \p a and \p b are disjoint (see
  /// createClassConstructor): neither is a subtype of the other, established
  /// by the superclass chains or by a resolved answer of the deep relation.
  /// Each direction is decided once.
  bool areClassConstructorsDisjoint(uint32_t a, uint32_t b) const;

  /// \return the end of the superclass chain of \p k, a ClassInstance or an
  /// Array (a class, or the key of a class constructor): \p k itself if it is
  /// an Array, else the first entry on its superclass chain that is not a
  /// ClassInstance, which is NoType for a root class. Reads only the
  /// superclass of each class, which it has from its reservation.
  Type arrayChainEnd(Type k) const;

  /// Type table. Index 0 = NoType. Pre-allocated entries for primitives.
  std::vector<TypeEntry> entries_;

  /// Side array storing union arm types and tuple element types, referenced by
  /// (armOffset, armCount) in Union entries and (elemOffset, elemCount) in
  /// Tuple entries. Type is layout-compatible with uint32_t (it wraps a
  /// uint32_t id).
  std::vector<Type> typeArrays_;

  /// Side array storing class and exact object field descriptors, referenced
  /// by (fieldOffset, fieldCount) in ClassInstance/ExactObject entries.
  std::vector<ExactObjectField> fieldArrays_;

  /// Side array storing function parameters, referenced by
  /// (paramOffset, paramCount) in Function entries.
  std::vector<FunctionParam> paramArrays_;

  /// Intern table mapping sorted arm sets to existing union type IDs.
  llvh::DenseMap<UnionInternKey, uint32_t, UnionInternKeyInfo> internTable_;

  /// Intern table mapping an element type id to the canonical Array type id.
  /// Non-recursive arrays only; recursive arrays are built via reserve/fill.
  llvh::DenseMap<uint32_t, uint32_t> arrayInternTable_;

  /// Intern table mapping an ordered element type id list to the canonical
  /// Tuple id. Non-recursive tuples only; recursive tuples are built via
  /// reserve/fill.
  llvh::DenseMap<TupleInternKey, uint32_t, TupleInternKeyInfo>
      tupleInternTable_;

  /// Intern table mapping an ordered (name, type id) field list to the
  /// canonical ExactObject id. Non-recursive objects only; recursive objects
  /// are built via reserve/fill.
  llvh::DenseMap<ExactObjectInternKey, uint32_t, ExactObjectInternKeyInfo>
      exactObjectInternTable_;

  /// Intern table mapping a function signature to the canonical Function id.
  /// Non-recursive functions only; recursive functions are built via
  /// reserve/fill.
  llvh::DenseMap<FunctionInternKey, uint32_t, FunctionInternKeyInfo>
      functionInternTable_;

  /// Intern table mapping a Function signature id to the canonical
  /// FunctionCode id of that signature.
  llvh::DenseMap<uint32_t, uint32_t> functionCodeInternTable_;

  /// Intern table mapping an instance type id to the canonical
  /// ClassConstructor id of that class.
  llvh::DenseMap<uint32_t, uint32_t> classConstructorInternTable_;

  /// Id of the untyped FunctionCode entry, or kNoTypeId before its first use.
  uint32_t untypedFunctionCodeId_{kNoTypeId};
  /// Ids of the UntypedFunction entries, indexed by isAsync * 2 + isGenerator;
  /// kNoTypeId before first use.
  uint32_t untypedFunctionIds_[4]{kNoTypeId, kNoTypeId, kNoTypeId, kNoTypeId};

  /// The answers of finished, resolved top-level deep queries, keyed by
  /// (subtype id, supertype id). Entries are filled once, so an answer
  /// between filled entries never changes (DS10).
  mutable llvh::DenseMap<std::pair<uint32_t, uint32_t>, bool> subtypeMemo_{};
  /// The number of pairs whose deep rule has run (testDeepWalks). Only the
  /// unit tests read it, but it is not conditional on UNIT_TEST: the tests
  /// link the library, so a conditional member would give TypeContext a
  /// different layout in the library and in the tests.
  mutable uint64_t deepWalks_{0};
  /// The number of leaf subtype checks union normalization has made
  /// (testUnionLeafChecks); unconditional for the same reason as deepWalks_.
  uint64_t unionLeafChecks_{0};
  /// The number of candidate arms union normalization has visited
  /// (testUnionCandidateVisits); unconditional for the same reason as
  /// deepWalks_.
  uint64_t unionCandidateVisits_{0};
  /// The number of pairs the deep relation has given to the pre-filter
  /// (testPrefilterChecks); unconditional for the same reason as deepWalks_.
  mutable uint64_t prefilterChecks_{0};

  /// Number of distinct primitive masks (the kPrimMaskBits index space).
  static constexpr uint32_t kNumPrimMasks = 1u << type_internal::kPrimMaskBits;

  /// Cache mapping a primitive mask to its canonical Type, lazily populated.
  /// Pure accelerator in front of internTable_; see lookupPrimMask. The live
  /// working set is tiny (tens of entries on real programs), so a hash map
  /// beats a dense kNumPrimMasks-slot array on cache locality.
  llvh::DenseMap<uint32_t, Type> primCache_;

  /// Return true if any component of the type at \p id satisfies \p pred.
  /// For leaf types, tests the kind directly. For unions, tests any arm.
  template <typename Pred>
  bool containsMatchingKind(uint32_t id, Pred pred) const;

  /// Return true if all components of the type at \p id satisfy \p pred.
  /// Returns false for NoType.
  template <typename Pred>
  bool allMatchKind(uint32_t id, Pred pred) const;

  /// Helper to append arms to typeArrays_ and create a union entry whose arms
  /// may be stale iff \p mayBeStale (see TypeEntry::union_).
  uint32_t addUnionEntry(llvh::ArrayRef<uint32_t> arms, bool mayBeStale);

  /// Flag every parameter in \p params whose type includes undefined
  /// optional, making a signature's parameters canonical (see
  /// createFunction).
  void flagOmittableParamsOptional(
      llvh::MutableArrayRef<FunctionParam> params) const;

  /// Intersect two non-union, non-empty type IDs. Of two equivalent leaves
  /// the smaller id is returned (DS9). The result is exact unless \p a and
  /// \p b overlap without either being a subtype of the other: two refined
  /// leaves that the relation does not relate in either direction and that
  /// are not disjoint (D5; see intersectTy). Their meet is not expressible,
  /// so \p a is returned (D9). The result is therefore always a subtype of
  /// \p a but not necessarily of \p b, and callers must pass the leaf whose
  /// type they keep as \p a.
  uint32_t intersectLeafTy(uint32_t a, uint32_t b) const;

  /// \return whether \p sup, of which \p sub is a subset, is their union:
  /// \p sup is not a stale union, whose arms may have become related since
  /// it was built (DS10), and no arm of \p sub is equivalent to an arm of
  /// \p sup with a larger id, which the union would replace with it (DS9).
  bool absorbsSubset(Type sup, Type sub) const;

  /// Create a union from two operands with full canonicalization and interning
  /// (createUnionFromGroupedArms). The arms of an operand that is a union
  /// whose arms may be stale (see TypeEntry::union_) are normalized against
  /// each other too; those of any other union only against the other
  /// operand's.
  uint32_t createUnionImpl(uint32_t a, uint32_t b);

  /// A leaf id to be normalized into a union, with its group: two arms of one
  /// group are known to be unrelated, so normalization never compares them.
  struct GroupedArm {
    /// The leaf id.
    uint32_t id;
    /// The group of the arm.
    uint32_t group;
  };

  /// Append to \p arms the arms of the operand \p id, a leaf, a union or
  /// NoType: a union whose arms are not stale as one new group, and every
  /// other arm in a new group of its own. \p nextGroup is the next unused
  /// group number.
  void addUnionOperand(
      llvh::SmallVectorImpl<GroupedArm> &arms,
      uint32_t id,
      uint32_t &nextGroup) const;

  /// Canonicalize \p arms, none of them NoType, into an interned union: keep
  /// one arm per maximal class (an arm is dropped if an arm of another group
  /// contains it strictly, or is equivalent to it and has a smaller id, DS9),
  /// deduplicate, sort, and intern. The arms come group by group, as
  /// addUnionOperand appends them, and the arms of one group must be pairwise
  /// unrelated: they are never compared, so only the pairs across groups
  /// cost a check. If \p resolved is not null, set it to whether every
  /// answer used was resolved; the union is marked stale if not.
  uint32_t createUnionFromGroupedArms(
      llvh::ArrayRef<GroupedArm> arms,
      bool *resolved = nullptr);

  /// Canonicalize a list of non-union type IDs into an interned union, as
  /// createUnionFromGroupedArms with every arm in its own group: every pair
  /// of arms is compared.
  uint32_t createUnionFromLeafArms(llvh::ArrayRef<uint32_t> arms);

  /// Look up (or lazily create) the canonical Type for primitive mask \p m.
  Type lookupPrimMask(uint16_t m);
  /// Build the canonical Type for primitive mask \p m by decoding it to leaf
  /// ids and interning through the existing union machinery.
  Type materializePrimMask(uint16_t m);
};

inline llvh::raw_ostream &operator<<(llvh::raw_ostream &OS, PrintedType pt) {
  pt.tc->print(OS, pt.t);
  return OS;
}

inline PrintedType TypeContext::fmt(Type t) const {
  return PrintedType{this, t};
}

inline llvh::Optional<bool> TypeContext::subsetFastPath(Type a, Type b) const {
  if (a.id_ == b.id_)
    return true;
  if (a.id_ == kNoTypeId)
    return true;
  if (b.id_ == kNoTypeId)
    return false;
  return leafMaskSubset(a, b);
}

inline TypeContext::ArmWalk::ArmWalk(const TypeContext &tc, Type a, Type b)
    : a_(a.id_), b_(b.id_), aCount_(1), bCount_(1), decided_(false) {
  const TypeEntry &ea = tc.entries_[a_];
  if (ea.kind == TypeKind::Union) {
    aOffset_ = ea.union_.armOffset;
    aCount_ = ea.union_.armCount;
  }
  const TypeEntry &eb = tc.entries_[b_];
  if (eb.kind == TypeKind::Union) {
    bOffset_ = eb.union_.armOffset;
    bCount_ = eb.union_.armCount;
  }
}

inline bool
TypeContext::ArmWalk::next(const TypeContext &tc, uint32_t &x, uint32_t &y) {
  while (!decided_) {
    if (aPos_ == aCount_) {
      decide(true);
      break;
    }
    uint32_t arm = aCount_ == 1 ? a_ : tc.typeArrays_[aOffset_ + aPos_].id_;
    // An arm of a union takes the checks of subsetFastPath against all of b
    // first; a leaf a took them before the walk.
    if (!armChecked_) {
      armChecked_ = true;
      if (aCount_ > 1) {
        if (llvh::Optional<bool> fast =
                tc.subsetFastPath(Type{arm}, Type{b_})) {
          if (*fast)
            nextArm();
          else
            decide(false);
          continue;
        }
      }
    }
    // A leaf b: the leaf rule decides the arm.
    if (bCount_ == 1) {
      x = arm;
      y = b_;
      return true;
    }
    // A union b: the arm must be a subset of some arm of b.
    if (bPos_ == bCount_) {
      decide(false);
      break;
    }
    uint32_t other = tc.typeArrays_[bOffset_ + bPos_].id_;
    if (llvh::Optional<bool> fast = tc.subsetFastPath(Type{arm}, Type{other})) {
      if (*fast)
        nextArm();
      else
        ++bPos_;
      continue;
    }
    x = arm;
    y = other;
    return true;
  }
  return false;
}

inline void TypeContext::ArmWalk::answer(bool holds) {
  assert(!decided_ && "the walk asked for no answer");
  if (holds)
    nextArm();
  else if (bCount_ > 1)
    ++bPos_;
  else
    decide(false);
}
} // namespace hermes

namespace llvh {
template <>
struct FoldingSetTrait<hermes::Type> {
  static inline void Profile(hermes::Type t, FoldingSetNodeID &ID) {
    t.Profile(ID);
  }
};
} // namespace llvh

#endif // HERMES_IR_TYPECONTEXT_H

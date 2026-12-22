/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/BCGen/HBC/Bytecode.h"

#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#ifdef HERMES_ENABLE_DIRECT_BCGEN
#include "hermes/BCGen/HBC/DirectMeta.h"
#include "hermes/BCGen/SerializedLiteralGenerator.h"
#endif
#include "hermes/IR/IR.h"
#include "hermes/SourceMap/SourceMapGenerator.h"

#include "llvh/ADT/SmallVector.h"
#ifdef HERMES_ENABLE_DIRECT_BCGEN
#include "llvh/Support/Endian.h"

#include <algorithm>
#include <cmath>
#endif

namespace hermes {
namespace hbc {

#ifdef HERMES_ENABLE_DIRECT_BCGEN
namespace {

void appendLiteralTagToBuffer(
    std::vector<unsigned char> &buff,
    SerializedLiteralGenerator::TagType tag,
    size_t seqLength) {
  if (seqLength > 15) {
    buff.push_back(static_cast<unsigned char>((tag | 0x80) | (seqLength >> 8)));
    buff.push_back(static_cast<unsigned char>(seqLength & 0xff));
  } else {
    buff.push_back(static_cast<unsigned char>(tag | seqLength));
  }
}

template <typename T>
void serializeLiteralValueToBuffer(T value, std::vector<unsigned char> &buff) {
  buff.resize(buff.size() + sizeof(T));
  llvh::support::endian::write<T, 1>(
      buff.data() + buff.size() - sizeof(T),
      value,
      llvh::support::endianness::little);
}

template <>
void serializeLiteralValueToBuffer(
    double value,
    std::vector<unsigned char> &buff) {
  buff.resize(buff.size() + sizeof(double));
  if (LLVM_UNLIKELY(std::isnan(value))) {
    static_assert(sizeof(double) == sizeof(uint64_t), "double must be 64 bits");
    static constexpr uint64_t kCanonicalQNaN = 0xfff8000000000000ULL;
    llvh::support::endian::write<uint64_t, 1>(
        buff.data() + buff.size() - sizeof(uint64_t),
        kCanonicalQNaN,
        llvh::support::endianness::little);
  } else {
    llvh::support::endian::write<double, 1>(
        buff.data() + buff.size() - sizeof(double),
        value,
        llvh::support::endianness::little);
  }
}

void serializeDirectLiteralElems(
    llvh::ArrayRef<DirectLiteralElem> elems,
    std::vector<unsigned char> &buff,
    bool isKeyBuffer) {
  if (elems.empty())
    return;

  using TagType = SerializedLiteralGenerator::TagType;
  TagType lastTag = SerializedLiteralGenerator::NumberTag;
  TagType newTag = SerializedLiteralGenerator::NumberTag;
  std::vector<unsigned char> tmpSeqBuffer;
  size_t seqLength = 0;

  for (const DirectLiteralElem &elem : elems) {
    switch (elem.kind) {
      case DirectLiteralElem::Kind::Null:
        assert(!isKeyBuffer && "null is not valid in key buffer");
        newTag = SerializedLiteralGenerator::ValueNullOrKeyPrivateNameTag;
        break;
      case DirectLiteralElem::Kind::Undefined:
        assert(!isKeyBuffer && "undefined is not valid in key buffer");
        newTag = SerializedLiteralGenerator::UndefinedTag;
        break;
      case DirectLiteralElem::Kind::True:
        assert(!isKeyBuffer && "bool is not valid in key buffer");
        newTag = SerializedLiteralGenerator::TrueTag;
        break;
      case DirectLiteralElem::Kind::False:
        assert(!isKeyBuffer && "bool is not valid in key buffer");
        newTag = SerializedLiteralGenerator::FalseTag;
        break;
      case DirectLiteralElem::Kind::Number:
        newTag = SerializedLiteralGenerator::NumberTag;
        break;
      case DirectLiteralElem::Kind::String:
        newTag = (elem.strID > UINT16_MAX)
            ? SerializedLiteralGenerator::LongStringTag
            : SerializedLiteralGenerator::ShortStringTag;
        break;
      case DirectLiteralElem::Kind::Integer:
        newTag = SerializedLiteralGenerator::IntegerTag;
        break;
    }

    if (newTag != lastTag ||
        seqLength == SerializedLiteralGenerator::SequenceMax) {
      if (seqLength > 0) {
        appendLiteralTagToBuffer(buff, lastTag, seqLength);
        buff.insert(buff.end(), tmpSeqBuffer.begin(), tmpSeqBuffer.end());
        tmpSeqBuffer.clear();
      }
      lastTag = newTag;
      seqLength = 0;
    }
    ++seqLength;

    switch (elem.kind) {
      case DirectLiteralElem::Kind::Number:
        serializeLiteralValueToBuffer<double>(elem.numVal, tmpSeqBuffer);
        break;
      case DirectLiteralElem::Kind::String:
        if (elem.strID > UINT16_MAX) {
          serializeLiteralValueToBuffer<uint32_t>(elem.strID, tmpSeqBuffer);
        } else {
          serializeLiteralValueToBuffer<uint16_t>(
              static_cast<uint16_t>(elem.strID), tmpSeqBuffer);
        }
        break;
      case DirectLiteralElem::Kind::Integer:
        serializeLiteralValueToBuffer<int32_t>(elem.intVal, tmpSeqBuffer);
        break;
      case DirectLiteralElem::Kind::Null:
      case DirectLiteralElem::Kind::Undefined:
      case DirectLiteralElem::Kind::True:
      case DirectLiteralElem::Kind::False:
        break;
    }
  }

  if (seqLength > 0) {
    appendLiteralTagToBuffer(buff, lastTag, seqLength);
    buff.insert(buff.end(), tmpSeqBuffer.begin(), tmpSeqBuffer.end());
  }
}

} // namespace
#endif

BytecodeModule::BytecodeModule(uint32_t functionCount) {
  functions_.resize(functionCount);
}

BytecodeModule::BytecodeModule() = default;

/// Destructor cleans up any Function IR that's been kept around for Eval
/// data.
BytecodeModule::~BytecodeModule() {
  // Run destructors on all BytecodeFunctions, freeing any IR they've
  // been keeping around for local eval.
  // Run this before resetForMoreCompilation to reduce the number of users of
  // VariableScopes as much as possible.
  functions_.clear();

  // Clean up any other parts of the IR that are no longer used.
  if (bcProviderFromSrc_ && bcProviderFromSrc_->getModule()) {
    bcProviderFromSrc_->getModule()->resetForMoreCompilation();
  }
}

void BytecodeModule::setFunction(
    uint32_t index,
    std::unique_ptr<BytecodeFunction> F) {
  assert(index < getNumFunctions() && "Function ID out of bound");
  functions_[index] = std::move(F);
}

void BytecodeModule::popUncompiledFunctions() {
  while (!functions_.empty() && !functions_.back())
    functions_.pop_back();
}

#ifdef HERMES_ENABLE_DIRECT_BCGEN
void BytecodeModule::truncateFunctions(uint32_t newSize) {
  assert(
      newSize <= functions_.size() &&
      "Cannot grow functions_ via truncateFunctions");
  functions_.resize(newSize);
}

void BytecodeModule::mergeFunctionSources(
    llvh::ArrayRef<std::pair<uint32_t, uint32_t>> entries) {
  if (entries.empty())
    return;

  std::vector<std::pair<uint32_t, uint32_t>> sorted(
      entries.begin(), entries.end());
  std::stable_sort(
      sorted.begin(),
      sorted.end(),
      [](const std::pair<uint32_t, uint32_t> &a,
         const std::pair<uint32_t, uint32_t> &b) { return a.first < b.first; });

  // Deduplicate incoming entries, keeping the last entry per functionID.
  std::vector<std::pair<uint32_t, uint32_t>> incoming;
  incoming.reserve(sorted.size());
  for (const auto &entry : sorted) {
    if (!incoming.empty() && incoming.back().first == entry.first) {
      incoming.back().second = entry.second;
    } else {
      incoming.push_back(entry);
    }
  }

  assert(
      std::adjacent_find(
          functionSourceTable_.begin(),
          functionSourceTable_.end(),
          [](const auto &a, const auto &b) { return a.first >= b.first; }) ==
          functionSourceTable_.end() &&
      "functionSourceTable_ must be strictly ascending by functionID");

  std::vector<std::pair<uint32_t, uint32_t>> merged;
  merged.reserve(functionSourceTable_.size() + incoming.size());
  size_t i = 0;
  size_t j = 0;
  while (i < functionSourceTable_.size() && j < incoming.size()) {
    if (functionSourceTable_[i].first < incoming[j].first) {
      merged.push_back(functionSourceTable_[i++]);
    } else if (incoming[j].first < functionSourceTable_[i].first) {
      merged.push_back(incoming[j++]);
    } else {
      // Incoming entry replaces existing entry for the same functionID.
      merged.push_back(incoming[j++]);
      ++i;
    }
  }
  while (i < functionSourceTable_.size()) {
    merged.push_back(functionSourceTable_[i++]);
  }
  while (j < incoming.size()) {
    merged.push_back(incoming[j++]);
  }
  functionSourceTable_ = std::move(merged);
}

uint32_t BytecodeModule::getOrCreateDirectTemplateObjectID(
    const char *siteLoc) {
  assert(siteLoc && "template site location must be non-null");
  auto [it, inserted] =
      directTemplateSiteIDs_.try_emplace(siteLoc, nextTemplateObjectID_);
  if (inserted) {
    ++nextTemplateObjectID_;
  }
  return it->second;
}

void BytecodeModule::ensureShapeTableInitialized() {
  static_assert(
      SHAPE_TABLE_CACHING_DISABLED == 0,
      "first shape table entry has no caching");
  if (objShapeTable_.empty()) {
    objShapeTable_.push_back({0, 0});
  }
}

uint32_t BytecodeModule::appendArrayLiteralBuffer(
    llvh::ArrayRef<DirectLiteralElem> elems) {
  ensureShapeTableInitialized();
  uint32_t valOffset = literalValueBuffer_.size();
  serializeDirectLiteralElems(
      elems, literalValueBuffer_, /* isKeyBuffer */ false);
  return valOffset;
}

std::pair<uint32_t, uint32_t> BytecodeModule::appendObjectLiteralBuffer(
    llvh::ArrayRef<DirectLiteralElem> keys,
    llvh::ArrayRef<DirectLiteralElem> vals) {
  assert(keys.size() == vals.size() && "keys and vals must have equal length");
  ensureShapeTableInitialized();
  uint32_t keyOffset = keys.empty() ? 0 : objKeyBuffer_.size();
  uint32_t valOffset = literalValueBuffer_.size();
  serializeDirectLiteralElems(keys, objKeyBuffer_, /* isKeyBuffer */ true);
  serializeDirectLiteralElems(
      vals, literalValueBuffer_, /* isKeyBuffer */ false);
  uint32_t shapeIdx = objShapeTable_.size();
  objShapeTable_.push_back({keyOffset, static_cast<uint32_t>(keys.size())});
  return {shapeIdx, valOffset};
}

uint32_t BytecodeModule::addEmptyObjectShape() {
  ensureShapeTableInitialized();
  if (objShapeTable_.size() <= UINT16_MAX) {
    uint32_t shapeIdx = objShapeTable_.size();
    objShapeTable_.push_back({0, 0});
    return shapeIdx;
  }
  return SHAPE_TABLE_CACHING_DISABLED;
}

void BytecodeModule::restoreLiteralBuffers(LiteralBufferSnapshot snap) {
  assert(
      snap.valSize <= literalValueBuffer_.size() &&
      "Cannot grow literalValueBuffer_ via restoreLiteralBuffers");
  assert(
      snap.keySize <= objKeyBuffer_.size() &&
      "Cannot grow objKeyBuffer_ via restoreLiteralBuffers");
  assert(
      snap.shapeSize <= objShapeTable_.size() &&
      "Cannot grow objShapeTable_ via restoreLiteralBuffers");
  literalValueBuffer_.resize(snap.valSize);
  objKeyBuffer_.resize(snap.keySize);
  objShapeTable_.resize(snap.shapeSize);
}
#endif

BytecodeFunction &BytecodeModule::getFunction(unsigned index) {
  assert(index < getNumFunctions() && "Function ID out of bound");
  assert(functions_[index] && "Invalid function");
  return *functions_[index];
}

void BytecodeModule::populateSourceMap(SourceMapGenerator *sourceMap) const {
  /// Construct a list of virtual function offsets, and pass it to DebugInfo to
  /// help it populate the source map.
  std::vector<uint32_t> functionOffsets;
  functionOffsets.reserve(functions_.size());
  uint32_t offset = 0;
  for (const auto &func : functions_) {
    functionOffsets.push_back(offset);
    offset += func->getHeader().getBytecodeSizeInBytes();
  }
  debugInfo_.populateSourceMap(
      sourceMap, std::move(functionOffsets), segmentID_);
}

BytecodeFunction::BytecodeFunction(
    std::vector<opcode_atom_t> &&opcodesAndJumpTables,
    FunctionHeader &&header,
    std::vector<HBCExceptionHandlerInfo> &&exceptionHandlers)
    : opcodesAndJumpTables_(std::move(opcodesAndJumpTables)),
      header_(std::move(header)),
      exceptions_(std::move(exceptionHandlers)) {}

BytecodeFunction::~BytecodeFunction() {
  if (functionIR_) {
    functionIR_->replaceAllUsesWith(nullptr);
    // Eager functions retained for eval can still be in the main list.
    if (functionIR_->isInCompiledFunctions()) {
      functionIR_->eraseFromCompiledFunctionsNoDestroy();
    } else {
      functionIR_->eraseFromParentNoDestroy();
    }
    Value::destroy(functionIR_);
  }
}

#ifdef HERMES_ENABLE_DIRECT_BCGEN
void BytecodeFunction::setDirectMeta(std::unique_ptr<DirectFunctionMeta> meta) {
  directMeta_ = std::move(meta);
}
#endif

bool BytecodeFunction::isLazy() const {
  return (functionIR_ && functionIR_->isLazy())
#ifdef HERMES_ENABLE_DIRECT_BCGEN
      || (directMeta_ && directMeta_->kind == DirectFunctionMeta::Kind::Lazy)
#endif
      ;
}

llvh::ArrayRef<uint32_t> BytecodeFunction::getJumpTablesOnly() const {
  // The jump tables (if there are any) start at the nearest 4-byte boundary
  // from the end of the opcodes.
  uint32_t jumpTableStartIdx =
      llvh::alignTo<sizeof(uint32_t)>(header_.getBytecodeSizeInBytes());

  if (jumpTableStartIdx > opcodesAndJumpTables_.size()) {
    return {};
  }

  uint32_t jumpTableBytes = opcodesAndJumpTables_.size() - jumpTableStartIdx;
  assert(jumpTableBytes % sizeof(uint32_t) == 0);
  uint32_t jumpTableSize = jumpTableBytes / sizeof(uint32_t);
  const uint32_t *jumpTableStart = reinterpret_cast<const uint32_t *>(
      opcodesAndJumpTables_.data() + jumpTableStartIdx);

  return {jumpTableStart, jumpTableSize};
}

ScopedTemplateObjectIDCounter::ScopedTemplateObjectIDCounter(
    Module &mod,
    BytecodeModule &bm)
    : mod_(mod),
      prevCounter_(
          mod_.setExternalTemplateIDCounter(&bm.nextTemplateObjectIDMut())) {}

ScopedTemplateObjectIDCounter::~ScopedTemplateObjectIDCounter() {
  mod_.setExternalTemplateIDCounter(prevCounter_);
}

} // namespace hbc
} // namespace hermes

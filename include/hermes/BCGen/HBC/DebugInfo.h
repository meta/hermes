/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_HBC_DEBUGINFO_H
#define HERMES_BCGEN_HBC_DEBUGINFO_H

#include "hermes/BCGen/HBC/BytecodeFileFormat.h"
#include "hermes/BCGen/HBC/ConsecutiveStringStorage.h"
#include "hermes/BCGen/HBC/StreamVector.h"
#include "hermes/BCGen/HBC/UniquingFilenameTable.h"
#include "hermes/Support/LEB128.h"
#include "hermes/Support/OptValue.h"
#include "hermes/Support/StringTable.h"
#include "hermes/Support/UTF8.h"
#include "llvh/ADT/StringRef.h"
#include "llvh/Support/Format.h"

#include <string>
#include <vector>

namespace llvh {
class raw_ostream;
} // namespace llvh

namespace hermes {
class SourceMapGenerator;
namespace hbc {

/// Represent an invalid sourceMappingUrl index.
constexpr uint32_t kInvalidSourceMappingUrlId = 0;

/// Holds the required state to restore the environment information needed to
/// perform an eval from the debugger.
class DebugScopingInfo {
  friend class OptValue<DebugScopingInfo>;

  /// We use int64_t to represent all the possible locations the environment can
  /// reside. There are 2 possible cases for what EnvLocationDescriptor means.
  /// >=0: a register in the current function.
  /// <0: this represents a spilled env, which can be found at a slot in the
  /// parent environment.
  /// The description of where to find the current scope-producing instruction.
  int64_t envLocation_;
  /// The idx of a sema::LexicalScope.
  uint32_t lexicalScopeIdxInParentFunction_;
#ifdef HERMES_ENABLE_DIRECT_BCGEN
  /// Physical DirectScopeID for DirectBCGen functions (0 for IR-compiled).
  uint32_t directScopeID_{0};
#endif

  static constexpr int64_t kFirstRegLocation = 0;

  DebugScopingInfo() = default;
  DebugScopingInfo(
      int64_t envLocation,
      uint32_t lexicalScope
#ifdef HERMES_ENABLE_DIRECT_BCGEN
      ,
      uint32_t directScopeID = 0
#endif
      )
      : envLocation_(envLocation),
        lexicalScopeIdxInParentFunction_(lexicalScope)
#ifdef HERMES_ENABLE_DIRECT_BCGEN
        ,
        directScopeID_(directScopeID)
#endif
  {
  }

 public:
  /// Construct and \return a DebugScopingInfo encoding the given register \p
  /// regNum as the environment location.
  static DebugScopingInfo forRegister(
      uint32_t regNum,
      uint32_t lexicalScope
#ifdef HERMES_ENABLE_DIRECT_BCGEN
      ,
      uint32_t directScopeID = 0
#endif
  ) {
    assert(regNum < UINT32_MAX);
    return {
        kFirstRegLocation + static_cast<uint32_t>(regNum),
        lexicalScope
#ifdef HERMES_ENABLE_DIRECT_BCGEN
        ,
        directScopeID
#endif
    };
  }
  /// \return EnvLocationDescriptor for the given spilled parent slot location.
  /// Construct and \return a DebugScopingInfo encoding the given slot \p
  /// slotInParentEnv as the environment location. \p slotInParentEnv cannot be
  /// UINT32_MAX.
  static DebugScopingInfo forSpilledSlot(
      uint32_t slotInParentEnv,
      uint32_t lexicalScope
#ifdef HERMES_ENABLE_DIRECT_BCGEN
      ,
      uint32_t directScopeID = 0
#endif
  ) {
    assert(slotInParentEnv < UINT32_MAX);
    return {
        -static_cast<int64_t>(slotInParentEnv + 1),
        lexicalScope
#ifdef HERMES_ENABLE_DIRECT_BCGEN
        ,
        directScopeID
#endif
    };
  }

  /// \return true if the environment location is in a register.
  bool isRegister() const {
    return envLocation_ >= kFirstRegLocation;
  }
  /// \return the register number that \p envLocDesc describes.
  uint32_t getRegister() const {
    return static_cast<uint32_t>(envLocation_ - kFirstRegLocation);
  }

  /// \return true if the environment location is spilled into the parent
  /// environment.
  bool isSpilledSlot() const {
    return envLocation_ < 0;
  }
  /// \return the slot in the parent that \p envLocDesc describes.
  uint32_t getSpilledSlot() const {
    assert(isSpilledSlot());
    return static_cast<uint32_t>((-envLocation_) - 1);
  }

  /// \return the lexical scope idx.
  uint32_t lexicalScopeIdxInParentFunction() const {
    return lexicalScopeIdxInParentFunction_;
  }

  /// \return the physical DirectScopeID (0 for IR-compiled functions).
  uint32_t getDirectScopeID() const {
#ifdef HERMES_ENABLE_DIRECT_BCGEN
    return directScopeID_;
#else
    return 0;
#endif
  }

  /// Friendly representation of this DebugScopingInfo for use in maps as a key.
#ifdef HERMES_ENABLE_DIRECT_BCGEN
  using MapKeyTy = std::pair<int64_t, std::pair<uint32_t, uint32_t>>;

  /// \return the contents of this DebugScopingInfo as a nested std::pair.
  MapKeyTy asKey() const {
    return {envLocation_, {lexicalScopeIdxInParentFunction_, directScopeID_}};
  }
#else
  using MapKeyTy = std::pair<int64_t, uint32_t>;

  /// \return the contents of this DebugScopingInfo as a std::pair.
  MapKeyTy asKey() const {
    return {envLocation_, lexicalScopeIdxInParentFunction_};
  }
#endif
};

/// The file name, line and column associated with a bytecode address.
/// It could be invalid (e.g., has 0 line number), so users must check its
/// validity before using it, unless explicitly stated by code returning it.
struct DebugSourceLocation {
  // The bytecode offset of this debug info.
  uint32_t address{0};
  // The filename index in the filename table.
  uint32_t filenameId{0};
  // The sourceMappingUrl index in the string table.
  // Use kInvalidSourceMappingUrlId for an invalid URL.
  uint32_t sourceMappingUrlId{kInvalidSourceMappingUrlId};
  // The line count, 1 based.
  // 0 indicates that there is no source location.
  uint32_t line{0};
  // The column count, 1 based.
  uint32_t column{0};
  // The statement at this location. 1 based, per function.
  // Initialized to 0, to show that no statements have been generated yet.
  // Thus, we can see which instructions aren't part of any user-written code.
  uint32_t statement{0};
  // 1 based index into a side table owned by DebugInfo. The side table is a
  // list DebugScopingInfo entries. 0 indicates no env info.
  uint32_t envIdx{0};

  /// Construct an invalid DebugSourceLocation.
  DebugSourceLocation() {}

  DebugSourceLocation(
      uint32_t address,
      uint32_t filenameId,
      uint32_t line,
      uint32_t column,
      uint32_t statement)
      : address(address),
        filenameId(filenameId),
        line(line),
        column(column),
        statement(statement) {}

  bool operator==(const DebugSourceLocation &rhs) const {
    return address == rhs.address && filenameId == rhs.filenameId &&
        line == rhs.line && column == rhs.column && statement == rhs.statement;
  }

  bool operator!=(const DebugSourceLocation &rhs) const {
    return !(*this == rhs);
  }

  /// \return true if this is a valid source location, i.e., non-zero line and
  /// column number.
  bool isValid() const {
    return line != 0 && column != 0;
  }
};

/// A type wrapping up the offsets into debugging data.
struct DebugOffsets {
  /// Offsets into the debugging data of the source locations
  /// (DebugSourceLocation).
  uint32_t sourceLocations = NO_OFFSET;

  /// Sentinel value indicating no offset.
  static constexpr uint32_t NO_OFFSET = UINT32_MAX;

  /// Constructors.
  DebugOffsets() = default;
  DebugOffsets(uint32_t src) : sourceLocations(src) {}
};

/// A result of a search for a bytecode offset for where a line/column fall.
struct DebugSearchResult {
  // Offset of the result function in the bytecode stream.
  uint32_t functionIndex{0};

  // Offset of the result instruction in the bytecode,
  // from the start of the function that it's in.
  uint32_t bytecodeOffset{0};

  /// The actual line that the search found.
  uint32_t line{0};

  /// The actual column that the search found.
  uint32_t column{0};

  DebugSearchResult() {}

  DebugSearchResult(
      uint32_t functionIndex,
      uint32_t bytecodeOffset,
      uint32_t line,
      uint32_t column)
      : functionIndex(functionIndex),
        bytecodeOffset(bytecodeOffset),
        line(line),
        column(column) {}
};

/// A data structure for storing debug info.
class DebugInfo {
 public:
  using DebugFileRegionList = llvh::SmallVector<DebugFileRegion, 1>;

 private:
  UniquingFilenameTable filenameTable_;

  DebugFileRegionList files_{};
  StreamVector<uint8_t> data_{};
  /// Side table holding all debug scoping information.
  std::vector<DebugScopingInfo> scopingInfoTable_{};
  /// Cache used to de-duplicte entries in the above table.
  llvh::DenseMap<DebugScopingInfo::MapKeyTy, uint32_t> scopingInfoCache_{};

  /// Get source filename as string id.
  OptValue<uint32_t> getFilenameForAddress(uint32_t debugOffset) const;

 public:
  explicit DebugInfo() = default;
  /*implicit*/ DebugInfo(DebugInfo &&that) = default;

  explicit DebugInfo(
      UniquingFilenameTable &&filenameTable,
      DebugFileRegionList &&files,
      StreamVector<uint8_t> &&data)
      : filenameTable_(std::move(filenameTable)),
        files_(std::move(files)),
        data_(std::move(data)) {}

  explicit DebugInfo(
      std::vector<StringTableEntry> &&filenameStrings,
      std::vector<unsigned char> &&filenameStorage,
      DebugFileRegionList &&files,
      StreamVector<uint8_t> &&data)
      : filenameTable_(
            ConsecutiveStringStorage{
                std::move(filenameStrings),
                std::move(filenameStorage)}),
        files_(std::move(files)),
        data_(std::move(data)) {}

  DebugInfo &operator=(DebugInfo &&that) = default;

  llvh::DenseMap<DebugScopingInfo::MapKeyTy, uint32_t> &getScopingInfoCache() {
    return scopingInfoCache_;
  }
  std::vector<DebugScopingInfo> &getScopingInfoTable() {
    return scopingInfoTable_;
  }
  /// \return whether the scoping info side table contains an entry for the
  /// 1-based \p envIdx (false for buffer-loaded bytecode whose side table was
  /// not serialized).
  bool hasScopingInfoAt(uint32_t envIdx) const {
    return envIdx != 0 && envIdx <= scopingInfoTable_.size();
  }
  /// \return the element in the scoping info side table for \p envIdx, which is
  /// 1-based.
  DebugScopingInfo getScopingInfoAt(uint32_t envIdx) const {
    assert(hasScopingInfoAt(envIdx) && "envIdx out of bounds");
    return scopingInfoTable_[envIdx - 1];
  }

  DebugFileRegionList &getFilesMut() {
    return files_;
  }
  const DebugFileRegionList &viewFiles() const {
    return files_;
  }
  void resetDataRef() {
    return data_.resetRef();
  }
  std::vector<uint8_t> &getDataMut() {
    return data_.getDataMut();
  }
  const StreamVector<uint8_t> &viewData() const {
    return data_;
  }
  UniquingFilenameTable &getFilenameTableMut() {
    return filenameTable_;
  }
  llvh::ArrayRef<StringTableEntry> getFilenameTable() const {
    return filenameTable_.getStringTableView();
  }
  llvh::ArrayRef<unsigned char> getFilenameStorage() const {
    return filenameTable_.getStringStorageView();
  }

  /// Retrieve the filename for a given \p id in the filename table.
  std::string getUTF8FilenameByID(uint32_t id) const {
    assert(id < getFilenameTable().size() && "Filename ID out of bounds");
    std::string utf8Storage;
    return getUTF8StringFromEntry(
               getFilenameTable()[id], getFilenameStorage(), utf8Storage)
        .str();
  }

  /// Get the location of \p offsetInFunction, given the function's debug
  /// offset. None if there is no source location or it's invalid.
  OptValue<DebugSourceLocation> getLocationForAddress(
      uint32_t debugOffset,
      uint32_t offsetInFunction) const;

  /// Get the location of the start of the function with \p debugOffset.
  /// None if there is no source location or it's invalid. Otherwise, always
  /// returns a valid DebugSourceLocation.
  OptValue<DebugSourceLocation> getLocationForFunction(
      uint32_t debugOffset) const;

  /// Given a \p targetLine and optional \p targetColumn,
  /// find a bytecode address at which that location is listed in debug info.
  /// If \p targetColumn is None, then it tries to match at the first location
  /// in \p line, else it tries to match at column \p targetColumn.
  OptValue<DebugSearchResult> getAddressForLocation(
      uint32_t filenameId,
      uint32_t targetLine,
      OptValue<uint32_t> targetColumn) const;

 private:
  /// \return the slice of data_ reflecting the source locations.
  llvh::ArrayRef<uint8_t> sourceLocationsData() const {
    return data_.getData();
  }

  void disassembleFilenames(llvh::raw_ostream &OS) const;
  void disassembleFilesAndOffsets(llvh::raw_ostream &OS) const;

 public:
  void disassemble(llvh::raw_ostream &OS) const {
    disassembleFilenames(OS);
    disassembleFilesAndOffsets(OS);
  }

  /// Populate the given source map \p sourceMap with debug information.
  /// Each opcode with line and column information is mapped to its absolute
  /// offset in the bytecode file. To determine these absolute offsets, the
  /// functionOffsets parameter maps functions (indexed by their id) to their
  /// start position in the bytecode file.
  void populateSourceMap(
      SourceMapGenerator *sourceMap,
      std::vector<uint32_t> &&functionOffsets,
      uint32_t segmentID) const;
};

class DebugInfoGenerator {
 private:
  /// An offset into Debug Lexical Table pointing to a special entry,
  /// representing the most common value in the Debug Lexical Table
  /// (vars count: 0, lexical parent: none). When compiled without -g,
  /// this common value applies to all functions without local variables.
  /// This optimization reduces hbc bundle size.
  ///
  /// When compiled with -g, the lexical parent is none for the global
  /// function, but not any other functions. As a result, this optimization
  /// does not provide value.
  static constexpr uint32_t kEmptyLexicalDataOffset = 0;

  bool validData{true};

  /// The DebugInfo object being generated.
  DebugInfo &debugInfo_;

  int32_t delta(uint32_t to, uint32_t from) {
    int64_t diff = (int64_t)to - from;
    // It's unlikely that lines or columns will ever jump from 0 to 3 billion,
    // but if it ever happens we can extend to 64bit types.
    assert(
        diff <= INT32_MAX && diff >= INT32_MIN &&
        "uint32_t delta too large when encoding debug info");
    return (int32_t)diff;
  }

  /// Appends a string \p str to the given \p data.
  /// This first appends the string's length, followed by the string bytes.
  static void appendString(std::vector<uint8_t> &data, llvh::StringRef str) {
    appendSignedLEB128(data, int64_t(str.size()));
    data.insert(data.end(), str.begin(), str.end());
  }

  /// No copy constructor or copy assignment operator.
  /// Note that filenameStrings_ is not copy-constructible or copy-assignable.
  DebugInfoGenerator(const DebugInfoGenerator &) = delete;
  DebugInfoGenerator &operator=(const DebugInfoGenerator &) = delete;

 public:
  explicit DebugInfoGenerator(DebugInfo &debugInfo) : debugInfo_(debugInfo) {}

  DebugInfoGenerator(DebugInfoGenerator &&) = default;

  uint32_t sourceLocationsDataSize() const {
    return debugInfo_.viewData().size();
  }

  /// Add a new filename to the table, returning an index into the table.
  uint32_t addFilename(llvh::StringRef filename) {
    return debugInfo_.getFilenameTableMut().addFilename(filename);
  }

  uint32_t appendSourceLocations(
      const DebugSourceLocation &start,
      uint32_t functionIndex,
      llvh::ArrayRef<DebugSourceLocation> offsets);

  /// Add \p scopingInfo to a maintained list of DebugScopingInfo, and return a
  /// 1-based index to find \p scopingInfo in that list.
  uint32_t addScopingInfo(const DebugScopingInfo &scopingInfo);

  // Finish generating the debug info.
  void generate() &&;
};

namespace detail {

/// A type used to iteratively deserialize function debug info.
struct FunctionDebugInfoDeserializer {
  /// Construct a deserializer that begins deserializing at \p offset in \p
  /// data. It will deserialize until the function's debug info is finished
  /// (address delta = -1) at which point isDone() will return true. The offset
  /// of the next section can be obtained via getOffset().
  /// isDone() will not be true until after the first call to next().
  FunctionDebugInfoDeserializer(llvh::ArrayRef<uint8_t> data, uint32_t offset)
      : data_(data), offset_(offset) {
    functionIndex_ = decode1Int();
    current_.line = decode1Int();
    current_.column = decode1Int();
    current_.envIdx = decode1Int();
  }

  /// \return the next debug location, or None if we reach the end.
  /// Sample usage: while (auto loc = fdid.next()) {...}
  OptValue<DebugSourceLocation> next() {
    assert(!done_ && "next() called after done");

    auto addressDelta = decode1Int();
    if (addressDelta == -1) {
      done_ = true;
      return llvh::None;
    }
    current_.address += addressDelta;

    // ldelta encoding: bits 3..32 contain the line delta.
    // Bit 0 indicates the presence of location information.
    // Bit 1 indicates the presence of statement information.
    // Bit 2 indicates the presence of envIdx information.

    int64_t lineDelta = decode1Int();
    if ((lineDelta & 1) == 0) {
      // No location information here, but not done yet.
      return llvh::None;
    }

    int64_t columnDelta = decode1Int();
    int64_t statementDelta = 0;
    if ((lineDelta & 2) != 0) {
      statementDelta = decode1Int();
    }

    int64_t envIdxDelta = 0;
    if ((lineDelta & 4) != 0) {
      envIdxDelta = decode1Int();
    }

    lineDelta >>= 3;

    current_.line += lineDelta;
    current_.column += columnDelta;
    current_.statement += statementDelta;
    current_.envIdx += envIdxDelta;
    return current_;
  }

  /// \return whether we're done reading the debug info for this function.
  /// next() must not be called when isDone() is true.
  bool isDone() const {
    return done_;
  }

  /// \return the offset of this deserializer in the data.
  uint32_t getOffset() const {
    return offset_;
  }

  /// \return the index of the function being deserialized.
  uint32_t getFunctionIndex() const {
    return functionIndex_;
  }

  /// \return the current source location. None if it's invalid.
  OptValue<DebugSourceLocation> getCurrent() const {
    if (current_.isValid())
      return current_;
    return llvh::None;
  }

  /// \return the current address. Note that the current offset may not have
  /// location information, but it still has valid address.
  uint32_t getCurrentAddress() const {
    return current_.address;
  }

 private:
  /// LEB-decode the next int.
  int64_t decode1Int() {
    int64_t result;
    offset_ += readSignedLEB128(data_, offset_, &result);
    return result;
  }

  llvh::ArrayRef<uint8_t> data_;
  uint32_t offset_;

  uint32_t functionIndex_;
  DebugSourceLocation current_;

  bool done_ = false;
};

} // namespace detail

} // namespace hbc
} // namespace hermes
#endif // HERMES_BCGEN_HBC_DEBUGINFO_H

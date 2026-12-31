/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_HBC_SIMPLEBYTECODEBUILDER_H
#define HERMES_BCGEN_HBC_SIMPLEBYTECODEBUILDER_H

#include "hermes/BCGen/HBC/BytecodeFileFormat.h"
#include "hermes/BCGen/HBC/BytecodeInstructionGenerator.h"
#include "hermes/BCGen/HBC/DebugInfo.h"
#include "hermes/Support/Buffer.h"

#include <memory>
#include <vector>

namespace hermes {
namespace hbc {
/// A builder that is able to generate bytecode for very simple functions.
/// This can be used to generate a few special functions needed by the Runtime.
class SimpleBytecodeBuilder {
  /// A wrapper for a few crutial fields needed to represent a function.
  /// We can add more fields to it if things get more complicated, but let's
  /// try to keep it as simple as we can.
  struct SimpleFunction {
    /// Offset of the bytecode. This will be populated later during buffer
    /// generation.
    uint32_t offset{};
    /// Number of parameters including "this".
    uint32_t paramCount;
    /// Size of the frame.
    uint32_t frameSize;
    /// The opcodes.
    std::vector<opcode_atom_t> opcodes;
    /// Header field for number of read cache slots.
    uint8_t readCacheSize;
    /// Header field for number of write cache slots.
    uint8_t writeCacheSize;
    /// Header field for number of private name cache slots.
    uint8_t privateNameCacheSize;
    /// Number of registers that only hold numbers. They come first.
    uint32_t numberRegCount;
    /// Number of other registers that never hold pointers. They come next.
    uint32_t nonPtrRegCount;
    /// The exception handlers.
    std::vector<HBCExceptionHandlerInfo> exceptionHandlers{};
    /// Offset of the full header, if not 0. The exception handlers and the
    /// debug offsets follow it.
    uint32_t infoOffset = 0;

    SimpleFunction(
        uint32_t paramCount,
        uint32_t frameSize,
        std::vector<opcode_atom_t> &&opcodes,
        uint8_t readCacheSize = 0,
        uint8_t writeCacheSize = 0,
        uint8_t privateNameCacheSize = 0,
        uint32_t numberRegCount = 0,
        uint32_t nonPtrRegCount = 0)
        : paramCount(paramCount),
          frameSize(frameSize),
          opcodes(std::move(opcodes)),
          readCacheSize(readCacheSize),
          writeCacheSize(writeCacheSize),
          privateNameCacheSize(privateNameCacheSize),
          numberRegCount(numberRegCount),
          nonPtrRegCount(nonPtrRegCount) {
      assert(paramCount > 0 && "paramCount must include 'this'");
    }
  };

  /// List of functions in the builder to be concatenated into the final
  /// bytecode buffer.
  std::vector<SimpleFunction> functions_{};

  /// Pointer to the debug info, if any.
  DebugInfo *debugInfo_ = nullptr;

 public:
  /// Add a function to the builder. We only need the \p frameSize and
  /// \p opcodes.
  /// \param highestReadCacheIndex the highestReadCacheIndex to set on the
  /// FunctionHeader.
  /// \param highestWriteCacheIndex the highestWriteCacheIndex to set on the
  /// FunctionHeader.
  void addFunction(
      uint32_t paramCount,
      uint32_t frameSize,
      std::vector<opcode_atom_t> &&opcodes,
      uint8_t highestReadCacheIndex = 0,
      uint8_t highestWriteCacheIndex = 0) {
    functions_.emplace_back(
        paramCount,
        frameSize,
        std::move(opcodes),
        highestReadCacheIndex,
        highestWriteCacheIndex);
  }

  /// Add a function whose first \p numberRegCount registers only hold numbers,
  /// and whose next \p nonPtrRegCount registers never hold pointers. The JIT
  /// can keep these in machine registers.
  void addFunctionWithRegCounts(
      uint32_t paramCount,
      uint32_t frameSize,
      std::vector<opcode_atom_t> &&opcodes,
      uint32_t numberRegCount,
      uint32_t nonPtrRegCount) {
    functions_.emplace_back(
        paramCount,
        frameSize,
        std::move(opcodes),
        0,
        0,
        0,
        numberRegCount,
        nonPtrRegCount);
  }

  /// Set the exception handlers of the function that was added last.
  void setExceptionHandlers(std::vector<HBCExceptionHandlerInfo> &&handlers) {
    functions_.back().exceptionHandlers = std::move(handlers);
  }

  /// Set the debug info for the builder.
  void setDebugInfo(DebugInfo *debugInfo) {
    debugInfo_ = debugInfo;
  }

  /// Generate the bytecode buffer given the list of functions in the builder.
  std::unique_ptr<Buffer> generateBytecodeBuffer();

 private:
  /// \return the header of \p function, whose offset is known.
  FunctionHeader makeHeader(const SimpleFunction &function) const;
};
} // namespace hbc
} // namespace hermes

#endif // HERMES_BCGEN_HBC_SIMPLEBYTECODEBUILDER_H

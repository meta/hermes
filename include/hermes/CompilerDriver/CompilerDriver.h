/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_COMPILERDRIVER_COMPILERDRIVER_H
#define HERMES_COMPILERDRIVER_COMPILERDRIVER_H

#include "hermes/BCGen/HBC/BCProvider.h"
#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#include "hermes/Utils/CompilerRuntimeFlags.h"
#include "llvh/Support/raw_ostream.h"

namespace hermes {
namespace driver {

enum CompileStatus {
  /// Compilation succeeded.
  Success,
  /// The combination of flags was invalid.
  InvalidFlags,
  /// The input files were source code that could not be parsed.
  ParsingFailed,
  /// The IR could not be verified.
  VerificationFailed,
  /// The file containing the global environment could not be parsed.
  LoadGlobalsFailed,
  /// An input file could not be read.
  InputFileError,
  /// An output file could not be written.
  OutputFileError,
  /// An error occured during optimization.
  OptimizationFailed,
  /// An error occured in the backend during/after IR lowering.
  BackendError,
};

/// Information about a bytecode file that is loaded into a buffer.
struct BytecodeBufferInfo {
  /// True if the buffer is mmapped
  bool bufferIsMmapped{false};
  /// Pointer to the beginning of the bytecode buffer.
  char *bufferStart{nullptr};
  /// Size of the bytecode buffer.
  size_t bufferSize{0};
  /// Name of the bytecode file.
  std::string filename;

  BytecodeBufferInfo() = default;

  BytecodeBufferInfo(
      bool isMmapped,
      char *start,
      size_t size,
      std::string filename)
      : bufferIsMmapped(isMmapped),
        bufferStart(start),
        bufferSize(size),
        filename(std::move(filename)) {};
};

/// A type wrapping up the possible outputs of compileFiles.
struct CompileResult {
  /// The result of compilation.
  CompileStatus status;

  /// If the target is hbc and execution was requested, the bytecode provider,
  /// otherwise nullptr.
  std::unique_ptr<hermes::hbc::BCProvider> bytecodeProvider{};

  /// Information about the hbc buffer. Only relevant if the bytecode is
  /// loaded from a file, that is, bytecodeProvider is a BCProviderFromBuffer.
  BytecodeBufferInfo bytecodeBufferInfo{};

  /* implicit */ CompileResult(CompileStatus status) : status(status) {}
};

/// VM features to report in version output.
struct VMFeatures {
  bool debugger = false;
  bool contiguousHeap = false;
  bool unicodeRegExpPropertyEscapes = false;
  bool jit = false;
};

/// Return the type of operation we're about to perform.
OutputFormatKind outputFormatFromCommandLineOptions();

/// Return whether the current command-line flags select the Direct AST-to-HBC
/// baseline compiler.
bool shouldUseDirectBCGen();

/// The REPL compiles each input with `eval`, as loose, untyped JavaScript.
/// \return the name, without the dash, of an option that is set and that the
///   REPL can't follow, for example `parse-ts`. Otherwise it is empty.
llvh::StringRef getOptionUnsupportedByREPL();

/// Drive the Hermes compiler according to the command line options.
/// \return an exit status.
CompileResult compileFromCommandLineOptions();

/// Print the Hermes version (with VM) to the given stream \p s.
/// \param vmFeatures describes which VM features are compiled in.
void printHermesCompilerVMVersion(
    llvh::raw_ostream &s,
    const VMFeatures *vmFeatures);

/// Print the Hermes version (without VM) to the given stream \p s.
void printHermesCompilerVersion(llvh::raw_ostream &s);

} // namespace driver
} // namespace hermes

namespace cl {
/// The following flags are used by both the compiler and the VM driver.
extern llvh::cl::opt<bool> BasicBlockProfiling;
extern llvh::cl::opt<std::string> ProfilingOutFile;
extern llvh::cl::list<std::string> InputFilenames;
extern llvh::cl::opt<bool> PrintCompilerTiming;
extern llvh::cl::opt<bool> HelpTyped;
extern llvh::cl::opt<bool> EnableFastNoncompliant;
extern llvh::cl::opt<bool> EnableTDZ;
extern ::hermes::CompilerRuntimeFlags compilerRuntimeFlags;
} // namespace cl
#endif

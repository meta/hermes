# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

set(hbc_core_sources
  HBC.cpp
  Bytecode.cpp
  BytecodeStream.cpp
  BCProvider.cpp
  BCProviderFromSrc.cpp
  ConsecutiveStringStorage.cpp
  DebugInfo.cpp
  DebugInfoNonLean.cpp
  SimpleBytecodeBuilder.cpp
  StringKind.cpp
  UniquingFilenameTable.cpp
  UniquingStringLiteralTable.cpp
)

set(direct_bcgen_sources)
if(HERMES_ENABLE_DIRECT_BCGEN)
  set(direct_bcgen_sources
    DirectBCGen/DirectBCGen.cpp
    DirectBCGen/DirectFuncEmitter.cpp
    DirectBCGen/DirectFuncEmitter-class.cpp
    DirectBCGen/DirectFuncEmitter-expr.cpp
    DirectBCGen/DirectFuncEmitter-gen.cpp
    DirectBCGen/DirectFuncEmitter-stmt.cpp
  )
endif()

add_hermes_library(hermesHBCBackend
  ${hbc_core_sources}
  HBCIR.cpp
  ISel.cpp ISel.h
  BytecodeGenerator.cpp BytecodeGenerator.h
  BytecodeDisassembler.cpp
  BytecodeFormConverter.cpp
  ${direct_bcgen_sources}
  Passes.cpp
  LoweringPipelines.cpp LoweringPipelines.h
  Passes/InsertProfilePoint.cpp
  Passes/LowerBits32.cpp
  Passes/OptParentEnvironment.cpp
  Passes/PeepholeLowering.cpp
  Passes/ReorderRegisters.cpp
  LINK_OBJLIBS
  hermesBackend
  hermesInst
  hermesRegex
  hermesSourceMap
  hermesAST
)

hermes_precompile_headers(hermesHBCBackend_obj
  <hermes/BCGen/HBC/BytecodeFileFormat.h>
  <hermes/IR/IRBuilder.h>
)

if(HERMES_ENABLE_DIRECT_BCGEN)
  add_hermes_library(hermesHBCBackendDirect
    ${hbc_core_sources}
    HBCDirectOnly.cpp
    ${direct_bcgen_sources}
    LINK_OBJLIBS
    hermesSemaUntyped
    hermesParser
    hermesAST
    hermesFrontEndDefs
    hermesInst
    hermesRegex
    hermesSourceMap
    hermesSupport
  )
endif()

add_hermes_library(hermesHBCBackendLean
  HBCStub.cpp
  BCProvider.cpp
  ConsecutiveStringStorage.cpp
  DebugInfo.cpp
  SimpleBytecodeBuilder.cpp
  UniquingFilenameTable.cpp
  LINK_OBJLIBS
  hermesSupport
)

if(HERMES_ENABLE_DIRECT_BCGEN)
  target_compile_definitions(hermesHBCBackend_obj PUBLIC HERMES_ENABLE_DIRECT_BCGEN)
  target_compile_definitions(hermesHBCBackendDirect_obj PUBLIC HERMES_ENABLE_DIRECT_BCGEN)
  target_compile_definitions(hermesHBCBackendLean_obj PUBLIC HERMES_ENABLE_DIRECT_BCGEN)
endif()

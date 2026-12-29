# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

add_hermes_library(hermesBackend
  Interval.cpp
  PhiLowering.cpp
  RegAlloc.cpp
  BackendContext.cpp
  Lowering.cpp
  LowerScopes.cpp
  Exceptions.cpp
  SerializedLiteralGenerator.cpp
  OptEnvironmentInit.cpp
  LiteralBufferBuilder.cpp
  LINK_OBJLIBS hermesFrontend hermesOptimizer
)

hermes_precompile_headers(hermesBackend_obj <hermes/IR/IRBuilder.h>)

add_subdirectory(HBC)
add_subdirectory(SH)

# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

set(BCSources
  BytecodeFileFormatTest.cpp
  BytecodeFormConverterTest.cpp
  RATest.cpp
  SupportTest.cpp
  StringKindTest.cpp
  TestHelpers.cpp
  HBC.cpp
  DebugInfo.cpp
  InstTest.cpp
  SHBits32Test.cpp
  TypedModeTest.cpp
  )

if(HERMES_ENABLE_DIRECT_BCGEN)
  list(APPEND BCSources DirectInfraTest.cpp)
endif()

add_hermes_unittest(HermesBCGenTests
  ${BCSources}
)

hermes_precompile_headers(HermesBCGenTests
  <hermes/IR/IRBuilder.h>
  <gtest/gtest.h>
)

target_link_libraries(HermesBCGenTests
 hermesSHBackend
 hermesHBCBackend
 hermesBackend
 )

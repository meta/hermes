# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

set(IRSources
  AttributesTest.cpp
  BasicBlockTest.cpp
  BuilderTest.cpp
  DeepSubtypeDifferentialTest.cpp
  DeepSubtypeTest.cpp
  FlowLoweringTest.cpp
  FlowReachesCycleTest.cpp
  FlowRelationTest.cpp
  FlowTypeEqualityTest.cpp
  FlowTypeHashTest.cpp
  InstrTest.cpp
  IntegerBoundTest.cpp
  IRHashTest.cpp
  TypeContextTest.cpp
  IRUtilsTest.cpp
  IRVerifierTest.cpp
  LoopAnalysisTest.cpp
  VariableTest.cpp
  )

add_hermes_unittest(HermesIRTests
  ${IRSources}
  )

hermes_precompile_headers(HermesIRTests <hermes/IR/IRBuilder.h> <gtest/gtest.h>)

target_link_libraries(HermesIRTests
  hermesFrontend
 )

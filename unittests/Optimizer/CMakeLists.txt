# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

set(OptimizerSources
  Scalar/FrameLoadStoreOptsTest.cpp
  Scalar/InstructionEscapeAnalysisTest.cpp
  Scalar/LowerBuiltinCallsTest.cpp
  Scalar/Mem2RegTest.cpp
  Scalar/ObjectStackPromotionTest.cpp
  Scalar/TDZDedupTest.cpp
  Scalar/TypeInferenceTest.cpp
  PassManager/PassManagerTest.cpp
  )

add_hermes_unittest(HermesOptimizerTests
  ${OptimizerSources}
  )

target_link_libraries(HermesOptimizerTests
 hermesOptimizer
 hermesFrontend
 )

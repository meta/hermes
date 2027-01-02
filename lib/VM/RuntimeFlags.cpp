/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_IS_MOBILE_BUILD

#include "hermes/VM/RuntimeFlags.h"

namespace hermes::cli {

/// Build runtime config from the parsed command line flags.
vm::RuntimeConfig buildRuntimeConfig(const RuntimeFlags &flags) {
  return vm::RuntimeConfig::Builder()
      .withGCConfig(
          vm::GCConfig::Builder()
              .withInitHeapSize(flags.InitHeapSize.bytes)
              .withMaxHeapSize(flags.MaxHeapSize.bytes)
              .withOccupancyTarget(flags.OccupancyTarget)
              .withSanitizeConfig(
                  vm::GCSanitizeConfig::Builder()
                      .withSanitizeRate(flags.GCSanitizeRate)
                      .withRandomSeed(flags.GCSanitizeRandomSeed)
                      .build())
              .withShouldRecordStats(flags.GCPrintStats)
              .withShouldReleaseUnused(vm::kReleaseUnusedOld)
              .withAllocInYoung(flags.GCAllocYoung)
              .withRevertToYGAtTTI(flags.GCRevertToYGAtTTI)
              .build())
      .withMaxNumRegisters(flags.MaxNumRegisters)
      .withEnableEval(flags.EnableEval)
      .withEnableAsyncGenerators(flags.EnableAsyncGenerators)
      .withVerifyEvalIR(flags.VerifyIR)
      .withOptimizedEval(flags.OptimizedEval)
      .withDirectEval(flags.DirectEval)
      .withAsyncBreakCheckInEval(flags.EmitAsyncBreakCheck)
      .withVMExperimentFlags(flags.VMExperimentFlags)
      .withES6Proxy(flags.ES6Proxy)
      .withES6BlockScoping(flags.ES6BlockScoping)
      .withIntl(flags.Intl)
      .withMicrotaskQueue(flags.MicrotaskQueue)
      .withEnableSampleProfiling(
          flags.SampleProfiling != ExecuteOptions::SampleProfilingMode::None)
      .withRandomizeMemoryLayout(flags.RandomizeMemoryLayout)
      .withTrackIO(flags.TrackBytecodeIO)
      .withEnableHermesInternal(flags.EnableHermesInternal)
      .withEnableHermesInternalTestMethods(
          flags.EnableHermesInternalTestMethods)
      .build();
}

} // namespace hermes::cli

#endif // HERMES_IS_MOBILE_BUILD

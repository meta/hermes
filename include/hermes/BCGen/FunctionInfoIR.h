/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_FUNCTIONINFOIR_H
#define HERMES_BCGEN_FUNCTIONINFOIR_H

/// \file
/// Conversions from IR function properties to the enums in FunctionInfo.h. They
/// are separate so that users of the enums, such as the VM, do not depend on
/// the IR.

#include "hermes/BCGen/FunctionInfo.h"
#include "hermes/IR/IR.h"

namespace hermes {

/// \return the ProhibitInvoke value corresponding to an IR function's
/// \p defKind.
constexpr ProhibitInvoke computeProhibitInvoke(
    Function::ProhibitInvoke defKind) {
  switch (defKind) {
    case Function::ProhibitInvoke::ProhibitNone:
      return ProhibitInvoke::None;
    case Function::ProhibitInvoke::ProhibitConstruct:
      return ProhibitInvoke::Construct;
    case Function::ProhibitInvoke::ProhibitCall:
      return ProhibitInvoke::Call;
  }
  llvm_unreachable("all cases handled");
}

/// \return the FuncKind value corresponding to an IR function's \p valKind.
constexpr FuncKind computeFuncKind(ValueKind valKind) {
  switch (valKind) {
    case ValueKind::GeneratorFunctionKind:
      return FuncKind::Generator;
    case ValueKind::AsyncFunctionKind:
      return FuncKind::Async;
    case ValueKind::AsyncGeneratorFunctionKind:
      return FuncKind::AsyncGenerator;
    default:
      return FuncKind::Normal;
  }
}

} // namespace hermes

#endif // HERMES_BCGEN_FUNCTIONINFOIR_H

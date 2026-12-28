/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_FUNCTIONINFO_H
#define HERMES_BCGEN_FUNCTIONINFO_H

namespace hermes {

/// Represents which kinds of calls on a function are prohibited.
/// Note: if more entries are added here, the backends may need to be updated to
/// reflect the larger enum size.
enum ProhibitInvoke {
  Call = 0,
  Construct = 1,
  None = 2,
};

/// Represents the kind of a function.
/// Note: if more entries are added here, the backends may need to be updated to
/// reflect the larger enum size.
enum FuncKind {
  Normal = 0,
  Generator = 1,
  Async = 2,
};

} // namespace hermes

#endif

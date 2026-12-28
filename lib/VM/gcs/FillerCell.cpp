/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/FillerCell.h"

#include "hermes/VM/BuildMetadata.h"

namespace hermes {
namespace vm {

const VTable FillerCell::vt{CellKind::FillerCellKind, 0};

void UninitializedBuildMeta(const GCCell *, Metadata::Builder &mb) {
  static VTable vt{CellKind::UninitializedKind, 0};
  mb.setVTable(&vt);
}
void FillerCellBuildMeta(const GCCell *, Metadata::Builder &mb) {
  mb.setVTable(&FillerCell::vt);
}

/// Build the metadata of the placeholder kind \p kind into \p mb. No cell has
/// such a kind. The metadata only fills its entries in the tables that are
/// indexed by kind.
template <CellKind kind>
static void placeholderBuildMeta(Metadata::Builder &mb) {
  static_assert(isPlaceholderCellKind(kind), "kind must be a placeholder");
  static const VTable vt{kind, 0};
  mb.setVTable(&vt);
}

/// Build the metadata of the placeholder kind CallableAlignPlaceholder1. The
/// comment in CellKinds.def explains the placeholders.
void CallableAlignPlaceholder1BuildMeta(const GCCell *, Metadata::Builder &mb) {
  placeholderBuildMeta<CellKind::CallableAlignPlaceholder1Kind>(mb);
}

/// Build the metadata of the placeholder kind CallableAlignPlaceholder2. The
/// comment in CellKinds.def explains the placeholders.
void CallableAlignPlaceholder2BuildMeta(const GCCell *, Metadata::Builder &mb) {
  placeholderBuildMeta<CellKind::CallableAlignPlaceholder2Kind>(mb);
}

/// Build the metadata of the placeholder kind CallableAlignPlaceholder3. The
/// comment in CellKinds.def explains the placeholders.
void CallableAlignPlaceholder3BuildMeta(const GCCell *, Metadata::Builder &mb) {
  placeholderBuildMeta<CellKind::CallableAlignPlaceholder3Kind>(mb);
}

} // namespace vm
} // namespace hermes

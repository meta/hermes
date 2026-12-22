/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_SEMA_FLOWTYPESDUMPER_H
#define HERMES_SEMA_FLOWTYPESDUMPER_H

#include "hermes/Sema/FlowContext.h"
#include "hermes/Sema/FlowTypeHash.h"

namespace hermes {

namespace ESTree {
class Node;
class IdentifierNode;
} // namespace ESTree

namespace flow {

class FlowTypesDumper {
  std::vector<const TypeInfo *> types_{};

  /// Hashes the keys of typeNumber_. The dumper runs on types that type
  /// checking has finished, which do not change while it lives.
  StructuralTypeHasher hasher_{};

  /// Map a type instance to a number. Types that TypeInfo::equals finds equal
  /// share one number.
  llvh::DenseMap<StructuralTypeKey, size_t, StructuralTypeKeyInfo>
      typeNumber_{};

  /// Set of TypeInfo pointers that are array class types or their homeObjects.
  /// When printing these, we suppress field details.
  llvh::DenseSet<const TypeInfo *> arrayClassInfos_{};

  /// Map from array ClassType info to its element type info,
  /// for printing abbreviated output like class(Array<element>).
  llvh::DenseMap<const TypeInfo *, const TypeInfo *> arrayElementTypes_{};

 public:
  /// \return the unique number associated with the type or 0 if it is a
  /// singleton.
  size_t getNumber(const TypeInfo *type);

  /// Print a reference to a type.
  void printTypeRef(llvh::raw_ostream &os, const TypeInfo *type);
  void printTypeRef(llvh::raw_ostream &os, const Type *type) {
    return printTypeRef(os, type->info);
  }

  /// Print a description of the type ending with a new line.
  void printTypeDescription(llvh::raw_ostream &os, const TypeInfo *type);

  /// Print the descriptions of all recorded types.
  void printAllNumberedTypes(llvh::raw_ostream &os);

  /// Print all types referenced from the given AST.
  void printAllTypes(
      llvh::raw_ostream &os,
      const FlowContext &flowTypes,
      ESTree::Node *root);

  /// Print all native externs.
  void printNativeExterns(
      llvh::raw_ostream &os,
      const NativeContext &nativeContext);
};

} // namespace flow
} // namespace hermes

#endif // HERMES_SEMA_FLOWTYPESDUMPER_H

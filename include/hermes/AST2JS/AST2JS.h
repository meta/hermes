/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_AST2JS_AST2JS_H
#define HERMES_AST2JS_AST2JS_H

namespace llvh {
class raw_ostream;
}

namespace hermes {
class SourceErrorManager;

namespace ESTree {
class Node;
}

/// Output the supplied AST as JS. Type annotations are left out, and so is what
/// the parser doesn't keep, like `abstract`. Any other syntax that isn't
/// JavaScript is an error, for example JSX or a type alias.
/// \param OS the output stream
/// \param sm reports the errors. Nothing is output then.
/// \param root the root AST node. If Sema would report an error for it, the
///   output can be a valid program.
/// \param pretty pretty print or not.
/// \return false if there were errors.
bool generateJS(
    llvh::raw_ostream &OS,
    SourceErrorManager &sm,
    ESTree::Node *root,
    bool pretty);

} // namespace hermes

#endif

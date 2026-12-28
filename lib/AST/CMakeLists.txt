# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

add_hermes_library(hermesAST
    ASTBuilder.cpp
    ASTUtils.cpp
    AsyncGenerator.cpp
    ESTree.cpp
    ESTreeJSONDumper.cpp
    CommonJS.cpp
    StripTS.cpp
    TS2Flow.cpp
    TransformAST.cpp
    TransformDecorate.cpp
    Context.cpp
    NativeContext.cpp
    LINK_OBJLIBS
    hermesRegex
    hermesSupport
)

hermes_precompile_headers(hermesAST_obj <hermes/AST/ESTree.h>)

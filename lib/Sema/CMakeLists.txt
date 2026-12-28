# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

add_hermes_library(hermesSemaUntyped
    ASTEval.cpp ASTEval.h
    CheckImplicitReturn.cpp
    DeclCollector.cpp DeclCollector.h
    ScopedFunctionPromoter.cpp ScopedFunctionPromoter.h
    SemContext.cpp
    SemResolveUntyped.cpp
    SemanticResolver.cpp SemanticResolver.h
    LINK_OBJLIBS
    hermesSupport
    hermesAST
)

add_hermes_library(hermesSema
    ASTLowering.cpp ASTLowering.h
    ESTreeClone.cpp ESTreeClone.h
    FlowContext.cpp
    FlowRelation.cpp
    FlowTypeHash.cpp
    FlowTypesDumper.cpp FlowTypesDumper.h
    FlowChecker.cpp FlowChecker.h
    FlowChecker-expr.cpp
    FlowChecker-scopetypes.cpp
    SemResolve.cpp
    LINK_OBJLIBS
    hermesSemaUntyped
)

hermes_precompile_headers(hermesSema_obj <hermes/Sema/SemContext.h>)

if(HERMES_ENABLE_DIRECT_BCGEN)
  target_compile_definitions(hermesSemaUntyped_obj PUBLIC HERMES_ENABLE_DIRECT_BCGEN)
  target_compile_definitions(hermesSema_obj PUBLIC HERMES_ENABLE_DIRECT_BCGEN)
endif()

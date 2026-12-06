// Copyright (c) 2026 Jose Antonio Escribano. All rights reserved.

#pragma once

#include <string>
#include "Core/HTNBuiltinSyntax.h"

inline constexpr char HTNVariablePrefix = '?';
inline constexpr char HTNConstantPrefix = '@';
inline constexpr char HTNAxiomCallPrefix = '#';
// Internal plan-step marker; domain source uses builtin::deferred.
inline constexpr char HTNDeferredCallPrefix = '&';
inline constexpr char HTNPrimitiveTaskPrefix = '!';
inline constexpr char HTNDeclarationPrefix = ':';

inline std::string HTNMakeAxiomPrefixInTaskDiagnostic()
{
    return "'" + std::string(1u, HTNAxiomCallPrefix) +
        "' is reserved for axiom calls; use '" +
        HTNMakeBuiltinName(HTNBuiltinDeferred) + "' for deferred method calls";
}

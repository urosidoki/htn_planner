// Copyright (c) 2026 Jose Antonio Escribano joseantonioescribanoayllon@gmail.com

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

// Language metadata shared by both frontends, tooling and debugger presentation.
// The operation indices preserve the existing split-node and generated metadata.
inline constexpr std::string_view HTNBuiltinNamespace = "builtin";
inline constexpr std::string_view HTNBuiltinDeferred = "deferred";
inline constexpr std::string_view HTNQualificationSeparator = "::";
inline constexpr std::array<std::string_view, 6> HTNBuiltinConditionNames = {
    "split_list", "split_list_front", "split_list_back", "best", "ordered", "near"
};
inline constexpr uint32_t HTNBuiltinBest = 3u;
inline constexpr uint32_t HTNBuiltinOrdered = 4u;
inline constexpr uint32_t HTNBuiltinNear = 5u;
inline constexpr uint32_t HTNUnknownBuiltinCondition = UINT32_MAX;

inline std::string HTNMakeBuiltinName(std::string_view inName)
{
    return std::string(HTNBuiltinNamespace) + std::string(HTNQualificationSeparator) + std::string(inName);
}

inline bool HTNIsBuiltinQualifiedName(std::string_view inName)
{
    return inName.starts_with(HTNBuiltinNamespace) &&
        inName.substr(HTNBuiltinNamespace.size()).starts_with(HTNQualificationSeparator);
}

inline uint32_t HTNFindBuiltinCondition(std::string_view inName)
{
    for (uint32_t I = 0; I < HTNBuiltinConditionNames.size(); ++I)
        if (inName == HTNBuiltinConditionNames[I]) return I;
    return HTNUnknownBuiltinCondition;
}

inline const std::string& HTNBuiltinConditionName(uint32_t inOperation)
{
    static const std::array<std::string, 6> Names = {
        HTNMakeBuiltinName(HTNBuiltinConditionNames[0]),
        HTNMakeBuiltinName(HTNBuiltinConditionNames[1]),
        HTNMakeBuiltinName(HTNBuiltinConditionNames[2]),
        HTNMakeBuiltinName(HTNBuiltinConditionNames[3]),
        HTNMakeBuiltinName(HTNBuiltinConditionNames[4]),
        HTNMakeBuiltinName(HTNBuiltinConditionNames[5])
    };
    return Names[inOperation < Names.size() ? inOperation : 0u];
}

inline std::string HTNUnknownBuiltinDiagnostic(std::string_view inName)
{
    return "Unknown builtin '" + HTNMakeBuiltinName(inName) + "'";
}

inline std::string HTNBuiltinContextDiagnostic()
{
    return "Operations in '" + HTNMakeBuiltinName("") + "' are only supported as conditions";
}

inline std::string HTNReservedBuiltinNamespaceDiagnostic()
{
    return "Domain name '" + std::string(HTNBuiltinNamespace) + "' is reserved for builtin operations";
}

inline std::string HTNBuiltinNameDiagnostic()
{
    return "Expected an operation name after '" + HTNMakeBuiltinName("") + "'";
}

inline std::string HTNBuiltinArityDiagnostic(std::string_view inName)
{
    return "Builtin '" + HTNMakeBuiltinName(inName) + "' requires exactly three arguments";
}

inline std::string HTNBuiltinSelectionDiagnostic(std::string_view inName)
{
    return "Builtin '" + HTNMakeBuiltinName(inName) + "' requires max or min, a numeric key expression and one candidate condition";
}

inline std::string HTNLegacyDeferredDiagnostic()
{
    return "Legacy deferred prefix is no longer supported; use (" + HTNMakeBuiltinName(HTNBuiltinDeferred) + " method arguments...)";
}

inline std::string HTNDeferredTargetDiagnostic()
{
    return "Builtin '" + HTNMakeBuiltinName(HTNBuiltinDeferred) + "' requires a compound method name";
}

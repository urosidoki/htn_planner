// Copyright (c) 2026 Jose Antonio Escribano joseantonioescribanoayllon@gmail.com

#pragma once

#include "Core/HTNAtomC.h"
#include <float.h>

// Shared numeric contract for interpreter and generated C. BOOL is not a score.
static inline int HTNBuiltin_TryNumber(const HTNAtom* value, double* result)
{
    if (!value) return 0;
    if (value->type == HTN_ATOM_TYPE_INT) *result = (double)value->value.int_value;
    else if (value->type == HTN_ATOM_TYPE_FLOAT) *result = (double)value->value.float_value;
    else return 0;
    return *result >= -DBL_MAX && *result <= DBL_MAX;
}

// Absolute distance for numbers, Euclidean distance for equally sized, nonempty
// flat numeric lists. Returns validity separately from the predicate result.
static inline int HTNBuiltin_TryNear(const HTNAtom* left, const HTNAtom* right,
                                    const HTNAtom* tolerance, int* result)
{
    double epsilon, a, b, squared = 0.0;
    *result = 0;
    if (!HTNBuiltin_TryNumber(tolerance, &epsilon) || epsilon < 0.0 || !left || !right) return 0;
    if (left->type == HTN_ATOM_TYPE_LIST && right->type == HTN_ATOM_TYPE_LIST)
    {
        const HTNAtomNode* l = left->value.list_value.head_node;
        const HTNAtomNode* r = right->value.list_value.head_node;
        if (!l || left->value.list_value.size != right->value.list_value.size) return 0;
        for (; l && r; l = l->next_node, r = r->next_node)
        {
            if (!HTNBuiltin_TryNumber(&l->data, &a) || !HTNBuiltin_TryNumber(&r->data, &b)) return 0;
            squared += (a - b) * (a - b);
        }
    }
    else
    {
        if (!HTNBuiltin_TryNumber(left, &a) || !HTNBuiltin_TryNumber(right, &b)) return 0;
        squared = (a - b) * (a - b);
    }
    *result = squared <= epsilon * epsilon;
    return 1;
}

// Copyright (c) 2026 Jose Antonio Escribano joseantonioescribanoayllon@gmail.com

// Emitted only for domains using ordered. Relinking nodes preserves allocator
// ownership and implements a stable, nonrecursive O(n log n) merge sort.
void EmitGeneratedSelectionSort(CodeWriter& W)
{
    W.Out << R"C(
static void HTN_SORT_CANDIDATES(HTNAtomList* list, int ascending)
{
    uint64_t width;
    for (width = 1u; width < list->size; width *= 2u) {
        HTNAtomNode* remaining = list->head_node;
        HTNAtomNode* head = NULL;
        HTNAtomNode* tail = NULL;
        while (remaining) {
            HTNAtomNode* left = remaining;
            HTNAtomNode* right = remaining;
            uint64_t lcount = 0u, rcount = width, i;
            for (i = 0u; i < width && right; ++i) { ++lcount; right = right->next_node; }
            while (lcount || (rcount && right)) {
                HTNAtomNode* next;
                double lkey = 0.0, rkey = 0.0;
                if (lcount && rcount && right) {
                    HTNBuiltin_TryNumber(&left->data.value.list_value.head_node->data, &lkey);
                    HTNBuiltin_TryNumber(&right->data.value.list_value.head_node->data, &rkey);
                }
                if (!lcount || (rcount && right && (ascending ? rkey < lkey : rkey > lkey))) {
                    next = right; right = right->next_node; --rcount;
                } else { next = left; left = left->next_node; --lcount; }
                if (tail) tail->next_node = next; else head = next;
                tail = next;
            }
            remaining = right;
        }
        tail->next_node = NULL;
        list->head_node = head;
        list->tail_node = tail;
    }
}

)C";
}

std::string GeneratedBuiltinDiagnostic(const HTNCompilerIR& B, const ConditionRecord& C, const std::string& Message)
{
    const std::string File = C.Source.FileIndex < B.SourceFiles.size() ? B.SourceFiles[C.Source.FileIndex] : "<domain>";
    return EscapeCString(File + ":" + std::to_string(C.Source.Range.Begin.Line) + ":" +
        std::to_string(C.Source.Range.Begin.Column) + ": " + Message + " [" + C.DomainExpression + "]");
}

void EmitGeneratedNear(CodeWriter& W, const HTNCompilerIR& B, uint32 Index,
                       uint32 Success, uint32 Failure, const std::string& Domain)
{
    const auto& C = B.Conditions[Index];
    W.Debug << "    HTN_GENERATED_EVENT_DEBUG_BEGIN_CONDITION(context, &" << Domain << "_PLANNER_DEFINITION, " << Index << "u, 0);\n";
    W.Out << "    { HTNAtom near_values[3]; int near_valid = 1, near_result = 0;\n"
          << "      HTNAtom_Init(&near_values[0]); HTNAtom_Init(&near_values[1]); HTNAtom_Init(&near_values[2]);\n";
    uint32 Temporary = 0;
    for (uint32 I = 0; I < 3; ++I)
        EmitGeneratedOwnedValue(W, B, B.Values[C.FirstArgument + I], Domain,
            "&near_values[" + std::to_string(I) + "]", "near_valid", "      ", Temporary, "near operand");
    W.Out << "      if (near_valid && !HTNBuiltin_TryNear(&near_values[0], &near_values[1], &near_values[2], &near_result))\n"
          << "          HTN_GENERATED_EXECUTION(context)->execution_info.last_error = \""
          << GeneratedBuiltinDiagnostic(B, C, "near requires finite numbers or equally sized nonempty numeric lists, and a finite nonnegative tolerance.") << "\";\n";
    W.Debug << "      HTN_GENERATED_EVENT_DEBUG_NEAR_OPERANDS(context, near_values);\n";
    W.Out << "      HTNAtom_DestroyRange(near_values, 3u);\n";
    W.Debug << "      HTN_GENERATED_EVENT_DEBUG_END_CONDITION(context, &" << Domain << "_PLANNER_DEFINITION, " << Index << "u, near_result, 0);\n";
    W.Out << "      if (near_result) goto " << W.Label(Success) << ";\n"
          << "      goto " << W.Label(Failure) << "; }\n";
}

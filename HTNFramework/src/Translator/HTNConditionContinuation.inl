// Copyright (c) 2026 Jose Antonio Escribano joseantonioescribanoayllon@gmail.com

// Compiler-side continuations emit C labels, not runtime callbacks. A successful
// condition leaves its checkpoints alive until its caller commits or retries it.
using GeneratedCommit = std::function<void()>;
using GeneratedSuccess = std::function<void(uint32, const GeneratedCommit&)>;

void EmitUnboundVariableGuard(CodeWriter& W, const ValueRecord& inValue, uint32 inFailure)
{
    if (inValue.Kind != HTNIRValueKind::Variable || inValue.VariableSlot == kNoIndex)
        W.Out << "    goto " << W.Label(inFailure) << ";\n";
    else
        W.Out << "    if (HTNGeneratedVariables_Get(&HTN_GENERATED_EXECUTION(context)->variables, "
              << inValue.VariableSlot << "u) != NULL) goto " << W.Label(inFailure) << ";\n";
}

void EmitConditionContinuation(CodeWriter& W, const HTNCompilerIR& B, uint32 inCondition,
                               const BoundVariableSet& inBound, uint32 inFailure,
                               const GeneratedSuccess& inSuccess, const std::string& inDomainSymbol, bool inEnumerateAll = false);

void EmitSelectionContinuation(CodeWriter& W, const HTNCompilerIR& B, const ConditionRecord& C,
                                const BoundVariableSet& inBound, uint32 Failure,
                                const GeneratedCheckpointPlan& Checkpoint, const std::string& Candidates,
                                const GeneratedSuccess& Success, const std::string& inDomainSymbol, bool inEnumerateAll)
{
    const uint32 Collected = W.NewLabel(), Next = W.NewLabel(), Retry = W.NewLabel();
    const bool Best = C.Kind == HTN_CONDITION_BEST;
    if (Best) W.Out << "    double " << Candidates << "_best = 0.0;\n";
    // The child always enumerates fully, even when external backtracking is
    // disabled. Retrying the selection never reevaluates its child or key.
    EmitConditionContinuation(W, B, B.ConditionChildRefs[C.FirstChildRef], inBound, Collected,
        [&](uint32 inRetry, const GeneratedCommit& inCommit) {
            W.Out << "    { HTNAtom candidate_key; int candidate_valid = 1; double candidate_number = 0.0;\n"
                  << "      HTNAtom_Init(&candidate_key);\n";
            uint32 Temporary = 0;
            EmitGeneratedOwnedValue(W, B, B.Values[C.FirstArgument], inDomainSymbol,
                "&candidate_key", "candidate_valid", "      ", Temporary, "Selection key");
            W.Debug << "      HTN_GENERATED_EVENT_DEBUG_SELECTION_CANDIDATE(context, &" << inDomainSymbol
                    << "_PLANNER_DEFINITION, &candidate_key, " << C.Id << ");\n";
            W.Out << "      if (candidate_valid && !HTNBuiltin_TryNumber(&candidate_key, &candidate_number)) {\n"
                  << "          candidate_valid = 0; HTN_GENERATED_EXECUTION(context)->execution_info.last_error = \""
                  << GeneratedBuiltinDiagnostic(B, C, "Selection key must evaluate to a bound finite INT or FLOAT.") << "\"; }\n";
            if (Best)
            {
                W.Out << "      if (candidate_valid && (!" << Candidates << ".value.list_value.size || candidate_number "
                      << (C.Id == 1u ? "<" : ">") << " " << Candidates << "_best)) {\n"
                      << "          HTNAtomList_Clear(&" << Candidates << ".value.list_value); " << Candidates << "_best = candidate_number; }\n"
                      << "      if (candidate_valid && candidate_number == " << Candidates << "_best) {\n";
            }
            else W.Out << "      if (candidate_valid) {\n";
            W.Out << "        HTNAtom candidate_row; HTNAtom_Init(&candidate_row); HTNAtom_SetEmptyListWithAllocator(&candidate_row, context->list_allocator);\n"
                  << "        candidate_valid = HTN_GENERATED_ALLOCATION_RESULT(context, HTNAtom_PushBackListElementMove(&candidate_row, &candidate_key));\n";
            for (uint32 Slot : Checkpoint.SavedSlots)
            {
                W.Out << "        if (candidate_valid) { HTNAtom value;\n"
                      << "            const HTNAtom* bound = HTNGeneratedVariables_Get(&HTN_GENERATED_EXECUTION(context)->variables, " << Slot << "u);\n"
                      << "            HTNAtom_Init(&value);\n"
                      << "            if (bound) candidate_valid = HTN_GENERATED_ASSIGN_COPY(context, &value, bound);\n"
                      << "            if (candidate_valid) candidate_valid = HTN_GENERATED_ALLOCATION_RESULT(context, HTNAtom_PushBackListElementMove(&candidate_row, &value));\n"
                      << "            HTNAtom_Destroy(&value); }\n";
            }
            W.Out << "        if (candidate_valid) candidate_valid = HTN_GENERATED_ALLOCATION_RESULT(context, HTNAtom_PushBackListElementMove(&"
                  << Candidates << ", &candidate_row));\n"
                  << "        HTNAtom_Destroy(&candidate_row);\n      }\n"
                  << "      HTNAtom_Destroy(&candidate_key);\n"
                  << "      if (!candidate_valid) {\n";
            inCommit();
            W.Out << "          goto " << W.Label(Failure) << ";\n      }\n"
                  << "      goto " << W.Label(inRetry) << ";\n    }\n";
        }, inDomainSymbol, true);
    W.Out << W.Label(Collected) << ":;\n"
          << "    if (HTN_GENERATED_EXECUTION(context)->failure_state != HTN_DECOMPOSITION_NO_PLAN) goto " << W.Label(Failure) << ";\n";
    if (!Best) W.Out << "    HTN_SORT_CANDIDATES(&" << Candidates << ".value.list_value, " << C.Id << ");\n";
    W.Out << "    const HTNAtomNode* " << Candidates << "_next = " << Candidates << ".value.list_value.head_node;\n"
          << W.Label(Next) << ":;\n"
          << "    if (!" << Candidates << "_next) goto " << W.Label(Failure) << ";\n";
    if (!Checkpoint.SavedSlots.empty())
    {
        W.Out << "    { const HTNAtomNode* selected_value = " << Candidates << "_next->data.value.list_value.head_node->next_node;\n";
        for (uint32 Slot : Checkpoint.SavedSlots)
        {
            W.Out << "      if (HTNAtom_IsBound(&selected_value->data)) {\n";
            EmitGeneratedVariableSetCopy(W, std::to_string(Slot) + "u", "&selected_value->data", "        ");
            W.Out << "      } else {\n";
            EmitGeneratedVariableUnbind(W, std::to_string(Slot) + "u", "        ");
            W.Out << "      }\n      selected_value = selected_value->next_node;\n";
        }
        W.Out << "    }\n";
    }
    W.Out << "    if (HTN_GENERATED_EXECUTION(context)->failure_state != HTN_DECOMPOSITION_NO_PLAN) goto " << W.Label(Failure) << ";\n";
    Success(Retry, [&] { W.Out << "    HTNAtom_Destroy(&" << Candidates << ");\n"; });
    W.Out << W.Label(Retry) << ":;\n";
    if (!inEnumerateAll && B.RuntimeBacktrackingSupport == HTNGeneratedRuntimeBacktrackingSupport::Enabled)
        W.Out << "    if ((context->backtracking_mode & HTN_BACKTRACKING_FACTS_AND_AXIOMS) == 0) goto " << W.Label(Failure) << ";\n";
    EmitGeneratedCheckpointRollback(W, Checkpoint);
    EmitGeneratedCheckpointPush(W, Checkpoint);
    W.Out << "    " << Candidates << "_next = " << Candidates << "_next->next_node;\n"
          << "    goto " << W.Label(Next) << ";\n";
}

void EmitAxiomContinuation(CodeWriter& W, const HTNCompilerIR& B, const ConditionRecord& C, uint32 inCondition,
                            uint32 Failure, const GeneratedCheckpointPlan& Checkpoint,
                            const GeneratedSuccess& Success, const std::string& inDomainSymbol, bool inEnumerateAll)
{
    const AxiomRecord& Axiom = B.Axioms[C.ResolvedIndex];
    const std::string Scope = GetGeneratedAxiomScopeName(inCondition) + "_" + std::to_string(Failure);
    const uint32 BodyFailure = W.NewLabel();
    BoundVariableSet Bound;
    for (uint32 I = 0; I < Axiom.ParameterCount; ++I)
    {
        const auto& Parameter = B.Values[Axiom.FirstParameter + I];
        if (B.Strings.Values[Parameter.Text].starts_with("inp_")) Bound.insert(Parameter.Text);
        if (B.Strings.Values[Parameter.Text].starts_with("out_"))
            EmitUnboundVariableGuard(W, B.Values[C.FirstArgument + I], Failure);
    }
    W.Profile << "    HTN_GENERATED_PROFILE_BEGIN(context, HTN_GENERATED_PROFILE_CONDITION_AXIOM_CONTROL);\n";
    EmitGeneratedAxiomBegin(W, B, C, inCondition, inDomainSymbol, Scope);
    W.Profile << "    HTN_GENERATED_PROFILE_END(context, HTN_GENERATED_PROFILE_CONDITION_AXIOM_CONTROL);\n";
    W.Out << "    const uint64_t " << Scope << "_frame = HTN_GENERATED_EXECUTION(context)->current_variable_frame_id;\n";
    EmitConditionContinuation(W, B, Axiom.Condition, Bound, BodyFailure,
        [&](uint32 inRetry, const GeneratedCommit& inCommit) {
            // Suspend the local frame while the caller checks its suffix. END
            // consumes a copy of the scope; the original survives for resumption.
            GeneratedCheckpointPlan Locals;
            Locals.Id = W.NewLabel();
            for (uint32 Word = 0; Word < Axiom.VariableSlotMask.size(); ++Word)
                for (uint32 Bit = 0; Bit < 64u; ++Bit)
                    if (Axiom.VariableSlotMask[Word] & (uint64_t{1} << Bit))
                        Locals.SavedSlots.push_back(Word * 64u + Bit);
            EmitGeneratedCheckpointDeclarations(W, Locals);
            EmitGeneratedCheckpointPush(W, Locals);
            const uint32 Slots = CountGeneratedAxiomScopeSlots(Axiom);
            W.Out << "    {\n    HTNAtom " << Scope << "_saved_copy[" << std::max(1u, Slots) << "u];\n"
                  << "    HTNAtom " << Scope << "_argument_copy[" << std::max(1u, C.ArgumentCount) << "u];\n"
                  << "    " << inDomainSymbol << "_AXIOM_SCOPE " << Scope << "_scope_copy = " << Scope << ";\n"
                  << "    " << Scope << "_scope_copy.saved_values = " << Scope << "_saved_copy; " << Scope << "_scope_copy.argument_values = " << Scope << "_argument_copy;\n";
            for (uint32 I = 0; I < Slots; ++I)
                W.Out << "    HTNAtom_Copy(&" << Scope << "_saved_copy[" << I << "u], &" << Scope << ".saved_values[" << I << "u]);\n";
            for (uint32 I = 0; I < C.ArgumentCount; ++I)
                W.Out << "    HTNAtom_Copy(&" << Scope << "_argument_copy[" << I << "u], &" << Scope << ".argument_values[" << I << "u]);\n";
            const uint32 Resume = W.NewLabel();
            W.Profile << "    HTN_GENERATED_PROFILE_BEGIN(context, HTN_GENERATED_PROFILE_CONDITION_AXIOM_CONTROL);\n";
            W.Out << "    const int " << Scope << "_valid = " << GetGeneratedAxiomEndHelperName(inDomainSymbol, inCondition)
                  << "(context, 1, &" << Scope << "_scope_copy);\n";
            W.Profile << "    HTN_GENERATED_PROFILE_END(context, HTN_GENERATED_PROFILE_CONDITION_AXIOM_CONTROL);\n";
            W.Out << "    if (!" << Scope << "_valid) goto " << W.Label(Resume) << ";\n";
            Success(Resume, [&] {
                inCommit();
                EmitGeneratedCheckpointCommit(W, Locals);
                W.Out << "    HTNAtom_DestroyRange(" << Scope << ".saved_values, " << Slots << "u);\n"
                      << "    HTNAtom_DestroyRange(" << Scope << ".argument_values, " << C.ArgumentCount << "u);\n";
            });
            W.Out << W.Label(Resume) << ":;\n";
            EmitGeneratedCheckpointRollback(W, Checkpoint);
            EmitGeneratedCheckpointPush(W, Checkpoint);
            EmitGeneratedCheckpointRollback(W, Locals);
            W.Out << "    HTN_GENERATED_EXECUTION(context)->current_variable_frame_id = " << Scope << "_frame;\n";
            W.Debug << "    HTN_GENERATED_EVENT_DEBUG_BEGIN_AXIOM(context, &" << inDomainSymbol
                  << "_PLANNER_DEFINITION, " << C.ResolvedIndex << "u);\n";
            W.Out << "    goto " << W.Label(inRetry) << ";\n    }\n";
        }, inDomainSymbol, inEnumerateAll);
    W.Out << W.Label(BodyFailure) << ":;\n";
    W.Profile << "    HTN_GENERATED_PROFILE_BEGIN(context, HTN_GENERATED_PROFILE_CONDITION_AXIOM_CONTROL);\n";
    EmitGeneratedAxiomEndCall(W, B, C, inCondition, inDomainSymbol, "0", "    (void)", ";\n", Scope);
    W.Profile << "    HTN_GENERATED_PROFILE_END(context, HTN_GENERATED_PROFILE_CONDITION_AXIOM_CONTROL);\n";
    W.Out << "    goto " << W.Label(Failure) << ";\n";
}

void EmitSequenceContinuation(CodeWriter& W, const HTNCompilerIR& B, const ConditionRecord& inAnd,
                              uint32 inOffset, const BoundVariableSet& inBound, uint32 inFailure,
                              const GeneratedSuccess& inSuccess, const std::string& inDomainSymbol, bool inEnumerateAll)
{
    if (inOffset == inAnd.ChildCount)
    {
        inSuccess(inFailure, [] {});
        return;
    }
    const uint32 Child = B.ConditionChildRefs[inAnd.FirstChildRef + inOffset];
    EmitConditionContinuation(W, B, Child, inBound, inFailure,
        [&](uint32 inRetry, const GeneratedCommit& inCommit) {
            EmitSequenceContinuation(W, B, inAnd, inOffset + 1u,
                AnalyzeCondition(B, Child, inBound).BoundAfter, inRetry,
                [&](uint32 inSuffixRetry, const GeneratedCommit& inSuffixCommit) {
                    inSuccess(inSuffixRetry, [&] { inSuffixCommit(); inCommit(); });
                }, inDomainSymbol, inEnumerateAll);
        }, inDomainSymbol, inEnumerateAll);
}

void EmitConditionContinuation(CodeWriter& W, const HTNCompilerIR& B, const uint32 inCondition,
                               const BoundVariableSet& inBound, const uint32 inFailure,
                               const GeneratedSuccess& inSuccess, const std::string& inDomainSymbol, bool inEnumerateAll)
{
    if (inCondition == kNoIndex)
    {
        inSuccess(inFailure, [] {});
        return;
    }
    const ConditionRecord& C = B.Conditions[inCondition];
    W.DomainExpressionComment(C.DomainExpression);
    const auto Analysis = AnalyzeCondition(B, inCondition, inBound);
    const uint32 Failure = W.NewLabel();
    const auto Checkpoint = BuildGeneratedConditionCheckpointPlan(B, W.NewLabel(), inCondition, inBound);
    const bool Selection = C.Kind == HTN_CONDITION_BEST || C.Kind == HTN_CONDITION_ORDERED;
    const std::string Candidates = "selection_" + std::to_string(Failure);
    W.Out << "    {\n";
    if (Selection)
        W.Out << "    HTNAtom " << Candidates << "; HTNAtom_Init(&" << Candidates << "); HTNAtom_SetEmptyListWithAllocator(&" << Candidates << ", context->list_allocator);\n";
    EmitGeneratedCheckpointDeclarations(W, Checkpoint);
    EmitGeneratedCheckpointPush(W, Checkpoint);
    const bool Composite = C.Kind == HTN_CONDITION_AND || C.Kind == HTN_CONDITION_OR ||
        C.Kind == HTN_CONDITION_ALT || C.Kind == HTN_CONDITION_NOT || C.Kind == HTN_CONDITION_AXIOM ||
        C.Kind == HTN_CONDITION_BEST || C.Kind == HTN_CONDITION_ORDERED;
    const auto Event = [&](bool inBegin, bool inResult) {
        if (!Composite) return;
        W.Debug << "    HTN_GENERATED_EVENT_DEBUG_" << (inBegin ? "BEGIN" : "END")
              << "_CONDITION(context, &" << inDomainSymbol << "_PLANNER_DEFINITION, " << inCondition
              << "u, " << (inBegin ? "" : (inResult ? "1, " : "0, ")) << "0);\n";
    };
    Event(true, false);
    if (C.AssignmentGuardValue != kNoIndex)
        EmitUnboundVariableGuard(W, B.Values[C.AssignmentGuardValue], Failure);
    const GeneratedSuccess Success = [&](uint32 inRetry, const GeneratedCommit& inCommit) {
        const uint32 Resume = Composite ? W.NewLabel() : inRetry;
        Event(false, true);
        inSuccess(Resume, [&] { inCommit(); EmitGeneratedCheckpointCommit(W, Checkpoint); });
        if (Composite)
        {
            W.Out << W.Label(Resume) << ":;\n";
            Event(true, false);
            W.Out << "    goto " << W.Label(inRetry) << ";\n";
        }
    };

    if (Selection)
        EmitSelectionContinuation(W, B, C, inBound, Failure, Checkpoint, Candidates, Success, inDomainSymbol, inEnumerateAll);
    else if (C.Kind == HTN_CONDITION_AND)
        EmitSequenceContinuation(W, B, C, 0u, inBound, Failure, Success, inDomainSymbol, inEnumerateAll);
    else if (C.Kind == HTN_CONDITION_OR || C.Kind == HTN_CONDITION_ALT)
    {
        const bool RuntimeAlt = !inEnumerateAll && C.Kind == HTN_CONDITION_ALT &&
            B.RuntimeBacktrackingSupport == HTNGeneratedRuntimeBacktrackingSupport::Enabled;
        if (RuntimeAlt)
            W.Out << "    int alt_matched_" << Failure << " = 0;\n";
        for (uint32 I = 0; I < C.ChildCount; ++I)
        {
            const uint32 Next = W.NewLabel();
            EmitConditionContinuation(W, B, B.ConditionChildRefs[C.FirstChildRef + I], inBound, Next,
                [&](uint32 inRetry, const GeneratedCommit& inCommit) {
                    if (C.Kind == HTN_CONDITION_OR)
                    {
                        // OR commits to the first success; ALT retains child choices.
                        inCommit();
                        Success(Failure, [] {});
                    }
                    else
                    {
                        if (RuntimeAlt) W.Out << "    alt_matched_" << Failure << " = 1;\n";
                        Success(inRetry, inCommit);
                    }
                }, inDomainSymbol, inEnumerateAll);
            W.Out << W.Label(Next) << ":;\n";
            if (RuntimeAlt)
                W.Out << "    if (alt_matched_" << Failure
                      << " && (context->backtracking_mode & HTN_BACKTRACKING_FACTS_AND_AXIOMS) == 0) goto "
                      << W.Label(Failure) << ";\n";
        }
        W.Out << "    goto " << W.Label(Failure) << ";\n";
    }
    else if (C.Kind == HTN_CONDITION_NOT)
    {
        const uint32 Absent = W.NewLabel();
        if (C.ChildCount)
            EmitConditionContinuation(W, B, B.ConditionChildRefs[C.FirstChildRef], inBound, Absent,
                [&](uint32, const GeneratedCommit& inCommit) {
                    inCommit();
                    W.Out << "    goto " << W.Label(Failure) << ";\n";
                }, inDomainSymbol, inEnumerateAll);
        else W.Out << "    goto " << W.Label(Absent) << ";\n";
        W.Out << W.Label(Absent) << ":;\n";
        Success(Failure, [] {});
    }
    else if (C.Kind == HTN_CONDITION_AXIOM)
        EmitAxiomContinuation(W, B, C, inCondition, Failure, Checkpoint, Success, inDomainSymbol, inEnumerateAll);
    else if (C.Kind == HTN_CONDITION_FACT && Analysis.MayProduceMultipleSolutions)
    {
        const uint32 Retry = W.NewLabel();
        const uint32 Next = W.NewLabel();
        // A local per invocation, outside the retry label: nested queries and
        // repeated axiom invocations never share their enumeration position.
        W.Out << "    uint64_t fact_choice_cursor_" << Retry << " = 0u;\n" << W.Label(Next) << ":;\n";
        W.Debug << "    HTN_GENERATED_EVENT_DEBUG_BEGIN_CONDITION(context, &" << inDomainSymbol
              << "_PLANNER_DEFINITION, " << inCondition << "u, 1);\n";
        W.Out << "    if (!" << GetGeneratedFactChoiceHelperName(inDomainSymbol, inCondition)
              << "(context, &fact_choice_cursor_" << Retry << ")) {\n";
        W.Debug << "    HTN_GENERATED_EVENT_DEBUG_END_CONDITION(context, &" << inDomainSymbol
              << "_PLANNER_DEFINITION, " << inCondition << "u, 0, 1);\n";
        W.Out << "    goto " << W.Label(Failure) << ";\n    }\n";
        W.Debug << "    HTN_GENERATED_EVENT_DEBUG_END_CONDITION(context, &" << inDomainSymbol
              << "_PLANNER_DEFINITION, " << inCondition << "u, 1, 1);\n";
        Success(Retry, [] {});
        W.Out << W.Label(Retry) << ":;\n";
        if (!inEnumerateAll && B.RuntimeBacktrackingSupport == HTNGeneratedRuntimeBacktrackingSupport::Enabled)
            W.Out << "    if ((context->backtracking_mode & HTN_BACKTRACKING_FACTS_AND_AXIOMS) == 0) goto " << W.Label(Failure) << ";\n";
        EmitGeneratedCheckpointRollback(W, Checkpoint);
        EmitGeneratedCheckpointPush(W, Checkpoint);
        W.Out << "    goto " << W.Label(Next) << ";\n";
    }
    else
    {
        const uint32 Matched = W.NewLabel();
        EmitGeneratedConditionLeaf(W, B, inCondition, inBound, Matched, Failure, inDomainSymbol);
        W.Out << W.Label(Matched) << ":;\n";
        Success(Failure, [] {});
    }
    W.Out << W.Label(Failure) << ":;\n";
    if (Selection) W.Out << "    HTNAtom_Destroy(&" << Candidates << ");\n";
    EmitGeneratedCheckpointRollback(W, Checkpoint);
    Event(false, false);
    W.Out << "    goto " << W.Label(inFailure) << ";\n    }\n";
}

void EmitLoweredCondition(CodeWriter& W, const HTNCompilerIR& B, uint32 inCondition,
                          const BoundVariableSet& inBound, uint32 inSuccess, uint32 inFailure,
                          const std::string& inDomainSymbol)
{
    EmitConditionContinuation(W, B, inCondition, inBound, inFailure,
        [&](uint32, const GeneratedCommit& inCommit) {
            inCommit();
            W.Out << "    goto " << W.Label(inSuccess) << ";\n";
        }, inDomainSymbol);
}

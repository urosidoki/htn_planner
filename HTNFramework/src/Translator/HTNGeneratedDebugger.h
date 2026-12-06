// Copyright (c) 2026 Jose Antonio Escribano joseantonioescribanoayllon@gmail.com

#pragma once

#ifdef HTN_DEBUG_DECOMPOSITION

#include "Core/HTNAtom.h"
#include "Core/HTNAtomListAllocator.h"
#include "Core/HTNDomainSyntax.h"
#include "Core/HTNBuiltinSyntax.h"
#include "Translator/HTNGeneratedDebug.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <iterator>
#include <string>
#include <utility>
#include <vector>
#ifdef HTN_GENERATED_EXECUTION_PROFILING
#include <chrono>
#endif

// Standalone event-based debugger for generated HTN execution.
// Deliberately depends only on generated metadata and generated event snapshots.
class HTNGeneratedDebugger
{
public:
#ifdef HTN_GENERATED_EXECUTION_PROFILING
    // Opt-in diagnostics, measured in a separate pass from benchmark wall time.
    struct PerformanceCounters
    {
        std::uint64_t EventNanoseconds = 0u, CaptureNanoseconds = 0u, SearchNanoseconds = 0u;
        std::uint64_t NodesCreated = 0u, ChildrenExamined = 0u, Captures = 0u;
        std::uint64_t SlotsExamined = 0u, AtomsCopied = 0u, ListsCopied = 0u;
    };
    void SetPerformanceCountersEnabled(bool inEnabled) { mMeasurePerformance = inEnabled; }
    const PerformanceCounters& GetPerformanceCounters() const { return mPerformance; }

    class PerformanceScope
    {
    public:
        explicit PerformanceScope(std::uint64_t* inNanoseconds) : mNanoseconds(inNanoseconds)
        {
            if (mNanoseconds) mStart = std::chrono::steady_clock::now();
        }
        explicit PerformanceScope(HTNGeneratedDebugger* inDebugger)
            : PerformanceScope(inDebugger && inDebugger->mEnabled && inDebugger->mMeasurePerformance
                ? &inDebugger->mPerformance.EventNanoseconds : nullptr) {}
        ~PerformanceScope()
        {
            if (mNanoseconds) *mNanoseconds += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - mStart).count());
        }
    private:
        std::uint64_t* mNanoseconds;
        std::chrono::steady_clock::time_point mStart;
    };
#endif
    enum class NodeKind : std::uint8_t
    {
        Plan,
        Method,
        Branch,
        Fact,
        Axiom,
        And,
        Or,
        Alt,
        Not,
        Call,
        CallBind,
        BuiltinComparison,
        BuiltinListSplit,
        Task,
        UnknownCondition,
        Best,
        Ordered,
        Near
    };

    struct SourceLocation
    {
        std::string DomainPath;
        std::uint32_t Line = 0u;
        std::uint32_t Column = 0u;
        std::uint32_t EndLine = 0u;
        std::uint32_t EndColumn = 0u;
    };

    struct Node
    {
        std::uint32_t EventNodeId = 0u;
        std::uint32_t MetadataIndex = HTN_GENERATED_NO_INDEX;
        std::uint32_t ParentEventNodeId = HTN_GENERATED_NO_INDEX;
        NodeKind Kind = NodeKind::UnknownCondition;
        SourceLocation Source;
        std::string DisplayName;
        enum class TitleTokenKind : std::uint8_t
        {
            Normal,
            Result,
            Variable,
            Constant,
            StringLiteral,
            CallExpression
        };

        struct TitleToken
        {
            TitleTokenKind Kind = TitleTokenKind::Normal;
            std::string Text;
            bool SpaceBefore = true;
        };

        struct VariableValue
        {
            std::uint32_t Slot = HTN_GENERATED_NO_INDEX;
            std::string Name;
            HTNAtomOwner Value;
        };

        struct ConstantValue
        {
            std::string Name;
            std::string Value;
        };

        bool Started = false;
        bool Completed = false;
        bool Succeeded = false;
        std::vector<TitleToken> TitleTokens;
        std::vector<ConstantValue> Constants;
        std::vector<VariableValue> VariablesBefore;
        std::vector<VariableValue> VariablesAfter;
        struct SelectionCandidate
        {
            HTNAtomOwner Key;
            std::vector<VariableValue> Variables;
        };
        std::vector<SelectionCandidate> SelectionCandidates;
        bool SelectionAscending = false;
        std::vector<HTNAtomOwner> NearOperands;
        std::vector<std::uint64_t> ScopeVariableMask;
        std::vector<std::uint32_t> Children;
    };

    void SetEnabled(const bool inEnabled)
    {
        mEnabled = inEnabled;
        if (!mEnabled)
            Reset();
    }

    bool IsEnabled() const { return mEnabled; }

    void Reset(const char* inDomainPath = nullptr)
    {
        mDomainPath = inDomainPath ? inDomainPath : std::string();
        mNodes.clear();
        mPendingConditionChildren.clear();
        mConditionPresentations.clear();
        mOpenNodes.clear();
        mConditionVisibility.clear();
        mPendingTasks.clear();
#ifdef HTN_GENERATED_EXECUTION_PROFILING
        mPerformance = {};
#endif
        ++mRevision;
    }

    const std::string& GetDomainPath() const { return mDomainPath; }
    std::uint64_t GetRevision() const { return mRevision; }
    const std::vector<Node>& GetNodes() const { return mNodes; }

    struct SelectionAttempt
    {
        std::uint32_t EventNodeId;
        bool Continued = false;
        std::vector<std::uint32_t> ContinuationChildren;
    };

    // Project each yielded selection and its suffix up to the next retry.
    // Preserve the event model; both compact UI and tests use this projection.
    std::vector<SelectionAttempt> GetSelectionAttempts(const Node& inCollection) const
    {
        std::vector<SelectionAttempt> Result;
        const Node* Parent = FindNode(inCollection.ParentEventNodeId);
        if (!Parent) return Result;
        SelectionAttempt* Attempt = nullptr;
        bool Collecting = false;
        bool Exhausted = false;
        for (const auto Id : Parent->Children)
        {
            const Node* Child = FindNode(Id);
            if (!Child || !Child->Started) continue;
            if (Child->MetadataIndex == inCollection.MetadataIndex && Child->Kind == inCollection.Kind)
            {
                if (Id == inCollection.EventNodeId) Collecting = true;
                else if (Collecting && !Child->SelectionCandidates.empty()) break;
                Attempt = nullptr;
                if (!Collecting) continue;
                Exhausted = Child->Completed && !Child->Succeeded;
                if (Child->Completed && Child->Succeeded)
                {
                    Result.push_back({Id, false, {}});
                    Attempt = &Result.back();
                }
            }
            else if (Attempt) Attempt->ContinuationChildren.push_back(Id);
        }
        if (!Result.empty() && !Exhausted) Result.back().Continued = Parent->Completed && Parent->Succeeded;
        return Result;
    }

    const Node* FindNode(const std::uint32_t inEventNodeId) const
    {
        return inEventNodeId < mNodes.size() ? &mNodes[inEventNodeId] : nullptr;
    }

    void BeginPlan(const HTNGeneratedPlannerDefinition* inDomain, const std::uint32_t inMethodIndex, const HTNAtom* inValues = nullptr, const std::uint64_t* inBoundMask = nullptr, const std::uint32_t inSlotCount = 0u, const bool inIndependentLists = false)
    {
        mIndependentLists = inIndependentLists;
        if (!mEnabled || !inDomain || !inDomain->debug_metadata || inMethodIndex >= inDomain->debug_metadata->method_count) return;
        // Cache only within a decomposition: a reloaded module can reuse an
        // address, and retained snapshots must own their presentation strings.
        mConditionPresentations.clear();
        mConditionPresentations.resize(inDomain->debug_metadata->condition_count);
        const HTNGeneratedDebugMethod& DebugMethod = inDomain->debug_metadata->methods[inMethodIndex];
        BeginNode(NodeKind::Plan, inMethodIndex, DebugMethod.source_line, ResolveString(inDomain, DebugMethod.id, "plan"));
        mNodes.back().DisplayName = "(" + mNodes.back().DisplayName + ")";
        ApplySourceLocation(mNodes.back(), inDomain, inDomain->debug_metadata->method_sources, inMethodIndex, inDomain->debug_metadata->method_count);
        SetCurrentNodeScopeMask(DebugMethod.variable_slot_mask);
        CaptureCurrentVariables(inDomain, inValues, inBoundMask, inSlotCount, true);
    }

    void EndPlan(const HTNGeneratedPlannerDefinition* inDomain, const HTNAtom* inValues, const std::uint64_t* inBoundMask, const std::uint32_t inSlotCount, const bool inResult) { EndNode(inDomain, inValues, inBoundMask, inSlotCount, inResult); }

    void BeginMethod(const HTNGeneratedPlannerDefinition* inDomain, const std::uint32_t inMethodIndex, const HTNAtom* inValues = nullptr, const std::uint64_t* inBoundMask = nullptr, const std::uint32_t inSlotCount = 0u)
    {
        if (!mEnabled || !inDomain || !inDomain->debug_metadata || inMethodIndex >= inDomain->debug_metadata->method_count) return;
        const HTNGeneratedDebugMethod& DebugMethod = inDomain->debug_metadata->methods[inMethodIndex];
        BeginNode(NodeKind::Method, inMethodIndex, DebugMethod.source_line, ResolveString(inDomain, DebugMethod.id, "method"));
        BuildDeclarationTitle(inDomain, "method", DebugMethod.first_parameter, DebugMethod.parameter_count, mNodes.back());
        ApplySourceLocation(mNodes.back(), inDomain, inDomain->debug_metadata->method_sources, inMethodIndex, inDomain->debug_metadata->method_count);
        SetCurrentNodeScopeMask(DebugMethod.variable_slot_mask);
        CaptureCurrentVariables(inDomain, inValues, inBoundMask, inSlotCount, true);
    }

    void EndMethod(const HTNGeneratedPlannerDefinition* inDomain, const HTNAtom* inValues, const std::uint64_t* inBoundMask, const std::uint32_t inSlotCount, const bool inResult) { EndNode(inDomain, inValues, inBoundMask, inSlotCount, inResult); }

    void BeginBranch(const HTNGeneratedPlannerDefinition* inDomain, const std::uint32_t inBranchIndex, const HTNAtom* inValues = nullptr, const std::uint64_t* inBoundMask = nullptr, const std::uint32_t inSlotCount = 0u)
    {
        if (!mEnabled || !inDomain || !inDomain->debug_metadata || !inDomain->debug_metadata->branches || inBranchIndex >= inDomain->debug_metadata->branch_count) return;
        const HTNGeneratedDebugBranch& Branch = inDomain->debug_metadata->branches[inBranchIndex];
        BeginNode(NodeKind::Branch, inBranchIndex, Branch.source_line, ResolveString(inDomain, Branch.id, "branch"));
        mNodes.back().DisplayName = "(" + mNodes.back().DisplayName + " ...)";
        ApplySourceLocation(mNodes.back(), inDomain, inDomain->debug_metadata->branch_sources, inBranchIndex, inDomain->debug_metadata->branch_count);
        BuildBranchScopeMask(inDomain, Branch, mNodes.back().ScopeVariableMask);
        AddParentMethodParametersToScope(inDomain, mNodes.back());
        CaptureCurrentVariables(inDomain, inValues, inBoundMask, inSlotCount, true);
    }

    void EndBranch(const HTNGeneratedPlannerDefinition* inDomain, const HTNAtom* inValues, const std::uint64_t* inBoundMask, const std::uint32_t inSlotCount, const bool inResult) { EndNode(inDomain, inValues, inBoundMask, inSlotCount, inResult); }

    void CapturePendingTask(const std::uint32_t inTaskIndex)
    {
        if (!mEnabled) return;
        PendingTask Pending;
        Pending.MetadataIndex = inTaskIndex;
        Pending.ParentEventNodeId = mOpenNodes.empty() ? HTN_GENERATED_NO_INDEX : mOpenNodes.back();
        mPendingTasks.push_back(Pending);
    }

    void BeginTask(const HTNGeneratedPlannerDefinition* inDomain, const std::uint32_t inTaskIndex, const HTNAtom* inValues = nullptr, const std::uint64_t* inBoundMask = nullptr, const std::uint32_t inSlotCount = 0u)
    {
        if (!mEnabled || !inDomain || !inDomain->debug_metadata || !inDomain->debug_metadata->tasks || inTaskIndex >= inDomain->debug_metadata->task_count) return;
        const HTNGeneratedDebugTask& Task = inDomain->debug_metadata->tasks[inTaskIndex];
        std::uint32_t ParentOverride = HTN_GENERATED_NO_INDEX;
        for (auto It = mPendingTasks.rbegin(); It != mPendingTasks.rend(); ++It)
        {
            if (It->MetadataIndex == inTaskIndex)
            {
                ParentOverride = It->ParentEventNodeId;
                mPendingTasks.erase(std::next(It).base());
                break;
            }
        }
        BeginNode(NodeKind::Task, inTaskIndex, Task.source_line, ResolveString(inDomain, Task.id, Task.kind == HTN_TASK_PRIMITIVE ? "primitive" : "compound"), ParentOverride);
        ApplySourceLocation(mNodes.back(), inDomain, inDomain->debug_metadata->task_sources, inTaskIndex, inDomain->debug_metadata->task_count);
        BuildTaskTitleTokens(inDomain, Task, mNodes.back());
        CaptureCurrentVariables(inDomain, inValues, inBoundMask, inSlotCount, true);
    }

    void EndTask(const HTNGeneratedPlannerDefinition* inDomain, const HTNAtom* inValues, const std::uint64_t* inBoundMask, const std::uint32_t inSlotCount, const bool inResult) { EndNode(inDomain, inValues, inBoundMask, inSlotCount, inResult); }

    void BeginAxiom(const HTNGeneratedPlannerDefinition* inDomain, const std::uint32_t inAxiomIndex, const HTNAtom* inValues = nullptr, const std::uint64_t* inBoundMask = nullptr, const std::uint32_t inSlotCount = 0u)
    {
        if (!mEnabled || !inDomain || !inDomain->debug_metadata || !inDomain->debug_metadata->axioms || inAxiomIndex >= inDomain->debug_metadata->axiom_count) return;
        const HTNGeneratedDebugAxiom& DebugAxiom = inDomain->debug_metadata->axioms[inAxiomIndex];
        BeginNode(NodeKind::Axiom, inAxiomIndex, DebugAxiom.source_line, ResolveString(inDomain, DebugAxiom.id, "axiom"));
        BuildDeclarationTitle(inDomain, "axiom", DebugAxiom.first_parameter, DebugAxiom.parameter_count, mNodes.back());
        ApplySourceLocation(mNodes.back(), inDomain, inDomain->debug_metadata->axiom_sources, inAxiomIndex, inDomain->debug_metadata->axiom_count);
        SetCurrentNodeScopeMask(DebugAxiom.variable_slot_mask);
        CaptureCurrentVariables(inDomain, inValues, inBoundMask, inSlotCount, true);
    }

    void EndAxiom(const HTNGeneratedPlannerDefinition* inDomain, const HTNAtom* inValues, const std::uint64_t* inBoundMask, const std::uint32_t inSlotCount, const bool inResult) { EndNode(inDomain, inValues, inBoundMask, inSlotCount, inResult); }

    void BeginCondition(const HTNGeneratedPlannerDefinition* inDomain, const std::uint32_t inConditionIndex, const HTNAtom* inValues = nullptr, const std::uint64_t* inBoundMask = nullptr, const std::uint32_t inSlotCount = 0u)
    {
        if (!mEnabled) return;
        const bool Visible = inDomain && inDomain->debug_metadata && inDomain->debug_metadata->conditions &&
            inConditionIndex < inDomain->debug_metadata->condition_count &&
            !inDomain->debug_metadata->conditions[inConditionIndex].is_internal;
        mConditionVisibility.push_back(Visible);
        if (!Visible) return;

        // Composite conditions pre-create their complete metadata subtree so the
        // debugger can always show every precondition, including terms skipped by
        // short-circuiting. When execution reaches one of those terms, reuse the
        // pending metadata node instead of creating a duplicate runtime node.
        const std::uint32_t Parent = mOpenNodes.empty() ? HTN_GENERATED_NO_INDEX : mOpenNodes.back();
        const std::uint32_t Existing = FindPendingConditionChild(Parent, inConditionIndex);
        if (Existing != HTN_GENERATED_NO_INDEX)
        {
            mNodes[Existing].Started = true;
            mOpenNodes.push_back(Existing);
        }
        else
        {
            const HTNGeneratedDebugCondition& Condition = inDomain->debug_metadata->conditions[inConditionIndex];
            const char* DisplayName = Condition.kind == HTN_CONDITION_BUILTIN_COMPARISON
                ? BuiltinComparisonName(Condition.id)
                : ResolveString(inDomain, Condition.id, ConditionName(Condition.kind));
            BeginNode(ConditionKind(Condition.kind), inConditionIndex, Condition.source_line, DisplayName);
            Node& RuntimeNode = mNodes.back();
            RuntimeNode.Started = true;
            ApplyConditionPresentation(inDomain, inConditionIndex, RuntimeNode);
            if (Condition.kind == HTN_CONDITION_NOT)
            {
                if (RuntimeNode.ScopeVariableMask.empty())
                    RuntimeNode.ScopeVariableMask.assign(HTN_GENERATED_VARIABLE_SLOT_MASK_WORDS, 0u);
                CollectConditionScopeSlots(inDomain, inConditionIndex, RuntimeNode.ScopeVariableMask);
            }
            CreateConditionMetadataChildren(inDomain, RuntimeNode.EventNodeId, Condition);
        }

        CaptureCurrentVariables(inDomain, inValues, inBoundMask, inSlotCount, true);
    }

    void CaptureNearOperands(const HTNAtom* inOperands)
    {
        if (!mEnabled || mOpenNodes.empty() || !inOperands) return;
        Node& Current = mNodes[mOpenNodes.back()];
        if (Current.Kind != NodeKind::Near) return;
        for (unsigned I = 0u; I < 3u; ++I)
        {
            HTNAtomOwner Value;
            HTNAtom_AssignCopyWithAllocator(Value.Get(), &inOperands[I], &HTNNewDeleteAtomListAllocator::Get());
            Current.NearOperands.emplace_back(std::move(Value));
        }
    }

    void CaptureSelectionCandidate(const HTNGeneratedPlannerDefinition* inDomain, const HTNAtom* inValues,
        const std::uint64_t* inBoundMask, const std::uint32_t inSlotCount, const HTNAtom* inKey, bool inAscending)
    {
        if (!mEnabled || mOpenNodes.empty() || !inKey) return;
        CaptureCurrentVariables(inDomain, inValues, inBoundMask, inSlotCount, false);
        Node& Current = mNodes[mOpenNodes.back()];
        if (Current.Kind != NodeKind::Best && Current.Kind != NodeKind::Ordered) return;
        Current.SelectionAscending = inAscending;
        Current.SelectionCandidates.push_back({HTNAtomOwner(*inKey), Current.VariablesAfter});
    }

    void EndCondition(const HTNGeneratedPlannerDefinition* inDomain, const HTNAtom* inValues, const std::uint64_t* inBoundMask, const std::uint32_t inSlotCount, const bool inResult)
    {
        if (!mEnabled || mConditionVisibility.empty()) return;
        const bool Visible = mConditionVisibility.back();
        mConditionVisibility.pop_back();
        if (Visible) EndNode(inDomain, inValues, inBoundMask, inSlotCount, inResult);
    }

private:
    static void BuildDeclarationTitle(const HTNGeneratedPlannerDefinition* inDomain, const char* inDeclaration,
                                      const std::uint32_t inFirstParameter, const std::uint32_t inParameterCount,
                                      Node& ioNode)
    {
        std::string Title = "(" + std::string(1u, HTNDeclarationPrefix) + inDeclaration + " (" + ioNode.DisplayName;
        const auto& Metadata = *inDomain->debug_metadata;
        for (std::uint32_t I = 0; Metadata.values && I < inParameterCount && inFirstParameter + I < Metadata.value_count; ++I)
            Title += " " + std::string(ResolveString(inDomain, Metadata.values[inFirstParameter + I].text, "?"));
        ioNode.DisplayName = Title + ") ...)";
    }

    static void ApplySourceLocation(Node& ioNode, const HTNGeneratedPlannerDefinition* inDomain,
                                    const HTNGeneratedDebugSourceRange* inRanges,
                                    const std::uint32_t inIndex, const std::uint32_t inCount)
    {
        if (!inDomain || !inDomain->debug_metadata || !inRanges || inIndex >= inCount) return;
        const HTNGeneratedDebugMetadata& Metadata = *inDomain->debug_metadata;
        const HTNGeneratedDebugSourceRange& Range = inRanges[inIndex];
        if (Metadata.source_files && Range.source_file_index < Metadata.source_file_count && Metadata.source_files[Range.source_file_index])
            ioNode.Source.DomainPath = Metadata.source_files[Range.source_file_index];
        ioNode.Source.Line = Range.begin_line;
        ioNode.Source.Column = Range.begin_column;
        ioNode.Source.EndLine = Range.end_line;
        ioNode.Source.EndColumn = Range.end_column;
    }

    static const char* ResolveString(const HTNGeneratedPlannerDefinition* inDomain, const std::uint32_t inStringId, const char* inFallback)
    {
        if (inDomain && inDomain->debug_metadata && inDomain->debug_metadata->strings &&
            inStringId < inDomain->debug_metadata->string_count && inDomain->debug_metadata->strings[inStringId])
            return inDomain->debug_metadata->strings[inStringId];
        return inFallback;
    }

    static NodeKind ConditionKind(const std::uint32_t inKind)
    {
        switch (inKind)
        {
        case HTN_CONDITION_BEST: return NodeKind::Best;
        case HTN_CONDITION_ORDERED: return NodeKind::Ordered;
        case HTN_CONDITION_NEAR: return NodeKind::Near;
        case HTN_CONDITION_FACT: return NodeKind::Fact;
        case HTN_CONDITION_AXIOM: return NodeKind::Axiom;
        case HTN_CONDITION_AND: return NodeKind::And;
        case HTN_CONDITION_OR: return NodeKind::Or;
        case HTN_CONDITION_ALT: return NodeKind::Alt;
        case HTN_CONDITION_NOT: return NodeKind::Not;
        case HTN_CONDITION_CALL: return NodeKind::Call;
        case HTN_CONDITION_ASSIGNMENT:
        case HTN_CONDITION_CALL_BIND: return NodeKind::CallBind;
        case HTN_CONDITION_BUILTIN_COMPARISON: return NodeKind::BuiltinComparison;
        case HTN_CONDITION_BUILTIN_LIST_SPLIT: return NodeKind::BuiltinListSplit;
        default: return NodeKind::UnknownCondition;
        }
    }


    static const char* BuiltinComparisonName(const std::uint32_t inOperator)
    {
        switch (inOperator)
        {
        case HTN_BUILTIN_COMPARE_EQUAL: return "==";
        case HTN_BUILTIN_COMPARE_NOT_EQUAL: return "!=";
        case HTN_BUILTIN_COMPARE_LESS: return "<";
        case HTN_BUILTIN_COMPARE_LESS_EQUAL: return "<=";
        case HTN_BUILTIN_COMPARE_GREATER: return ">";
        case HTN_BUILTIN_COMPARE_GREATER_EQUAL: return ">=";
        default: return "comparison";
        }
    }


    static const char* BuiltinListSplitName(const std::uint32_t inOperation)
    {
        return HTNBuiltinConditionName(inOperation).c_str();
    }

    static const char* ConditionName(const std::uint32_t inKind)
    {
        switch (inKind)
        {
        case HTN_CONDITION_BEST: return HTNBuiltinConditionName(HTNBuiltinBest).c_str();
        case HTN_CONDITION_ORDERED: return HTNBuiltinConditionName(HTNBuiltinOrdered).c_str();
        case HTN_CONDITION_NEAR: return HTNBuiltinConditionName(HTNBuiltinNear).c_str();
        case HTN_CONDITION_AND: return "and";
        case HTN_CONDITION_OR: return "or";
        case HTN_CONDITION_ALT: return "alt";
        case HTN_CONDITION_NOT: return "not";
        case HTN_CONDITION_CALL: return "call";
        case HTN_CONDITION_ASSIGNMENT: return "=";
        case HTN_CONDITION_CALL_BIND: return "call-bind";
        case HTN_CONDITION_BUILTIN_COMPARISON: return "comparison";
        case HTN_CONDITION_BUILTIN_LIST_SPLIT: return BuiltinListSplitName(HTN_BUILTIN_LIST_SPLIT);
        case HTN_CONDITION_AXIOM: return "axiom";
        case HTN_CONDITION_FACT: return "fact";
        default: return "condition";
        }
    }

    static void AddTitleToken(Node& ioNode, const Node::TitleTokenKind inKind, const std::string& inText)
    {
        if (inText.empty())
            return;
        Node::TitleToken Token;
        Token.Kind = inKind;
        Token.Text = inText;
        ioNode.TitleTokens.emplace_back(std::move(Token));
    }

    static void AddConstantValue(Node& ioNode, const std::string& inName, const std::string& inValue)
    {
        const auto Existing = std::find_if(
            ioNode.Constants.begin(),
            ioNode.Constants.end(),
            [&inName](const Node::ConstantValue& inConstant)
            {
                return inConstant.Name == inName;
            });
        if (Existing != ioNode.Constants.end())
            return;

        Node::ConstantValue Constant;
        Constant.Name = inName;
        Constant.Value = inValue;
        ioNode.Constants.emplace_back(std::move(Constant));
    }

    static void AddValueTitleToken(const HTNGeneratedPlannerDefinition* inDomain, const std::uint32_t inValueIndex, Node& ioNode)
    {
        if (!inDomain || !inDomain->debug_metadata || !inDomain->debug_metadata->values || inValueIndex >= inDomain->debug_metadata->value_count)
        {
            AddTitleToken(ioNode, Node::TitleTokenKind::Normal, "<invalid>");
            return;
        }

        const HTNGeneratedDebugValue& Value = inDomain->debug_metadata->values[inValueIndex];
        // Debug metadata stores the original domain expression rather than the
        // resolved runtime value. This preserves names such as @split_list_input
        // and also keeps source punctuation such as '?' and string quotes intact.
        const std::string Text = ResolveString(inDomain, Value.text, "?");
        if ((Value.flags & HTN_GENERATED_DEBUG_VALUE_FLAG_VARIABLE) != 0u)
        {
            AddTitleToken(ioNode, Node::TitleTokenKind::Variable, Text);
            return;
        }

        if (!Text.empty() && Text.front() == '@')
        {
            AddTitleToken(ioNode, Node::TitleTokenKind::Constant, Text);
            AddConstantValue(ioNode, Text, ResolveString(inDomain, Value.resolved_text, "<unresolved>"));
            return;
        }

        if ((Value.flags & HTN_GENERATED_DEBUG_VALUE_FLAG_STRING_LITERAL) != 0u)
        {
            AddTitleToken(ioNode, Node::TitleTokenKind::StringLiteral, Text);
            return;
        }

        if ((Value.flags & HTN_GENERATED_DEBUG_VALUE_FLAG_CALL_EXPRESSION) != 0u)
        {
            AddTitleToken(ioNode, Node::TitleTokenKind::CallExpression, Text);
            return;
        }

        AddTitleToken(ioNode, Node::TitleTokenKind::Normal, Text);
    }

    static void BuildTaskTitleTokens(const HTNGeneratedPlannerDefinition* inDomain,
                                     const HTNGeneratedDebugTask& inTask,
                                     Node& ioNode)
    {
        ioNode.TitleTokens.clear();

        std::string Head;
        if ((inTask.kind == HTN_TASK_PRIMITIVE || inTask.kind == HTN_TASK_DEFERRED) &&
            inTask.plan_step_head_string_id != HTN_GENERATED_NO_INDEX)
        {
            const char Prefix = inTask.kind == HTN_TASK_PRIMITIVE
                ? HTNPrimitiveTaskPrefix : HTNDeferredCallPrefix;
            const std::string Fallback = std::string(1u, Prefix) +
                (inTask.kind == HTN_TASK_PRIMITIVE ? "primitive" : "deferred");
            Head = ResolveString(inDomain, inTask.plan_step_head_string_id,
                                 Fallback.c_str());
        }
        else
        {
            const std::string Fallback = inTask.kind == HTN_TASK_PRIMITIVE
                ? std::string(1u, HTNPrimitiveTaskPrefix) + "primitive"
                : "compound";
            Head = ResolveString(inDomain, inTask.id, Fallback.c_str());
            if (inTask.kind == HTN_TASK_PRIMITIVE &&
                (Head.empty() || Head.front() != HTNPrimitiveTaskPrefix))
                Head.insert(Head.begin(), HTNPrimitiveTaskPrefix);
        }

        if (inTask.kind == HTN_TASK_DEFERRED)
        {
            if (!Head.empty() && Head.front() == HTNDeferredCallPrefix) Head.erase(0u, 1u);
            Head = HTNMakeBuiltinName(HTNBuiltinDeferred) + " " + Head;
        }

        AddTitleToken(ioNode, Node::TitleTokenKind::Normal, "(" + Head);
        for (std::uint32_t I = 0u; I < inTask.argument_count; ++I)
            AddValueTitleToken(inDomain, inTask.first_argument + I, ioNode);
        AddTitleToken(ioNode, Node::TitleTokenKind::Normal, ")");
        ioNode.TitleTokens.back().SpaceBefore = false;

        ioNode.DisplayName.clear();
        for (const Node::TitleToken& Token : ioNode.TitleTokens)
        {
            if (!ioNode.DisplayName.empty() && Token.SpaceBefore)
                ioNode.DisplayName += ' ';
            ioNode.DisplayName += Token.Text;
        }
    }

    static void BuildConditionTitleTokens(const HTNGeneratedPlannerDefinition* inDomain,
                                          const HTNGeneratedDebugCondition& inCondition,
                                          Node& ioNode)
    {
        ioNode.TitleTokens.clear();
        ioNode.DisplayName = inCondition.expression ? inCondition.expression : "<condition>";
        const std::string& Expression = ioNode.DisplayName;
        bool Head = false;
        bool CallName = false;
        // Split compiler-formatted source for coloring only. Execution and variable
        // resolution continue to use the IR metadata, never this display text.
        for (size_t I = 0; I < Expression.size();)
        {
            if (Expression[I] == ' ') { ++I; continue; }
            const size_t Begin = I;
            const char First = Expression[I++];
            if (First == '"')
            {
                while (I < Expression.size())
                {
                    const char C = Expression[I++];
                    if (C == '\\' && I < Expression.size()) ++I;
                    else if (C == '"') break;
                }
            }
            else if (First != '(' && First != ')')
            {
                while (I < Expression.size() && Expression[I] != ' ' &&
                       Expression[I] != '(' && Expression[I] != ')') ++I;
            }
            const std::string Text = Expression.substr(Begin, I - Begin);
            auto Kind = Node::TitleTokenKind::Normal;
            if (First == HTNVariablePrefix) Kind = Node::TitleTokenKind::Variable;
            else if (First == HTNConstantPrefix) Kind = Node::TitleTokenKind::Constant;
            else if (First == '"') Kind = Node::TitleTokenKind::StringLiteral;
            else if (Text == "call" || CallName) Kind = Node::TitleTokenKind::CallExpression;
            else if (Head && First != ')') Kind = Node::TitleTokenKind::Result;
            AddTitleToken(ioNode, Kind, Text);
            ioNode.TitleTokens.back().SpaceBefore = Begin == 0 || Expression[Begin - 1u] == ' ';
            Head = First == '(';
            CallName = Text == "call";
            if (Kind == Node::TitleTokenKind::Constant && inDomain && inDomain->debug_metadata)
            {
                const auto& Metadata = *inDomain->debug_metadata;
                for (std::uint32_t V = 0; Metadata.values && V < Metadata.value_count; ++V)
                {
                    const auto& Value = Metadata.values[V];
                    if (Text == ResolveString(inDomain, Value.text, ""))
                    {
                        AddConstantValue(ioNode, Text, ResolveString(inDomain, Value.resolved_text, "<unresolved>"));
                        break;
                    }
                }
            }
        }
    }

    void ApplyConditionPresentation(const HTNGeneratedPlannerDefinition* inDomain,
                                    const std::uint32_t inConditionIndex, Node& ioNode)
    {
        if (mConditionPresentations.size() != inDomain->debug_metadata->condition_count)
            mConditionPresentations.resize(inDomain->debug_metadata->condition_count);
        Node& Presentation = mConditionPresentations[inConditionIndex];
        if (Presentation.MetadataIndex == HTN_GENERATED_NO_INDEX)
        {
            Presentation.MetadataIndex = inConditionIndex;
            Presentation.Source = ioNode.Source;
            ApplySourceLocation(Presentation, inDomain, inDomain->debug_metadata->condition_sources,
                                inConditionIndex, inDomain->debug_metadata->condition_count);
            BuildConditionTitleTokens(inDomain, inDomain->debug_metadata->conditions[inConditionIndex], Presentation);
        }
        ioNode.Source = Presentation.Source;
        ioNode.DisplayName = Presentation.DisplayName;
        ioNode.TitleTokens = Presentation.TitleTokens;
        ioNode.Constants = Presentation.Constants;
    }

    std::uint32_t FindPendingConditionChild(const std::uint32_t inParentEventNodeId, const std::uint32_t inConditionIndex)
    {
#ifdef HTN_GENERATED_EXECUTION_PROFILING
        PerformanceScope Timing(mMeasurePerformance ? &mPerformance.SearchNanoseconds : nullptr);
#endif
        if (inParentEventNodeId == HTN_GENERATED_NO_INDEX || inParentEventNodeId >= mNodes.size())
            return HTN_GENERATED_NO_INDEX;

        // Metadata placeholders are a fixed prefix. Runtime retries append nodes
        // after that prefix and can never be pending. Do not rescan the history.
        auto& Pending = mPendingConditionChildren[inParentEventNodeId];
        const auto& Children = mNodes[inParentEventNodeId].Children;
        while (Pending.Next < Pending.End && mNodes[Children[Pending.Next]].Started)
            ++Pending.Next;
        for (auto I = Pending.Next; I < Pending.End; ++I)
        {
            const std::uint32_t ChildId = Children[I];
#ifdef HTN_GENERATED_EXECUTION_PROFILING
            if (mMeasurePerformance) ++mPerformance.ChildrenExamined;
#endif
            if (ChildId >= mNodes.size())
                continue;
            const Node& Child = mNodes[ChildId];
            if (!Child.Started && Child.MetadataIndex == inConditionIndex && IsConditionNodeKind(Child.Kind))
                return ChildId;
        }
        return HTN_GENERATED_NO_INDEX;
    }

    static bool IsConditionNodeKind(const NodeKind inKind)
    {
        switch (inKind)
        {
        case NodeKind::Fact:
        case NodeKind::Axiom:
        case NodeKind::And:
        case NodeKind::Or:
        case NodeKind::Alt:
        case NodeKind::Not:
        case NodeKind::Call:
        case NodeKind::CallBind:
        case NodeKind::BuiltinComparison:
        case NodeKind::BuiltinListSplit:
        case NodeKind::Best:
        case NodeKind::Ordered:
        case NodeKind::Near:
        case NodeKind::UnknownCondition:
            return true;
        default:
            return false;
        }
    }

    std::uint32_t CreateConditionMetadataNode(const HTNGeneratedPlannerDefinition* inDomain,
                                              const std::uint32_t inConditionIndex,
                                              const std::uint32_t inParentEventNodeId)
    {
        if (!inDomain || !inDomain->debug_metadata || !inDomain->debug_metadata->conditions || inConditionIndex >= inDomain->debug_metadata->condition_count)
            return HTN_GENERATED_NO_INDEX;

        const HTNGeneratedDebugCondition& Condition = inDomain->debug_metadata->conditions[inConditionIndex];
        if (Condition.is_internal) return HTN_GENERATED_NO_INDEX;
        Node NewNode;
#ifdef HTN_GENERATED_EXECUTION_PROFILING
        if (mMeasurePerformance) ++mPerformance.NodesCreated;
#endif
        NewNode.EventNodeId = static_cast<std::uint32_t>(mNodes.size());
        NewNode.MetadataIndex = inConditionIndex;
        NewNode.ParentEventNodeId = inParentEventNodeId;
        NewNode.Kind = ConditionKind(Condition.kind);
        NewNode.Started = false;
        NewNode.Source.DomainPath = mDomainPath;
        NewNode.Source.Line = Condition.source_line;
        NewNode.Source.EndLine = Condition.source_line;
        ApplyConditionPresentation(inDomain, inConditionIndex, NewNode);

        if (inParentEventNodeId != HTN_GENERATED_NO_INDEX && inParentEventNodeId < mNodes.size())
        {
            NewNode.ScopeVariableMask = mNodes[inParentEventNodeId].ScopeVariableMask;
            mNodes[inParentEventNodeId].Children.push_back(NewNode.EventNodeId);
            mPendingConditionChildren[inParentEventNodeId].End =
                static_cast<std::uint32_t>(mNodes[inParentEventNodeId].Children.size());
        }

        if (Condition.kind == HTN_CONDITION_NOT)
        {
            if (NewNode.ScopeVariableMask.empty())
                NewNode.ScopeVariableMask.assign(HTN_GENERATED_VARIABLE_SLOT_MASK_WORDS, 0u);
            CollectConditionScopeSlots(inDomain, inConditionIndex, NewNode.ScopeVariableMask);
        }

        mNodes.push_back(std::move(NewNode));
        mPendingConditionChildren.emplace_back();
        const std::uint32_t NewNodeId = static_cast<std::uint32_t>(mNodes.size() - 1u);
        CreateConditionMetadataChildren(inDomain, NewNodeId, Condition);
        return NewNodeId;
    }

    void CreateConditionMetadataChildren(const HTNGeneratedPlannerDefinition* inDomain,
                                         const std::uint32_t inParentEventNodeId,
                                         const HTNGeneratedDebugCondition& inCondition)
    {
        if (!inDomain || !inDomain->debug_metadata || !inDomain->debug_metadata->condition_child_refs || inCondition.child_count == 0u)
            return;

        for (std::uint32_t I = 0u; I < inCondition.child_count; ++I)
        {
            const std::uint32_t Ref = inCondition.first_child_ref + I;
            if (Ref >= inDomain->debug_metadata->condition_child_ref_count)
                continue;
            const std::uint32_t ChildCondition = inDomain->debug_metadata->condition_child_refs[Ref];
            CreateConditionMetadataNode(inDomain, ChildCondition, inParentEventNodeId);
        }
    }

    void BeginNode(const NodeKind inKind, const std::uint32_t inMetadataIndex, const std::uint32_t inLine, const char* inName, const std::uint32_t inParentOverride = HTN_GENERATED_NO_INDEX)
    {
#ifdef HTN_GENERATED_EXECUTION_PROFILING
        if (mMeasurePerformance) ++mPerformance.NodesCreated;
#endif
        Node NewNode;
        NewNode.EventNodeId = static_cast<std::uint32_t>(mNodes.size());
        NewNode.MetadataIndex = inMetadataIndex;
        NewNode.ParentEventNodeId = inParentOverride != HTN_GENERATED_NO_INDEX ? inParentOverride : (mOpenNodes.empty() ? HTN_GENERATED_NO_INDEX : mOpenNodes.back());
        NewNode.Kind = inKind;
        NewNode.Started = true;
        NewNode.Source.DomainPath = mDomainPath;
        NewNode.Source.Line = inLine;
        NewNode.Source.EndLine = inLine;
        NewNode.DisplayName = inName ? inName : "";

        if (NewNode.ParentEventNodeId != HTN_GENERATED_NO_INDEX && NewNode.ParentEventNodeId < mNodes.size())
        {
            NewNode.ScopeVariableMask = mNodes[NewNode.ParentEventNodeId].ScopeVariableMask;
            mNodes[NewNode.ParentEventNodeId].Children.push_back(NewNode.EventNodeId);
        }

        mNodes.push_back(std::move(NewNode));
        mPendingConditionChildren.emplace_back();
        mOpenNodes.push_back(static_cast<std::uint32_t>(mNodes.size() - 1u));
    }

    void SetCurrentNodeScopeMask(const std::uint64_t* inMask)
    {
        if (mOpenNodes.empty() || !inMask)
            return;
        Node& Current = mNodes[mOpenNodes.back()];
        Current.ScopeVariableMask.assign(inMask, inMask + HTN_GENERATED_VARIABLE_SLOT_MASK_WORDS);
    }

    static void MarkValueSlot(const HTNGeneratedPlannerDefinition* inDomain, const std::uint32_t inValueIndex, std::vector<std::uint64_t>& ioMask)
    {
        if (!inDomain || !inDomain->debug_metadata || !inDomain->debug_metadata->values || inValueIndex >= inDomain->debug_metadata->value_count)
            return;
        const HTNGeneratedDebugValue& Value = inDomain->debug_metadata->values[inValueIndex];
        if ((Value.flags & HTN_GENERATED_DEBUG_VALUE_FLAG_VARIABLE) == 0u || Value.variable_slot == HTN_GENERATED_NO_INDEX)
            return;
        const std::uint32_t Word = Value.variable_slot >> 6u;
        if (Word >= ioMask.size())
            return;
        ioMask[Word] |= (std::uint64_t{1} << (Value.variable_slot & 63u));
    }

    static void CollectConditionScopeSlots(const HTNGeneratedPlannerDefinition* inDomain, const std::uint32_t inConditionIndex, std::vector<std::uint64_t>& ioMask)
    {
        if (!inDomain || !inDomain->debug_metadata || !inDomain->debug_metadata->conditions || inConditionIndex >= inDomain->debug_metadata->condition_count)
            return;
        const HTNGeneratedDebugCondition& Condition = inDomain->debug_metadata->conditions[inConditionIndex];
        for (std::uint32_t I = 0u; I < Condition.argument_count; ++I)
            MarkValueSlot(inDomain, Condition.first_argument + I, ioMask);
        if (Condition.output_value != HTN_GENERATED_NO_INDEX)
            MarkValueSlot(inDomain, Condition.output_value, ioMask);
        if (!inDomain->debug_metadata->condition_child_refs)
            return;
        for (std::uint32_t I = 0u; I < Condition.child_count; ++I)
        {
            const std::uint32_t Ref = Condition.first_child_ref + I;
            if (Ref < inDomain->debug_metadata->condition_child_ref_count)
                CollectConditionScopeSlots(inDomain, inDomain->debug_metadata->condition_child_refs[Ref], ioMask);
        }
    }

    static void CollectExportedConditionScopeSlots(const HTNGeneratedPlannerDefinition* inDomain, const std::uint32_t inConditionIndex, std::vector<std::uint64_t>& ioMask)
    {
        if (!inDomain || !inDomain->debug_metadata || !inDomain->debug_metadata->conditions || inConditionIndex >= inDomain->debug_metadata->condition_count)
            return;

        const HTNGeneratedDebugCondition& Condition = inDomain->debug_metadata->conditions[inConditionIndex];
        for (std::uint32_t I = 0u; I < Condition.argument_count; ++I)
            MarkValueSlot(inDomain, Condition.first_argument + I, ioMask);
        if (Condition.output_value != HTN_GENERATED_NO_INDEX)
            MarkValueSlot(inDomain, Condition.output_value, ioMask);

        // Bindings created while evaluating NOT are local to NOT. They are useful
        // while inspecting its child subtree, but they must never become part of
        // the enclosing branch/watch scope.
        if (Condition.kind == HTN_CONDITION_NOT || !inDomain->debug_metadata->condition_child_refs)
            return;

        for (std::uint32_t I = 0u; I < Condition.child_count; ++I)
        {
            const std::uint32_t Ref = Condition.first_child_ref + I;
            if (Ref < inDomain->debug_metadata->condition_child_ref_count)
                CollectExportedConditionScopeSlots(inDomain, inDomain->debug_metadata->condition_child_refs[Ref], ioMask);
        }
    }

    static void BuildBranchScopeMask(const HTNGeneratedPlannerDefinition* inDomain, const HTNGeneratedDebugBranch& inBranch, std::vector<std::uint64_t>& outMask)
    {
        outMask.assign(HTN_GENERATED_VARIABLE_SLOT_MASK_WORDS, 0u);
        CollectExportedConditionScopeSlots(inDomain, inBranch.condition, outMask);
        if (!inDomain || !inDomain->debug_metadata || !inDomain->debug_metadata->tasks || !inDomain->debug_metadata->values)
            return;
        for (std::uint32_t I = 0u; I < inBranch.task_count; ++I)
        {
            const std::uint32_t TaskIndex = inBranch.first_task + I;
            if (TaskIndex >= inDomain->debug_metadata->task_count)
                continue;
            const HTNGeneratedDebugTask& Task = inDomain->debug_metadata->tasks[TaskIndex];
            for (std::uint32_t A = 0u; A < Task.argument_count; ++A)
                MarkValueSlot(inDomain, Task.first_argument + A, outMask);
        }
    }

    void AddParentMethodParametersToScope(const HTNGeneratedPlannerDefinition* inDomain, Node& ioNode) const
    {
        if (!inDomain || !inDomain->debug_metadata || !inDomain->debug_metadata->methods || ioNode.ParentEventNodeId == HTN_GENERATED_NO_INDEX ||
            ioNode.ParentEventNodeId >= mNodes.size())
            return;
        const Node& Parent = mNodes[ioNode.ParentEventNodeId];
        if ((Parent.Kind != NodeKind::Method && Parent.Kind != NodeKind::Plan) || Parent.MetadataIndex >= inDomain->debug_metadata->method_count)
            return;
        const HTNGeneratedDebugMethod& Method = inDomain->debug_metadata->methods[Parent.MetadataIndex];
        for (std::uint32_t I = 0u; I < Method.parameter_count; ++I)
            MarkValueSlot(inDomain, Method.first_parameter + I, ioNode.ScopeVariableMask);
    }

    void CaptureCurrentVariables(const HTNGeneratedPlannerDefinition* inDomain, const HTNAtom* inValues,
                                 const std::uint64_t* inBoundMask, const std::uint32_t inSlotCount,
                                 const bool inBefore)
    {
        if (!mEnabled || mOpenNodes.empty() || !inDomain || !inDomain->debug_metadata || !inValues || !inBoundMask || !inDomain->debug_metadata->variable_string_ids)
            return;

#ifdef HTN_GENERATED_EXECUTION_PROFILING
        PerformanceScope Timing(mMeasurePerformance ? &mPerformance.CaptureNanoseconds : nullptr);
        if (mMeasurePerformance) ++mPerformance.Captures;
#endif

        Node& Current = mNodes[mOpenNodes.back()];
        std::vector<Node::VariableValue>& Out = inBefore ? Current.VariablesBefore : Current.VariablesAfter;
        Out.clear();
        const std::uint32_t SlotCount = std::min({inSlotCount, inDomain->debug_metadata->variable_slot_count,
                                                HTN_GENERATED_MAX_VARIABLE_SLOTS});
        // Reserve only the bindings actually captured, not the domain's complete
        // variable capacity twice for every event. Iterate bound/scope bits in
        // slot order so the observable snapshots remain identical.
        std::array<std::uint32_t, HTN_GENERATED_MAX_VARIABLE_SLOTS> Slots;
        std::uint32_t Count = 0u;
        for (std::uint32_t Word = 0u; Word < (SlotCount + 63u) / 64u; ++Word)
        {
            std::uint64_t Mask = inBoundMask[Word];
            if (!Current.ScopeVariableMask.empty())
                Mask &= Word < Current.ScopeVariableMask.size() ? Current.ScopeVariableMask[Word] : 0u;
            while (Mask)
            {
                const std::uint32_t Slot = Word * 64u + std::countr_zero(Mask);
                Mask &= Mask - 1u;
#ifdef HTN_GENERATED_EXECUTION_PROFILING
                if (mMeasurePerformance) ++mPerformance.SlotsExamined;
#endif
                if (Slot < SlotCount && inDomain->debug_metadata->variable_string_ids[Slot] != HTN_GENERATED_NO_INDEX)
                    Slots[Count++] = Slot;
            }
        }
        Out.reserve(Count);
        for (std::uint32_t I = 0; I < Count; ++I)
        {
            const std::uint32_t Slot = Slots[I];

            Node::VariableValue Variable;
#ifdef HTN_GENERATED_EXECUTION_PROFILING
            if (mMeasurePerformance)
            {
                ++mPerformance.AtomsCopied;
                if (inValues[Slot].type == HTN_ATOM_TYPE_LIST) ++mPerformance.ListsCopied;
            }
#endif
            Variable.Slot = Slot;
            Variable.Name = ResolveString(inDomain, inDomain->debug_metadata->variable_string_ids[Slot], "?");
            // Debug history outlives decomposition and must not consume a bounded
            // execution pool or retain the client's allocator through snapshots.
            HTNAtom_AssignCopyWithAllocator(Variable.Value.Get(), &inValues[Slot],
                mIndependentLists ? &HTNNewDeleteAtomListAllocator::Get() : nullptr);
            Out.emplace_back(std::move(Variable));
        }
    }

    void EndNode(const HTNGeneratedPlannerDefinition* inDomain, const HTNAtom* inValues,
                 const std::uint64_t* inBoundMask, const std::uint32_t inSlotCount,
                 const bool inResult)
    {
        if (!mEnabled || mOpenNodes.empty()) return;
        CaptureCurrentVariables(inDomain, inValues, inBoundMask, inSlotCount, false);
        const std::uint32_t NodeId = mOpenNodes.back();
        mOpenNodes.pop_back();
        Node& Current = mNodes[NodeId];
        Current.Completed = true;
        Current.Succeeded = inResult;
    }

    struct PendingTask { std::uint32_t MetadataIndex = HTN_GENERATED_NO_INDEX; std::uint32_t ParentEventNodeId = HTN_GENERATED_NO_INDEX; };
    struct PendingConditionChildren { std::uint32_t Next = 0u, End = 0u; };

    bool mEnabled = false;
#ifdef HTN_GENERATED_EXECUTION_PROFILING
    bool mMeasurePerformance = false;
    mutable PerformanceCounters mPerformance;
#endif
    bool mIndependentLists = false;
    std::string mDomainPath;
    std::vector<Node> mNodes;
    std::vector<PendingConditionChildren> mPendingConditionChildren;
    std::vector<Node> mConditionPresentations;
    std::vector<std::uint32_t> mOpenNodes;
    // Hidden conditions still emit balanced events. Keep their nesting separate
    // from visible method/axiom/task nodes so their End event cannot close a parent.
    std::vector<bool> mConditionVisibility;
    std::vector<PendingTask> mPendingTasks;
    std::uint64_t mRevision = 0u;
};

#endif // HTN_DEBUG_DECOMPOSITION

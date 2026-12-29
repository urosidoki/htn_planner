// Copyright (c) 2026 Jose Antonio Escribano joseantonioescribanoayllon@gmail.com

#include "Core/HTNAtomListAllocator.h"
#include "Core/HTNTask.h"
#include "Core/HTNFileHelpers.h"
#include "Domain/Diagnostics/HTNDiagnosticSink.h"
#include "Hook/HTNDatabaseHook.h"
#include "Hook/HTNPlannerHook.h"
#include "Translator/HTNCompilerDomainLoader.h"
#include "Translator/HTNGeneratedDebugger.h"
#include "Translator/HTNGeneratedPlanner.h"
#include "Translator/HTNGeneratedProfiling.h"
#include "HTNGTest.h"

#include <limits>
#include <unordered_set>

extern "C" const HTNGeneratedPlannerDefinition* CreateBuiltinSelectionHTN_GetDefinition(void);
extern "C" const HTNGeneratedPlannerDefinition* CreateBuiltinSelectionNoneHTN_GetDefinition(void);

namespace
{
struct SelectionInstance
{
    int Backend;
    HTNDatabaseHook Database;
    HTNCallTermRegistry Registry;
    HTNPlannerHook Generated{Database.GetWorldState(), Registry};
    const HTNGeneratedPlannerDefinition* Definition = nullptr;
    HTNGeneratedPlannerContext Context{};
    HTNAtomOwner Plan;
    int ScoreCalls = 0, AcceptId = -1;
    std::vector<int> Attempts;
#ifdef HTN_DEBUG_DECOMPOSITION
    HTNGeneratedDebugger Debugger;
#endif

    explicit SelectionInstance(int inBackend, HTNAtomListAllocator* Allocator = nullptr) : Backend(inBackend)
    {
        Registry.Bind("score", [this](const HTNCallTermArguments& Args) { ++ScoreCalls; return HTNAtomOwner(Args[0]); });
        Registry.Bind("payload", [](const HTNCallTermArguments& Args) {
            return HTNAtomOwner(HTNAtomListOwner{HtnSymbol::sGetSymbol("item"), HTNAtomOwner(Args[0]), HTNAtomListOwner{HTNAtomOwner(Args[1])}});
        });
        Registry.Bind("fail_key", [](const HTNCallTermArguments&) { return HTNAtomOwner(); });
        Registry.Bind("accept", [this](const HTNCallTermArguments& Args) {
            const int Id = HTNAtomGetValue<int32>(Args[0]);
            Attempts.push_back(Id);
            return Id == AcceptId;
        });
        Context.world_state = &Database.GetWorldState();
        Context.backtracking_mode = HTN_BACKTRACKING_ALL;
        Context.callterm_error_policy = HTNCallTermErrorPolicy::FailSilently;
        {
            Definition = Backend == 1 ? CreateBuiltinSelectionHTN_GetDefinition() : CreateBuiltinSelectionNoneHTN_GetDefinition();
            EXPECT_TRUE(Generated.SetGeneratedPlannerDefinition(Definition));
            Database.GetWorldState().SetFactRegistry(&Generated.GetFactRegistry());
            Context.callterm_binding_context = &Generated.GetCallTermBindingContext();
            Context.prepared_storage = Generated.GetGeneratedPreparedStorage();
            Context.execution_storage = ::operator new(Definition->execution_storage_size);
            EXPECT_TRUE(Definition->initialize_execution_storage(Context.execution_storage));
            Context.list_allocator = Allocator;
#ifdef HTN_DEBUG_DECOMPOSITION
            Debugger.SetEnabled(true);
            Context.debugger = &Debugger;
#endif
        }
        Add(1, 5);
        Add(2, 10);
        Add(3, 10);
        Add(4, -2);
    }
    ~SelectionInstance()
    {
        if (Definition)
        {
            Definition->destroy_execution_storage(Context.execution_storage);
            ::operator delete(Context.execution_storage);
        }
    }
    template<typename T> void Add(int Id, T Score)
    {
        EXPECT_TRUE(Database.GetWorldState().WriteFact(HtnSymbol::sGetSymbol("candidate"), Id, Score));
    }
    HTNDecompositionStatus RunCall(const HTNAtom& Call, bool Public = true)
    {
        Plan = HTNAtomOwner();
        Attempts.clear();
        ScoreCalls = 0;
        return Definition->decompose_call(&Context, &Call, Public, Plan.Get());
    }
    template<typename... Args> HTNDecompositionStatus Run(const char* Method, Args&&... Arguments)
    {
        const HTNAtomOwner Call(HTNAtom::sCreateCall(HtnSymbol::sGetSymbol(Method), std::forward<Args>(Arguments)...));
        return RunCall(*Call.Get());
    }
    std::string Text() const { return HTNAtomToString(*Plan.Get(), true); }
};

class HTNBuiltinSelectionTest : public testing::TestWithParam<int> {};

#if defined(HTN_PROFILE_DETAILED) && defined(HTN_DEBUG_DECOMPOSITION) && defined(HTN_GENERATED_EXECUTION_PROFILING)
TEST(HTNBuiltinSelectionProfilingTest, TimingsCountersAndCandidateBindingsInTheSameDecomposition)
{
    SelectionInstance P(1);
    auto* Profiling = P.Definition->get_execution_profiling(P.Context.execution_storage);
    ASSERT_NE(Profiling, nullptr);
    HTNGeneratedProfiling_SetEnabled(Profiling, 1);
    P.AcceptId = 3;
    for (int Attempt = 0; Attempt < 2; ++Attempt)
    {
        HTNGeneratedProfiling_ResetProfile(Profiling);
        P.Debugger.Reset();
        ASSERT_EQ(P.Run("best_retry"), HTN_DECOMPOSITION_SUCCEEDED);
        EXPECT_EQ(P.Text(), "((!result 3 10))");
        EXPECT_EQ(P.ScoreCalls, 4);
        EXPECT_EQ(P.Attempts, (std::vector<int>{2, 3}));
        HTNGeneratedProfileSample Sample{};
        ASSERT_TRUE(HTNGeneratedProfiling_GetProfileSample(Profiling, HTN_GENERATED_PROFILE_CALLTERM, &Sample));
        EXPECT_EQ(Sample.calls, 6u); // four candidate scores and two continuations
        EXPECT_GT(Sample.nanoseconds, 0u);
        HTNGeneratedStructuralCounters Counters{};
        ASSERT_TRUE(HTNGeneratedProfiling_GetStructuralCounters(Profiling, &Counters));
        EXPECT_EQ(Counters.calls[HTN_GENERATED_PROFILE_CALLTERM], Sample.calls);
        bool FoundCandidates = false;
        for (const auto& Node : P.Debugger.GetNodes())
            if (!Node.SelectionCandidates.empty())
            {
                EXPECT_EQ(Node.SelectionCandidates.size(), 4u);
                EXPECT_EQ(P.Debugger.GetSelectionAttempts(Node).size(), 2u);
                FoundCandidates = true;
            }
        EXPECT_TRUE(FoundCandidates);
    }
    HTNGeneratedProfiling_ResetProfile(Profiling);
    P.Debugger.Reset();
    ASSERT_EQ(P.Run("best_max"), HTN_DECOMPOSITION_SUCCEEDED);
    HTNGeneratedProfileSample Sample{};
    ASSERT_TRUE(HTNGeneratedProfiling_GetProfileSample(Profiling, HTN_GENERATED_PROFILE_CALLTERM, &Sample));
    EXPECT_EQ(Sample.calls, 0u);
    EXPECT_EQ(Sample.nanoseconds, 0u);
}
#endif

TEST_P(HTNBuiltinSelectionTest, BestMinMaxStableTiesAndEnumerationWithoutExternalBacktracking)
{
    SelectionInstance P(GetParam());
    for (auto Mode : {HTN_BACKTRACKING_ALL, HTN_BACKTRACKING_NONE})
    {
        P.Context.backtracking_mode = Mode;
        EXPECT_EQ(P.Run("best_max"), HTN_DECOMPOSITION_SUCCEEDED);
        EXPECT_EQ(P.Text(), "((!result 2 10))");
        EXPECT_EQ(P.Run("best_min"), HTN_DECOMPOSITION_SUCCEEDED);
        EXPECT_EQ(P.Text(), "((!result 4 -2))");
        EXPECT_EQ(P.Run("alternatives"), HTN_DECOMPOSITION_SUCCEEDED);
        EXPECT_EQ(P.Text(), "((!result 7))");
    }
}

TEST_P(HTNBuiltinSelectionTest, BestRetriesTiesButNeverInferiorCandidates)
{
    SelectionInstance P(GetParam());
    P.AcceptId = 3;
    EXPECT_EQ(P.Run("best_retry"), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Attempts, (std::vector<int>{2, 3}));
    EXPECT_EQ(P.ScoreCalls, 4);
    P.AcceptId = 1;
    EXPECT_EQ(P.Run("best_retry"), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Attempts, (std::vector<int>{2, 3}));
    EXPECT_EQ(P.ScoreCalls, 4);
    P.Context.backtracking_mode = HTN_BACKTRACKING_NONE;
    P.AcceptId = 3;
    EXPECT_EQ(P.Run("best_retry"), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Attempts, (std::vector<int>{2}));
    EXPECT_EQ(P.ScoreCalls, 4);
}

TEST_P(HTNBuiltinSelectionTest, OrderedEnumeratesEachCandidateOnceInStableOrder)
{
    SelectionInstance P(GetParam());
    EXPECT_EQ(P.Run("ordered_max"), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Attempts, (std::vector<int>{2, 3, 1, 4}));
    EXPECT_EQ(P.ScoreCalls, 4);
    EXPECT_EQ(P.Run("ordered_min"), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Attempts, (std::vector<int>{4, 1, 2, 3}));
    P.AcceptId = 1;
    EXPECT_EQ(P.Run("ordered_max"), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Text(), "((!result 1 5))");
    EXPECT_EQ(P.ScoreCalls, 4);
}

TEST_P(HTNBuiltinSelectionTest, OuterBacktrackingRebuildsSelectionWithNewInputBindings)
{
    SelectionInstance P(GetParam());
    auto& World = P.Database.GetWorldState();
    ASSERT_TRUE(World.WriteFact(HtnSymbol::sGetSymbol("group"), 1));
    ASSERT_TRUE(World.WriteFact(HtnSymbol::sGetSymbol("group"), 2));
    ASSERT_TRUE(World.WriteFact(HtnSymbol::sGetSymbol("group_candidate"), 1, 1, 20));
    ASSERT_TRUE(World.WriteFact(HtnSymbol::sGetSymbol("group_candidate"), 2, 2, 30));
    P.AcceptId = 2;
    EXPECT_EQ(P.Run("outer_retry"), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Text(), "((!result 2 30))");
    EXPECT_EQ(P.Attempts, (std::vector<int>{1, 2}));
    EXPECT_EQ(P.ScoreCalls, 2);
}

TEST_P(HTNBuiltinSelectionTest, FiltersAssignmentsNestedSelectionsAndRollback)
{
    SelectionInstance P(GetParam());
    EXPECT_EQ(P.Run("filter_inside"), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Text(), "((!result 1 5))");
    EXPECT_EQ(P.Run("filter_outside"), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Run("assigned_key"), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Text(), "((!result 4 2))");
    EXPECT_EQ(P.Run("nested"), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Text(), "((!result 4 -2))");
    EXPECT_EQ(P.Run("restore"), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Text(), "((!result 99 42))");
    EXPECT_EQ(P.Run("empty"), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Run("not_selection"), HTN_DECOMPOSITION_SUCCEEDED);
}

TEST_P(HTNBuiltinSelectionTest, AxiomOutputsAndBoundAndUnboundIo)
{
    SelectionInstance P(GetParam());
    P.AcceptId = 1;
    EXPECT_EQ(P.Run("axiom_candidates"), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Attempts, (std::vector<int>{2, 3, 1}));
    EXPECT_EQ(P.Text(), "((!result 1 5))");
    EXPECT_EQ(P.Run("axiom_bound_io", 1), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Text(), "((!result 1 5))");
    EXPECT_EQ(P.Run("axiom_unbound_io"), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Text(), "((!result 2 10))");
}

TEST_P(HTNBuiltinSelectionTest, InvalidAndUnboundKeysFailSafely)
{
    SelectionInstance P(GetParam());
    for (const auto& Key : {HTNAtomOwner("bad"), HTNAtomOwner(true), HTNAtomOwner(HTNAtomListOwner{1}),
                           HTNAtomOwner(std::numeric_limits<float>::infinity()), HTNAtomOwner(std::numeric_limits<float>::quiet_NaN())})
    {
        EXPECT_EQ(P.Run("invalid_key", Key), HTN_DECOMPOSITION_NO_PLAN);
        if (P.Definition)
        {
            const auto* Info = P.Definition->get_execution_info(P.Context.execution_storage);
            ASSERT_NE(Info->last_error, nullptr);
            EXPECT_NE(std::string(Info->last_error).find("Selection key"), std::string::npos);
            EXPECT_NE(std::string(Info->last_error).find("builtin_selection.domain:"), std::string::npos);
        }
    }
    EXPECT_EQ(P.Run("unbound_key"), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Run("failed_key"), HTN_DECOMPOSITION_NO_PLAN);
}

TEST_P(HTNBuiltinSelectionTest, NearScalarAndVectorDistanceHasInclusiveBoundary)
{
    SelectionInstance P(GetParam());
    EXPECT_EQ(P.Run("near_expressions"), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.ScoreCalls, 1);
    EXPECT_EQ(P.Run("near_failed"), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.ScoreCalls, 0);
    EXPECT_EQ(P.Run("near", -2, 3.0f, 5), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Run("near", 1, 1, 0), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Run("near", -2, 3.0f, 4.99f), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Run("near", HTNAtomListOwner{0, 0, 0}, HTNAtomListOwner{3, 4, 0}, 5), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Run("near", HTNAtomListOwner{0, 0}, HTNAtomListOwner{3, 4}, 4), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Run("near", 1, 1, -1), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Run("near", "x", "x", 0), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Run("near", true, true, 0), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Run("near", HTNAtomListOwner{0}, HTNAtomListOwner{0, 0}, 0), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Run("near", HTNAtomListOwner{}, HTNAtomListOwner{}, 0), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Run("near", std::numeric_limits<float>::infinity(), 0, 1), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(P.Run("near", 0, 0, std::numeric_limits<float>::quiet_NaN()), HTN_DECOMPOSITION_NO_PLAN);
}

TEST_P(HTNBuiltinSelectionTest, DeferredDecompositionAndOwningListBindings)
{
    SelectionInstance P(GetParam());
    P.AcceptId = 1;
    EXPECT_EQ(P.Run("list_values"), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Text(), "((!result 1 (item 1 (5))))");
    ASSERT_EQ(P.Run("deferred"), HTN_DECOMPOSITION_SUCCEEDED);
    const HTNAtomOwner Call = HTNMakeCallFromDeferredPlanStep(HTNAtomOwner(*HTNAtom_GetListElement(P.Plan.Get(), 0u)));
    EXPECT_EQ(P.RunCall(*Call.Get(), false), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Text(), "((!result 2 10))");
#ifdef HTN_DEBUG_DECOMPOSITION
    if (GetParam() == 1)
    {
        bool Found = false;
        for (const auto& Node : P.Debugger.GetNodes())
            if (Node.Kind == HTNGeneratedDebugger::NodeKind::Best)
            {
                Found = true;
                EXPECT_EQ(Node.DisplayName.find("(builtin::best max"), 0u);
                EXPECT_GT(Node.Source.Line, 0u);
                EXPECT_FALSE(Node.Children.empty());
                EXPECT_TRUE(Node.Succeeded);
            }
        EXPECT_TRUE(Found);
    }
    if (GetParam() == 2) EXPECT_TRUE(P.Debugger.GetNodes().empty());
#endif
}

#ifdef HTN_DEBUG_DECOMPOSITION
TEST(HTNBuiltinSelectionDebuggerTest, CapturesEveryEvaluatedCandidateAndBothTiedWinners)
{
    SelectionInstance P(1);
    P.AcceptId = 3;
    ASSERT_EQ(P.Run("best_retry"), HTN_DECOMPOSITION_SUCCEEDED);
    std::vector<std::string> Evaluated, Selected;
    std::vector<std::string> Keys;
    for (const auto& Node : P.Debugger.GetNodes())
    {
        for (const auto& Candidate : Node.SelectionCandidates)
        {
            Keys.push_back(Candidate.Key.ToString(true));
            EXPECT_FALSE(Candidate.Variables.empty());
        }
        if (!Node.SelectionCandidates.empty())
        {
            const auto Attempts = P.Debugger.GetSelectionAttempts(Node);
            ASSERT_EQ(Attempts.size(), 2u);
            EXPECT_FALSE(Attempts[0].Continued);
            EXPECT_TRUE(Attempts[1].Continued);
            for (const auto& Attempt : Attempts)
            {
                ASSERT_EQ(Attempt.ContinuationChildren.size(), 1u);
                const auto* Suffix = P.Debugger.FindNode(Attempt.ContinuationChildren[0]);
                ASSERT_NE(Suffix, nullptr);
                EXPECT_EQ(Suffix->Kind, HTNGeneratedDebugger::NodeKind::Call);
                const auto Id = std::find_if(Suffix->VariablesBefore.begin(), Suffix->VariablesBefore.end(),
                    [](const auto& Variable) { return Variable.Name == "id"; });
                ASSERT_NE(Id, Suffix->VariablesBefore.end());
                EXPECT_EQ(Id->Value.ToString(true), Attempt.Continued ? "3" : "2");
                EXPECT_EQ(Suffix->Succeeded, Attempt.Continued);
            }
        }
        if (!Node.Completed || !Node.Succeeded) continue;
        const auto Id = std::find_if(Node.VariablesAfter.begin(), Node.VariablesAfter.end(),
            [](const auto& Variable) { return Variable.Name == "id"; });
        if (Id == Node.VariablesAfter.end()) continue;
        if (Node.Kind == HTNGeneratedDebugger::NodeKind::Fact)
            Evaluated.push_back(Id->Value.ToString(true));
        if (Node.Kind == HTNGeneratedDebugger::NodeKind::Best)
            Selected.push_back(Id->Value.ToString(true));
    }
    EXPECT_EQ(Evaluated, (std::vector<std::string>{"1", "2", "3", "4"}));
    EXPECT_EQ(Selected, (std::vector<std::string>{"2", "3"}));
    EXPECT_EQ(Keys, (std::vector<std::string>{"5", "10", "10", "-2"}));
    P.AcceptId = -1;
    P.Debugger.Reset();
    ASSERT_EQ(P.Run("best_retry"), HTN_DECOMPOSITION_NO_PLAN);
    for (const auto& Node : P.Debugger.GetNodes())
        if (!Node.SelectionCandidates.empty())
        {
            const auto Attempts = P.Debugger.GetSelectionAttempts(Node);
            ASSERT_EQ(Attempts.size(), 2u);
            for (const auto& Attempt : Attempts)
            {
                EXPECT_FALSE(Attempt.Continued);
                ASSERT_EQ(Attempt.ContinuationChildren.size(), 1u);
                EXPECT_FALSE(P.Debugger.FindNode(Attempt.ContinuationChildren[0])->Succeeded);
            }
        }
}

TEST(HTNBuiltinSelectionDebuggerTest, CapturesOrderedKeysAndOwnedNearOperands)
{
    SelectionInstance P(1);
    P.AcceptId = 1;
    ASSERT_EQ(P.Run("ordered_min"), HTN_DECOMPOSITION_SUCCEEDED);
    std::vector<std::string> Keys;
    for (const auto& Node : P.Debugger.GetNodes())
        for (const auto& Candidate : Node.SelectionCandidates) Keys.push_back(Candidate.Key.ToString(true));
    EXPECT_EQ(Keys, (std::vector<std::string>{"6", "11", "11", "-1"}));
    ASSERT_EQ(P.Run("near", HTNAtomListOwner{0, 0, 0}, HTNAtomListOwner{3, 4, 0}, 5), HTN_DECOMPOSITION_SUCCEEDED);
    bool Found = false;
    for (const auto& Node : P.Debugger.GetNodes())
        if (Node.Kind == HTNGeneratedDebugger::NodeKind::Near && Node.Started)
        {
            Found = true;
            ASSERT_EQ(Node.NearOperands.size(), 3u);
            EXPECT_EQ(Node.NearOperands[0].ToString(true), "(0 0 0)");
            EXPECT_EQ(Node.NearOperands[1].ToString(true), "(3 4 0)");
            EXPECT_EQ(Node.NearOperands[2].ToString(true), "5");
        }
    EXPECT_TRUE(Found);
}
#endif

TEST_P(HTNBuiltinSelectionTest, ThousandCandidatesWithMixedNumericTypes)
{
    SelectionInstance P(GetParam());
    P.Database.GetWorldState().RemoveAllFacts();
    for (int I = 0; I < 1000; ++I)
        if (I % 2) P.Add(I, I); else P.Add(I, static_cast<float>(I));
    EXPECT_EQ(P.Run("best_max"), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(P.Text(), "((!result 999 999))");
    P.AcceptId = 0;
    EXPECT_EQ(P.Run("ordered_max"), HTN_DECOMPOSITION_SUCCEEDED);
    ASSERT_EQ(P.Attempts.size(), 1000u);
    for (size_t I = 0; I < P.Attempts.size(); ++I) EXPECT_EQ(P.Attempts[I], 999 - static_cast<int>(I));
    EXPECT_EQ(P.ScoreCalls, 1000);
}

INSTANTIATE_TEST_SUITE_P(Backends, HTNBuiltinSelectionTest, testing::Values(1, 2));

#ifdef HTN_GENERATED_EXECUTION_PROFILING
TEST(HTNBuiltinSelectionComplexityTest, BestScansEachRowOnceRegardlessOfInputOrder)
{
    SelectionInstance P(1);
    for (int Count : {16, 64, 256, 1024})
        for (int Order = 0; Order < 3; ++Order)
        {
            SCOPED_TRACE(Count);
            SCOPED_TRACE(Order);
            P.Database.GetWorldState().RemoveAllFacts();
            for (int I = 0; I < Count; ++I)
            {
                const int Id = Order == 0 ? I : Order == 1 ? Count - I - 1 : (I * 17) % Count;
                P.Add(Id, Id);
            }
            ASSERT_EQ(P.Run("best_max"), HTN_DECOMPOSITION_SUCCEEDED);
            HTNGeneratedStructuralCounters Counters{};
            ASSERT_TRUE(HTNGeneratedProfiling_GetStructuralCounters(
                P.Definition->get_execution_profiling(P.Context.execution_storage), &Counters));
            EXPECT_EQ(Counters.events[HTN_GENERATED_STRUCTURAL_FACT_ROW_TESTED], static_cast<uint64_t>(Count));
            EXPECT_EQ(HTNAtom_GetListElement(HTNAtom_GetListElement(P.Plan.Get(), 0u), 1u)->value.int_value, Count - 1);
        }
}
#endif

TEST(HTNBuiltinSelectionSyntaxTest, CompilerFrontendRejectMalformedFormsAndUnknownVariablesWithLocations)
{
    for (bool Generated : {true})
        for (const char* Condition : {"(builtin::best ?score (candidate ?id ?score))",
             "(builtin::best highest ?score (candidate ?id ?score))", "(builtin::ordered max)",
             "(builtin::best max ?score (candidate ?id ?score) (other))", "(builtin::near 1 2)",
             "(builtin::best max ?unknown (candidate ?id ?score))", "(builtin::best max ?any_score (candidate ?id ?any_score))"})
        {
            SCOPED_TRACE(Condition);
            SCOPED_TRACE(Generated);
            const std::string Source = "(:domain Bad top_level_domain\n(:method (run) top_level_method\n(branch (and " + std::string(Condition) + ") ((!result)))))";
            HTNDiagnosticSink Diagnostics;
            if (Generated)
            {
                HTNCompilerDomainLoadResult Result;
                EXPECT_FALSE(HTNCompilerDomainLoader().LoadFromSource("Bad.domain", Source, {}, Result, Diagnostics));
            }

            ASSERT_NE(Diagnostics.GetFirstError(), nullptr);
            EXPECT_EQ(Diagnostics.GetFirstError()->FilePath, "Bad.domain");
            EXPECT_EQ(Diagnostics.GetFirstError()->Range.Begin.Line, 3);
            EXPECT_GT(Diagnostics.GetFirstError()->Range.Begin.Column, 0);
        }
}

class SelectionAllocator final : public HTNAtomListAllocator
{
public:
    size_t Attempts = 0, FailAt = std::numeric_limits<size_t>::max();
    std::unordered_set<HTNAtomNode*> Live;
    HTNAtomNode* Allocate() override
    {
        if (Attempts++ == FailAt) return nullptr;
        auto* Node = HTNNewDeleteAtomListAllocator::Get().Allocate();
        if (Node)
        {
            EXPECT_TRUE(Live.insert(Node).second);
        }
        return Node;
    }
    void Deallocate(HTNAtomNode* Node) override
    {
        ASSERT_EQ(Live.erase(Node), 1u);
        HTNNewDeleteAtomListAllocator::Get().Deallocate(Node);
    }
};

TEST(HTNBuiltinSelectionAllocationTest, EveryAllocationFailureCleansCandidatesCheckpointsAndPlan)
{
    for (int Backend : {1, 2})
    {
        size_t Count = 0;
        SelectionAllocator Allocator;
        {
            SelectionInstance P(Backend, &Allocator);
            P.AcceptId = 1;
            ASSERT_EQ(P.Run("list_values"), HTN_DECOMPOSITION_SUCCEEDED);
            Count = Allocator.Attempts;
            EXPECT_GT(Count, 0u);
        }
        EXPECT_TRUE(Allocator.Live.empty());
        for (size_t I = 0; I < Count; ++I)
        {
            SCOPED_TRACE(I);
            Allocator.Attempts = 0;
            Allocator.FailAt = I;
            {
                SelectionInstance P(Backend, &Allocator);
                P.AcceptId = 1;
                EXPECT_EQ(P.Run("list_values"), HTN_DECOMPOSITION_OUT_OF_MEMORY);
            }
            EXPECT_TRUE(Allocator.Live.empty());
        }
    }
}
}

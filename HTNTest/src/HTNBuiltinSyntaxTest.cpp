// Copyright (c) 2026 Jose Antonio Escribano joseantonioescribanoayllon@gmail.com

#include "Core/HTNBuiltinSyntax.h"
#include "Core/HTNFileHelpers.h"
#include "Core/HTNTask.h"
#include "Domain/Diagnostics/HTNDiagnosticSink.h"
#include "Hook/HTNDatabaseHook.h"
#include "Hook/HTNPlannerHook.h"
#include "Translator/HTNCCodeGenerator.h"
#include "Translator/HTNCompilerDomainLoader.h"
#include "Translator/HTNCompilerIRBuilder.h"
#include "Translator/HTNCompilerToolingModel.h"
#include "Translator/HTNGeneratedDebugger.h"
#include "Translator/HTNGeneratedPlanner.h"
#include "HTNGTest.h"

#include <algorithm>
#include <fstream>

extern "C" const HTNGeneratedPlannerDefinition* CreateBuiltinNamespaceHTN_GetDefinition(void);
extern "C" const HTNGeneratedPlannerDefinition* CreateBuiltinNamespaceNoneHTN_GetDefinition(void);

namespace
{
std::string Domain(const std::string& inCondition, const std::string& inTasks = "(!result)")
{
    return "(:domain Builtins top_level_domain\n"
           "    (:method (run) top_level_method\n"
           "        (ready (and " + inCondition + ") (" + inTasks + "))))";
}

bool Load(bool inGenerated, const std::string& inSource, HTNDiagnosticSink& outDiagnostics)
{
    (void)inGenerated;
    HTNCompilerDomainLoadResult Result;
    return HTNCompilerDomainLoader().LoadFromSource("Builtins.domain", inSource, {}, Result, outDiagnostics);
}

TEST(HTNBuiltinSyntaxTest, CompilerFrontendAcceptQualifiedSplitsAndUnqualifiedFactNames)
{
    for (bool Generated : {true})
        for (const auto Name : {HTNBuiltinConditionNames[0], HTNBuiltinConditionNames[1], HTNBuiltinConditionNames[2]})
        {
            SCOPED_TRACE(Generated);
            SCOPED_TRACE(std::string(Name));
            HTNDiagnosticSink Diagnostics;
            EXPECT_TRUE(Load(Generated, Domain("(" + HTNMakeBuiltinName(Name) + " (1 2) ?a ?b)"), Diagnostics));
            EXPECT_FALSE(Diagnostics.HasErrors());
            EXPECT_TRUE(Load(Generated, Domain("(" + std::string(Name) + " 42)"), Diagnostics));
            EXPECT_FALSE(Diagnostics.HasErrors());
        }
}

TEST(HTNBuiltinSyntaxTest, CompilerFrontendRejectUnknownMalformedAndMisplacedBuiltinsWithLocations)
{
    struct Case { const char* Condition; const char* Tasks; const char* Message; };
    for (bool Generated : {true})
        for (const auto& Test : {
            Case{"(builtin::unknown)", "(!result)", "Unknown builtin"},
            Case{"(builtin::deferred later)", "(!result)", "only supported in task lists"},
            Case{"(builtin::split_list_front (1 2) ?a)", "(!result)", "exactly three arguments"},
            Case{"(builtin::split_list_front (1 2) ?a ?b ?c)", "(!result)", "exactly three arguments"},
            Case{"(builtin::)", "(!result)", "Expected an operation name"},
            Case{"(builtin:split_list (1 2) ?a ?b)", "(!result)", "Expected an operation name"},
            Case{"(builtin::split_list::extra (1 2) ?a ?b)", "(!result)", "Expected an operation name"},
            Case{"(#builtin::split_list (1 2) ?a ?b)", "(!result)", "only supported as conditions"},
            Case{"(call builtin::split_list)", "(!result)", "only supported as conditions"},
            Case{"(= ?value (builtin::split_list (1 2) 1 (2)))", "(!result)", "only supported as conditions"},
            Case{"(builtin::split_list (builtin::split_list (1 2) 1 (2)) ?a ?b)", "(!result)", "only supported as conditions"},
            Case{"(== (call builtin::split_list) 1)", "(!result)", "only supported as conditions"},
            Case{"", "(builtin::split_list (1 2) 1 (2))", "only supported as conditions"},
            Case{"", "(builtin::deferred !split_list (1 2) 1 (2))", "requires a compound method name"},
            Case{"", "(!builtin::split_list)", "only supported as conditions"}})
        {
            SCOPED_TRACE(Generated);
            const std::string Source = Domain(Test.Condition, Test.Tasks);
            SCOPED_TRACE(Source);
            HTNDiagnosticSink Diagnostics;
            EXPECT_FALSE(Load(Generated, Source, Diagnostics));
            ASSERT_NE(Diagnostics.GetFirstError(), nullptr);
            const auto& Error = *Diagnostics.GetFirstError();
            EXPECT_NE(Error.Message.find(Test.Message), std::string::npos) << Error.Message;
            EXPECT_EQ(Error.FilePath, "Builtins.domain");
            const auto Expected = HTNSourceText(Source).GetPosition(Source.rfind("builtin"));
            EXPECT_EQ(Error.Range.Begin.Line, Expected.Line);
            EXPECT_EQ(Error.Range.Begin.Column, Expected.Column);
        }
}

TEST(HTNBuiltinSyntaxTest, CompilerFrontendAcceptDeferredTargetsAndRejectLegacySyntax)
{
    for (bool Generated : {true})
    {
        HTNDiagnosticSink Diagnostics;
        const std::string Methods = " (:method (later) (b () ((!zero))))"
                                    " (:method (later ?inp_value) (b () ((!one ?inp_value))))";
        std::string Source = Domain("", "(builtin::deferred later) (builtin::deferred later 7) (builtin::deferred Builtins::later 8)");
        Source.insert(Source.size() - 1u, Methods);
        EXPECT_TRUE(Load(Generated, Source, Diagnostics));
        EXPECT_FALSE(Diagnostics.HasErrors());
        EXPECT_FALSE(Load(Generated, Domain("", "(&later)"), Diagnostics));
        ASSERT_NE(Diagnostics.GetFirstError(), nullptr);
        EXPECT_NE(Diagnostics.GetFirstError()->Message.find(HTNLegacyDeferredDiagnostic()), std::string::npos);
        for (const auto Task : {"(&later)", "(builtin::deferred)", "(builtin::deferred !later)",
                               "(builtin::deferred #later)", "(builtin::deferred ?target)"})
        {
            SCOPED_TRACE(Task);
            EXPECT_FALSE(Load(Generated, Domain("", Task), Diagnostics));
            ASSERT_NE(Diagnostics.GetFirstError(), nullptr);
            EXPECT_EQ(Diagnostics.GetFirstError()->FilePath, "Builtins.domain");
            EXPECT_GT(Diagnostics.GetFirstError()->Range.Begin.Line, 0);
            EXPECT_GT(Diagnostics.GetFirstError()->Range.Begin.Column, 0);
        }
    }
}

TEST(HTNBuiltinSyntaxTest, NamespaceIsReservedOnlyForDomainQualification)
{
    for (bool Generated : {true})
    {
        HTNDiagnosticSink Diagnostics;
        EXPECT_FALSE(Load(Generated, "(:domain builtin top_level_domain)", Diagnostics));
        ASSERT_NE(Diagnostics.GetFirstError(), nullptr);
        EXPECT_NE(Diagnostics.GetFirstError()->Message.find("reserved"), std::string::npos);
        EXPECT_EQ(Diagnostics.GetFirstError()->Range.Begin.Column, 10);
        EXPECT_TRUE(Load(Generated,
            Domain("(builtin) (best max) (ordered near)", "(!result builtin best max split_list_front)"), Diagnostics));
    }
}

TEST(HTNBuiltinSyntaxTest, CompilerSeparatesBuiltinIrFromSameNamedFactsAndKeepsSourceText)
{
    const std::string Source = Domain(
        "(split_list_front 42) (builtin::split_list_front (1 2) ?first ?rest)", "(!result ?first ?rest)");
    HTNCompilerDomainLoadResult Loaded;
    HTNDiagnosticSink Diagnostics;
    ASSERT_TRUE(HTNCompilerDomainLoader().LoadFromSource("Builtins.domain", Source, {}, Loaded, Diagnostics));
    const auto& Children = Loaded.Domain.Methods.front()->Branches.front()->Precondition->Children;
    ASSERT_EQ(Children.size(), 2u);
    EXPECT_EQ(Children[0]->Kind, HTNCompilerAST::ConditionKind::Fact);
    EXPECT_EQ(Children[1]->Kind, HTNCompilerAST::ConditionKind::Split);
    EXPECT_EQ(Children[1]->Operator, 1u);
    HTNCompilerIR IR;
    std::string Error;
    ASSERT_TRUE(HTNBuildCompilerIR(Loaded.Domain, Loaded.SourceFiles,
        HTNGeneratedRuntimeBacktrackingSupport::Enabled, IR, Error)) << Error;
    ASSERT_EQ(IR.FactStringIds.size(), 1u);
    EXPECT_EQ(IR.Strings.Values[IR.FactStringIds[0]], "split_list_front");
    EXPECT_TRUE(std::any_of(IR.Conditions.begin(), IR.Conditions.end(), [](const auto& Condition) {
        return Condition.Kind == HTN_CONDITION_BUILTIN_LIST_SPLIT;
    }));
    const auto Path = HTNFileHelpers::MakeAbsolutePath("build/logs/builtin-migration/syntax.generated.c");
    std::filesystem::create_directories(Path.parent_path());
    HTNCCodeGeneratorOptions Options;
    Options.OutputSourcePath = Path.string();
    Options.EntryPointName = "CreateBuiltinProbe";
    Options.SourceFilePath = "Builtins.domain";
    Options.SourceText = Source;
    Options.LinkedSourceFiles = Loaded.SourceFiles;
    ASSERT_TRUE(HTNCCodeGenerator().Generate(Loaded.Domain, Options, Error)) << Error;
    std::ifstream File(Path);
    const std::string C{std::istreambuf_iterator<char>(File), std::istreambuf_iterator<char>()};
    EXPECT_NE(C.find("HTNAtomList_SplitWithAllocator"), std::string::npos);
    EXPECT_NE(C.find("builtin::split_list_front"), std::string::npos);
}

TEST(HTNBuiltinSyntaxTest, ToolingRecognizesNamesAndCompletesAnIncompleteBuiltin)
{
    HTNCompilerToolingModel Model;
    const auto Source = Domain("(builtin::split_list_front (1 2) ?a ?b)");
    Model.Analyze("Builtins.domain", Source);
    EXPECT_TRUE(Model.IsLoaded());
    EXPECT_EQ(Model.GetTokenKind(Source.find("builtin::")), HTNCompilerToolingTokenKind::BuiltinValid);
    HTNCompilerToolingDefinition Definition;
    EXPECT_FALSE(Model.GetDefinitionAtOffset(Source.find("builtin::"), Definition));
    const auto Deferred = Domain("", "(builtin::deferred run)");
    Model.Analyze("Builtins.domain", Deferred);
    EXPECT_TRUE(Model.IsLoaded());
    EXPECT_EQ(Model.GetTokenKind(Deferred.find("builtin::")), HTNCompilerToolingTokenKind::BuiltinValid);
    const auto Incomplete = Domain("(builtin::spl)");
    Model.Analyze("Builtins.domain", Incomplete);
    const auto Candidates = Model.GetAutocompleteCandidates(Incomplete.find("builtin::spl") + 12u);
    ASSERT_EQ(Candidates.size(), 3u);
    EXPECT_EQ(Candidates[0], "builtin::split_list");
    EXPECT_EQ(Model.GetTokenKind(Incomplete.find("builtin::")), HTNCompilerToolingTokenKind::BuiltinInvalid);
}

class HTNBuiltinRuntimeTest : public testing::TestWithParam<bool> {};

TEST_P(HTNBuiltinRuntimeTest, QualifiedBuiltinsCoexistWithFactsAxiomsMethodsCalltermsAndSymbols)
{
    const auto* Definition = GetParam() ? CreateBuiltinNamespaceHTN_GetDefinition() : CreateBuiltinNamespaceNoneHTN_GetDefinition();
    HTNDatabaseHook Database;
    HTNCallTermRegistry Registry;
    Registry.Bind("split_list_back", [](const HTNCallTermArguments&) { return HTNAtomOwner(true); });
    HTNPlannerHook Hook(Database.GetWorldState(), Registry);
    ASSERT_TRUE(Hook.SetGeneratedPlannerDefinition(Definition));
    Database.GetWorldState().SetFactRegistry(&Hook.GetFactRegistry());
    HTNGeneratedPlannerContext Context{};
    Context.world_state = &Database.GetWorldState();
    Context.callterm_binding_context = &Hook.GetCallTermBindingContext();
    Context.prepared_storage = Hook.GetGeneratedPreparedStorage();
    Context.backtracking_mode = HTN_BACKTRACKING_ALL;
    Context.callterm_error_policy = HTNCallTermErrorPolicy::FailSilently;
    Context.execution_storage = ::operator new(Definition->execution_storage_size);
    ASSERT_TRUE(Definition->initialize_execution_storage(Context.execution_storage));
    HTNAtomOwner Call(HTNAtom::sCreateCall(HtnSymbol::sGetSymbol("run"))), Plan;
    EXPECT_NE(Definition->decompose_call(&Context, Call.Get(), 1, Plan.Get()), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_TRUE(Database.GetWorldState().WriteFact(HtnSymbol::sGetSymbol("split_list"), 7));
    EXPECT_TRUE(Database.GetWorldState().WriteFact(HtnSymbol::sGetSymbol("split_list_front"), 8));
    EXPECT_TRUE(Database.GetWorldState().WriteFact(HtnSymbol::sGetSymbol("split_list_front"), 1, 2, 3));
    EXPECT_TRUE(Database.GetWorldState().WriteFact(HtnSymbol::sGetSymbol("split_list_back"), 9));
#ifdef HTN_DEBUG_DECOMPOSITION
    HTNGeneratedDebugger Debugger;
    Debugger.SetEnabled(true);
    Context.debugger = &Debugger;
#endif
    EXPECT_EQ(Definition->decompose_call(&Context, Call.Get(), 1, Plan.Get()), HTN_DECOMPOSITION_SUCCEEDED);
    const std::string Text = HTNAtomToString(*Plan.Get(), true);
    EXPECT_NE(Text.find("10 (20) 30 split_list split_list_front split_list_back builtin best max"), std::string::npos) << Text;
    EXPECT_NE(Text.find("ordinary_method"), std::string::npos) << Text;
    EXPECT_EQ(HTNAtom_GetListSize(Plan.Get()), 3);
    const auto* DeferredStep = HTNAtom_GetListElement(Plan.Get(), 2u);
    EXPECT_TRUE(HTNIsDeferredCallHead(HTNGetCallHead(DeferredStep)));
#ifdef HTN_DEBUG_DECOMPOSITION
    if (GetParam())
    {
        uint32_t Splits = 0;
        for (const auto& Node : Debugger.GetNodes())
            if (Node.Kind == HTNGeneratedDebugger::NodeKind::BuiltinListSplit)
            {
                ++Splits;
                EXPECT_EQ(Node.DisplayName.find("(builtin::"), 0u);
                EXPECT_EQ(Node.DisplayName.back(), ')');
                EXPECT_GT(Node.Source.Line, 0u);
            }
        EXPECT_GE(Splits, 3u);
        EXPECT_TRUE(std::any_of(Debugger.GetNodes().begin(), Debugger.GetNodes().end(), [](const auto& Node) {
            return Node.DisplayName == "(builtin::deferred split_list_front)";
        }));
    }
    else EXPECT_TRUE(Debugger.GetNodes().empty());
#endif
    if (DeferredStep)
    {
        HTNAtomOwner DeferredCall = HTNMakeCallFromDeferredPlanStep(HTNAtomOwner(*DeferredStep));
        HTNAtomOwner DeferredPlan;
        EXPECT_EQ(Definition->decompose_call(&Context, DeferredCall.Get(), 0, DeferredPlan.Get()), HTN_DECOMPOSITION_SUCCEEDED);
        EXPECT_EQ(HTNAtomToString(*DeferredPlan.Get(), true), "((!ordinary_method))");
    }
    Definition->destroy_execution_storage(Context.execution_storage);
    ::operator delete(Context.execution_storage);
}

INSTANTIATE_TEST_SUITE_P(Instrumentation, HTNBuiltinRuntimeTest, testing::Bool());
}

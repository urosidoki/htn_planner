// Copyright (c) 2026 Jose Antonio Escribano. All rights reserved.

#include "Core/HTNAtomListAllocator.h"
#include "Core/HTNBuiltinNumeric.h"
#include "Core/HTNCallTermBinding.h"
#include "Core/HTNTask.h"
#include "Hook/HTNDatabaseHook.h"
#include "Hook/HTNPlannerHook.h"
#include "Hook/HTNPlanningUnit.h"
#include "Translator/HTNGeneratedPlanner.h"
#ifdef HTN_DEBUG_DECOMPOSITION
#include "Translator/HTNGeneratedDebugger.h"
#endif

#include "gtest/gtest.h"

#include <format>

extern "C" const HTNGeneratedPlannerDefinition* CreateNativeObjectReferencesHTN_GetDefinition(void);

namespace NativeObjectTest
{
inline constexpr int EntityTag = 1;
inline constexpr int OtherTag = 2;

struct Entity
{
    bool Available;
    int Checks = 0;
    int Lookups = 0;

    static Entity* Missing() { return nullptr; }

    static Entity* Identity(Entity* inEntity)
    {
        ++inEntity->Lookups;
        return inEntity;
    }

    static bool IsAvailable(Entity* inEntity)
    {
        ++inEntity->Checks;
        return inEntity->Available;
    }
};
}

template<>
struct HTNTypeTraits<NativeObjectTest::Entity*> : HTNTypeTraits<HTNObjectReference>
{
    static constexpr const char* Name = "Entity*";
};

template<>
struct HTNTypeConverter<NativeObjectTest::Entity*> : HTNObjectPointerConverter<NativeObjectTest::Entity, &NativeObjectTest::EntityTag> {};

TEST(HTNNativeObjectReferencesTest, Generated)
{
    using namespace NativeObjectTest;
    Entity Owner{true}, Rejected{false}, Selected{true};
    int Reports = 0;
    HTNDatabaseHook Database;
    HTNCallTermRegistry Registry;
    HTN_CALLTERM_BIND(Registry, "identity", Entity, Identity);
    HTN_CALLTERM_BIND(Registry, "available", Entity, IsAvailable);
    auto& World = Database.GetWorldState();
    HTNPlannerHook Hook(World, Registry);
    ASSERT_TRUE(Hook.SetGeneratedPlannerDefinition(CreateNativeObjectReferencesHTN_GetDefinition()));
    World.SetFactRegistry(&Hook.GetFactRegistry());
    const auto* Candidate = HtnSymbol::sGetSymbol("candidate");
    const auto* Select = HtnSymbol::sGetSymbol("select_target");
#ifdef HTN_DEBUG_DECOMPOSITION
    HTNGeneratedDebugger Debugger;
#endif
    HTNPlanningUnit Unit(Database, Hook, Select);
#ifdef HTN_DEBUG_DECOMPOSITION
    Debugger.SetEnabled(true);
    Unit.SetGeneratedDebugger(&Debugger);
#endif
    Unit.SetBacktrackingMode(HTN_BACKTRACKING_ALL);
    Unit.SetClientContext(&Reports);
    Unit.GetExecutionContext().CallTermErrorPolicy = HTNCallTermErrorPolicy::Report;
    Unit.GetExecutionContext().CallTermErrorCallback = [](void* inContext, const HTNCallTermErrorInfo* inInfo) {
        ++*static_cast<int*>(inContext);
        EXPECT_STREQ(inInfo->Name, "identity");
        EXPECT_EQ(inInfo->Reason, HTNCallTermErrorReason::ArgumentConversionFailed);
        EXPECT_EQ(inInfo->ArgumentIndex, 0u);
        EXPECT_EQ(inInfo->ActualAtomType, static_cast<uint32_t>(HTN_ATOM_TYPE_OBJECT));
        EXPECT_STREQ(inInfo->ExpectedTypeName, "Entity*");
    };

    // Skip another owner's row, reject the first match and retry with fresh axiom output.
    ASSERT_TRUE(World.WriteFact(Candidate, &Selected, &Owner));
    ASSERT_TRUE(World.WriteFact(Candidate, HTNObjectReference{&Owner, &OtherTag}, &Owner));
    ASSERT_TRUE(World.WriteFact(Candidate, &Owner, &Rejected));
    ASSERT_TRUE(World.WriteFact(Candidate, &Owner, &Selected));
    ASSERT_EQ(Unit.DecomposeTopLevelMethod(Select, &Owner), HTN_DECOMPOSITION_SUCCEEDED);
    EXPECT_EQ(Owner.Lookups, 0);
    EXPECT_EQ(Rejected.Checks, 1);
    EXPECT_EQ(Selected.Checks, 1);
    ASSERT_EQ(Unit.GetCurrentPlan().size(), 2u);
    const HTNAtomOwner First = Unit.GetCurrentPlan().front();
    EXPECT_EQ(HTNGetTaskHead(First), HtnSymbol::sGetSymbol("!selected"));
    EXPECT_EQ(HTNGetPlanStepKind(Unit.GetCurrentPlan().back()), HTNPlanStepKind::DeferredCall);

#ifdef HTN_DEBUG_DECOMPOSITION
    bool Captured = false;
    for (const auto& Node : Debugger.GetNodes())
        for (const auto& Binding : Node.VariablesAfter)
            if (Binding.Value.IsType<HTNObjectReference>() &&
                Binding.Value.GetValue<HTNObjectReference>().object == &Selected)
            {
                Captured = true;
                EXPECT_EQ(Binding.Value.GetValue<HTNObjectReference>().type, &EntityTag);
            }
    EXPECT_TRUE(Captured);
#endif
    World.RemoveAllFacts();
    Unit.CompleteCurrentPrimitiveTask();
    ASSERT_EQ(Unit.ResolveCurrentPrimitiveTask(), HTNPrimitiveTaskResolution::TaskReady);
    ASSERT_NE(Unit.GetCurrentPrimitiveTask(), nullptr);
    const auto& Deferred = *Unit.GetCurrentPrimitiveTask();
    EXPECT_EQ(HTNGetTaskHead(Deferred), HtnSymbol::sGetSymbol("!inspect"));
    ASSERT_EQ(HTNGetTaskArgumentCount(Deferred), 1u);
    Entity* Result = nullptr;
    ASSERT_TRUE(HTNTryParseType(HTNGetTaskArgument(Deferred, 0u), Result));
    EXPECT_EQ(Result, &Selected);
    EXPECT_EQ(Selected.Checks, 2);
    EXPECT_EQ(Reports, 0);

    // Keep the address identical. Only the foreign descriptor should prevent invocation.
    Unit.ClearCurrentPlan();
    ASSERT_TRUE(World.WriteFact(Candidate, &Owner, HTNObjectReference{&Selected, &OtherTag}));
    EXPECT_EQ(Unit.DecomposeTopLevelMethod(Select, &Owner), HTN_DECOMPOSITION_NO_PLAN);
    EXPECT_EQ(Reports, 1);
    EXPECT_EQ(Selected.Lookups, 1);
    EXPECT_TRUE(Unit.GetCurrentPlan().empty());

    // A copied task survives a new decomposition while its client objects remain alive.
    ASSERT_EQ(HTNGetTaskArgumentCount(First), 2u);
    ASSERT_TRUE(HTNTryParseType(HTNGetTaskArgument(First, 0u), Result));
    EXPECT_EQ(Result, &Owner);
    ASSERT_TRUE(HTNTryParseType(HTNGetTaskArgument(First, 1u), Result));
    EXPECT_EQ(Result, &Selected);
}

TEST(HTNNativeObjectReferencesTest, IdentityCopyMoveAndOpaqueDisplay)
{
    using namespace NativeObjectTest;
    static_assert(!std::is_constructible_v<HTNAtomOwner, Entity*>);
    static_assert(!std::is_assignable_v<HTNAtomOwner&, Entity*>);
    static_assert(std::is_trivially_copyable_v<HTNObjectReference>);
    static_assert(sizeof(HTNObjectReference) == 2 * sizeof(void*));
    static_assert(sizeof(void*) != 8 || (sizeof(HTNAtom) == 40 && alignof(HTNAtom) == 8 && sizeof(HTNAtomNode) == 56));

    Entity First{true}, Second{true};
    const HTNAtomOwner Original(HTNObjectReference{&First, &EntityTag});
    HTNAtomOwner Copy = Original;
    HTNAtomOwner Moved = std::move(Copy);
    EXPECT_FALSE(Copy.IsBound());
    EXPECT_EQ(Original, Moved);
    EXPECT_NE(Original, HTNAtomOwner(HTNObjectReference{&First, &OtherTag}));
    EXPECT_NE(Original, HTNAtomOwner(HTNObjectReference{&Second, &EntityTag}));
    EXPECT_NE(Original, HTNAtomOwner(true));
    EXPECT_EQ(Original.ToString(false), std::format("<object {} type {}>", static_cast<void*>(&First),
                                                  static_cast<const void*>(&EntityTag)));
    double Score = 0;
    EXPECT_FALSE(HTNBuiltin_TryNumber(Original.Get(), &Score));
    Moved.Unbind();
    Entity* Parsed = nullptr;
    ASSERT_TRUE(HTNTryParseType(Original, Parsed));
    EXPECT_EQ(Parsed, &First);
}

TEST(HTNNativeObjectReferencesTest, InvalidReferencesAreTransactional)
{
    using namespace NativeObjectTest;
    Entity Target{true};
    HTNAtomOwner Value("existing owned string value");
    Entity* Null = nullptr;
    EXPECT_FALSE(HTNTryToAtom(Null, Value));
    EXPECT_FALSE(HTNTryToAtom(HTNObjectReference{&Target, nullptr}, Value));
    EXPECT_EQ(Value.GetString(), "existing owned string value");
    const auto* Fact = HtnSymbol::sGetSymbol("candidate");
    HTNFactRegistry Registry;
    Registry.Register(Fact);
    HTNWorldState World;
    World.SetFactRegistry(&Registry);
    EXPECT_FALSE(World.WriteFact(Fact, &Target, Null));
    EXPECT_EQ(World.GetFactArgumentsCollectionSize("candidate", 2), 0u);
    HTNAtomOwner InvalidCall(HTNAtom::sCreateCall(Fact, HTNObjectReference{nullptr, &EntityTag}));
    EXPECT_FALSE(InvalidCall.IsBound());
    ASSERT_TRUE(HTNAtom_SetObject(Value.Get(), {&Target, &OtherTag}));
    Entity* Parsed = nullptr;
    EXPECT_FALSE(HTNTryParseType(Value, Parsed));
    EXPECT_EQ(Parsed, nullptr);
}

TEST(HTNNativeObjectReferencesTest, NestedListCopiesOwnNodesAndBorrowObjects)
{
    using namespace NativeObjectTest;
    Entity Target{true};
    HTNPooledAtomListAllocator Pool(2);
    HTNAtomOwner Copy;
    {
        HTNAtomOwner Inner(HTNAtomListOwner{HTNObjectReference{&Target, &EntityTag}});
        HTNAtomOwner Outer(HTNAtomListOwner{Inner});
        ASSERT_TRUE(HTNAtom_AssignCopyWithAllocator(Copy.Get(), Outer.Get(), &Pool));
        EXPECT_EQ(Outer, Copy);
    }
    EXPECT_EQ(Pool.GetAllocatedNodeCount(), 2u);
    Entity* Parsed = nullptr;
    ASSERT_TRUE(HTNTryParseType(HTNAtomGetListElement(Copy.GetListElement(0), 0), Parsed));
    EXPECT_EQ(Parsed, &Target);
    Copy.Unbind();
    EXPECT_EQ(Pool.GetAllocatedNodeCount(), 0u);
}

TEST(HTNNativeObjectReferencesTest, NullReturnReportsOnceAndCanFailSilently)
{
    HTNCallTermRegistry Registry;
    HTN_CALLTERM_BIND(Registry, "missing_target", NativeObjectTest::Entity, Missing);
    int Reports = 0;
    HTNPlannerExecutionContext Execution{};
    Execution.ClientContext = &Reports;
    Execution.CallTermErrorPolicy = HTNCallTermErrorPolicy::Report;
    Execution.CallTermErrorCallback = [](void* inContext, const HTNCallTermErrorInfo* inInfo) {
        ++*static_cast<int*>(inContext);
        EXPECT_EQ(inInfo->Reason, HTNCallTermErrorReason::ReturnConversionFailed);
        EXPECT_STREQ(inInfo->ExpectedTypeName, "Entity*");
    };
    const HTNCallTermArguments Empty(nullptr, 0u);
    EXPECT_FALSE(Registry.Execute("missing_target", Execution, Empty).IsBound());
    EXPECT_EQ(Reports, 1);
    Execution.CallTermErrorPolicy = HTNCallTermErrorPolicy::FailSilently;
    EXPECT_FALSE(Registry.Execute("missing_target", Execution, Empty).IsBound());
    EXPECT_EQ(Reports, 1);
}

// Copyright (c) 2026 Jose Antonio Escribano joseantonioescribanoayllon@gmail.com
#include "HTNPlanner.h"
#include "Translator/HTNGeneratedDebugger.h"
#include "Translator/HTNGeneratedProfiling.h"
#include "Translator/HTNRuntimeBridge.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <new>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
using Module = HMODULE;
static Module Open(const char* Path) { return LoadLibraryExA(Path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32); }
static auto Symbol(Module Value, const char* Name) { return GetProcAddress(Value, Name); }
static void Close(Module Value) { FreeLibrary(Value); }
#else
#include <dlfcn.h>
using Module = void*;
static Module Open(const char* Path) { return dlopen(Path, RTLD_NOW | RTLD_LOCAL); }
static auto Symbol(Module Value, const char* Name) { return dlsym(Value, Name); }
static void Close(Module Value) { dlclose(Value); }
#endif

#define CHECK(Expression) do { if (!(Expression)) { std::fprintf(stderr, "Failed: %s (line %d)\n", #Expression, __LINE__); Valid = false; } } while (0)

static bool Run(const HTNGeneratedPlannerDefinition* Definition)
{
    bool Valid = true;
    HTNFactRegistry Facts;
    HTNWorldState World;
    World.SetFactRegistry(&Facts);
    HTNCallTermRegistry Registry;
    unsigned Invocations = 0u;
    std::atomic<unsigned> Work{0u};
    Registry.Bind("work", [&](const HTNCallTermArguments& Arguments) {
        ++Invocations;
        for (unsigned I = 0u; I < 1000u; ++I) Work.fetch_add(I, std::memory_order_relaxed);
        return HTNAtomGetValue<int32>(Arguments[0]) == 2;
    });
    Registry.Bind("inner", [&](const HTNCallTermArguments&) { ++Invocations; return 7; });
    Registry.Bind("outer", [&](const HTNCallTermArguments& Arguments) { ++Invocations; return HTNAtomGetValue<int32>(Arguments[0]); });
    HTNCallTermBindingContext Bindings(Registry);
    Facts.Register(HtnSymbol::sGetSymbol("candidate"));
    CHECK(World.WriteFact(HtnSymbol::sGetSymbol("candidate"), 1));
    CHECK(World.WriteFact(HtnSymbol::sGetSymbol("candidate"), 2));
    void* Prepared = ::operator new(Definition->prepared_storage_size, std::nothrow);
    void* Execution = ::operator new(Definition->execution_storage_size, std::nothrow);
    const bool PreparedReady = Prepared && Definition->initialize_prepared_storage(Prepared);
    const bool ExecutionReady = Execution && Definition->initialize_execution_storage(Execution);
    CHECK(PreparedReady && ExecutionReady);
    if (PreparedReady && ExecutionReady)
    {
        HTNGeneratedPlannerContext Context{};
        Context.world_state = &World;
        Context.callterm_binding_context = &Bindings;
        Context.prepared_storage = Prepared;
        Context.execution_storage = Execution;
        Context.backtracking_mode = HTN_BACKTRACKING_ALL;
        Context.callterm_error_policy = HTNCallTermErrorPolicy::FailSilently;
#ifdef HTN_DEBUG_DECOMPOSITION
        HTNGeneratedDebugger Debugger;
        Debugger.SetEnabled(true);
        Context.debugger = &Debugger;
#endif
        HTNGeneratedProfilingState* Profiling = nullptr;
#ifdef HTN_GENERATED_EXECUTION_PROFILING
        Profiling = Definition->get_execution_profiling(Execution);
        CHECK(Profiling != nullptr);
#endif
        HTNGeneratedProfiling_SetEnabled(Profiling, 1);
        const auto Execute = [&](const char* Method, bool Public, unsigned ExpectedCalls, HTNDecompositionStatus ExpectedStatus) {
            HTNGeneratedProfiling_ResetProfile(Profiling);
#ifdef HTN_DEBUG_DECOMPOSITION
            Debugger.Reset();
#endif
            Invocations = 0u;
            HTNAtomOwner Call(HTNAtom::sCreateCall(HtnSymbol::sGetSymbol(Method))), Plan;
            CHECK(Definition->decompose_call(&Context, Call.Get(), Public, Plan.Get()) == ExpectedStatus);
            CHECK(Invocations == ExpectedCalls);
#ifdef HTN_GENERATED_EXECUTION_PROFILING
            HTNGeneratedStructuralCounters Counters{};
            CHECK(HTNGeneratedProfiling_GetStructuralCounters(Profiling, &Counters));
            CHECK(Counters.calls[HTN_GENERATED_PROFILE_CALLTERM] == ExpectedCalls);
#endif
            HTNGeneratedProfileSample Sample{};
            const bool Available = HTNGeneratedProfiling_GetProfileSample(Profiling, HTN_GENERATED_PROFILE_CALLTERM, &Sample) != 0;
#ifdef HTN_PROFILE_DETAILED
            CHECK(Available);
            CHECK(Sample.calls == ExpectedCalls);
            CHECK(ExpectedCalls ? Sample.nanoseconds > 0u : Sample.nanoseconds == 0u);
            CHECK(Sample.self_nanoseconds <= Sample.nanoseconds);
#else
            CHECK(!Available && Sample.calls == 0u && Sample.nanoseconds == 0u);
#endif
#ifdef HTN_DEBUG_DECOMPOSITION
            CHECK(!Debugger.GetNodes().empty());
            if (std::strcmp(Method, "run") == 0)
            {
                bool FoundBinding = false;
                for (const auto& Node : Debugger.GetNodes())
                    for (const auto& Variable : Node.VariablesAfter)
                        if (Variable.Name == "value" && Variable.Value.ToString(true) == "2") FoundBinding = true;
                CHECK(FoundBinding);
            }
#endif
        };
        Execute("run", true, 2u, HTN_DECOMPOSITION_SUCCEEDED);
        Execute("run", true, 2u, HTN_DECOMPOSITION_SUCCEEDED); // explicit reset prevents accumulation
        Execute("no_calls", true, 0u, HTN_DECOMPOSITION_SUCCEEDED);
        Execute("failed", true, 1u, HTN_DECOMPOSITION_NO_PLAN);
        Execute("nested", true, 2u, HTN_DECOMPOSITION_SUCCEEDED);
        Execute("deferred", true, 0u, HTN_DECOMPOSITION_SUCCEEDED);
        Execute("later", false, 1u, HTN_DECOMPOSITION_SUCCEEDED);
        HTNGeneratedProfiling_SetEnabled(Profiling, 0);
        HTNGeneratedProfileSample Disabled{};
        CHECK(!HTNGeneratedProfiling_GetProfileSample(Profiling, HTN_GENERATED_PROFILE_CALLTERM, &Disabled));
    }
    if (ExecutionReady) Definition->destroy_execution_storage(Execution);
    if (PreparedReady) Definition->destroy_prepared_storage(Prepared);
    ::operator delete(Execution);
    ::operator delete(Prepared);
    return Valid;
}

int main(int argc, char** argv)
{
    if (argc < 3) return 1;
    Module Bridge = Open(argv[2]);
    if (!Bridge) return 2;
    auto Bind = reinterpret_cast<HTNRuntimeBridgeBindFn>(Symbol(Bridge, "HTNRuntimeBridge_Bind"));
    const auto API = HTNCreateHostRuntimeAPI();
    if (!Bind || !Bind(&API)) { Close(Bridge); return 3; }
    Module Domain = Open(argv[1]);
    if (!Domain) { Close(Bridge); return 4; }
    auto GetDefinition = reinterpret_cast<const HTNGeneratedPlannerDefinition*(*)()>(Symbol(Domain, "CreateProfilingConsumerHTN_GetDefinition"));
    const bool Compatible = GetDefinition && HTNGeneratedPlanner_ValidateDefinition(GetDefinition());
    const bool ExpectMismatch = argc == 4 && std::strcmp(argv[3], "--expect-incompatible") == 0;
    const bool Valid = ExpectMismatch ? GetDefinition && !Compatible : Compatible && Run(GetDefinition());
    Close(Domain);
    Close(Bridge);
    std::puts(Valid ? "Profiling/debugger dynamic consumer: PASS" : "Profiling/debugger dynamic consumer: FAIL");
    return Valid ? 0 : 5;
}

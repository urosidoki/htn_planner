# Detailed callterm timings with the generated debugger

The optional optimized SDK variants are:

| Platform | Variant | C/C++ runtime |
| --- | --- | --- |
| Windows | `StaticReleaseProfileDetailedInstrumented` | MSVC /MT |
| Windows | `DynamicReleaseProfileDetailedInstrumented` | MSVC /MD |
| Linux | `ReleaseProfileDetailedInstrumented` | libstdc++, normal release ABI |

They define `HTN_PROFILE_DETAILED`, `HTN_DEBUG_DECOMPOSITION` and
`HTN_GENERATED_EXECUTION_PROFILING`, with full optimization and symbols. Existing
Plain/Instrumented variants retain their existing options. The development
configuration `ProfileDetailed` alone does **not** include the debugger; the
additional execution-profiling option also does not imply debugger support.

For the development solution, explicitly opt in to both facilities:

```powershell
ThirdParty/premake/bin/premake5.exe --profile-detailed-debugger --generated-execution-profiling --runtime-backtracking-support=enabled vs2022
```

Build `HTNTest` and `HTNDemo` in `ProfileDetailed`. This enables the same three
features together; without `--profile-detailed-debugger`, the development
configuration retains its usual debugger-free behavior. On the builtin selection
branch, the combined tests cover callterm timing while inspecting candidates and
compare the two 64-event queries with temporal profiling and debugger capture
toggled separately. Timings with both disabled still come from an instrumented
binary with structural counters; they are not a Plain shipping baseline.

## Engine CMake mapping

```cmake
# Set these before find_package. ProfileDetailed must be one of the engine's
# CMAKE_CONFIGURATION_TYPES (or CMAKE_BUILD_TYPE for a single-config generator).
set(HTN_VARIANT_DEBUG StaticDebugInstrumented)
set(HTN_VARIANT_RELEASENOOPTIMIZATIONS StaticReleaseInstrumented)
set(HTN_VARIANT_PROFILE StaticReleasePlain)
set(HTN_VARIANT_RELEASE StaticReleasePlain)
set(HTN_VARIANT_SUBMISSION StaticReleasePlain)
set(HTN_VARIANT_PROFILEDETAILED StaticReleaseProfileDetailedInstrumented)
find_package(HTN CONFIG REQUIRED)
target_link_libraries(Engine PRIVATE HTN::HTNIntegration)
htn_configure_target(Engine)

# Apply the SAME selected variant/defines/runtime to generated domain targets.
target_link_libraries(DomainModule PRIVATE HTN::HTNRuntimeBridge)
htn_configure_target(DomainModule)
```

Use Dynamic variants consistently if the engine uses /MD. `Static`/`Dynamic`
here select the CRT, not whether generated domains can be DLLs. The framework
and integration libraries remain static; HTNRuntimeBridge is a DLL/shared library.
Do not add conflicting defines manually. CMake compiles a per-target ABI contract;
the detailed combination also has distinct planner and bridge ABI identifiers.
The host must validate the domain definition and bind the bridge before execution.
Generated domains compiled without temporal profiling are rejected by a detailed
host, even if debugger and execution-counter flags otherwise match.

Compile domains for the selected variant and rebuild host/domain/bridge together.
The new detailed ABI identifiers distinguish feature availability; existing
variant identifiers, the atom format and planner context layout are unchanged.

## Per-decomposition enable, reset, read

After initializing execution storage and filling the normal context fields:

```cpp
auto* profiling = definition->get_execution_profiling(context.execution_storage);
HTNGeneratedProfiling_SetEnabled(profiling, 1);
HTNGeneratedDebugger debugger;
debugger.SetEnabled(true);
context.debugger = &debugger;

// Immediately before EVERY top-level or deferred decomposition:
HTNGeneratedProfiling_ResetProfile(profiling);
debugger.Reset();
const auto begin = std::chrono::steady_clock::now();
const auto status = definition->decompose_call(&context, call, isTopLevel, plan);
const auto elapsed = std::chrono::steady_clock::now() - begin;
const auto totalNs = std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();

HTNGeneratedProfileSample sample{};
const bool available = HTNGeneratedProfiling_GetProfileSample(
    profiling, HTN_GENERATED_PROFILE_CALLTERM, &sample) != 0;
if (available) {
    const auto calltermNs = sample.nanoseconds;
    const auto remainderNs = std::max<int64_t>(0, totalNs - static_cast<int64_t>(calltermNs));
    // Display: total decomposition, callterm dispatch, remainder INCLUDING debugger.
    // sample.calls counts dispatcher attempts, including failed attempts.
}
```

The state is owned by execution storage; do not destroy it independently. Do not
reset while decomposition is running. Each concurrent planner needs independent
execution storage, profiling state and debugger. Same-instance reentrant execution
is unsupported; callbacks must not decompose again using that same storage/state.

`ResetExecution`, called by generated entry preparation, resets structural counters
and active frames; it does **not** clear temporal buckets. Call `ResetProfile`
explicitly per decomposition, or deliberately accumulate several calls. Enablement
survives resets. `GetProfileSample` returns false and zeroes the sample if timing
is not compiled in, disabled, or the state/category is invalid. An enabled detailed
state with no callterms returns true with calls/time zero. Keep that availability
flag separate from numeric zero in the engine UI.

## What CALLTERM measures

The emitted CALLTERM span surrounds `InvokeGeneratedCallTermWithSource`. It
includes registry/binding/instance dispatch, typed argument conversion performed
by the binding, callback execution, return conversion, transfer of the returned
atom and dispatcher error reporting. It is **not callback-only time**. Evaluating
argument expressions before invoking the dispatcher is outside that span. A
task-call span can also include constructing its source descriptor. Copies into
the planner's owning-list allocator after dispatch and normal debugger capture
are outside the span. Client code invoked by dispatch, including its error
callback and any client profiling, is inside it.

All real generated dispatch attempts are counted, including attempts rejected
during backtracking, callback false/unbound results and missing callterm attempts.
Therefore calls is not necessarily the number of callbacks actually entered.
Generated nested expressions evaluate inner callterms before dispatching the
outer callterm: their CALLTERM spans are sequential and their times can be summed
without double counting. The integration consumer verifies two calls for an
inner/outer expression. Do not sum inclusive times across profiler categories:
their hierarchical spans overlap. `self_nanoseconds` subtracts all child spans,
not just nested callterm spans. Independent planners invoked from a callback
produce separate measurements; do not aggregate them with the parent's inclusive
callback time as if they were independent wall-clock costs.

## Debugger and profiler overhead

The external total covers preparation, planner execution, callterms, generated
debugger event dispatch/capture, profiling instrumentation and allocations during
the call. Rendering the debugger afterwards is outside the measured total.
Total minus CALLTERM is the **non-callterm remainder including instrumentation**,
not "pure planner". There is no clean callback-only or debugger-free time derived
from that subtraction. Capture counters/timers are useful diagnostics but do not
remove allocation, scheduling, clock or cache perturbation exactly. For a shipping
baseline, measure the Plain variant in a separate comparable run. For less
instrumentation keep using the existing Profile/Plain configurations.

Translator `--instrumentation=none` removes the emitted profiling/debug hooks.
Use the normal/full instrumented output for this diagnostic variant. A valid ABI
alone does not reconstruct hooks deliberately stripped from generated source.

The packaged ProfilingConsumer loads a bridge-only generated DLL and checks
timings, counts/reset, no-call availability, failed/backtracking/deferred/nested
calls and debugger bindings in the same execution. It runs on all variants and
expects timing to be unavailable on non-detailed builds. It checks positive time
for actual measurable work, not an arbitrary timing threshold.

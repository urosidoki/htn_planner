# Event selection: backtracking versus best

Select **EventSelectionPerformanceDemo** in HTNDemo's Domain Runner and set
**Backtracking** to **All**. The domain has two top-level entry points:

- `react_to_events_backtracking` calls an axiom that enumerates an event and
  rejects it if another event with a larger timestamp exists.
- `react_to_events_best` calls an axiom containing `builtin::best max` over
  those same events. Its three output parameters propagate type, ID and timestamp
  to the method.

Both methods then resolve the event position and agent position, calculate age,
and generate the same plan through compound reaction and approach methods.
There are no callterms or external side effects during decomposition.

## World states

`event_selection_performance_demo_ascending` and
`event_selection_performance_demo_descending` contain exactly 64 `event` rows,
one position for each event, and the controlled agent's ID and position. The
timestamp ranges from 0 to 63; only insertion order differs. The unique winner
is `alarm event_63`, timestamp 63. Its position is `(63 0 0)`, beyond the
`near` tolerance of 5, so the plan includes movement before investigation.

## Detailed profiling with debugger capture

Generate the development solution with:

```powershell
ThirdParty/premake/bin/premake5.exe --profile-detailed-debugger --generated-execution-profiling --runtime-backtracking-support=enabled vs2022
```

Build HTNTest and HTNDemo in `ProfileDetailed`. Run the focused tests with
`HTNTest` as the working directory (the test file helpers resolve its parent):

```powershell
Push-Location HTNTest
../bin/ProfileDetailed-windows-x86_64/HTNTest/HTNTest.exe --gtest_filter="*BuiltinSelection*:*EventSelectionDemo*"
Pop-Location
```

`Compare64EventsWithTemporalProfilingAndDebugger` compares both queries for both
insertion orders, with reused execution storage and three runtime modes:
profiling/debugger disabled, temporal profiling only, and temporal profiling plus
debugger capture. Each case has one warmup and ten measured decompositions; it
prints the median wall time, fact rows tested and captured nodes. It verifies
identical plans and all 64 candidate bindings in the captured best query. No
timing threshold is asserted.

The disabled mode still executes an instrumented binary with structural counters,
so it is not a Plain shipping baseline. This domain has no callterms: an enabled
CALLTERM sample must be available with zero calls/time. The separate
`HTNBuiltinSelectionProfilingTest` exercises four scoring callbacks and two
continuation attempts while retaining candidate/alternative inspection, then
verifies reset and a zero-call query. See [timing semantics](DETAILED_PROFILING.md)
before interpreting total-minus-callterm as a planner cost.

### Development measurements before public export, 2026-10-12

Windows x64, MSVC v143, optimized ProfileDetailed with temporal profiling,
execution counters and decomposition debugging compiled in. The focused suite
passed all 57 tests. Evidence: `build/logs/builtin-detailed/build.log` and
`build/logs/builtin-detailed/tests-correct-cwd.log`.

Median wall time in microseconds (one warmup, ten measured decompositions):

| Event order | Temporal profiling | Debugger capture | Backtracking | Best |
| --- | --- | --- | ---: | ---: |
| Ascending | Off | Off | 243.350 | 36.200 |
| Ascending | On | Off | 882.200 | 53.350 |
| Ascending | On | On | 5953.050 | 167.100 |
| Descending | Off | Off | 13.400 | 13.200 |
| Descending | On | Off | 35.800 | 30.800 |
| Descending | On | On | 239.950 | 130.100 |

Ascending insertion tested 2,273 fact rows with backtracking versus 130 with best;
descending insertion tested 68 versus 67. These totals include subsequent position
lookups, whose scan length also depends on insertion order. Best enumerates the
64 event candidates once in both cases. With debugger capture, ascending recorded
4,509 nodes versus 96, and descending recorded 162 versus 96. All four query/order
combinations produced the same complete plan, and both best traces retained all
64 candidates with bindings.

The favorable descending order makes classic selection almost as cheap as best
with temporal profiling and capture disabled. Instrumentation amplifies the cost
of the much larger ascending traversal: the captured-mode difference is not a
debugger-free planner speedup. These local samples are diagnostic observations,
not timing guarantees or asserted performance thresholds.

Expected plan for either method and either state:

```lisp
(!begin_plan react_to_event event_63)
(!record_selection alarm event_63 63 37)
(!face_event event_63 (63 0 0))
(!raise_alert npc event_63)
(!move_to_event npc (63 0 0))
(!investigate_here npc (63 0 0))
(!remember_event npc event_63 63)
(!end_plan)
```

## Compare performance

1. Use **Run Both & Compare** to verify the plan and inspect the axiom outputs
   and candidate alternatives in DebugInstrumented.
2. For timing, use a Release build and select one method and one world state.
3. Press **Benchmark Generated (100 runs)**, then repeat with the other method
   on the same state. This benchmark disables the debugger and reuses execution
   storage. Keep Backtracking Mode set to All.
4. Repeat for the other insertion order.

The classical query can scan the event table repeatedly. With ascending
timestamps it rejects many candidates before reaching the winner. With
descending timestamps it finds the maximum first and only checks that no larger
timestamp exists. `best` enumerates the events once, but stores selected bindings;
it is not guaranteed to beat the favorable descending case. These queries are
equivalent here because the maximum is unique and there is no downstream filter
that rejects the winner.

The integration tests compare both generated queries against exact complete
plans for both states. A separate observational timing test performs a warmup and 100 generated
decompositions per method/state, with prepared data and execution storage reused,
and no debugger. It prints the median of ten batch averages, includes plan
cleanup, and imposes no timing threshold. This is a small workload comparison,
not a general performance guarantee.

## Development measurements before public export

Windows ReleasePlain, 64 events, 100 runs per case, median of batch averages:

| Event insertion order | Backtracking | best |
| --- | ---: | ---: |
| Ascending timestamps | 170.925 us | 34.470 us |
| Descending timestamps | 9.785 us | 10.885 us |

In this run best was about 5 times faster in the ascending case, but slightly
slower in the descending case. Its own ascending/descending difference reflects
the cost of replacing saved winners as increasing keys are encountered. Treat
these as local observations, not performance thresholds.

All 35 focused ReleasePlain tests passed. Log:
`build/logs/builtin-selection/tests-event-demo-release.log`.
HTNDemo DebugInstrumented build log:
`build/logs/builtin-selection/build-event-demo.log`.
All 37 focused DebugInstrumented tests also passed:
`build/logs/builtin-selection/tests-event-demo.log`.

For the exported repository validation, see [2.5.0 validation](RELEASE_2_5_0.md#validation).

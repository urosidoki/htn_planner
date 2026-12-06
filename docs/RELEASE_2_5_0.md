# HTN 2.5.0 candidate: builtins, detailed profiling and generated debugger

## Language and debugger

- Add `builtin::best max|min`, `builtin::ordered max|min` and `builtin::near`
  in generated execution. `best` retries tied winners only;
  `ordered` retries candidates in key order. `near` uses an explicit absolute
  tolerance for numbers or numeric lists. See [contracts](BUILTIN_SELECTION.md).
- Show evaluated candidates, keys, selected bindings and inspectable continuation
  attempts in the generated debugger, plus operands for proximity conditions.
- Add HTNDemo selection examples and a 64-event comparison using selection inside
  an axiom followed by further method work. See
  [the event-selection demo](EVENT_SELECTION_PERFORMANCE.md).

### Breaking source changes

- List builtins now require `builtin::split_list`, `builtin::split_list_front`
  or `builtin::split_list_back`. Unqualified names are ordinary fact queries,
  without legacy aliases; they may still compile with a different meaning.
- Replace `(&method arguments...)` with
  `(builtin::deferred method arguments...)`. Qualified method targets and arity
  overloads remain supported. The old source syntax is rejected with a diagnostic.
- The domain name `builtin` is reserved. Arithmetic, comparisons, logical forms,
  ordinary qualified calls and axiom calls retain their syntax.

Migrate included domains too, regenerate and rebuild, and check resulting plans.
See [migration details](RELEASE_NOTES_BUILTIN_NAMESPACE.md). The internal deferred
plan marker is unchanged; clients should continue using the plan-step helpers.

## Detailed profiling

- Add Static/DynamicReleaseProfileDetailedInstrumented Windows SDK variants
  and ReleaseProfileDetailedInstrumented in the Linux packaging matrix.
- Full optimization, symbols, detailed temporal profiling, generated debugger
  and execution metrics in the same opt-in configuration. Existing configurations
  retain their options.
- Propagate defines, CRT selection and ABI metadata through the SDK manifest and
  CMake targets. Windows CMake compiles per-target ABI contracts. Detailed domains
  have a distinct ABI and are rejected by incompatible hosts before execution.
- Sample queries report unavailability for disabled/non-temporal profiling and
  return available zero samples when no callterms ran. Reset temporal buckets
  explicitly per decomposition.
- Emit profiling storage, macros and descriptor accessors according to the
  generated domain's compile flags, independently of the translator executable's
  own configuration. The packaged Plain translator can generate all SDK variants.
- Add a packaged consumer that loads a generated domain DLL and checks timing,
  reset, backtracking, failures, nested/deferred calls and simultaneous debugger
  bindings. Add rejection of domains compiled without temporal profiling.
- The new detailed combination has its own feature-specific ABI identifiers.
  Select matching host/domain/bridge configurations; the runtime bridge revision
  change below applies to all bridge variants.

CALLTERM samples include dispatch and binding conversions, not only callbacks.
The total-minus-callterm remainder still includes debugger/profiler overhead.
See [the exact contract and engine examples](DETAILED_PROFILING.md).

## Runtime bridge and compatibility

- Export `HTNAtomList_Clear`, `HTNGeneratedEventDebug_SelectionCandidate` and
  `HTNGeneratedEventDebug_NearOperands` through the canonical runtime bridge.
- Bump the host runtime bridge revision from 10 to 11 in every feature variant.
  Older host tables are rejected by ABI/size checks. Rebuild the host and bridge
  together and relink domain libraries against the matching import library.
- `HTNAtom`, `HTNGeneratedPlannerContext` and the generated descriptor layout are
  unchanged. The source migration itself does not change those ABIs.
- Make bridge auditing mandatory in SDK validation: inspect generator includes,
  macros and inline dependencies; check actual object imports and library exports;
  compile, load and execute packaged domains; require strict Linux shared-library
  linking. Windows source validation now requires Python 3 on PATH.

## Validation

Release validation runs from the exported public repository, not from private
build outputs. Its logs are stored under `build/logs/release-2.5.0/`:

- `build-detailed.log` and `tests-detailed.log`: solution build and full unit suite
  with temporal profiling, execution metrics and debugger.
- `build-release.log` and `tests-release.log`: Release unit suite.
- `windows-sdk.log`: all ten Windows variants and extracted external consumers.
- `linux-sdk.log`: all five Linux variants and GCC/Clang external consumers.
- `interpreter-boundary.log`: repository paths and source include isolation.

The SDK scripts also retain detailed logs in `build/sdk/` and `build/sdk-linux/`.
Require successful suite and package-validator exit codes before tagging or
publishing. Automated debugger-data checks do not replace a final visual review.
This remains an unpublished release candidate until the release is approved.

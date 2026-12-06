# Selection and proximity builtins

These conditions are available in HTN Planner 2.5.0 generated domains.
The `builtin::` namespace is required.
They are conditions, not callterms or value expressions.

## `builtin::best`

```lisp
(:axiom (most_important_event ?out_type ?out_event_id ?out_timestamp)
    (and
        (builtin::best max ?out_timestamp
            (event ?out_type ?out_event_id ?out_timestamp))))
```

Syntax: `(builtin::best max|min key candidate-condition)`.

Enumerate the child condition's solutions and evaluate the key with each
solution's bindings. Return the complete bindings of the best solution.
`max` selects the highest numeric key; `min` selects the lowest. An empty
candidate set fails. Ties preserve enumeration order. If a later condition
fails, fact/axiom backtracking can try another **tied winner**, never a worse key.

For a single fact scan and a constant-cost key, selection takes O(N) work and
stores O(K × B) values in generated code, where K is the number of tied winners
retained and B is the number of bindings produced by the child. Arbitrary child conditions can
still be expensive; this builtin does not make their enumeration linear.

### Filter before selecting when eligibility affects the winner

```lisp
(builtin::best max ?timestamp
    (and
        (event ?type ?id ?timestamp)
        (>= ?timestamp ?window_start)
        (<= ?timestamp ?window_end)))
```

Placing the range checks after `best` instead checks whether the overall best
event is eligible. It does not fall back to a lower-scoring eligible event.

## `builtin::ordered`

```lisp
(and
    (builtin::ordered max ?score
        (candidate ?target ?score))
    (call can_reach ?target))
```

Syntax: `(builtin::ordered max|min key candidate-condition)`.

Enumerate once, save all candidate bindings, then offer them in descending
(`max`) or ascending (`min`) numeric order. Ties are stable. With fact/axiom
backtracking enabled, a later failed condition can try the next candidate,
including candidates with worse keys. Empty input fails.

Sorting takes O(N log N), with O(N × B) saved values. Generated C uses an
iterative merge sort of owning list nodes; sorting requires no extra allocations
and introduces no runtime recursion or external sorting service.

## Evaluation, rollback and ownership

- Keys must evaluate to finite `INT` or `FLOAT` atoms. Mixed integer/float keys
  compare numerically. BOOL, symbols, strings, lists, unbound values, NaN and
  infinity are invalid keys and fail the selection with a runtime diagnostic.
- A key can contain arithmetic and callterms. It is evaluated once per successful
  child solution, after that child's bindings exist. A failed key callterm fails
  the selection. Existing callterm error policies continue to apply.
- Retrying a saved candidate does not run the child or key again. A fresh outer
  attempt evaluates them again with the new outer bindings.
- The child can be a fact, axiom or composite condition, including another
  selector. `or` still commits to its first success; use `alt` to enumerate its
  alternatives. Normal variable declarations and `?out_`/`?io_` contracts apply.
- Candidate enumeration is complete even with external runtime backtracking
  disabled. That setting controls whether a later condition can request another
  saved result, not whether the selector finds the true optimum.
- Failed alternatives restore their bindings. Selected outputs propagate to the
  caller, including owning lists and axiom outputs.
- Generated candidate snapshots use the instance's `list_allocator`, or the
  normal list allocator when it is null. They are destroyed on commit, exhaustion
  or failure. Allocation failure returns `HTN_DECOMPOSITION_OUT_OF_MEMORY`.
  Copies retained in execution storage or returned plans retain the existing
  allocator lifetime contract.
- Callterm side effects are persistent. Selection does not roll back changes
  made by callbacks. Child queries use the existing world-state iteration rules,
  rather than a frozen database snapshot. Do not remove facts during decomposition
  or append an unbounded stream of new candidates while enumerating them.

## `builtin::near`

```lisp
(builtin::near ?time ?deadline 0.05)
(builtin::near ?position ?destination 0.25)
(builtin::near (0 0 0) (3 4 0) 5)
(builtin::near (call distance_to ?target) 0.0 (+ 0.1 0.2))
```

Syntax: `(builtin::near left right tolerance)`.

For numbers, succeed when `abs(left - right) <= tolerance`. For equally sized,
nonempty flat lists of numbers, use Euclidean distance. Numeric inputs can mix
integers and floats. All components and the tolerance must be finite; tolerance
must be nonnegative. Empty, unequal or nonnumeric lists and other atom types
fail with a diagnostic. There is no implicit conversion from arbitrary client
objects or BOOL atoms and no relative-tolerance mode. The operation never binds
variables. Operands evaluate left to right and stop after an evaluation failure.

## Debugging and compatibility

Generated debugger nodes retain the domain expression and source line. Selection
nodes contain the child query and expose the selected bindings on successful
exit; child attempts retain the existing decomposition history.
`--instrumentation=none` preserves semantics without debugger events.

The compiler AST/IR and debug condition-kind enum are extended. No exposed C
structure or atom representation changes are needed for these conditions.
The accompanying RuntimeBridge exports require bridge revision 11; rebuild the
host/bridge and relink domain libraries consistently. Regenerate source using the new builtins
with this translator and its accompanying headers. The separate migration of
the three list builtins to `builtin::` remains a breaking source change; see
[namespace migration](RELEASE_NOTES_BUILTIN_NAMESPACE.md).

## Try it in HTNDemo

Build and launch `HTNDemo` in `Debug` (or `DebugInstrumented` with `--test-matrix`). In Domain Runner, select
`BuiltinSelectionDemo`, choose either world state below and a top-level method.
Set **Backtracking** to **All**, then press **Run generated planner**. Expand
the generated debugger to inspect candidate attempts and selected bindings.

The two states are `builtin_selection_demo_ties` and
`builtin_selection_demo_lower_only`. Both contain candidates `scout` (5),
`guard` (10), `sniper` (10), and `civilian` (-2). The first makes only `sniper`
reachable; the second makes only `scout` reachable.

| Method | ties | lower_only |
| --- | --- | --- |
| `best_max` | `!selected guard 10` | `!selected guard 10` |
| `best_min` | `!selected civilian -2` | `!selected civilian -2` |
| `best_ties` | `!selected sniper 10` | `!no_eligible_winner` |
| `ordered_fallback` | `!selected sniper 10` | `!selected scout 5` |
| `filter_before_best` | `!selected sniper 10` | `!selected scout 5` |
| `near_position` | `!within_tolerance (0 0 0) (3 4 0) 5` | `!outside_tolerance` |

`best_ties` checks reachability after selecting the maximum score: it can retry
another tied winner, but cannot fall back to score 5. `ordered_fallback` can.
`filter_before_best` checks reachability while collecting candidates, so it
selects the best reachable candidate directly. The proximity example compares
positions at distance 5 with tolerances 5 and 4 respectively.

Fallback methods still produce successful plans. These examples require no
callterm bindings or execution of primitive tasks: inspect the returned plan.
The integration regression runs all six methods against both world states and
checks generated plans against these expected results.

In the generated debugger's **Normal** view, selection has a dedicated table:
each evaluated solution shows its bindings, evaluated key and whether it is a
winner (`best`) or eligible (`ordered`). Tied winners remain visible even when
only the first is tried. A separate section lists yielded candidates in execution
order and the outcome of their condition continuation. Click an evaluated row to
inspect its captured bindings in the watch window. This is distinct from whether
the entire plan succeeds. Exhausted fact enumeration is not displayed as a failed
candidate; **Verbose** retains the underlying event history. `near` displays its
evaluated left/right operands, tolerance and result, including values from calls.
Each selected candidate is expandable. Its subtree contains the subsequent
condition events for that attempt, ending at the next selection retry. Click its
heading to inspect the selected bindings, or a child such as `reachable` to inspect
that condition's before/after bindings. Those events are projected under their
attempt instead of being collapsed into an uninspectable sibling `retry` label.
All additional snapshots are debugger-only; near list snapshots own independent
storage and do not retain the planner's temporary allocation pool.

## Validation

The regression domain is `Domains/Test/builtin_selection.domain`. Tests cover
full and `--instrumentation=none` output, tie retries, ordered fallback, axiom
outputs/IO, failure cleanup, list allocation failure, proximity operands and
candidate/continuation debugger snapshots. Demo regressions check both world
states and the complete 64-event reaction plans.

See [the public 2.5.0 validation record](RELEASE_2_5_0.md#validation) for configurations,
results and actual log paths. Automated capture checks do not replace visual UI review.

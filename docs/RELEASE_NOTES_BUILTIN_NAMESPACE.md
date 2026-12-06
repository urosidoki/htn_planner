# Named builtin namespace migration (2.5.0)

## Migration overview

### Breaking change: explicit `builtin::` namespace for named operations

Named builtin conditions now require the `builtin::` prefix. This makes builtin
operations explicit and allows ordinary facts to use the same unqualified names.
It also introduces a consistent namespace for the new `best`, `ordered` and `near`
conditions.

**Action required before translating existing domains:** update every intended
list builtin, including those in included domains:

```lisp
// Before
(split_list ?list ?first ?rest)
(split_list_front ?list ?first ?rest)
(split_list_back ?list ?rest ?last)

// After
(builtin::split_list ?list ?first ?rest)
(builtin::split_list_front ?list ?first ?rest)
(builtin::split_list_back ?list ?rest ?last)
```

Argument order and list-splitting behavior are unchanged. `builtin::split_list`
remains an alias of `builtin::split_list_front`. The change applies when translating generated domains.

**There are no legacy aliases.** An unqualified call such as
`(split_list_front ?list ?first ?rest)` is now an ordinary fact query. It may
compile successfully while producing a different plan or causing decomposition
to fail. A successful compilation alone does not confirm that the migration is
complete.

Review the intended meaning of each occurrence. Preserve names that belong to
ordinary facts, methods, axioms, callterms, constants or symbol values. Regenerate
and rebuild migrated domains, then verify their plans against representative
world states.

The domain name `builtin` is now reserved; rename any domain using that name and
update its qualified references. Unknown `builtin::` operations produce a
source-located diagnostic. Arithmetic and comparison operators, logical forms,
qualified domain calls keep their existing syntax. Deferred calls now use
`(builtin::deferred method arguments...)`; the previous `&method` syntax is
rejected with a migration diagnostic.

The syntax migration itself does not change the atom representation or planner
descriptor ABI. The runtime bridge correction below changes the host API ABI. Previously compiled domains retain their behavior;
the new syntax takes effect when source is parsed or regenerated with the updated
frontend.

See [the language reference](DOMAIN_LANGUAGE.md#named-builtin-namespace) and
[selection and proximity examples](BUILTIN_SELECTION.md).

## Implementation scope

HTN Planner 2.5.0 makes the namespace explicit for the three existing named list operations:

| Previous condition | New builtin condition |
| --- | --- |
| `(split_list ?list ?first ?rest)` | `(builtin::split_list ?list ?first ?rest)` |
| `(split_list_front ?list ?first ?rest)` | `(builtin::split_list_front ?list ?first ?rest)` |
| `(split_list_back ?list ?rest ?last)` | `(builtin::split_list_back ?list ?rest ?last)` |

The alias, argument order, binding rules, ownership and backtracking behavior are
unchanged. The compiler frontend uses the new spelling.
Examples, SDK consumer source, debugger labels and tooling completion follow it.

## Source compatibility

This is a **breaking language change**. There are no legacy aliases:
unqualified `(split_list ...)`, `(split_list_front ...)` and `(split_list_back ...)`
are now ordinary fact queries, of any supported arity. They can compile
successfully and then fail or produce a different plan according to the world
state. Before regenerating old domains, migrate every intended list operation.
Do not blindly rename same-named methods, axioms, callterms or symbol values.

Only the `builtin::` namespace is reserved. A domain named `builtin` is rejected
to prevent collision with qualified domain calls. The bare names `builtin`,
`split_list`, `split_list_front` and `split_list_back` remain available as data,
facts, methods, axioms and callterms. Unknown builtin names and use of a condition builtin
in a task/value/callterm position produce source-located errors.

Ordinary `Base::method`, `#Base::axiom`, arithmetic/comparison operators and
logical forms retain their existing syntax. Deferred tasks migrate to
`(builtin::deferred method ...)`. This version also implements [`best`, `ordered` and `near`](BUILTIN_SELECTION.md).
`deferred::` is not the selected syntax.

## Runtime compatibility

The AST/IR reuse the existing split operation representation. No atom layout,
generated descriptor or allocator contract changes. The bridge host API changes
as described below. Previously
compiled domains keep their behavior; regenerate migrated source to obtain the
updated debug metadata. The public SDK candidate is 2.5.0; its release notes explicitly document this
source incompatibility.

## Validation

Frontend, AST/IR, tooling, generated execution, dynamic-module and debugger tests
cover named operations, ordinary-name collisions and deferred targets. See
[the public validation record](RELEASE_2_5_0.md#validation) for results and log paths.

## Deferred task migration

Replace `(&method arguments...)` with `(builtin::deferred method arguments...)`
in the compiler frontend. Qualified targets such as `Movement::move_to` and overload
selection by argument count remain supported. Arguments are captured when the
plan is built; the target body is decomposed later at the client's request.

The deferred syntax preserves the internal plan marker and planner descriptor ABI.
Clients should keep
using the plan-step helpers to recognize deferred calls. Previously compiled
domains still run; regenerate domains to adopt the new source syntax.

## Dynamic-module runtime bridge correction

Generated selection/proximity DLLs require exports for `HTNAtomList_Clear`,
`HTNGeneratedEventDebug_SelectionCandidate` and
`HTNGeneratedEventDebug_NearOperands`. These are now forwarded through the shared
runtime bridge; domain DLLs continue to use the host's debugger and allocator.

Bridge revision 11 expands `HTNHostRuntimeAPI`. All bridge feature variants bump
from revision 10 to 11 (the feature-specific high bits remain unchanged). Older
host tables are rejected by ABI and size checks. Rebuild the host and bridge
together and relink generated DLLs against the new import library. No change to
`HTNAtom`, `HTNGeneratedPlannerContext` or the generated descriptor ABI is required.

The dynamic-module regression loads the DLL with immediate symbol resolution,
checks all declared bridge exports, exercises best/ordered alternatives and near,
and inspects captured candidates, bindings, operand values and source locations.
It also runs with debugging disabled and rejects missing host callback pointers.

### Dynamic-module validation

The SDK coverage consumer compiles and loads a real generated domain library.
It checks selection/proximity debug data and deferred plan execution alongside
imports/exports and incompatible host-table rejection. See
[the public validation record](RELEASE_2_5_0.md#validation).

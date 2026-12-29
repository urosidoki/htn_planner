# Client context in type conversions

Consumers specialize `HTNTypeTraits<T>` and `HTNTypeConverter<T>` for engine types.
Converters now receive the borrowed client context as their first argument:

```cpp
static bool FromAtom(void* inClientContext, const HTNAtom& inAtom, EntityRef& outValue);
static bool ToAtom(void* inClientContext, const EntityRef& inValue, HTNAtom& outAtom);
```

For example, cast `inClientContext` to your own services structure, read an integer
EntityId from the atom, and resolve it through your entity manager. Return `false`
if the manager is unavailable, the ID is stale, or the entity is not owned by it.
The framework does not know your services type and performs no cast for you.

## Supplying the context

```cpp
struct ClientServices
{
    EntityManager* Entities;
};
ClientServices Services{&Entities};
auto& Execution = Unit.GetExecutionContext();
Execution.ClientContext = &Services;
Execution.CallTermErrorPolicy = HTNCallTermErrorPolicy::FailSilently;
```

`Unit` is the planning unit associated with `Hook`. It copies the configured
pointer into `HTNPlannerExecutionContext::ClientContext` for each execution,
including deferred calls and top-level call construction. Consumers calling
`HTNPlannerHook::Decompose` directly set `ExecutionContext.ClientContext`.
Core-only consumers set `HTNGeneratedPlannerContext::client_context` directly.
Client pointer, missing-callterm policy and callback are direct execution fields.
They are not stored in `HTNCallTermBindingContext`.
Typed static and daemon bindings receive that execution's context automatically
for both argument conversion and return conversion. Generated C calls use this dispatch. Raw bindings can access the same pointer
via `HTNCallTermArguments::GetClientContext()`.

Explicit conversions outside planner execution accept the same first argument:

```cpp
HTNTryParseType(&Services, Atom, Entity);
HTNTryToAtom(&Services, Entity, Atom);
HTNAtom Call = HTNAtom::sCreateCallWithContext(&Services, Method, Entity);
// Use Call, then release its owned storage.
HTNAtom::sDestroy(Call);
```

Composite converters must forward `inClientContext` to each nested conversion.
The two-argument helpers and existing `sCreateCall` supply `nullptr`. Builtin
converters ignore the context. Custom converters decide whether null is valid;
context-dependent converters should return `false` when required services are
unavailable. There is no fallback to global state.

Conversion failure preserves normal callterm failure behavior. Failed arguments
prevent the callable from running. A failed return conversion produces an unbound
result; effects already performed by the callable are not rolled back. Conversion
failures are not missing-callterm reports.

## Boolean arguments

`HTNTryParseType(context, atom, boolValue)` accepts BOOL or an INT whose value is
exactly `0` or `1`. Typed static and member callterm bindings accept the same
inputs for C++ `bool` parameters. Other integers, floats, strings, symbols,
lists and unbound atoms are rejected. Failed conversions leave the destination
unchanged. C++ `bool` converts back to BOOL; integer destinations remain strict.

Raw bindings with a BOOL signature also accept INT `0`/`1`, but receive the
original atom. Use `HTNTryParseType` to read it rather than assuming its union
member or type. `HTNAtomIsType<bool>` still tests the actual BOOL type.
Callterms used as independent conditions must still return BOOL.

World-state matching and `HTNAtom_Equals` treat BOOL false/true as equivalent to
INT 0/1, including nested lists, without converting stored values. Writes of
C++ `bool` remain BOOL and writes of integers remain INT.
In domain and `.worldstate` source, bare `true`/`false` are SYMBOL values and
therefore fail boolean conversion. Use numeric `1`/`0` or user-defined constants
such as `(:constants (true 1) (false 0))`, referenced as `@true`/`@false`.

## Ownership and concurrency

The context is a borrowed `void*`, also used by the missing-callterm report callback.
HTN never allocates, deletes, or retains ownership of the payload or its managers.
Keep them alive throughout planning and callbacks. Returned native references must
remain valid for the duration of the call; converters must not dereference stale
pointers to validate them.

A const execution descriptor does not imply a const client payload. Use a client-defined
structure containing pointers to const services where read-only access is needed.
Set the pointer before execution, or change it between executions after they have
finished. Keep planning-unit payloads alive while deferred calls can still execute;
never mutate a planning unit or execution descriptor concurrently with execution.

Multiple contexts may share one registry. Invocation carries the current pointer
in a local argument view, not in the registry or a global/thread-local variable.
Clients must synchronize access to shared managers and their own mutable state.
The framework does not add locks around converters or client callbacks.

## Migration and ABI

Update every custom `FromAtom` and `ToAtom` specialization with the leading
`void*` parameter, even when unused. Forward it in composite converters. Update
any direct calls to a specialization. Existing context-free helper calls remain
valid; use the explicit overload when a conversion needs services.

Rebuild C++ consumers and host libraries together: `HTNCallTermArguments` has
changed layout. Its callable signature and daemon-instance argument are unchanged.
The execution descriptor carries the client context, policy and callback on
each invocation. Regenerate domains and rebuild the host, runtime bridge and
modules together. Old definitions and bridge tables are rejected. Use the
execution descriptor or planning unit instead of binding-context SetClientContext.

## Writing world-state facts

`World.WriteFact(Fact, values...)` delegates to
`World.WriteFactWithContext(nullptr, Fact, values...)`. To resolve engine values
through client services, use `World.WriteFactWithContext(&Services, Fact, Entity)`.
Both paths convert each argument through `HTNTryToAtom(context, value, atom)`.
The symbol must belong to the world's fact registry for the write to return
`true` and become visible to the planner. With `HTN_DEBUG_DECOMPOSITION`, valid
unregistered writes are converted and retained in `GetUnregisteredFacts()` for
inspection, but still return `false`. Without this macro they return `false`
before conversion, as before. See the [2.4.0 release notes](RELEASE_2_4_0.md).

Arguments are owned temporaries until all conversions succeed and produce bound
atoms. Conversion failure returns `false` without inserting a row or creating fact storage;
previous rows and other arities remain unchanged. Conversion short-circuits on
failure and releases temporary owned values. Converter side effects on client
services are outside this world-state transaction and are not rolled back.

Native HTN values, custom registered types, string literals and mutable/const
C strings are supported. Null C strings retain the existing empty-string behavior.
C-string conversion is input-only; use `std::string` for conversion from atoms.
Zero-argument facts and duplicate-row append behavior are preserved. No client
context is stored in the world state. Native atoms and lists are copied, even
when passed with `std::move`; inputs remain usable after successful or failed
writes. This intentionally replaces the previous rvalue-consuming behavior.
Keep ownership of raw C atoms/lists and destroy them explicitly; wrap owning
raw temporaries in `HTNAtomOwner`/`HTNAtomListOwner` before passing them to avoid
leaks. RAII-owned temporaries clean themselves up normally. Custom converters
retain their existing `const T&` contract.

The transactional WriteFact update itself required only a C++ rebuild.
The later OBJECT tag requires the ABI upgrade described below.

See the [fact-writing release notes](RELEASE_NOTES_WRITE_FACT.md) for ownership
migration requirements and the recorded development validation.

**World-state contract:** facts must not be deleted while a decomposition is in
progress, including from callterms or custom converters invoked during planning.
Do not remove rows, clear fact tables or reset/replace the world state until the
decomposition has returned and no other decomposition uses that world state.
This planner assumption also applies to deferred method expansion; it is not
enforced by `WriteFact` or its transactional conversion behavior. Supported fact
insertion does not grant permission to delete facts during decomposition.

## Native object references

An OBJECT atom carries two borrowed pointers. `object` points to a live client
object and `type` identifies the representation of that pointer. The planner
compares both addresses for equality, fact matching and list equality. It never
reads either pointee. Descriptors are trusted client input. Tagging an arbitrary
address does not prove that the object exists or that the tag is correct.

The C API is `HTNAtom_SetObject(&atom, reference)` on an initialized atom.
A null object or descriptor fails without changing the destination. An invalid
reference used to construct a fresh owner produces an unbound atom. Native
objects have no domain literal, numeric ordering, arithmetic or truth value.
A callterm used as a standalone condition must still return BOOL.

### Engine A — exact tags without RTTI

Define one stable tag per type. The tag address is its identity. Its contents
are irrelevant. Register before instantiating the bindings.

```cpp
#include "Core/HTNTypeConversion.h"

struct Entity { int Health; };
inline constexpr unsigned char EntityTag = 1;

template<> struct HTNTypeTraits<Entity*> : HTNTypeTraits<HTNObjectReference>
{
    static constexpr const char* Name = "Entity*";
};
template<> struct HTNTypeConverter<Entity*>
    : HTNObjectPointerConverter<Entity, &EntityTag> {};
```

With a registered fact and a living entity, use
`world.WriteFact(HtnSymbol::sGetSymbol("enemy"), &entity)`.
A native callterm can now return `Entity*` or receive it as an argument.
To build a single atom use `HTNTryToAtom(&entity, atom)` or
`HTNAtomOwner(HTNObjectReference{&entity, &EntityTag})`. Passing a raw client
pointer directly to the owner is rejected to avoid accidental conversion to BOOL.
Write `ptr != nullptr` explicitly when you intend a boolean. For raw
`Registry.Bind` lambdas, return a tagged reference or an atom. Use
`HTN_CALLTERM_BIND` for automatic typed pointer conversion.
Use the same canonical tag address across modules. Separate DLL-local copies
of a tag with identical contents are distinct. Export a tag from one shared
module or use a client context when its address is determined at runtime.

### Engine B — reflection and inheritance

Suppose an engine has a reflection registry. Store the canonical base pointer
and the actual class descriptor. An illustrative registry API follows.
The client validates the descriptor and performs any base-to-derived pointer
adjustment. A plain cast from a stored base address to an unrelated pointer
can be wrong with multiple inheritance.

```cpp
struct Actor;
struct Reflection
{
    bool Describe(Actor* actor, HTNObjectReference& reference) const;
    Actor* TryCastToActor(const HTNObjectReference& reference) const;
};

template<> struct HTNTypeTraits<Actor*> : HTNTypeTraits<HTNObjectReference>
{
    static constexpr const char* Name = "Actor*";
};
template<> struct HTNTypeConverter<Actor*>
{
    static bool ToAtom(void* context, Actor* actor, HTNAtom& atom)
    {
        HTNObjectReference ref{};
        return context && actor &&
            static_cast<Reflection*>(context)->Describe(actor, ref) &&
            HTNTryToAtom(context, ref, atom);
    }
    static bool FromAtom(void* context, const HTNAtom& atom, Actor*& actor)
    {
        HTNObjectReference ref{};
        if (!context || !HTNTryParseType(context, atom, ref)) return false;
        Actor* result = static_cast<Reflection*>(context)->TryCastToActor(ref);
        if (!result) return false;
        actor = result;
        return true;
    }
};
```

Set `unit.SetClientContext(&reflection)` and pass the same services to
`WriteFactWithContext`, `sCreateCallWithContext` and `HTNTryParseType`.
An NPC descriptor may satisfy an Actor parameter while a Weapon descriptor
fails. For a typed callterm a wrong descriptor reports
`ArgumentConversionFailed` under Report. A null pointer returned through the
exact-tag converter reports `ReturnConversionFailed`. Validation of the
descriptor is the converter's responsibility. HTN never guesses inheritance.

### Plans and lifetime

```lisp
(:method (engage ?inp_agent) top_level_method
    (attack
        (and (= ?enemy (call closest_enemy ?inp_agent))
             (call is_alive ?enemy))
        ((!attack ?enemy))))
```

The method returns a decomposition status. Its plan carries the reference
in the primitive argument. After checking the step head and arity, recover it
with `Entity* enemy = nullptr;` and check
`HTNTryParseType(HTNGetTaskArgument(step, 0u), enemy)` before use.
The same representation works for axioms, lists and deferred calls.

Copies, rollback and plan retention only copy the pair. They never retain,
release or clone the client object. Backtracking cannot undo client mutations.
Keep both pointees valid for every fact, captured binding, plan and deferred
step that uses them. Synchronize concurrent access in the engine. Clear
references before destroying objects or unloading a module that owns a tag.
Use a generation-checked handle and a manager instead for destructible entities
whose lifetime cannot be guaranteed. Debug output shows opaque addresses only.
Never serialize, replicate or reload these addresses.

The new tag fits the existing x64 atom layout. Rebuild consumers and the
bridge and regenerate all domains. The planner and bridge ABI revisions
changed so older implementations cannot silently discard the new value.

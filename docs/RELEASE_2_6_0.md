# HTN 2.6.0 — Native object references

A host can pass a live object to a generated method, return one from a callterm
and recover the very same object from a primitive or deferred step. The domain
does not need to know about the host's type hierarchy.

```lisp
(:method (engage ?inp_agent) top_level_method
    (attack
        (and (= ?target (call closest_enemy ?inp_agent))
             (call is_alive ?target))
        ((!attack ?target))))
```

With a registered pointer converter, `closest_enemy` can return an `Entity*`.
After a successful decomposition, check the task name and arity and use
`HTNTryParseType(HTNGetTaskArgument(step, 0u), target)` to read the pointer.
The method still returns a decomposition status. Its plan carries the reference.

## Ownership and types

- `HTNObjectReference` stores a non-null object pointer and a non-null type
  descriptor. Equality and fact matching compare both addresses.
- The host keeps both alive for all retained facts, plan steps, deferred
  calls and debugger snapshots. Copies borrow the same pointers. Use a
  generation-checked handle for objects that may be destroyed sooner.
- Use one shared tag address across modules, or let a client converter check
  the engine's RTTI and adjust the pointer for inheritance. HTN never
  dereferences the object or serializes its address.
- Register raw pointer types explicitly with traits and a converter. Direct
  construction or assignment of an atom owner from an arbitrary client
  pointer is rejected. Write `ptr != nullptr` for an intentional boolean.
- See [type conversion examples](TYPE_CONVERSION.md#native-object-references)
  and the SDK's `examples/CoreConsumer` for a complete round trip.

## Upgrading from 2.5.0

1. Use the same SDK version and compatible variant in the client and modules.
2. Regenerate all domains with the new translator. Rebuild the client, the
   runtime bridge and all statically or dynamically linked domains together.
3. Replace cached domain modules and check the definition before using it.
   Older ABI versions are rejected even though the x64 atom remains 40 bytes.

| Features | Planner ABI | Runtime bridge ABI |
| --- | --- | --- |
| Plain | `0x4854000A` | `0x4858000C` |
| Decomposition debugger | `0x4855000C` | `0x4859000C` |
| Execution profiling | `0x4856000A` | `0x485A000C` |
| Debugger and execution profiling | `0x4857000C` | `0x485B000C` |
| Both with detailed profiling | `0x485C000C` | `0x485D000C` |

For projects upgrading from an earlier release, also check the
[2.5.0 builtin migration](RELEASE_NOTES_BUILTIN_NAMESPACE.md).

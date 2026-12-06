# Runtime bridge validation

The bridge X-macro table is the canonical forwarding/export list. It is **not**
an independent inventory of what a generated domain needs. SDK validation uses
three complementary gates, mandatory in `BuildAndValidateSDK.bat` and
`BuildAndValidateSDK.sh`.

## Source coverage and signatures

`SDK/AuditRuntimeBridge.py` follows the C generator and its included `.inl`/`.inc`
files. It walks runtime macro expansions and static inline helpers across every
conditional definition, including debugger/profiling branches. External calls
must have a bridge entry. Unclassified function/macro references fail validation;
there is no blanket exception for `HTN_` macros.

Static inline helpers, generated local helpers and two explicitly inventoried
translator-only functions are not DLL imports. When introducing a runtime header,
add it to the auditor inventory. When adding a generator include, keep it visible
through a literal include so the audit follows it.

Signature compatibility is compiler-checked: bridge forwarding definitions must
match public declarations, and `HTNCreateHostRuntimeAPI` assigns the declared
functions to the typed callback fields. The source audit does not attempt to
replace the C/C++ type system with a signature regex.

Regression tests remove `HTNAtom_SetInt`, `HTNAtom_SetFloat`, `HTNAtomList_Clear`,
`SelectionCandidate` and `NearOperands` from temporary bridge tables and require
failure. They also verify macro/inline expansion and reject an unknown new macro.
Windows source builds now require Python 3 for this audit, in addition to their
existing MSVC/CMake requirements.

## Real domain imports and loading

The packaged BridgeConsumer compiles `coverage.domain` into a shared domain that
links **only** RuntimeBridge. It exercises arithmetic, axiom alternatives,
primitive/compound/deferred tasks, callterms, static/runtime lists, list splitting,
best/ordered selection and near. It checks returned plans and debugger captures.
The separate profiling consumer exercises the temporal/debugger combination.

Windows validation compares object imports with both DLL exports and the import
library using dumpbin. Linux compares undefined object symbols with actual ELF
exports using nm. The coverage object must retain numeric and list-clear imports;
in instrumented variants it must also import both selection/proximity callbacks.
This prevents an accidentally weakened fixture from making the gate pass.

Every shared domain target uses strict link resolution on Linux (`-Wl,-z,defs`),
including profiling and negative ABI fixtures. Linux consumers load with
`RTLD_NOW`; Windows uses normal eager import resolution. The existing package
validators run these checks for every distributed variant, and Linux runs its
external consumers with both GCC and Clang.

## Rule for future changes

Whenever a generator feature introduces a new runtime dependency:

1. Add the public declaration and canonical bridge entry, with matching guards.
2. Bump the bridge ABI when its host callback table changes.
3. Add an executable path to the package coverage domain/consumer; use debugger
   or profiling fixtures for feature-specific callbacks.
4. Run source-audit regressions and packaged consumer validation. A static
   HTNTest/HTNDemo executable does not verify the DLL boundary.

The source scanner is deliberately conservative; compiled-object imports and real
DLL execution remain authoritative for the exercised fixtures. Coverage must grow
with new language/runtime features.

## Local validation (2026-10-17)

- Four source-audit regression tests passed on Windows and Ubuntu, including
  injected missing exports. Logs: `build/logs/bridge-validation/audit-regressions-final.log`
  and `build/logs/bridge-validation/linux-audit-regressions-final.log`.
- Full Windows SDK rebuild and extracted-package validation: ten variants,
  62 CTest checks plus CRT/unknown-variant rejection. Log:
  `build/logs/bridge-validation/windows-sdk.log`.
- Full Linux SDK rebuild: five variants, 31 package checks with GCC 14 and
  31 with Clang 18, plus incompatible libstdc++/unknown-variant rejection. Log:
  `build/logs/bridge-validation/linux-sdk.log`. Detailed logs:
  `build/sdk-linux/e84fd16d349b42b5bf447349a77bfabd/`.
- The detailed Linux Ninja build contained strict `-z,defs` flags on all four
  shared domain targets: `build/logs/bridge-validation/linux-strict-link-flags.log`.

Validation artifacts use the separate version `2.5.0-bridge-validation`;
normal release packages were not replaced. GCC also caught a partial aggregate
initializer in debugger selection attempts; its fields are now initialized
explicitly, with unchanged behavior and ABI.

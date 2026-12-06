# SDK variants

This page describes the **Windows** CRT/instrumentation matrix. Linux packages
provide five variants (DebugPlain, DebugInstrumented, ReleasePlain,
ReleaseInstrumented, ReleaseProfileDetailedInstrumented) without the MSVC CRT axis. See the [Linux SDK guide](LINUX.md)
for dependencies, commands, manifests, compatibility and external validation.

## Windows variants

`BuildAndValidateSDK.bat` now builds all ten variants, packages them, extracts
the ZIP into a fresh temporary directory and validates external consumers.
The build/validation wrapper replaces a local package by default. Keep published
release artifacts immutable and select a new version when preparing a release.

| Variant | CRT | Instrumentation | Optimization |
| --- | --- | --- | --- |
| StaticDebugPlain | /MTd | Off | Off |
| StaticDebugInstrumented | /MTd | On | Off |
| StaticReleasePlain | /MT | Off | Full |
| StaticReleaseInstrumented | /MT | On | Full |
| DynamicDebugPlain | /MDd | Off | Off |
| DynamicDebugInstrumented | /MDd | On | Off |
| DynamicReleasePlain | /MD | Off | Full |
| DynamicReleaseInstrumented | /MD | On | Full |
| StaticReleaseProfileDetailedInstrumented | /MT | On + detailed times/execution metrics | Full |
| DynamicReleaseProfileDetailedInstrumented | /MD | On + detailed times/execution metrics | Full |

Every variant includes symbols. Instrumented variants define
`HTN_DEBUG_DECOMPOSITION` and include generated event metadata. Instrumentation
does not select a Debug CRT or disable optimization.

The main developer solution keeps Debug/Profile/ProfileDetailed/Release.
Only `--sdk` uses this matrix. Detailed profiling with debugger is explicitly
opt-in; see [timing contracts and examples](DETAILED_PROFILING.md). Atom diagnostic
experiments are not part of the binary SDK matrix.

Every Windows variant includes `debug/HTN.natvis` with views for `HtnSymbol`,
`HTNAtom`, `HTNAtomOwner` and `HTNAtomList`. Linking the packaged CMake targets
`HTN::HTNFramework`, `HTN::HTNIntegration` or `HTN::HTNRuntimeBridge` adds the
visualizer to the consuming Visual Studio project automatically.

With a custom engine build system, add the SDK's `debug/HTN.natvis` to the
generated project; in a manually maintained Visual Studio project, use
**Add > Existing Item**. Use the visualizer from the same SDK version as the
headers and libraries. It is available in Plain and Instrumented builds.

`ValidatePackage.ps1` requires the visualizer and its four type definitions,
checks its package checksum, and verifies that the generated host and domain
projects include it for all ten variants.

## CMake selection

Select a variant for every configuration before calling `find_package`:

```cmake
set(HTN_VARIANT_DEBUG StaticDebugInstrumented)
set(HTN_VARIANT_RELEASENOOPTIMIZATIONS StaticReleaseInstrumented)
set(HTN_VARIANT_PROFILE StaticReleasePlain)
set(HTN_VARIANT_RELEASE StaticReleasePlain)
set(HTN_VARIANT_SUBMISSION StaticReleasePlain)
set(HTN_VARIANT_PROFILEDETAILED StaticReleaseProfileDetailedInstrumented)
find_package(HTN CONFIG REQUIRED)
target_link_libraries(MyConsumer PRIVATE HTN::HTNIntegration)
htn_configure_target(MyConsumer)
```

`htn_configure_target` applies the selected runtime library, language level and
required definitions to that target. Every library linked into the same final binary
must use a compatible CRT and iterator-debug setting.

The manifest also propagates `_DEBUG` for Debug CRT variants and `NDEBUG` for
Release CRT variants through the imported targets, including custom configuration
names such as `Validation`. Consequently, assertions in consumer translation
units follow the selected SDK runtime configuration.
No flags are applied globally. The consumer may be unoptimized while its SDK is
optimized; instrumented SDK PDBs remain available but optimized stepping can be
less convenient. Detailed profiling is opt-in through the additional Release variants.

The examples test generated C against Framework, the reference Integration,
and a loaded domain DLL using RuntimeBridge. Instrumented variants require
captured debugger nodes. The DLL host also checks bridge ABI rejection.

## Generated-domain compatibility

Generated source, the host runtime and `HTNRuntimeBridge` must use the same
instrumentation contract. `HTNGeneratedPlanner_ValidateDefinition` and the bridge
binding API reject incompatible modules at runtime.

The ten-variant matrix covers Windows x64 / v143 only. Planner-as-DLL distribution,
other architectures/toolchains are separate
product dimensions; these variants do not claim to cover those dimensions.

# HTN 2.5.0 public candidate validation

Validated from the exported `htn-planner-generated` working tree on 2026-12-06.
The changes remain uncommitted for review; no tag or release has been published.

## Windows solution and unit tests

- ProfileDetailed with `--profile-detailed-debugger --generated-execution-profiling`:
  the full solution builds and all **478 tests pass**.
- Release with neither option: the full solution builds and all **456 tests pass**.
- Tests execute with `HTNTest` as their working directory.
- Coverage includes full/none generated instrumentation, selection tie retries,
  ordered fallback, near operands, axiom outputs/IO, owning-list failure cleanup,
  deferred execution, real domain DLL loading, and profiling/debugger data together.

Logs:

- `build/logs/release-2.5.0/build-detailed.log`
- `build/logs/release-2.5.0/tests-detailed.log`
- `build/logs/release-2.5.0/build-release.log`
- `build/logs/release-2.5.0/tests-release.log`

## Generated-only boundary

Repository paths and source includes contain no interpreter, node hierarchy,
legacy loader/parser, interpreted hook or interpreted planning unit. Compiler-backed
`Domain/Tooling` remains available for authoring tools. See
`build/logs/release-2.5.0/interpreter-boundary.log`.

## SDK release gate

SDK rebuild and extracted-package validation are recorded in:

- `build/logs/release-2.5.0/windows-sdk.log`
- `build/logs/release-2.5.0/linux-sdk.log`

Both validators finished successfully:

| Package | Variants | External CTest checks |
| --- | ---: | ---: |
| Windows x64, MSVC v143 | 10 | 62 |
| Linux x86_64, GCC 14 | 5 | 31 |
| Linux x86_64, Clang 18 | 5 | 31 |

Windows rejects incompatible CRT and unknown variants. Linux rejects unknown
variants and incompatible libstdc++ ABIs. Both platforms pass the four bridge-audit
regressions, including deliberately removed exports. Packages retain Natvis,
headers, libraries, tools, RuntimeBridge and the detailed profiling/debugger variant.
New packaged guide links resolve correctly in the Windows SDK.

Windows extracted consumer builds:
`C:/Users/josea/AppData/Local/Temp/htn-sdk-validation-ca8086880eca4c2da6849fcce4b8fc47/`.
Linux managed logs, including copied GCC/Clang consumer evidence:
`build/sdk-linux/eecde6a2c7174a1aab4ba360aeb60551/`.

Linux make emitted clock-skew warnings on the mounted Windows filesystem. Each
variant was cleaned and rebuilt with `-B`; ABI probes and consumers from the
relocated archive passed. No stale build was accepted as validation evidence.

Both archives are under `dist/`, with matching `.sha256` sidecars. Final hashes
were independently verified; see `build/logs/release-2.5.0/validation-summary.json`.
The SDK scripts retain their detailed logs in their managed build directories.

## Manual release checks

Review the visual debugger and integrate the candidate into the client engine
before publication. Automated tests verify captured candidate/continuation data,
not the rendered layout. Review the breaking syntax and bridge revision 11
migration in [the release notes](RELEASE_2_5_0.md).

## Client C++ precompiled-header regression

The initial SDK reproduced MSVC STL1003 when its generated C ABI contract inherited
an unguarded C++ PCH. The contract is now excluded from PCH, with the source property
applied to each resolved configuration path. ABI assertions remain enabled. The
packaged BridgeConsumer deliberately uses a C++ PCH for regression coverage.

Repackaged without rebuilding unchanged libraries. All 62 Windows package checks
and 31 GCC + 31 Clang checks pass again. Actual logs:

- `build/logs/release-2.5.0/pch-sdk-windows.log`
- `build/logs/release-2.5.0/pch-sdk-linux.log`
- `build/sdk-linux/pch-4a12412159a74b26a8a49f02d332c960/`

Clients already using the earlier candidate can replace `cmake/HTNConfig.cmake`
with the corrected module and regenerate their CMake projects. No runtime ABI,
atom layout or domain-language change is introduced by this packaging correction.

### Archive SHA-256

- `HTNSDK-2.5.0-windows-x86_64.zip`: `8fa21aeddba509ebec3f1800fa0e0b118e0dfaa04d944bba9bbf715081a44d76`
- `HTNSDK-2.5.0-linux-x86_64.tar.gz`: `4ce4da5ea726099cb008840b264d475d9d9834404b1d9a4d8278f64f14fa8c9e`

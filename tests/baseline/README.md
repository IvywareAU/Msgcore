# Baseline: Msgcore 4.2.1

What the last Msgcore built on MFC did, recorded so that removing MFC can be checked against it.
Targetcore has the same for 3.18.0 in its `baseline-check` folder, and uses `baseline_common.ps1` and
`baseline_files.h` from here.

| File | What it is |
|---|---|
| `class_sizes.cpp` | Prints the size of every exported class |
| `reference_files.cpp` | Writes stores and logs, with Cyrillic names and text, and compares them with `reference/` |
| `reference/store-*.p2p` | Saved stores, with 32-bit and 64-bit addressing |
| `reference/store-*.txt` | What those stores hold, read back |
| `reference/log-wide.txt` | A P2Pevent log, UTF-8 |
| `reference/log-narrow-*.txt` | The narrow overloads under a Russian and a US English thread locale. Windows only |
| `reference/class-sizes-*.txt` | Class sizes, one file per platform and configuration. Windows only |
| `run_baseline.ps1` | Builds and runs all of it against one built DLL, with `tests/out_of_memory.cpp`, and `tests/debug_macros.cpp`, which needs neither the DLL nor MFC |

The exported names are in `tools/ci/exports-*.manifest`, which `tools/ci/check_exports.ps1` checks.

## Run it

Build `Msgcore(2026).vcxproj` first, then, for the same configuration:

```powershell
pwsh tests\baseline\run_baseline.ps1 -Platform x64 -Configuration Debug
```

CI does this for Debug and Release on x64 and Win32. On Linux the CMake test `msgcore_reference`
compares the stores and `log-wide.txt`, and `msgcore_out_of_memory` makes every allocation in
`Load`, `Save` and logging fail in turn.

## Record it again

The class sizes and C++ exports here are those of `P2PString`, which replaced `CString` for 5.0.0.
Everything else is still what 4.2.1 wrote.

Only for a change that is meant, such as a class that changes size in a major version. Add `-Record`,
or take the files from the CI run: its log prints each one that differs, and its `baseline-*` artifact
holds them all. Read the difference before committing it. A store that no longer matches is a change of
file format, and is never recorded again.

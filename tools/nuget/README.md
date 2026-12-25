# Ivyware.Msgcore

Msgcore is a hierarchical data store for native C and C++ on Windows. It keeps named,
typed fields in an in-memory tree with lists, vectors, attributes and cursors, and
saves and loads the whole tree as one binary file. It is the structured message store
underneath the [Ivyware.TargetCore](https://www.nuget.org/packages/Ivyware.TargetCore)
networking library, and works on its own.

This package contains its flat C API: headers, import library, DLL and PDB for x64,
Debug and Release.

## Requirements

- **x64 only.** Other platforms stop the build with an error.
- **Visual Studio C++ projects (`.vcxproj`).** The package adds the include folder
  and import library, and copies `Msgcore.dll` and its PDB beside your program.
- **Release builds** need the x64 Visual C++ Redistributable on the target machine,
  because the DLL uses the shared C++ runtime.
- **Debug builds** need the debug runtime, so they run only where Visual
  Studio is installed.

## Rules

- Do not use one store from two threads at once.
- Load only one copy of Msgcore in a process.
- The C API in `Msgcore_c.h` is the only supported surface. The DLL also exports
  C++ classes; those are internal and may change without notice.

## Example

```c
/* Build a store, save it, load it, check it. */
#include <stdio.h>
#include <string.h>
#include <Msgcore_c.h>

static int g_failures = 0;
static void check(int ok, const char* what)
{
    printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_failures;
}

int main(void)
{
    MsgMgrHandle   hMgr;
    MsgFieldHandle hRoot, hItem;
    const char*    szName;

    printf("compiled against Msgcore %s\n", MSGCORE_VERSION_STRING);

    /* 1. Build and save */
    hMgr  = msgcore_mgr_create();
    check(msgcore_mgr_is_valid(hMgr), "store created");
    hRoot = msgcore_mgr_root(hMgr);
    hItem = msgcore_field_declare_wstr_u8(hRoot, "Name", "Alexander", 1);
    check(hItem != NULL, "string field added");
    msgcore_field_destroy(hItem);
    hItem = msgcore_field_declare_int_u8(hRoot, "Count", 42, 1);
    check(hItem != NULL, "integer field added");
    msgcore_field_destroy(hItem);
    msgcore_field_destroy(hRoot);
    check(msgcore_mgr_save_u8(hMgr, "smoke.p2p"), "store saved");
    msgcore_mgr_destroy(hMgr);

    /* 2. Load and compare */
    hMgr  = msgcore_mgr_create();
    check(msgcore_mgr_load_u8(hMgr, "smoke.p2p"), "store loaded");
    hRoot = msgcore_mgr_root(hMgr);
    hItem = msgcore_field_child_u8(hRoot, "Name");
    szName = hItem ? msgcore_field_get_wstr_u8(hItem) : NULL;
    check(szName && strcmp(szName, "Alexander") == 0, "string field read back");
    msgcore_field_destroy(hItem);
    hItem = msgcore_field_child_u8(hRoot, "Count");
    check(hItem && msgcore_field_get_int(hItem) == 42, "integer field read back");
    msgcore_field_destroy(hItem);
    msgcore_field_destroy(hRoot);
    msgcore_mgr_destroy(hMgr);

    printf(g_failures ? "MSGCORE PACKAGE FAILED\n" : "MSGCORE PACKAGE OK\n");
    return g_failures ? 1 : 0;
}
```

## Licence

Apache License 2.0. See `licenses/LICENSE` and `licenses/NOTICE` in the package.
Source: https://github.com/IvywareAU/Msgcore

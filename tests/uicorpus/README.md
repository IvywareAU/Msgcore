# UI layout corpus

The conformance corpus of the MsgcoreUiLayouts specification: 490 message bodies, each a saved
layout of one control (a list, a table, a tree, a toolbar's dock state, and 15 other layouts), and
what every kind of receiver must do with it.

| Path | What it is |
|---|---|
| `corpus/<Layout>/<case>.p2pmsg` | One body, as Msgcore saves it |
| `corpus/<Layout>/<case>.json` | For each receiver: accept or refuse, and the state it then shows |
| `corpus/receivers.json` | The receivers the cases name |
| `corpus/BODIES.txt` | Every body as text, as `bodydump.c` prints it |
| `corpusdump.c`, `bodydump.c`, `bodydump.h` | Reads every body through `Msgcore_c.h` only and compares it with `BODIES.txt` |

## What runs here

On Linux the CMake build has the test `msgcore_uicorpus`, and CI runs it on x64 and arm64. It needs
nothing but Msgcore and a C compiler, which is the point: it shows that a body reads the same on a
platform, or through a binding, where MsgcoreMFC does not run. Exit code 0 when all bodies read the
same.

```
ctest --test-dir build -R msgcore_uicorpus --output-on-failure
```

## Where it is made

The corpus is generated on Windows by the MsgcoreUiLayouts tools (`uicorpus generate`), which
apply every body to real MFC controls; those tools and the specification live with MsgcoreGUI, not
here. This folder is a copy of their output. When the corpus changes there, copy `corpus/` and the
three C files here in one commit. Do not edit a body by hand: `BODIES.txt` would no longer match it.

Every body is synthetic: names such as `alpha` and `a.txt`, widths and flags. A third of the cases
are meant to be refused.

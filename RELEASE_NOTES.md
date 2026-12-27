# Msgcore release notes

User-facing changes, newest first. The full rationale for every version, including the ones
before this file existed, is kept in `Msgcore_version.h`.

## Unreleased

- **Negative 8-bit integers on ARM Linux and Android read back negative.** An `INT08` of -5 used to
  read back as 251, through the C API and through `P3PmsgData::c_char()`. The stored bytes were
  always right, so existing files and messages now read correctly and nothing needs converting.
  On these platforms `c_char()` now returns `signed char`, so C++ programs must be rebuilt. Windows
  and x64 Linux are unchanged.

## 5.0.1

A patch release for the NuGet package. The code is the same as 5.0.0, apart from the version number.

- **The NuGet package has an icon**, and its title, description, tags and README say what Msgcore is:
  a hierarchical data store for C and C++.

## 5.0.0

A major release, made together with Targetcore 4.0.0. **Msgcore no longer uses MFC or ATL on
Windows.** It builds in a Visual Studio without those components, and `Msgcore.dll` no longer needs
`mfc140u.dll`.

**If you use the C API (`Msgcore_c.h`) or the NuGet package**, nothing changes in your code. The C
API, the message image format and saved files are the same.

**If you use the C++ classes, rebuild every program against the new headers.** Class sizes and
exported names have changed, so do not mix old and new builds. Use Targetcore 4.0.0 with this
release: older Targetcore versions do not build against it.

### `P2PString` replaces `CString`

The C++ API now takes and returns `P2PString` on Windows and Linux. MFC programs can go on using
`CString` in their own code. Include `afx.h` or `afxwin.h` before the Msgcore headers, and these work
as before:

```cpp
CString s = pEVT->GetMessage();       // a new CString
ShowText(pEVT->GetMessage());         // void ShowText(const CString&)
```

**Call `.GetString()` where the compiler reports an ambiguous conversion.** `P2PString` converts to
both `CString` and `const wchar_t*`, and in these places the compiler cannot choose between them:

```cpp
// Assigning to a CString that already exists
csWhy = pEVT->GetMessage();                                               // before
csWhy = pEVT->GetMessage().GetString();                                   // now

// Choosing between the two types
CString s = pEVT ? pEVT->GetMessage() : CString(L"none");                 // before
CString s = pEVT ? CString(pEVT->GetMessage().GetString()) : CString(L"none");   // now
```

`+=` on a `CString` can need the same edit. The lines marked "now" also compile with older versions of Msgcore, so you can
change your code before you upgrade.

Two more cases need a change:

- **Functions that fill in a `CString&`.** Pass a `P2PString` to a Msgcore function that takes a
  `P2PString&`. `P3Pmsg_SplitRootPath` still accepts `CString` and `std::vector<CString>`.
  The public functions of MsgcoreUtils take `P2PString&` as well.
- **`Format` and `printf`.** A `CString` could be passed for `%s` as it was. A `P2PString` cannot:
  write `(LPCWSTR)str` or `str.GetString()`. Visual C++ reports this as warning C4840. Compile with
  `/we4840` to make it an error, so that none is missed.

### Other changes for C++ programs

- **Includes.** The Msgcore headers no longer include MFC for you. A program that uses MFC includes
  it itself, before them: `#include <afxwin.h>`.
- **Libraries.** MFC's headers also told the linker which Windows libraries to use. A program without
  MFC may have to link `user32.lib`, `ole32.lib`, `oleaut32.lib`, `advapi32.lib` and `shell32.lib`.
  Visual Studio projects and CMake do by default.
- **Running out of memory.** A failed allocation in the library throws `std::bad_alloc`, not a
  `CMemoryException` pointer. The `catch_pCException_Cancel` and `catch_pCException_SetLast` macros
  catch both in an MFC program.
- **MFC exceptions from your callbacks.** If one reaches the library, it is reported as "Unknown
  exception", without its own text.
- **`DEBUG_NEW`.** The public headers no longer redefine `new`. Debug leak reports no longer name the
  file and line of an allocation made inside the library.
- **On Linux**, `CString` is still available as another name for `P2PString`. Narrow text converts as
  UTF-8 and no longer loses characters. The macros `USES_CONVERSION`, `W2A`, `A2W`, `T2A`, `A2T`,
  `T2W` and `W2T` are gone; use `P2PStringA` and `P2PString`.

### Fixes

- **Running out of memory no longer ends the program inside an error handler.** `Save` removes its
  temporary file when it fails, a failed `Load` or heap creation does not leak, and
  `P2PmsgMgr::Factory` returns null when it cannot load the file. Before, it could return a store
  with nothing in it.
- **Creating a message is quicker than in 4.2.2**, which measured each name and value twice.

### Speed

Compared with 4.2.1 on Windows, building paths takes 29 to 54% less time and lists about 10% less. A few
very short operations, such as writing one value to an existing field, take up to 6% longer.

## 4.2.2

A patch release. The flat C API, every exported class layout, the message image format and saved
files are unchanged.

- **Fixed: a 32-bit Windows build could not create a message with 64-bit addressing.**
  `P3PmsgBSTR(VBLock_Addr64, ...)`, and Targetcore's `P2PeerMsg64`, threw in Release builds and
  asserted in Debug. List elements added to such a message were given too little room as well.
- **Fixed: assigning to a list element asserted in Debug builds**, on every platform.
- **Assigning to a list element no longer wastes space in Release builds.** The value always moved
  to a new block, even when it fitted where it was. It now stays in place, so a message changed this
  way is shorter than the one 4.2.1 built. Both versions read both, but a byte-for-byte comparison
  with an image saved by an earlier version can differ.

## 4.2.1

A patch release. The flat C API, every exported class layout, the message image format and saved
files are unchanged.

- **Fixed: a `VT_INT` variant written to an INT32 cell was dropped.** On Windows an INT32 cell reads
  back as `VT_INT`, but `P2PmsgData_var` accepted only `VT_I4` when writing, so a value read and
  written back unchanged was lost (and asserted in Debug builds). MsgcoreMFC's property grid does
  this round trip.
- The build and test scripts use Visual Studio 2026 only.

## 4.2.0

A minor release: the flat C API (`Msgcore_c.h`) gains functions, and nothing on it is removed or
changed in signature. Saved files and the message image are unchanged.

- **New: children that share a name.** `msgcore_field_append_null`, `_int`, `_int_typed`,
  `_double`, `_bool`, `_wstr` and `_blob` (and their `_u8` twins) add a child after the last one,
  whatever its name, and return a live handle to it. The `declare` functions find a child by name,
  ignoring case, so before this a list with two entries called "pear" could not be built through
  the C API.
- **New: a child by position.** `msgcore_field_child_count` and `msgcore_field_child_at` give a
  live handle to the nth child, so the second of two children with one name can be changed.
- **Changed: blobs of every size.** `msgcore_field_get_blob` now reads every blob type; it read
  BLOB16 only and returned NULL for the rest. `msgcore_field_declare_blob` writes BLOB32 above
  65,535 bytes instead of failing.
- **New for C++ libraries: `msgcore_field_from_object`** (`Msgcore_c_cxx.h`) wraps a node as a
  handle the C API accepts. Targetcore uses it to give a message's body to C callers.

## 4.1.3

A patch release with two fixes, one for each platform. The flat C API, every exported class layout,
the message image format and saved files are unchanged.

- **Fixed: on Windows, `P2PmsgMgr::Save` could fail with "Access is denied" because another program
  had one of its files open for a moment**, such as a virus scanner, an indexer or a reader of the
  store. `Save` waited up to a second for a lock that was held, but gave up at once when a released
  lock file lingered, and when the old store was being read as it was replaced. It now waits up to a
  second in those cases too. A refusal that will not pass, such as a read-only store, is still
  reported at once. A failed `Save` left the old store intact, and still does. Windows only.
- **Fixed: `P2Pmsg.cfg` is now found on Linux**, in every place the Readme names. Before, only
  `LoadConfigFile()` with an explicit path worked there.
  - Beside the program: the path was joined with a backslash, so a file called `bin\P2Pmsg.cfg` in the
    parent folder was looked for instead. A folder name that is not ASCII was also misread.
  - Beside Msgcore's own shared library, for a host such as a JVM: never searched.
  - `P2PMSG_CONFIG`: ignored.

  **Check before upgrading on Linux:** a `P2Pmsg.cfg` that had no effect until now will take effect.
  A relative `LogFile` is now created in the configuration file's folder, not beside that folder with
  a backslash in its name. Windows is unchanged. Test: `p2p_cfgsearch` in MscsUnitTests.

## 4.1.2

A patch release with one fix. The flat C API, every exported class layout, the message image format
and saved files are unchanged.

- **Fixed: events raised while `P2Pmsg.cfg` was still being read ignored it.** The file is read on
  the first event. If other threads raised events during that read, theirs went to stderr instead of
  the configured `LogFile`, and `ErrToMessageBox: 0` could be missed, so a windowed program could
  still show a modal dialog on a hub's own thread. Those threads now wait for the read to finish.
  Windows programs with a `P2Pmsg.cfg` were affected; on Linux it was seen only as ThreadSanitizer
  reports. Test: `p2p_cfgrace` in MscsUnitTests.

## 4.1.1

A patch release with one fix, made together with Targetcore 3.17.0, which needs it. The flat C API,
every exported class layout, the message image format and saved files are unchanged.

- **Fixed: a corrupted message image could crash `AssertValid` in Release.** `P3PmsgCurs::Goto`
  followed a sibling link, and the Desc or Attr block it starts from, after checking only that the
  address lay inside the heap; the checks that it named an allocated block of the right kind were
  `ASSERT`s. On a heap built from an image (a received frame) each of those blocks is now checked
  with `P2PmsgHeap_IsValidAlloc` and for its kind before it is read, and refused with a thrown
  `P2Pevent`, as the cyclic-chain guard in the same loop already was. Heaps built in-process are
  unchanged. Found with Targetcore's byte-flip tests (`TargetcoreSuite.cpp` in MscsUnitTests).

## 4.1.0

A minor release, made together with Targetcore 3.16.0. Msgcore's internal MFC `CList` and `CMap`
collections are now standard C++ containers. The flat C API, the message image format and saved
files are unchanged, and so is the size of every exported class.

- **One C++ function changed its signature.** `P3Pmsg_SplitRootPath` takes a
  `std::vector<CString>&` instead of a `CList<CString>&`. A C++ program that calls it must be
  changed and rebuilt; nothing else in the C++ surface moved.
- **The heap's registries are standard containers.** The allocation registry, touched on every
  allocation and free of a standalone object or list, is a hash set held in one vector, so adding
  and removing entries allocates nothing. Building lists is as fast as with 4.0.1, and in the
  December bake-off its five heap-registry cases were faster on Windows in every code placement
  tested.
- **On Linux, the MFC shim no longer has `CList` or `CMap`.** Use Targetcore 3.16.0 or later with
  this release on Linux; older Targetcore releases do not build against it.
- **Fixed: a path like `.Root.pya` could crash.** A `.pya`, `.pys` or `.pyw` component with nothing
  before it was an assertion in Debug and a null dereference in Release. It is now a component of
  its own.
- **Fixed on Linux: dropping a window's triggers could leave some behind.** When a trigger list
  emptied during `P2PmsgHeap_DropTriggers`, the next address could be skipped. Windows was never
  affected.

## 4.0.1

A patch release, Linux only. It stands alone: no Targetcore release goes with it, and no
consumer needs rebuilding.

- **Fixed: a thread-ordering gap in the Linux event shim.** A thread woken by `SetEvent` could,
  rarely, see the event signalled before it saw the data the signalling thread had written.
  ThreadSanitizer caught it in about 1 run in 20 of a sealed-message test. Windows events were
  never affected.

## 4.0.0

A major release. It stands alone: no Targetcore release goes with it. **Rebuild every C++
consumer against the new headers**: the C++ classes changed size. The flat C API is unchanged,
and so are the message image format and saved files, so a program that uses only `Msgcore_c.h`,
and every message on the wire or on disk, is unaffected.

- **Field handles and cursors are far smaller.** A field handle went from 1,856 bytes to 200 and
  a cursor from 5,736 to 768 (x64). They used to carry fixed buffers they seldom used. Now:
  - the text buffers behind `ToString` and `ToStringDefs` are allocated on first use;
  - an item's 704-byte inline block is allocated only when something is rendered into it, and
    freed blocks are kept in a small per-thread cache (at most about 11 KB a thread);
  - a plain value (an int, a double) no longer allocates a separate object;
  - a cursor no longer builds its field, list and vector members until it moves onto one;
  - walking a vector reuses its element wrapper.
- **It is faster at every layer.** Against 3.8.1:
  - walking a vector is 43% to 57% faster;
  - a lookup that misses is 4% to 23% faster;
  - building a nested message is 2% to 14% faster;
  - the MsgFacade layers are 3% to 5% faster on average (C++, C API, facade and COM alike);
  - Targetcore's one-way latency is 3% to 6% lower and its throughput 7% to 13% higher, from
    64-byte to 32 KB messages.
  - Allocations per operation fell wherever there were any: building a 512-field message went
    from 539 to 25.
  - A few cheap operations (under 3 µs) are 3% to 4% slower on Linux.
- **Copying a cursor no longer copies its field, list and vector members.** The copy starts with
  them empty and builds them on its next move, which is what a moved cursor did anyway.
- **Three new C++ exports**, all on `P3PmsgObject`: `InlineVBLock`, `IsInlineAddr` and
  `kInlineSize`. Nothing was removed.

## 3.8.1

A patch release that changes only how Msgcore is compiled on Windows. It stands alone: no
Targetcore release goes with it. The flat C API, the C++ exports, every class layout, the image
format and saved files are unchanged.

- **Optimized Windows builds use `/QIntel-jcc-erratum`.** Many Intel processors from Skylake on
  run a jump slowly when it crosses or ends on a 32-byte boundary. The flag lays out code to avoid
  that. It applies to every non-Debug configuration of `Msgcore(2026).vcxproj`, and to the
  CMake `msgcore` and `msgcore_static` targets when the compiler is MSVC (not clang-cl).
- **Measured on an i7-8700** (Release x64, `msgcore_bench`, four code layouts each way): building
  a flat message is 8% to 10% faster, looking up names in a large collection up to 18% faster,
  and adopting a received message 5% to 7% faster. No case is slower. Timings also vary far less
  with code layout.
- **`Msgcore.dll` is 4.7% larger.** Processors without the erratum (AMD, newer Intel) were not
  measured; the padding is expected to cost them little.
- Linux builds are unchanged.

## 3.8.0

A minor release. It stands alone: no Targetcore release goes with it. The flat C API, the C++
exports, every class layout, the image format and saved files are unchanged.

- **Building a large message is no longer quadratic.** Adding a field first proves its name is
  new, and that used to mean comparing it with every sibling, so a message of *n* fields cost
  about *n²/2* comparisons. A collection of 32 or more children now keeps a small runtime set of
  its children's names. A name the set does not hold is known to be new without a walk, and the
  set is kept current as fields are added. Building 512 fields is about 69% faster on Windows
  and 74% faster on Linux, and the cost per field no longer grows with the message. Looking up
  a name that is absent from 512 siblings is about 96% faster.
- **Nothing changes for small messages.** At 64 fields or fewer the added work is under 1% of
  instructions retired.
- **The set is never trusted past a change.** Every operation that could add or change a name
  retires the sets on that heap, so a lookup falls back to the walk rather than giving a wrong
  answer. Names the set cannot judge (non-ASCII, chained long names) are always walked. A Debug
  build, or one with `-DP2P_NAME_FILTER_CHECK`, walks anyway after every "absent" and throws
  `NAME-FILTER-MISMATCH` if the name was there. The sets live only in memory, never in a
  message image or a saved file.

## 3.7.1

A patch release, paired with Targetcore 3.10.1. The flat C API, the C++ exports, every class
layout, the image format and saved files are unchanged.

- **The walks over a received message's object graph are now bounded.** A frame can pass the
  block-structure checks that accept an image and still carry a forged *graph* those blocks
  form — a sibling chain linked back on itself, or a descendant aimed at an ancestor. Reading
  such a message used to hang the reader (a non-terminating sibling walk) or overflow the stack
  (unbounded recursion). The sibling walks now stop at the heap's own size, and the tree
  recursion at a fixed depth, so a forged graph is refused with an exception instead. A
  well-formed message is unaffected. Found and fixed as F-P6-6; Targetcore 3.10.1 is what calls
  the now-safe whole-tree check on every message it receives.

## 3.7.0

A minor release, paired with Targetcore 3.10.0. The flat C API, the C++ exports, every class
layout, the image format and saved files are unchanged.

- **Release builds no longer validate the messages they build themselves.**
  `g_bP2Pmsg_AssertValid` now defaults to false in Release; Debug is unchanged. Targetcore reads it
  on its post paths, where it was a quarter of the CPU of a round trip. To turn it back on, set
  the environment variable `P2P_ASSERT_VALID=1` before the process starts, or set the variable to
  true. The checks on an image received from elsewhere do not read this switch and are unchanged.
- **New: `Platform/p2pshm.h`**, the shared-memory primitives under Targetcore 3.10.0's
  shared-memory transport, for Windows 8 or later and Linux. Header-only, no exported symbols.

## 3.6.2

A patch release that changes build settings only. The Visual Studio project's Release
configurations now build with full inlining (`/Ob2`, was `/Ob1`), as the CMake build always has.
The source, exports, layouts, image format and saved files are unchanged.

| `perf_ab`, 64 B, Windows Release, Visual Studio-built DLLs | 3.6.1 + Targetcore 3.7.3 | 3.6.2 + Targetcore 3.7.4 |
|---|---|---|
| one-way latency p50 | 105.0 µs | ~94 µs |
| throughput | 21.9k msg/s | ~26.4k msg/s |

`/sdl` stays on. Turning it off would recover about 4% more, but it would also remove the
`__autoclassinit2` members `/sdl` generates from the DLL's C++ export table, which programs
compiled with `/sdl` call.

## 3.6.1

A patch release: fewer heap allocations on every name lookup. The flat C API, the C++ export
surface, class layouts, the image format and saved files are unchanged; a 3.6.0 consumer runs
on it as is.

### Changed: a name lookup no longer allocates

`Exists(name)` and a one-level `SelectObject(name)` allocated a descriptor and a cursor on the
heap for every step of the path and freed them at once. They are now on the stack. The answers
are the same.

On Linux, the completion-port shim also stopped allocating on every wait.

| Targetcore message path, 64 B, 5 rounds (base 3.6.0 built in the same tree) | 3.6.0 | 3.6.1 |
|---|---|---|
| allocations per message, Linux, one-way / pipelined | 86 / 79 | 34 / 34 |
| throughput, Windows | 26.4k msg/s | 27.9k msg/s (+5.7%) |
| one-way latency p50, Windows | 92.7 µs | 89.0 µs (−4.0%) |
| throughput, Linux VM | 17.5k msg/s | 18.1k msg/s (+3.2%) |

## 3.6.0

A minor release: a fix for lookups after a child was deleted through another object, and
faster `MsgFieldRef` reads. The flat C API, the image format, saved files and every exported
class layout are unchanged. The C++ export surface gains one member, `P3PmsgCurs::IsAt`, which
`MsgFieldRef.hpp` now calls: code built against 3.6.0 headers needs a 3.6.0 DLL.

### Fixed: lookups through one object after a child was deleted through another

Two `P3PmsgField` objects over the same node each keep their own cursor. When a child was
deleted through one of them, the other's cursor was left on the freed block:

- every name lookup through that object then threw, whatever the name, until the space was
  reused;
- through the C API this showed as `msgcore_field_child` answering null for a child that
  exists;
- a lookup by index could return the freed block.

The cursor now checks that the block it stands on is still a live child of its collection
before trusting it, and walks the siblings again when it is not. SYSTEM heaps (standalone
fields) behave as before. 3.5.2 and 3.5.3 both have the defect.

### Changed: `MsgFieldRef` reads a field without walking its siblings again

A read asked a fresh walk whether the field existed and then fetched it through the parent's
cursor. It now asks the cursor first, and walks only when the cursor is somewhere else. The
answers are the same, and an `Exists()` still moves no cursor.

| `Field(parent, name).AsInt()`, last of N siblings (7 rounds, p50, Windows Release) | 3.5.3 | 3.6.0 |
|---|---|---|
| N = 1 | 729 ns | 286 ns |
| N = 8 | 1.05 µs | 286 ns |
| N = 64 | 2.55 µs | 286 ns |
| N = 512 | 13.46 µs | 285 ns |

The check costs about 14 ns on a lookup the cursor answers at once (112 → 126 ns); other
lookups and writes move by 5% or less.

### Added: `P3PmsgCurs::IsAt`

`IsAt(name)` answers whether the cursor already stands on a live item of that name. It never
walks and never moves the cursor, and answers false on a SYSTEM heap.

## 3.5.3

A patch release: one C API call is faster. The flat C API, the C++ export surface, the image
format, saved files and every exported class layout are unchanged.

### Changed: `msgcore_field_child` walks the siblings once

It asked whether the child existed and then fetched it, walking the siblings twice. It now
fetches once and answers null on a miss, as before. The answers are the same, including null
for a list or vect child.

| `msgcore_field_child`, last of N siblings (7 rounds, p50, Windows Release) | 3.5.2 | 3.5.3 |
|---|---|---|
| N = 8 | 1.58 µs | 468 ns |
| N = 64 | 3.17 µs | 466 ns |
| N = 512 | 15.2 µs | 484 ns |

## 3.5.2

A patch release: creating a message is faster. The flat C API, the C++ export surface, the
image format, saved files and every exported class layout are unchanged, and so are the bytes
of every message built.

### Changed: the message skeleton is built in place

Creating an empty message and adding its `Msg` item went through the general object model: a
name lookup on a root with no children, then a temporary field that was copied into the heap.
`InitItem` now writes the item straight into the heap, and `Exists` on the skeleton items asks
the root's own cursor.

| create + destroy (3.5.1 and 3.5.2 interleaved, 7 rounds, p50) | 3.5.1 | 3.5.2 |
|---|---|---|
| empty message, Windows Release | 5,471 ns | 3,283 ns (−40%) |
| empty message, Linux Release | 10.4 µs, 9 allocations | 6.3 µs (−40%), 7 allocations |

- **Same bytes.** A test builds 36 messages both ways — every addressing width; empty, scalar,
  string and blob values up to 3 KB — and compares the images byte for byte.
- Sorted collections and names over 63 characters take the old route, unchanged.
- `DeclareItem` (adding ordinary fields) is unchanged in this release.

## 3.5.1

A patch release: building a large message copies far less. The flat C API, the C++ export
surface, the image format, saved files and every exported class layout are unchanged.

### Changed: a message's heap doubles when it grows

When an allocation did not fit, a message's heap grew by a fifth of its size. So a message
built up to 1 MB grew 23 times and copied 5.3 times its own size doing it. It now doubles:

| built to (8 KB fields) | grows | bytes copied | build time (p50, Windows Release) |
|---|---|---|---|
| 64 KB | 8 → 4 | 3.8× → 1.1× its size | 106 → 95 µs |
| 1 MB | 23 → 8 | 5.3× → 1.2× its size | 1,978 → 1,312 µs |

- A message being built holds up to twice its live bytes in memory. It sends none of that
  slack: Targetcore 3.7.0 and later trim a message before sending it (`TrimP2Piomage`, 3.5.0).
- If you send a message's image yourself, call `TrimP2Piomage()` first, as you would on 3.5.0.
- **Stores are unchanged.** A `P2PmsgMgr` still grows by a fifth, because `Save` writes its whole
  heap and saved files stay byte-identical.
- Messages with many small fields build no faster. Their cost is the sibling insert, not the
  growth.

## 3.5.0

A minor release: a message can now be sent without its unused space. The flat C API, the image
format, saved files and every exported class layout are unchanged. The C++ export surface
gains one member, so **Targetcore 3.7.0 needs this release**.

### New: `P3PmsgBSTR::TrimP2Piomage()`

A message's wire image used to be its whole heap, including the free space at the end. A message
with one small field went out as about 2 KB. `TrimP2Piomage()` removes that free space, so the
next image ends at the message's last block.

- **One `int` field: 2,056 → 307 bytes.**
- Any receiver accepts a trimmed image, including older releases. An image says only how long it
  is, not how big its heap was, and a trimmed image passes every check a receiver makes.
- The message stays usable. If you add to it after trimming, its heap grows as it would from any
  full heap.
- It answers the bytes removed, and 0 while an image is prepared (the length is already stamped).
- Saving is unchanged: saved images are byte-identical to 3.4.7.

### Fixed: a heap created at a size that is not a multiple of 8

Such a heap rounds its storage up to a multiple of 8 but recorded the size it was asked for, so
its last free block ran past its own recorded end. Nothing read it wrongly, but the trim above
could not see that block, and sealed messages (whose copies are created at such sizes) did not
shrink. The heap now records the rounded size. Its image bytes are unchanged, and receivers
already used the rounded size.

## 3.4.7

A patch release with a **security fix** on the receive path, and faster name lookups in
messages built in-process. The flat C API, the C++ export surface, the image format and every
exported class layout are unchanged. **Upgrade if you relay or copy received messages.**

### Security: copying a received value could write past its destination

Copying a value trusted the lengths in the value's own header. A received binary value could
claim to use more bytes than its capacity. Copying it then wrote past the end of the
destination, and the bytes written were ones the sender chose. Copying could also read past the
end of the received value. A relay that copies a received message (for example, Targetcore
redirecting one) took this path.

- The copy now refuses a value whose used length is larger than its capacity.
- It refuses to read past the source value's block, or to write past the destination.
- A declared capacity larger than the destination now becomes the destination's real size,
  instead of being zero-filled past its end.
- **Setting a received value had the same flaw.** `c_vBlob`, `c_memcpy` and `c_wcscpy` trusted
  the capacity a received value declared, so writing a longer value into it could run past its
  block. They now check the block's real size and grow the value when it doesn't fit, as they
  always did for a value that was too small. `c_memset` refuses such a value.
- Values this library writes copy and set exactly as before.

### Faster: name lookups in messages built in-process

Every name is checked against its message's bounds before it is read, because a received
message's bytes come from someone else. A message this process built from empty holds no such
bytes, so a Release build now skips those checks on it.

- **Received messages are checked exactly as before.** Only a message that this process
  created empty skips the checks. One built from received or loaded bytes never does.
- **Lookups at 512 siblings, message built in-process:** −25…−29% on Windows, −15…−16% on
  Linux.
- **Building a 512-field message:** −22% on Windows and −13% on Linux.
- Debug builds still run every check.
- Only the DLL / shared library needs replacing; nothing rebuilds against new headers.

## 3.4.6

A patch release that makes name lookups a little faster again. The flat C API, the C++ export
surface, the image format and every class layout are unchanged.

### Faster: the safety bounds are read once per lookup

Each sibling a lookup steps over has its name checked against the received message's image.
The image's bounds are the same for the whole lookup, but they were read again for every
sibling. They are now read once per lookup. Every check still runs, in the same order.

- **Lookups:** −3% on Windows and −7% on Linux at 512 siblings. Misses are −9% on both.
- **Building a 512-field message:** −2% on Windows and −7% on Linux.
- Only the DLL / shared library needs replacing; nothing rebuilds against new headers.

## 3.4.5

A patch release that makes name lookups about twice as fast on Windows and three to four
times as fast on Linux, and building a large message three to six times as fast. The flat C
API, the C++ export surface, the image format and every class layout are unchanged.

### Faster: finding a name among many siblings

A lookup used to set up a cursor on every sibling it stepped over, convert the sibling's name
to a wide string (on Linux, a copy) and compare it with a locale-aware compare. Now it first
reads the stored name straight from the image, after the same safety checks as before, and
compares it as ASCII ignoring case. Most siblings are ruled out there.

- **Lookups are faster:** `Exists()`, `SelectObject()` and `FieldRef` reads at 512 siblings
  take 12.1 → 6.4 µs on Windows (−47%) and 70.6 → 19.5 µs on Linux (−72%). Misses gain the
  same share.
- **The answers are the same.** The fast check can only say "this one is different". Any
  sibling that might match goes through the original compare, and so does every name with a
  non-ASCII character, so the first match still wins and case rules are unchanged, including
  for characters such as the Kelvin sign and `ß`.

### Faster: adding a new field

Adding a field by name searched the siblings to prove the name was new, and then searched
them again to find the field it had just added. It now goes straight to the new field, which
is always the last one.

- **Building a 512-field message:** 13.25 → 4.38 ms on Windows (−67%) and 74.3 → 12.9 ms on
  Linux (−83%). Allocations are unchanged.
- Building still takes longer than linear time, because each new name must be checked against
  every sibling already there.
- Only the DLL / shared library needs replacing; nothing rebuilds against new headers.

## 3.4.4

A patch release that makes every name lookup on a received message faster. The flat C API,
the C++ export surface, the image format and every class layout are unchanged.

### Faster: name checks on a received message

When a lookup steps over the siblings of a received message, it checks each sibling's name
against the image. Each check is a few compares, but they were made through about 20 function
calls per sibling, and the same image bounds were read four times. Now the bounds are read
once and the checks run inline.

- **Lookups are faster:** `Exists()`, `SelectObject()` and `FieldRef` reads at 512 siblings
  take 15.4 → 12.1 µs on Windows (−21%) and 80.1 → 70.7 µs on Linux (−12%). Misses gain the
  same share.
- **The same checks still run.** None was dropped or loosened, and a malformed name is
  refused exactly as before, with the same message. The suite's refusal cases pass
  unchanged: a name outside its block, no terminator, a capacity larger than the block, and
  a name chained to address 0.
- Only the DLL / shared library needs replacing; nothing rebuilds against new headers.

## 3.4.3

A patch release that makes a name lookup that misses twice as fast. The flat C API, the C++
export surface, the image format and every class layout are unchanged.

### Fixed: a lookup that missed walked the siblings twice

`Exists()`, `SelectObject()` and every path lookup that did not find a plain name searched
the whole sibling list, then searched it again with the same name. (The second search exists
for stored names that contain a delimiter, such as `Log.pys`; for a plain name it repeated
the first one.) It now runs only when the path has a delimiter left.

- **Every miss is about twice as fast:** 62.5 → 30.2 µs on Windows and 304 → 155 µs on
  Linux, for a 512-sibling lookup on a received message.
- **Answers are unchanged.** A stored dotted name is still found; a new suite case pins
  that, and a plain miss still misses.
- Targetcore's message path looks names up with `Exists()`, so it benefits without a
  rebuild against new headers. Only the DLL / shared library needs replacing.

## 3.4.2

A patch release that makes images smaller. The flat C API, the C++ export surface and every
class layout are unchanged.

### Fixed: every name took a 127-byte slot

Every field, list and vect in a message reserved the full 127-byte name slot, whatever its
name: a field called `a` cost as much as one with a 63-character name. A name now takes the
room it needs: a short header plus its UTF-16 units, with a small minimum per addressing
mode.

- **Images are smaller**, by roughly the unused part of 127 bytes for every named item.
- **Old images still work.** Each name records its own size, so images written by 3.4.1 and
  earlier load, read and accept new items under 3.4.2, and 3.4.2 images are the same format.
- **Bytes on disk change.** The same tree saved by 3.4.2 is not byte-identical to 3.4.1's
  output. Anything that compares saved images byte-for-byte needs a new reference;
  MscsUnitTests' `golden_ref.p2p` has been regenerated.
- **Renaming in place:** an item's name block is now only as big as its name, so renaming it
  to a longer name moves the name to its own block (the existing chained-name path) instead
  of reusing spare room in the slot.

## 3.4.1

A patch release that brings **Android**. The flat C API, the C++ export surface, the image
format and every class layout are unchanged, and a Windows build compiles to the same code.

### New: Android (NDK), over an epoll backend

The cores now build with the Android NDK (clang, libc++, bionic) for `arm64-v8a` and `x86_64`,
API 29 and later. P2PeerLan's Android app is the first consumer: it runs them natively.

- **`Platform/p2piocp_epoll.cpp`** implements the `p2piocp` hooks over **epoll**. Android
  blocks io_uring for apps. The completion model is the same as on Windows and io_uring:
  - reads and writes on a socket complete in order;
  - every operation reports its completion;
  - a write completes in full or fails;
  - closing a socket cancels its pending work first.
- **Choosing it:** Targetcore's `P2P_IO_BACKEND=epoll` selects it, and it is the default when
  building for Android. Linux keeps io_uring by default. epoll also serves a Linux kernel too
  old for io_uring.
- **Tested:** the new `platform_iocp_epoll_test` passes 125/125 on Linux, clean under ASan and
  TSan. The whole MSCS suite built on epoll passes on Linux. P2PeerLan's native tests pass on an
  Android 14 emulator.

### Fixed (Linux and Android; nothing changes on Windows)

- **MSVC format sizes crashed bionic's printf.** `%I64`, `%I32` and `%I` are now rewritten to
  `ll`, nothing and `z` before formatting, for narrow and wide formats alike. glibc tolerated
  them by accident; on Android, `P3PmsgField::Print` crashed.
- **Pipe paths:** `p2p_pipe_path` falls back from `$XDG_RUNTIME_DIR` to `$TMPDIR`, then
  `/tmp`. Android has no `/tmp`.
- **Smaller fixes:** `CList` gains const `GetNext`/`GetPrev`, and `sys/timeb.h` is included
  only where it exists.

## 3.4.0

A minor release. The flat C API gains two calls, and nothing in it was removed or changed
signature. The C++ export surface, the image format and every class layout a consumer sees are
unchanged.

### Fixed: three ways to lose data

- **Moving a node onto a name the destination already holds destroyed the source.**
  `msgcore_field_move_child` (and the C++ `P3PmsgRefactor_Move`, all four overloads) kept the
  destination and deleted the source anyway. If the source held several items of that name, it
  moved one and deleted the rest. The move is now **refused**, and nothing changes.
- **Moving a node into its own subtree crashed the process** with a stack overflow
  (0xC00000FD). It is now **refused**, and nothing changes.
- **A p2pos held across a delete resolved to the wrong node.** The heap reuses freed blocks,
  so a cached p2pos silently named whatever node took the block. The new calls below give a
  number that is refused instead.

TreeFs already guarded both moves itself; MsgFacade's `Move` did not, and now reports
`MSGF_E_CORE` for them.

### Changed behaviour

- A refused move throws in C++ and makes `msgcore_field_move_child` return **0**.
  Previously a move onto a taken name returned 1.
- A move now moves exactly one item: the first of that name.

### New: checked inodes

```c
unsigned long long inode = msgcore_field_get_inode(hField);   /* 0 if the field has none */
MsgFieldHandle     hNode = msgcore_mgr_inode2field(hMgr, inode); /* NULL once stale */
```

An inode is the p2pos with two tags beside it: how many times its block has been freed, and a
stamp for the open store that minted it. `msgcore_mgr_inode2field` returns a live handle, or
NULL when the node was deleted, the store was reloaded or defragmented, or the inode came from
another store. It never resolves to a different node.

- **Kept in memory, never saved:** an inode is valid for one open of a store, as a FUSE inode
  is for one mount. Tracking starts on the first `msgcore_field_get_inode` call, so a store that
  never asks costs nothing.
- **A moved node gets a new inode.** `msgcore_field_move_child` copies the node to a new block,
  so fetch the inode again after a move.
- **Limits:** a p2pos above 32 bits gets no inode. A block's free count wraps after 65,536
  frees and the stamp after 65,535 stores; only an inode carrying exactly the wrapped-onto
  value could then resolve wrongly.
- **Existing p2pos calls are unchanged** and still recycle.

Guard a portable call with `MSGCORE_VERSION_AT_LEAST(3,4,0)`.

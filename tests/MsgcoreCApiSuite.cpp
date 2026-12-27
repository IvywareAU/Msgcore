// Copyright © 2026 Khrustal & Mann
//              MELBOURNE, VICTORIA, AUSTRALIA, 3000
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or
// implied. See the License for the specific language governing
// permissions and limitations under the License.
//
// MsgcoreCApiSuite.cpp
//
// Unit tests for the flat C wrapper (Msgcore_c.h) that the P2P FileSystem
// TreeFS core will call. This is the first test coverage of the C API itself
// (the other suites exercise the C++ classes directly).
//
// The load-bearing question for that filesystem design -- which is specified in
// an internal design note not published with this repository -- is: do tree
// mutations performed through C-API handles actually persist into the live
// P2PmsgMgr tree, survive a Save/Load, and remain addressable by a stable
// positional handle (the FS inode)?
//
// (Upstream this paragraph named the design note by filename. The name is
// removed rather than allowlisted, because the question it introduces is
// answered in full below and a reader loses nothing by not having the note --
// which is the difference between a citation worth exempting and one worth
// rewording. See CONTRIBUTING.md and tools/ci/check_md_citations.ps1.)
//
// The answer, established here, is nuanced and important for the FS design:
//   * msgcore_mgr_as_field / msgcore_*_select_item return a DETACHED deep copy
//     (safe to read; mutations are lost).
//   * msgcore_mgr_root / msgcore_field_child return a LIVE alias of the heap
//     node; declares / renames / retypes through those DO persist.
// These cases pin that contract and cover the new FS-support wrappers:
//   msgcore_field_get_p2pos / msgcore_mgr_p2pos2field / msgcore_mgr_p2pos2path,
//   msgcore_type_name, msgcore_field_rename_child / _move_child / _retype_child_*.

// Ported from MscsUnitTests for the release-readiness register, item 15 (Stage E). The
// cases are carried unchanged; only the precompiled-header include is replaced,
// because this repository's test build has no PCH and pulls test_mfc.h,
// exactly as tests/C4LoadTest.cpp does.
#include "test_mfc.h"

#include "Msgcore_c.h"
#include "Msgcore_c_cxx.h"
#include "P2Pmsg.h"
#include "MsgDesc.h"

#include "TestFramework.h"

#include <cwchar>
#include <cstring>
#include <string>

// ---------------------------------------------------------------------------
static void MakeTempP2pPath(wchar_t* szOut, const wchar_t* lpszLeaf)
{
    wchar_t szDir[MAX_PATH] = { 0 };
    GetTempPathW(MAX_PATH, szDir);
    swprintf_s(szOut, MAX_PATH, L"%s%s", szDir, lpszLeaf);
}

// ---------------------------------------------------------------------------
// msgcore_type_name : pure MSGCORE_DATA_* -> stable ASCII name (the ".type" file)
// ---------------------------------------------------------------------------
static void Test_CApi_TypeNames()
{
    TF_CASE("msgcore_type_name maps the documented type codes")
    {
        TF_CHECK(strcmp(msgcore_type_name(MSGCORE_DATA_INT32),  "INT32")  == 0);
        TF_CHECK(strcmp(msgcore_type_name(MSGCORE_DATA_INT64),  "INT64")  == 0);
        TF_CHECK(strcmp(msgcore_type_name(MSGCORE_DATA_DOUBLE), "DOUBLE") == 0);
        TF_CHECK(strcmp(msgcore_type_name(MSGCORE_DATA_BOOL),   "BOOL")   == 0);
        TF_CHECK(strcmp(msgcore_type_name(MSGCORE_DATA_WSTR16), "WSTR16") == 0);
        TF_CHECK(strcmp(msgcore_type_name(MSGCORE_DATA_BLOB16), "BLOB16") == 0);
        TF_CHECK(strcmp(msgcore_type_name(MSGCORE_DATA_GUID),   "GUID")   == 0);
    }
    TF_CASE("msgcore_type_name never returns NULL for unknown codes")
    {
        const char* p = msgcore_type_name(200);
        TF_CHECK(p != nullptr);
        TF_CHECK(p != nullptr && strcmp(p, "UNKNOWN") == 0);
    }
}

// ---------------------------------------------------------------------------
// Detached-vs-live contract: mutating through msgcore_mgr_as_field must NOT be
// visible in the live tree; mutating through msgcore_mgr_root MUST be.
// ---------------------------------------------------------------------------
static void Test_CApi_LiveVsDetached()
{
    TF_CASE("declares through msgcore_mgr_as_field do NOT reach the live tree")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        MsgFieldHandle hDetached = msgcore_mgr_as_field(hMgr);
        TF_CHECK(hDetached != nullptr);
        if (hDetached)
        {
            // declare returns an OWNED field handle (a new P3PmsgField) — dispose it,
            // else it leaks (LeakSanitizer, MsgcoreCApiSuite.cpp:73).
            MsgFieldHandle hDecl = msgcore_field_declare_wstr(hDetached, L"Ghost", L"x", 1);
            msgcore_field_destroy(hDecl);
        }
        msgcore_field_destroy(hDetached);

        MsgFieldHandle hLive = msgcore_mgr_root(hMgr);
        TF_CHECK(hLive != nullptr);
        TF_CHECK(hLive && msgcore_field_exists(hLive, L"Ghost") == 0);   // lost, as expected
        msgcore_field_destroy(hLive);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("declares through msgcore_mgr_root are visible via a fresh live handle")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        {
            MsgFieldHandle hLive = msgcore_mgr_root(hMgr);
            TF_CHECK(hLive != nullptr);
            if (hLive)
            {
                // declare returns an OWNED field handle — dispose it (else leaks).
                MsgFieldHandle hDecl = msgcore_field_declare_wstr(hLive, L"Real", L"x", 1);
                msgcore_field_destroy(hDecl);
            }
            msgcore_field_destroy(hLive);
        }
        {
            MsgFieldHandle hLive = msgcore_mgr_root(hMgr);
            TF_CHECK(hLive && msgcore_field_exists(hLive, L"Real") == 1);
            msgcore_field_destroy(hLive);
        }
        msgcore_mgr_destroy(hMgr);
    }
}

// ---------------------------------------------------------------------------
// The core question: build via the C API, Save, Load, read back.
// ---------------------------------------------------------------------------
static void Test_CApi_PersistThroughSaveLoad()
{
    TF_CASE("declares through a live handle persist across mgr Save/Load")
    {
        wchar_t szPath[MAX_PATH] = { 0 };
        MakeTempP2pPath(szPath, L"mscs_capi_persist.p2p");

        // --- write phase ---
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        TF_CHECK(hMgr != nullptr);
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            TF_CHECK(hRoot != nullptr);
            if (hRoot)
            {
                MsgFieldHandle hDecl = msgcore_field_declare_wstr(hRoot, L"Topic", L"Hello", 1);
                TF_CHECK(hDecl != nullptr);
                msgcore_field_destroy(hDecl);
            }
            msgcore_field_destroy(hRoot);
        }
        int saved = msgcore_mgr_save(hMgr, szPath);
        TF_CHECK_EQ(saved, 1);
        msgcore_mgr_destroy(hMgr);

        // --- read phase ---
        MsgMgrHandle hMgr2 = msgcore_mgr_open_file(szPath);
        TF_CHECK(hMgr2 != nullptr);
        if (hMgr2)
        {
            MsgFieldHandle hRoot2 = msgcore_mgr_root(hMgr2);
            TF_CHECK(hRoot2 && msgcore_field_exists(hRoot2, L"Topic") == 1);

            MsgFieldHandle hTopic = msgcore_field_child(hRoot2, L"Topic");
            TF_CHECK(hTopic != nullptr);
            const wchar_t* val = hTopic ? msgcore_field_get_wstr(hTopic) : nullptr;
            TF_CHECK(val != nullptr && wcscmp(val, L"Hello") == 0);

            msgcore_field_destroy(hTopic);
            msgcore_field_destroy(hRoot2);
            msgcore_mgr_destroy(hMgr2);
        }
        _wremove(szPath);
    }
}

// ---------------------------------------------------------------------------
// P2Pos is the FS inode: get it from a live node, resolve it back to node+path.
// ---------------------------------------------------------------------------
static void Test_CApi_P2PosRoundTrip()
{
    TF_CASE("get_p2pos round-trips through p2pos2field / p2pos2path")
    {
        wchar_t szPath[MAX_PATH] = { 0 };
        MakeTempP2pPath(szPath, L"mscs_capi_p2pos.p2p");

        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            if (hRoot)
            {
                MsgFieldHandle hDecl = msgcore_field_declare_wstr(hRoot, L"Node", L"v", 1);
                msgcore_field_destroy(hDecl);
            }
            msgcore_field_destroy(hRoot);
        }
        msgcore_mgr_save(hMgr, szPath);
        msgcore_mgr_destroy(hMgr);

        MsgMgrHandle hMgr2 = msgcore_mgr_open_file(szPath);
        TF_CHECK(hMgr2 != nullptr);
        if (hMgr2)
        {
            MsgFieldHandle hRoot2 = msgcore_mgr_root(hMgr2);
            MsgFieldHandle hNode  = hRoot2 ? msgcore_field_child(hRoot2, L"Node") : nullptr;
            TF_CHECK(hNode != nullptr);

            if (hNode)
            {
                unsigned long long pos = msgcore_field_get_p2pos(hNode);
                TF_CHECK(pos != 0ULL);

                MsgFieldHandle hByPos = msgcore_mgr_p2pos2field(hMgr2, pos);
                TF_CHECK(hByPos != nullptr);
                const wchar_t* nm = hByPos ? msgcore_field_get_name(hByPos) : nullptr;
                TF_CHECK(nm != nullptr && wcscmp(nm, L"Node") == 0);

                const wchar_t* path = msgcore_mgr_p2pos2path(hMgr2, pos);
                TF_CHECK(path != nullptr);

                msgcore_field_destroy(hByPos);
            }
            msgcore_field_destroy(hNode);
            msgcore_field_destroy(hRoot2);
            msgcore_mgr_destroy(hMgr2);
        }
        _wremove(szPath);
    }
}

// ---------------------------------------------------------------------------
// Checked inodes: msgcore_field_get_inode / msgcore_mgr_inode2field. A p2pos
// held across a delete resolves to whatever took its block; an inode refuses.
// ---------------------------------------------------------------------------
static const wchar_t* InodeName(MsgMgrHandle hMgr, unsigned long long inode, wchar_t* szOut, size_t nOut)
{
    szOut[0] = 0;
    MsgFieldHandle h = msgcore_mgr_inode2field(hMgr, inode);
    if (!h) return nullptr;
    const wchar_t* nm = msgcore_field_get_name(h);
    size_t n = 0;                          // by hand: wcsncpy_s is MSVC's
    for (; nm && nm[n] && n + 1 < nOut; ++n)
        szOut[n] = nm[n];
    szOut[n] = 0;
    msgcore_field_destroy(h);
    return szOut;
}

static void Test_CApi_Inode()
{
    TF_CASE("an inode refuses once its node is deleted and the block reused; the p2pos does not")
    {
        wchar_t szName[64];
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        msgcore_field_destroy(msgcore_field_declare_int(hRoot, L"T1", 1, 1));
        MsgFieldHandle hT1 = msgcore_field_child(hRoot, L"T1");
        const unsigned long long pos1   = msgcore_field_get_p2pos(hT1);
        const unsigned long long inode1 = msgcore_field_get_inode(hT1);
        msgcore_field_destroy(hT1);
        TF_CHECK(inode1 != 0ULL);
        TF_CHECK(InodeName(hMgr, inode1, szName, 64) && wcscmp(szName, L"T1") == 0);

        TF_CHECK_EQ(msgcore_field_delete_item(hRoot, L"T1"), 1);
        msgcore_field_destroy(msgcore_field_declare_int(hRoot, L"T2", 2, 1));
        MsgFieldHandle hT2 = msgcore_field_child(hRoot, L"T2");
        const unsigned long long inode2 = msgcore_field_get_inode(hT2);
        //  The precondition that makes this case mean anything: T2 really was
        //  handed T1's block, so T1's p2pos now names T2.
        TF_CHECK_EQ(msgcore_field_get_p2pos(hT2), pos1);
        msgcore_field_destroy(hT2);
        MsgFieldHandle hStale = msgcore_mgr_p2pos2field(hMgr, pos1);
        const wchar_t* nm = hStale ? msgcore_field_get_name(hStale) : nullptr;
        TF_CHECK(nm && wcscmp(nm, L"T2") == 0);
        msgcore_field_destroy(hStale);

        TF_CHECK(InodeName(hMgr, inode1, szName, 64) == nullptr);
        TF_CHECK(inode2 != inode1);
        TF_CHECK(InodeName(hMgr, inode2, szName, 64) && wcscmp(szName, L"T2") == 0);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("an inode from another store, or from before a reload, is refused")
    {
        wchar_t szName[64];
        wchar_t szPath[MAX_PATH] = { 0 };
        MakeTempP2pPath(szPath, L"mscs_capi_inode.p2p");

        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        msgcore_field_destroy(msgcore_field_declare_int(hRoot, L"Node", 1, 1));
        MsgFieldHandle hNode = msgcore_field_child(hRoot, L"Node");
        const unsigned long long inode = msgcore_field_get_inode(hNode);
        msgcore_field_destroy(hNode);
        msgcore_field_destroy(hRoot);

        //  Built the same way, so the same p2pos names the same-named node.
        MsgMgrHandle hOther = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        MsgFieldHandle hRootO = msgcore_mgr_root(hOther);
        msgcore_field_destroy(msgcore_field_declare_int(hRootO, L"Node", 1, 1));
        msgcore_field_destroy(hRootO);
        TF_CHECK(InodeName(hOther, inode, szName, 64) == nullptr);
        msgcore_mgr_destroy(hOther);

        TF_CHECK_EQ(msgcore_mgr_save(hMgr, szPath), 1);
        MsgMgrHandle hReopened = msgcore_mgr_open_file(szPath);
        TF_CHECK(hReopened != nullptr);
        if (hReopened)
        {
            TF_CHECK(InodeName(hReopened, inode, szName, 64) == nullptr);
            MsgFieldHandle hRootR = msgcore_mgr_root(hReopened);
            MsgFieldHandle hNodeR = hRootR ? msgcore_field_child(hRootR, L"Node") : nullptr;
            const unsigned long long inodeR = hNodeR ? msgcore_field_get_inode(hNodeR) : 0ULL;
            TF_CHECK(InodeName(hReopened, inodeR, szName, 64) && wcscmp(szName, L"Node") == 0);
            msgcore_field_destroy(hNodeR);
            msgcore_field_destroy(hRootR);
            msgcore_mgr_destroy(hReopened);
        }
        TF_CHECK(InodeName(hMgr, inode, szName, 64) && wcscmp(szName, L"Node") == 0);
        msgcore_mgr_destroy(hMgr);
        _wremove(szPath);
    }

    TF_CASE("a moved node's old inode is refused; a new one resolves")
    {
        wchar_t szName[64];
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        msgcore_field_destroy(msgcore_field_declare_int(hRoot, L"Dir", 0, 1));
        msgcore_field_destroy(msgcore_field_declare_int(hRoot, L"Leaf", 7, 1));
        MsgFieldHandle hLeaf = msgcore_field_child(hRoot, L"Leaf");
        const unsigned long long inode = msgcore_field_get_inode(hLeaf);
        msgcore_field_destroy(hLeaf);

        MsgFieldHandle hDir = msgcore_field_child(hRoot, L"Dir");
        TF_CHECK_EQ(msgcore_field_move_child(hRoot, hDir, L"Leaf"), 1);
        msgcore_field_destroy(hDir);
        TF_CHECK(InodeName(hMgr, inode, szName, 64) == nullptr);

        hDir = msgcore_field_child(hRoot, L"Dir");
        hLeaf = hDir ? msgcore_field_child(hDir, L"Leaf") : nullptr;
        const unsigned long long inodeMoved = hLeaf ? msgcore_field_get_inode(hLeaf) : 0ULL;
        TF_CHECK(InodeName(hMgr, inodeMoved, szName, 64) && wcscmp(szName, L"Leaf") == 0);
        msgcore_field_destroy(hLeaf);
        msgcore_field_destroy(hDir);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("an inode resolves to a LIVE handle; null and made-up inodes are refused")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        msgcore_field_destroy(msgcore_field_declare_wstr(hRoot, L"F", L"before", 1));
        MsgFieldHandle hF = msgcore_field_child(hRoot, L"F");
        const unsigned long long inode = msgcore_field_get_inode(hF);
        msgcore_field_destroy(hF);

        MsgFieldHandle hByInode = msgcore_mgr_inode2field(hMgr, inode);
        TF_CHECK(hByInode != nullptr);
        if (hByInode) msgcore_field_set_wstr(hByInode, L"after");
        msgcore_field_destroy(hByInode);
        hF = msgcore_field_child(hRoot, L"F");
        const wchar_t* v = hF ? msgcore_field_get_wstr(hF) : nullptr;
        TF_CHECK(v && wcscmp(v, L"after") == 0);
        msgcore_field_destroy(hF);

        //  A detached copy is not the store's node: whatever its inode, the
        //  store must not resolve it.
        MsgFieldHandle hCopy = msgcore_field_select_item(hRoot, L"F");
        const unsigned long long inodeCopy = hCopy ? msgcore_field_get_inode(hCopy) : 0ULL;
        printf("      a detached copy's inode                            %s\n", inodeCopy ? "nonzero" : "0");
        TF_CHECK(msgcore_mgr_inode2field(hMgr, inodeCopy) == nullptr);
        msgcore_field_destroy(hCopy);

        TF_CHECK_EQ(msgcore_field_get_inode(nullptr), 0ULL);
        TF_CHECK(msgcore_mgr_inode2field(hMgr, 0ULL) == nullptr);
        TF_CHECK(msgcore_mgr_inode2field(nullptr, inode) == nullptr);
        //  Right stamp and generation, an address that is no block's.
        TF_CHECK(msgcore_mgr_inode2field(hMgr, (inode & ~0xFFFFFFFFULL) | 3ULL) == nullptr);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }
}

// ---------------------------------------------------------------------------
// st_mtime: set_tstamp / get_tstamp. Also pins the P3Pmsg_GetTStamp fix (the
// getter previously read the wrong attribute key and always returned 0).
// Handles are re-resolved per op (VBHeap-relocation discipline, §4.4).
// ---------------------------------------------------------------------------
static void Test_CApi_Tstamp()
{
    TF_CASE("set_tstamp is read back by get_tstamp (getter-key fix)")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            if (hRoot)
            {
                MsgFieldHandle h = msgcore_field_declare_wstr(hRoot, L"Node", L"v", 1);
                msgcore_field_destroy(h);
            }
            msgcore_field_destroy(hRoot);
        }

        const long long kTs = 1234567890LL;
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            MsgFieldHandle hNode = hRoot ? msgcore_field_child(hRoot, L"Node") : nullptr;
            TF_CHECK(hNode != nullptr);
            if (hNode)
            {
                long long stored = msgcore_field_set_tstamp(hNode, kTs);
                TF_CHECK_EQ(stored, kTs);
            }
            msgcore_field_destroy(hNode);
            msgcore_field_destroy(hRoot);
        }

        // fresh live handle: the fixed getter must now return the stored value
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            MsgFieldHandle hNode = hRoot ? msgcore_field_child(hRoot, L"Node") : nullptr;
            TF_CHECK(hNode && msgcore_field_get_tstamp(hNode) == kTs);
            msgcore_field_destroy(hNode);
            msgcore_field_destroy(hRoot);
        }

        // an unstamped node reads 0
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            if (hRoot)
            {
                MsgFieldHandle h = msgcore_field_declare_wstr(hRoot, L"Bare", L"", 1);
                msgcore_field_destroy(h);
            }
            MsgFieldHandle hBare = hRoot ? msgcore_field_child(hRoot, L"Bare") : nullptr;
            TF_CHECK(hBare && msgcore_field_get_tstamp(hBare) == 0LL);
            msgcore_field_destroy(hBare);
            msgcore_field_destroy(hRoot);
        }

        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("set_tstamp(-1) records 'now' and it reads back identically")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            if (hRoot)
            {
                MsgFieldHandle h = msgcore_field_declare_wstr(hRoot, L"Node", L"v", 1);
                msgcore_field_destroy(h);
            }
            msgcore_field_destroy(hRoot);
        }

        long long now = 0;
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            MsgFieldHandle hNode = hRoot ? msgcore_field_child(hRoot, L"Node") : nullptr;
            if (hNode)
                now = msgcore_field_set_tstamp(hNode, -1);
            TF_CHECK(now > 0);
            msgcore_field_destroy(hNode);
            msgcore_field_destroy(hRoot);
        }
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            MsgFieldHandle hNode = hRoot ? msgcore_field_child(hRoot, L"Node") : nullptr;
            TF_CHECK(hNode && msgcore_field_get_tstamp(hNode) == now);
            msgcore_field_destroy(hNode);
            msgcore_field_destroy(hRoot);
        }
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("a timestamp persists across mgr Save/Load")
    {
        wchar_t szPath[MAX_PATH] = { 0 };
        MakeTempP2pPath(szPath, L"mscs_capi_tstamp.p2p");
        const long long kTs = 1700000000LL;

        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            if (hRoot)
            {
                MsgFieldHandle h = msgcore_field_declare_wstr(hRoot, L"Node", L"v", 1);
                msgcore_field_destroy(h);
            }
            msgcore_field_destroy(hRoot);
        }
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            MsgFieldHandle hNode = hRoot ? msgcore_field_child(hRoot, L"Node") : nullptr;
            if (hNode) msgcore_field_set_tstamp(hNode, kTs);
            msgcore_field_destroy(hNode);
            msgcore_field_destroy(hRoot);
        }
        msgcore_mgr_save(hMgr, szPath);
        msgcore_mgr_destroy(hMgr);

        MsgMgrHandle hMgr2 = msgcore_mgr_open_file(szPath);
        TF_CHECK(hMgr2 != nullptr);
        if (hMgr2)
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr2);
            MsgFieldHandle hNode = hRoot ? msgcore_field_child(hRoot, L"Node") : nullptr;
            TF_CHECK(hNode && msgcore_field_get_tstamp(hNode) == kTs);
            msgcore_field_destroy(hNode);
            msgcore_field_destroy(hRoot);
            msgcore_mgr_destroy(hMgr2);
        }
        _wremove(szPath);
    }
}

// ---------------------------------------------------------------------------
// rename(2) within a directory.
// ---------------------------------------------------------------------------
static void Test_CApi_RenameChild()
{
    TF_CASE("rename_child renames a descendant in the live tree")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            if (hRoot)
            {
                MsgFieldHandle h = msgcore_field_declare_wstr(hRoot, L"A", L"x", 1);
                msgcore_field_destroy(h);
            }
            msgcore_field_destroy(hRoot);
        }

        int rc = 0;
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            rc = msgcore_field_rename_child(hRoot, L"A", L"A2");
            msgcore_field_destroy(hRoot);
        }
        TF_CHECK_EQ(rc, 1);

        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            TF_CHECK(hRoot && msgcore_field_exists(hRoot, L"A2") == 1);
            TF_CHECK(hRoot && msgcore_field_exists(hRoot, L"A")  == 0);
            msgcore_field_destroy(hRoot);
        }

        int rcMissing = 1;
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            rcMissing = msgcore_field_rename_child(hRoot, L"Nope", L"Whatever");
            msgcore_field_destroy(hRoot);
        }
        TF_CHECK_EQ(rcMissing, 0);

        msgcore_mgr_destroy(hMgr);
    }
}

// ---------------------------------------------------------------------------
// rename(2) across directories.
// ---------------------------------------------------------------------------
static void Test_CApi_MoveChild()
{
    TF_CASE("move_child relocates a descendant between parents in the live tree")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            if (hRoot)
            {
                MsgFieldHandle h1 = msgcore_field_declare_wstr(hRoot, L"Dir",  L"", 1);
                MsgFieldHandle h2 = msgcore_field_declare_wstr(hRoot, L"Leaf", L"data", 1);
                msgcore_field_destroy(h1);
                msgcore_field_destroy(h2);
            }
            msgcore_field_destroy(hRoot);
        }

        int rc = 0;
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            MsgFieldHandle hDir  = hRoot ? msgcore_field_child(hRoot, L"Dir") : nullptr;
            TF_CHECK(hDir != nullptr);
            if (hRoot && hDir)
                rc = msgcore_field_move_child(hRoot, hDir, L"Leaf");
            msgcore_field_destroy(hDir);
            msgcore_field_destroy(hRoot);
        }
        TF_CHECK_EQ(rc, 1);

        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            TF_CHECK(hRoot && msgcore_field_exists(hRoot, L"Leaf") == 0);
            MsgFieldHandle hDir = hRoot ? msgcore_field_child(hRoot, L"Dir") : nullptr;
            TF_CHECK(hDir != nullptr);
            TF_CHECK(hDir && msgcore_field_exists(hDir, L"Leaf") == 1);
            msgcore_field_destroy(hDir);
            msgcore_field_destroy(hRoot);
        }

        msgcore_mgr_destroy(hMgr);
    }

    //  The source used to be deleted whether or not it had been copied, so this
    //  move kept the destination's 222 and destroyed the source's 111.
    TF_CASE("move_child onto a name the destination holds is refused; both survive")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        msgcore_field_destroy(msgcore_field_declare_int(hRoot, L"Src", 0, 1));
        msgcore_field_destroy(msgcore_field_declare_int(hRoot, L"Dst", 0, 1));
        MsgFieldHandle hSrc = msgcore_field_child(hRoot, L"Src");
        MsgFieldHandle hDst = msgcore_field_child(hRoot, L"Dst");
        msgcore_field_destroy(msgcore_field_declare_int(hSrc, L"n", 111, 1));
        msgcore_field_destroy(msgcore_field_declare_int(hDst, L"n", 222, 1));
        msgcore_field_destroy(hDst);
        msgcore_field_destroy(hSrc);

        hSrc = msgcore_field_child(hRoot, L"Src");
        hDst = msgcore_field_child(hRoot, L"Dst");
        TF_CHECK_EQ(msgcore_field_move_child(hSrc, hDst, L"n"), 0);
        msgcore_field_destroy(hDst);
        msgcore_field_destroy(hSrc);

        hSrc = msgcore_field_child(hRoot, L"Src");
        hDst = msgcore_field_child(hRoot, L"Dst");
        MsgFieldHandle hSrcN = hSrc ? msgcore_field_child(hSrc, L"n") : nullptr;
        MsgFieldHandle hDstN = hDst ? msgcore_field_child(hDst, L"n") : nullptr;
        TF_CHECK(hSrcN && msgcore_field_get_int(hSrcN) == 111);
        TF_CHECK(hDstN && msgcore_field_get_int(hDstN) == 222);
        msgcore_field_destroy(hDstN);
        msgcore_field_destroy(hSrcN);
        msgcore_field_destroy(hDst);
        msgcore_field_destroy(hSrc);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }

    //  Copying an item into its own subtree recursed until the stack
    //  overflowed (0xC00000FD). Both spellings: into the item, and below it.
    TF_CASE("move_child into the child itself or beneath it is refused; the tree is intact")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        msgcore_field_destroy(msgcore_field_declare_int(hRoot, L"A", 1, 1));
        MsgFieldHandle hA = msgcore_field_child(hRoot, L"A");
        msgcore_field_destroy(msgcore_field_declare_int(hA, L"B", 2, 1));
        MsgFieldHandle hB = msgcore_field_child(hA, L"B");
        msgcore_field_destroy(msgcore_field_declare_int(hB, L"Leaf", 3, 1));
        msgcore_field_destroy(hB);
        msgcore_field_destroy(hA);

        hA = msgcore_field_child(hRoot, L"A");
        TF_CHECK_EQ(msgcore_field_move_child(hRoot, hA, L"A"), 0);
        MsgFieldHandle hB2 = hA ? msgcore_field_child(hA, L"B") : nullptr;
        TF_CHECK_EQ(msgcore_field_move_child(hRoot, hB2, L"A"), 0);
        msgcore_field_destroy(hB2);
        msgcore_field_destroy(hA);

        hA = msgcore_field_child(hRoot, L"A");
        hB = hA ? msgcore_field_child(hA, L"B") : nullptr;
        MsgFieldHandle hLeaf = hB ? msgcore_field_child(hB, L"Leaf") : nullptr;
        TF_CHECK(hA && msgcore_field_get_int(hA) == 1);
        TF_CHECK(hLeaf && msgcore_field_get_int(hLeaf) == 3);
        msgcore_field_destroy(hLeaf);
        msgcore_field_destroy(hB);
        msgcore_field_destroy(hA);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }
}

// ---------------------------------------------------------------------------
// The ".type" write path.
// ---------------------------------------------------------------------------
static void Test_CApi_RetypeChild()
{
    TF_CASE("retype_child changes a child's data type in place")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            if (hRoot)
            {
                MsgFieldHandle h = msgcore_field_declare_int(hRoot, L"Num", 42, 1);
                msgcore_field_destroy(h);
            }
            msgcore_field_destroy(hRoot);
        }

        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            MsgFieldHandle hNum  = hRoot ? msgcore_field_child(hRoot, L"Num") : nullptr;
            TF_CHECK(hNum && msgcore_field_get_data_type(hNum) != MSGCORE_DATA_WSTR16);
            msgcore_field_destroy(hNum);
            msgcore_field_destroy(hRoot);
        }

        int rc = 0;
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            rc = msgcore_field_retype_child_wstr(hRoot, L"Num", L"hello");
            msgcore_field_destroy(hRoot);
        }
        TF_CHECK_EQ(rc, 1);

        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            MsgFieldHandle hNum  = hRoot ? msgcore_field_child(hRoot, L"Num") : nullptr;
            TF_CHECK(hNum && msgcore_field_get_data_type(hNum) == MSGCORE_DATA_WSTR16);
            msgcore_field_destroy(hNum);
            msgcore_field_destroy(hRoot);
        }

        int rcMissing = 1;
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            rcMissing = msgcore_field_retype_child_int(hRoot, L"Ghost", 1);
            msgcore_field_destroy(hRoot);
        }
        TF_CHECK_EQ(rcMissing, 0);

        msgcore_mgr_destroy(hMgr);
    }
}

// ---------------------------------------------------------------------------
// msgcore_type_from_name: inverse of msgcore_type_name (the ".type" write path).
// ---------------------------------------------------------------------------
static void Test_CApi_TypeFromName()
{
    TF_CASE("type_from_name inverts type_name for every code, 0xFF for unknown")
    {
        const unsigned char kCodes[] = {
            MSGCORE_DATA_NULL,  MSGCORE_DATA_INT08,  MSGCORE_DATA_UINT08,
            MSGCORE_DATA_INT16, MSGCORE_DATA_UINT16, MSGCORE_DATA_INT32,
            MSGCORE_DATA_UINT32, MSGCORE_DATA_INT64, MSGCORE_DATA_UINT64,
            MSGCORE_DATA_FLOAT, MSGCORE_DATA_DOUBLE, MSGCORE_DATA_BOOL,
            MSGCORE_DATA_BSTR16, MSGCORE_DATA_WSTR16, MSGCORE_DATA_BLOB16,
            MSGCORE_DATA_GUID,
        };
        for (unsigned char code : kCodes)
            TF_CHECK_EQ((int)msgcore_type_from_name(msgcore_type_name(code)), (int)code);

        TF_CHECK_EQ((int)msgcore_type_from_name("UNKNOWN"), 0xFF);
        TF_CHECK_EQ((int)msgcore_type_from_name("int32"),   0xFF);   // case-sensitive
        TF_CHECK_EQ((int)msgcore_type_from_name(""),        0xFF);
        TF_CHECK_EQ((int)msgcore_type_from_name(nullptr),   0xFF);
    }
}

// ---------------------------------------------------------------------------
// Headless trigger sink: a windowless host gets a function-pointer callback for
// armed nodes, in place of the HWND PostMessage.
// ---------------------------------------------------------------------------
namespace {
struct TrigCapture { int count; unsigned int lastType; unsigned long long lastPos; };
static void TrigSink(void* pUser, unsigned int nType, unsigned long long p2pos)
{
    TrigCapture* c = static_cast<TrigCapture*>(pUser);
    c->count++;
    c->lastType = nType;
    c->lastPos  = p2pos;
}
} // namespace

static void Test_CApi_TriggerSink()
{
    TF_CASE("an armed node fires the headless sink on manual fire; drop stops it")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);

        unsigned long long pos = 0;
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            MsgFieldHandle h = msgcore_field_declare_wstr(hRoot, L"Watched", L"v", 1);
            MsgFieldHandle live = msgcore_field_child(hRoot, L"Watched");
            pos = msgcore_field_get_p2pos(live);
            msgcore_field_destroy(live);
            msgcore_field_destroy(h);
            msgcore_field_destroy(hRoot);
        }
        TF_CHECK(pos != 0);

        TrigCapture cap = { 0, 0, 0 };
        msgcore_mgr_set_trigger_sink(hMgr, &TrigSink, &cap);
        msgcore_mgr_create_trigger(hMgr, MSGCORE_TRIGGER_UPDATE | MSGCORE_TRIGGER_INSERT, pos);

        // Fire UPDATE -> sink called once with (UPDATE, pos). (Avoid firing the
        // DELETE mask as a probe: ProcTriggers treats a DELETE pass as "object
        // gone" and drops ALL of the node's registrations.)
        TF_CHECK_EQ(msgcore_mgr_fire_trigger(hMgr, MSGCORE_TRIGGER_UPDATE, pos), 1);
        TF_CHECK_EQ(cap.count, 1);
        TF_CHECK_EQ((int)cap.lastType, MSGCORE_TRIGGER_UPDATE);
        TF_CHECK(cap.lastPos == pos);

        // The INSERT arm is independent and fires on its own mask.
        TF_CHECK_EQ(msgcore_mgr_fire_trigger(hMgr, MSGCORE_TRIGGER_INSERT, pos), 1);
        TF_CHECK_EQ(cap.count, 2);
        TF_CHECK_EQ((int)cap.lastType, MSGCORE_TRIGGER_INSERT);

        // Drop the UPDATE arm -> no more UPDATE callbacks; INSERT still armed.
        msgcore_mgr_drop_triggers(hMgr, MSGCORE_TRIGGER_UPDATE, pos);
        TF_CHECK_EQ(msgcore_mgr_fire_trigger(hMgr, MSGCORE_TRIGGER_UPDATE, pos), 0);
        TF_CHECK_EQ(cap.count, 2);

        // Clearing the sink is safe even while the INSERT registration remains.
        msgcore_mgr_set_trigger_sink(hMgr, nullptr, nullptr);
        TF_CHECK_EQ(msgcore_mgr_fire_trigger(hMgr, MSGCORE_TRIGGER_INSERT, pos), 1);
        TF_CHECK_EQ(cap.count, 2);   // sink cleared -> capture unchanged

        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("deleting an armed node auto-fires the sink with DELETE")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);

        unsigned long long pos = 0;
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            MsgFieldHandle h = msgcore_field_declare_wstr(hRoot, L"Doomed", L"v", 1);
            MsgFieldHandle live = msgcore_field_child(hRoot, L"Doomed");
            pos = msgcore_field_get_p2pos(live);
            msgcore_field_destroy(live);
            msgcore_field_destroy(h);
            msgcore_field_destroy(hRoot);
        }

        TrigCapture cap = { 0, 0, 0 };
        msgcore_mgr_set_trigger_sink(hMgr, &TrigSink, &cap);
        msgcore_mgr_create_trigger(hMgr, MSGCORE_TRIGGER_DELETE, pos);

        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            (void)msgcore_field_delete_item(hRoot, L"Doomed");
            msgcore_field_destroy(hRoot);
        }
        TF_CHECK_EQ(cap.count, 1);
        TF_CHECK_EQ((int)cap.lastType, MSGCORE_TRIGGER_DELETE);
        TF_CHECK(cap.lastPos == pos);

        msgcore_mgr_destroy(hMgr);
    }
}

// ---------------------------------------------------------------------------
// Handle validation across the flat C ABI (SECURITY_REVIEW M1)
//
// Every handle typedef in Msgcore_c.h is `void*`, and until the registry landed
// each entry point static_cast<>ed whatever arrived straight to its C++ class.
// Three things were therefore indistinguishable from a valid handle: a pointer
// this API never issued, one it issued and has since destroyed, and one of a
// DIFFERENT kind (nine unrelated classes, one ABI).
//
// These cases drive the C surface the way a hostile or merely buggy FFI caller
// would. The bogus-pointer case uses (void*)0x1 deliberately: any design that
// validates by reading a magic word THROUGH the caller's pointer faults there,
// which is why the registry never dereferences what it is handed.
//
// The last case is the control. Without it every case here would still pass
// against an API that answered "invalid" to everything.
// ---------------------------------------------------------------------------
static void Test_CApi_HandleGuards()
{
    TF_CASE("a pointer the C API never issued is refused, not dereferenced")
    {
        void* pvBogus = (void*)0x1;         // faults on any read-through check

        TF_CHECK_EQ(msgcore_mgr_is_dirty(pvBogus), 0);
        TF_CHECK(msgcore_mgr_get_filename(pvBogus) == nullptr);
        TF_CHECK(msgcore_mgr_root(pvBogus)         == nullptr);
        TF_CHECK(msgcore_field_child(pvBogus, L"x") == nullptr);
        TF_CHECK_EQ(msgcore_field_exists(pvBogus, L"x"), 0);
        TF_CHECK(msgcore_curs_get_field(pvBogus)   == nullptr);
        TF_CHECK_EQ(msgcore_list_get_count(pvBogus), 0);
        TF_CHECK_EQ(msgcore_vect_get_count(pvBogus), 0);

        //  Destroy must also refuse it rather than delete it.
        msgcore_field_destroy(pvBogus);
        msgcore_mgr_destroy(pvBogus);
    }

    TF_CASE("a destroyed handle is refused, and a second destroy is a no-op")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create();
        TF_CHECK(hMgr != nullptr);

        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        TF_CHECK(hRoot != nullptr);
        TF_CHECK(msgcore_field_declare_int(hRoot, L"n", 1, 1) != nullptr);

        msgcore_field_destroy(hRoot);

        //  The value is unchanged - it is the same address the caller still
        //  holds - but the API no longer answers to it.
        TF_CHECK_EQ(msgcore_field_exists(hRoot, L"n"), 0);
        TF_CHECK(msgcore_field_child(hRoot, L"n") == nullptr);

        //  Double destroy: refused, not a double free.
        msgcore_field_destroy(hRoot);

        msgcore_mgr_destroy(hMgr);
        TF_CHECK_EQ(msgcore_mgr_is_dirty(hMgr), 0);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("a handle of the wrong kind is refused")
    {
        MsgMgrHandle   hMgr  = msgcore_mgr_create();
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        TF_CHECK(hMgr != nullptr && hRoot != nullptr);

        MsgCursHandle hCurs = msgcore_curs_from_field(hRoot);
        TF_CHECK(hCurs != nullptr);

        //  Each of these is a live handle - of the wrong class. Before the
        //  registry every one of them was a static_cast into a foreign object.
        TF_CHECK_EQ(msgcore_mgr_is_dirty(hRoot), 0);          // field spent as manager
        TF_CHECK(msgcore_mgr_root(hCurs)        == nullptr);  // cursor spent as manager
        TF_CHECK_EQ(msgcore_field_exists(hMgr, L"x"), 0);     // manager spent as field
        TF_CHECK_EQ(msgcore_list_get_count(hRoot), 0);        // field spent as list
        TF_CHECK_EQ(msgcore_vect_get_count(hCurs), 0);        // cursor spent as vector
        TF_CHECK(msgcore_curs_get_field(hRoot)  == nullptr);  // field spent as cursor

        //  Destroying under the wrong kind must not delete the object either -
        //  the handle is still usable afterwards.
        msgcore_curs_destroy(hRoot);
        TF_CHECK_EQ(msgcore_field_exists(hRoot, L"anything"), 0);   // answers, does not crash
        TF_CHECK(msgcore_field_declare_int(hRoot, L"n", 7, 1) != nullptr);

        msgcore_curs_destroy(hCurs);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("the registry still says yes to a live handle of the right kind")
    {
        //  The control. Every case above would pass against an API that refused
        //  everything; this is what makes them mean what they say.
        MsgMgrHandle   hMgr  = msgcore_mgr_create();
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        TF_CHECK(hMgr != nullptr && hRoot != nullptr);

        TF_CHECK(msgcore_field_declare_int(hRoot, L"live", 42, 1) != nullptr);
        TF_CHECK_EQ(msgcore_field_exists(hRoot, L"live"), 1);

        MsgFieldHandle hChild = msgcore_field_child(hRoot, L"live");
        TF_CHECK(hChild != nullptr);
        TF_CHECK_EQ(msgcore_field_get_int(hChild), 42);

        MsgCursHandle hCurs = msgcore_curs_from_field(hRoot);
        TF_CHECK(hCurs != nullptr);
        msgcore_curs_destroy(hCurs);

        msgcore_field_destroy(hChild);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }
}

// ---------------------------------------------------------------------------
// msgcore_field_is_sole : an export whose TRUE is a guarantee and whose FALSE
// is not the opposite one.
//
// These cases exist for the CONTRACT rather than for the arithmetic -- the
// arithmetic is pinned on the C++ side, by Test_SoleCollectionCursors and its
// neighbours in MsgcoreSuite.cpp, which can read the heap's own refcount. What
// is pinned HERE is the pair of promises Msgcore_c.h publishes above the
// declaration, in the only vocabulary a flat caller has: handles.
//
// The last case is the load-bearing one and it asserts a FALSE. It is there so
// that a later reader who finds the asymmetry untidy and "fixes" FALSE into the
// opposite guarantee breaks a test rather than a consumer: the shortfall it
// pins is a real reference on the store's own heap, not a bug.
// ---------------------------------------------------------------------------
static void CApiSoleRow(const char* pszWhat, MsgFieldHandle h)
{
    printf("      %-50s is_sole=%d\n", pszWhat, msgcore_field_is_sole(h));
}

static void Test_CApi_IsSole()
{
    TF_CASE("TRUE is a guarantee: a detached copy nobody else can reach")
    {
        MsgMgrHandle   hMgr  = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        TF_CHECK(hRoot != nullptr);
        msgcore_field_destroy(msgcore_field_declare_int(hRoot, L"n", 7, 1));

        //  select_item is the detached half of the header's contract: a deep
        //  copy, exempt from rule 2 and unable to see the tree.
        MsgFieldHandle hCopy = msgcore_field_select_item(hRoot, L"n");
        TF_CHECK(hCopy != nullptr);
        CApiSoleRow("a detached copy of a leaf", hCopy);
        TF_CHECK_EQ(msgcore_field_is_sole(hCopy), 1);

        //  The guarantee, spent: mutate in place, and nobody is looking.
        msgcore_field_set_int(hCopy, 99);
        TF_CHECK_EQ(msgcore_field_get_int(hCopy), 99);

        MsgFieldHandle hLive = msgcore_field_child(hRoot, L"n");
        TF_CHECK(hLive != nullptr);
        TF_CHECK_EQ(msgcore_field_get_int(hLive), 7);       // unmoved

        msgcore_field_destroy(hLive);
        msgcore_field_destroy(hCopy);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("the FIELD's answer, not the object's: a floater with descendants")
    {
        //  The width of the TRUE half, pinned. msgcore_field_is_sole forwards to
        //  P3PmsgField::IsSole, which subtracts the sub-objects the field made
        //  itself; P3PmsgObject::IsSole cannot tell those from a stranger and
        //  answers FALSE from the moment a field is asked for its descendants.
        //  That is stack_paths.md section 26's headline row, reached flat. If
        //  this case ever reads 0, somebody has narrowed the export to the
        //  object's question and the guarantee got smaller without the header
        //  or the manifest moving.
        MsgMgrHandle   hMgr  = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        MsgFieldHandle hCopy = msgcore_mgr_as_field(hMgr);     // detached, grown
        TF_CHECK(hCopy != nullptr);
        CApiSoleRow("a detached store copy, untouched", hCopy);

        MsgListHandle hList = msgcore_field_declare_list(hCopy, L"kids");
        TF_CHECK(hList != nullptr);
        msgcore_list_destroy(hList);       // the only OTHER view, gone again

        //  What is left holding the heap besides hCopy is hCopy's own
        //  P3PmsgDesc, cached by the declare. It is the field's, so it is
        //  subtracted, so the answer stays TRUE.
        CApiSoleRow("... once it has been given a descendant", hCopy);
        TF_CHECK_EQ(msgcore_field_is_sole(hCopy), 1);

        msgcore_field_destroy(hCopy);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("FALSE where it is earned: a second live view of one item")
    {
        MsgMgrHandle   hMgr  = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        TF_CHECK(hRoot != nullptr);
        msgcore_field_destroy(msgcore_field_declare_int(hRoot, L"n", 7, 1));

        MsgFieldHandle hA = msgcore_field_child(hRoot, L"n");
        MsgFieldHandle hB = msgcore_field_child(hRoot, L"n");
        TF_CHECK(hA != nullptr && hB != nullptr);
        CApiSoleRow("one of two live handles on the same item", hA);
        TF_CHECK_EQ(msgcore_field_is_sole(hA), 0);
        TF_CHECK_EQ(msgcore_field_is_sole(hB), 0);

        //  This is the thing FALSE is warning about, when it happens to be
        //  right: an in-place write through hA is visible through hB.
        msgcore_field_set_int(hA, 99);
        TF_CHECK_EQ(msgcore_field_get_int(hB), 99);

        msgcore_field_destroy(hB);
        msgcore_field_destroy(hA);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("FALSE IS NOT A GUARANTEE: the only handle on a store reads FALSE")
    {
        //  THE ROW THAT MUST NOT BE 'FIXED'. hRoot is the one and only field
        //  handle this API has issued against hMgr; no second flat view of that
        //  item exists, and the caller cannot make one without asking. The
        //  answer is 0 anyway, because the store holds references on its own
        //  heap that the field cannot attribute to itself -- see stack_paths.md
        //  section 36, which measures the shortfall at exactly one and shows it
        //  is deliberate.
        //
        //  If this ever reads 1, somebody has taught FALSE to mean "a second
        //  view exists". It does not and must not: the header says so in as
        //  many words, and a consumer that inverted it would write in place on
        //  the strength of a count that was merely short.
        MsgMgrHandle   hMgr  = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 1u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        TF_CHECK(hRoot != nullptr);
        CApiSoleRow("the sole flat handle on an untouched store root", hRoot);
        TF_CHECK_EQ(msgcore_field_is_sole(hRoot), 0);

        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("an invalid handle answers 0, which is the answer that promises nothing")
    {
        void* pvBogus = (void*)0x1;                  // faults on any read-through check
        TF_CHECK_EQ(msgcore_field_is_sole(pvBogus), 0);

        MsgMgrHandle   hMgr  = msgcore_mgr_create();
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        TF_CHECK(hRoot != nullptr);

        TF_CHECK_EQ(msgcore_field_is_sole(hMgr), 0); // manager spent as field
        msgcore_field_destroy(hRoot);
        TF_CHECK_EQ(msgcore_field_is_sole(hRoot), 0);// destroyed handle

        msgcore_mgr_destroy(hMgr);
    }
}

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// 4.2.0: bodies with repeated names, blobs of every size, children by position
// (the MsgcoreUiLayouts platform floor, gaps G1-G3)
// ---------------------------------------------------------------------------

// The name and int value of each child of the store's root, as "name=value,"
static std::wstring CApiChildren(MsgMgrHandle hMgr)
{
    std::wstring str;
    MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
    const int n = msgcore_field_child_count(hRoot);
    for (int i = 0; i < n; i++)
    {
        MsgFieldHandle h = msgcore_field_child_at(hRoot, i);
        if (!h) { str += L"?,"; continue; }
        long long v = 0; int bUnsigned = 0;
        wchar_t sz[96];
        if (msgcore_field_get_int_any(h, &v, &bUnsigned))
            swprintf(sz, 96, L"%ls=%lld,", msgcore_field_get_name(h), v);
        else
            swprintf(sz, 96, L"%ls,", msgcore_field_get_name(h));
        str += sz;
        msgcore_field_destroy(h);
    }
    msgcore_field_destroy(hRoot);
    return str;
}

static void Test_CApi_UiBodies()
{
    TF_CASE("append keeps children of one name apart, in order; declare does not")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 8u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        // G1 as found: three declares, three handles, one child
        MsgFieldHandle a = msgcore_field_declare_int(hRoot, L"pear", 1, 0);
        MsgFieldHandle b = msgcore_field_declare_int(hRoot, L"pear", 2, 0);
        MsgFieldHandle c = msgcore_field_declare_int(hRoot, L"PEAR", 3, 0);
        TF_CHECK(a && b && c);
        msgcore_field_destroy(a); msgcore_field_destroy(b); msgcore_field_destroy(c);
        msgcore_field_destroy(hRoot);
        TF_CHECK(CApiChildren(hMgr) == L"pear=1,");

        // Append: one child each
        hRoot = msgcore_mgr_root(hMgr);
        msgcore_field_truncate(hRoot);
        msgcore_field_destroy(hRoot);
        const wchar_t* aNames[3] = { L"pear", L"pear", L"PEAR" };
        for (int i = 0; i < 3; i++)
        {
            hRoot = msgcore_mgr_root(hMgr);
            MsgFieldHandle h = msgcore_field_append_int(hRoot, aNames[i], i + 1);
            TF_CHECK(h != nullptr);
            TF_CHECK(h && msgcore_field_get_int(h) == i + 1);      // the new one, not the first of its name
            msgcore_field_destroy(h);
            msgcore_field_destroy(hRoot);
        }
        TF_CHECK(CApiChildren(hMgr) == L"pear=1,pear=2,PEAR=3,");
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("a negative INT08 reads back negative")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 8u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        const long long aValues[4] = { -128, -1, 0, 127 };
        for (int i = 0; i < 4; i++)
        {
            MsgFieldHandle h[2] = {
                msgcore_field_declare_int_typed(hRoot, L"Declared", aValues[i], MSGCORE_DATA_INT08, 1),
                msgcore_field_append_int_typed(hRoot, L"Appended", aValues[i], MSGCORE_DATA_INT08) };
            for (int n = 0; n < 2; n++)
            {
                long long value = 999;
                int bUnsigned   = 1;
                TF_CHECK(h[n] && msgcore_field_get_data_type(h[n]) == MSGCORE_DATA_INT08);
                TF_CHECK(msgcore_field_get_int_any(h[n], &value, &bUnsigned) == 1);
                TF_CHECK(value == aValues[i] && bUnsigned == 0);
                msgcore_field_destroy(h[n]);
            }
        }
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("every append type, and a live handle that reaches the tree")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 8u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        MsgFieldHandle h[8] = {
            msgcore_field_append_null(hRoot, L"Rows"),
            msgcore_field_append_int_typed(hRoot, L"Item", 0xFFFFFFFF0ll, MSGCORE_DATA_UINT64),
            msgcore_field_append_int_typed(hRoot, L"Item", -5, MSGCORE_DATA_INT16),
            msgcore_field_append_double(hRoot, L"Item", 2.5),
            msgcore_field_append_bool(hRoot, L"Item", 7),
            msgcore_field_append_wstr(hRoot, L"Item", L"caf\u00e9"),
            msgcore_field_append_blob(hRoot, L"Item", "abc", 3),
            msgcore_field_append_int(hRoot, L"Item", 9) };
        const unsigned char aTypes[8] = { MSGCORE_DATA_NULL, MSGCORE_DATA_UINT64, MSGCORE_DATA_INT16, MSGCORE_DATA_DOUBLE
                                        , MSGCORE_DATA_BOOL, MSGCORE_DATA_WSTR16, MSGCORE_DATA_BLOB16, MSGCORE_DATA_INT32 };
        for (int i = 0; i < 8; i++)
        {
            TF_CHECK(h[i] != nullptr);
            msgcore_field_destroy(h[i]);
        }
        msgcore_field_destroy(hRoot);
        hRoot = msgcore_mgr_root(hMgr);
        TF_CHECK_EQ(msgcore_field_child_count(hRoot), 8);
        for (int i = 0; i < 8; i++)
        {
            MsgFieldHandle hc = msgcore_field_child_at(hRoot, i);
            TF_CHECK(hc && msgcore_field_get_data_type(hc) == aTypes[i]);
            msgcore_field_destroy(hc);
        }
        MsgFieldHandle hc = msgcore_field_child_at(hRoot, 5);
        TF_CHECK(hc && wcscmp(msgcore_field_get_wstr(hc), L"caf\u00e9") == 0);
        msgcore_field_destroy(hc);
        hc = msgcore_field_child_at(hRoot, 3);
        TF_CHECK(hc && msgcore_field_get_double(hc) == 2.5);
        msgcore_field_destroy(hc);

        // Children for the first of two equal names, then the second
        msgcore_field_destroy(msgcore_field_append_null(hRoot, L"Row"));
        msgcore_field_destroy(hRoot);
        hRoot = msgcore_mgr_root(hMgr);
        msgcore_field_destroy(msgcore_field_append_null(hRoot, L"Row"));
        msgcore_field_destroy(hRoot);
        hRoot = msgcore_mgr_root(hMgr);
        MsgFieldHandle hSecond = msgcore_field_child_at(hRoot, 9);
        TF_CHECK(hSecond && wcscmp(msgcore_field_get_name(hSecond), L"Row") == 0);
        msgcore_field_destroy(msgcore_field_append_wstr(hSecond, L"Text", L"second"));
        msgcore_field_destroy(hSecond);
        msgcore_field_destroy(hRoot);
        hRoot = msgcore_mgr_root(hMgr);
        MsgFieldHandle hAttr = msgcore_field_child_at(hRoot, 9);
        MsgAttrHandle  oAttr = msgcore_attr_from_field(hAttr, 1);
        msgcore_field_destroy(msgcore_attr_declare_int(oAttr, L"sel", 1, 1));
        msgcore_attr_destroy(oAttr);
        msgcore_field_destroy(hAttr);
        msgcore_field_destroy(hRoot);
        hRoot = msgcore_mgr_root(hMgr);
        MsgFieldHandle hFirst = msgcore_field_child_at(hRoot, 8);
        hSecond = msgcore_field_child_at(hRoot, 9);
        TF_CHECK_EQ(msgcore_field_child_count(hFirst), 0);
        TF_CHECK_EQ(msgcore_field_is_attributed(hFirst), 0);
        TF_CHECK_EQ(msgcore_field_child_count(hSecond), 1);
        TF_CHECK_EQ(msgcore_field_is_attributed(hSecond), 1);
        MsgFieldHandle hText = msgcore_field_child_at(hSecond, 0);
        TF_CHECK(hText && wcscmp(msgcore_field_get_wstr(hText), L"second") == 0);
        msgcore_field_destroy(hText);
        msgcore_field_destroy(hFirst);
        msgcore_field_destroy(hSecond);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("children by position: range, lists, a field with none, bad handles")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 8u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        TF_CHECK_EQ(msgcore_field_child_count(hRoot), 0);
        TF_CHECK(msgcore_field_child_at(hRoot, 0) == nullptr);
        TF_CHECK_EQ(msgcore_field_is_descendant(hRoot), 0);          // asking created nothing
        msgcore_field_destroy(msgcore_field_append_int(hRoot, L"a", 1));
        msgcore_field_destroy(hRoot);
        hRoot = msgcore_mgr_root(hMgr);
        MsgListHandle hList = msgcore_field_declare_list(hRoot, L"l");
        msgcore_list_destroy(hList);
        msgcore_field_destroy(hRoot);
        hRoot = msgcore_mgr_root(hMgr);
        TF_CHECK_EQ(msgcore_field_child_count(hRoot), 2);              // lists count
        TF_CHECK(msgcore_field_child_at(hRoot, 1) == nullptr);         // but are not fields
        TF_CHECK(msgcore_field_child_at(hRoot, 2) == nullptr);
        TF_CHECK(msgcore_field_child_at(hRoot, -1) == nullptr);
        TF_CHECK(msgcore_field_child_at(nullptr, 0) == nullptr);
        TF_CHECK_EQ(msgcore_field_child_count(nullptr), 0);
        TF_CHECK_EQ(msgcore_field_child_count((MsgFieldHandle)&hMgr), 0);
        // Refused names add nothing
        TF_CHECK(msgcore_field_append_int(hRoot, L"x123456789x123456789x123456789x123456789x123456789x1234567890123", 1) == nullptr);
        TF_CHECK(msgcore_field_append_int(hRoot, nullptr, 1) == nullptr);
        TF_CHECK(msgcore_field_append_wstr(hRoot, L"w", nullptr) == nullptr);
        TF_CHECK(msgcore_field_append_blob(hRoot, L"b", nullptr, 4) == nullptr);
        TF_CHECK(msgcore_field_append_blob(hRoot, L"b", "x", -1) == nullptr);
        TF_CHECK(msgcore_field_append_int(nullptr, L"a", 1) == nullptr);
        msgcore_field_destroy(hRoot);
        hRoot = msgcore_mgr_root(hMgr);
        TF_CHECK_EQ(msgcore_field_child_count(hRoot), 2);
        // An empty name is a name: a status-bar part with no text has one
        MsgFieldHandle hEmpty = msgcore_field_append_int(hRoot, L"", 1);
        TF_CHECK(hEmpty && wcscmp(msgcore_field_get_name(hEmpty), L"") == 0);
        msgcore_field_destroy(hEmpty);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);

        // A detached copy takes appends to itself
        MsgFieldHandle hFloat = msgcore_field_create();
        msgcore_field_destroy(msgcore_field_append_int(hFloat, L"x", 1));
        msgcore_field_destroy(msgcore_field_append_int(hFloat, L"x", 2));
        TF_CHECK_EQ(msgcore_field_child_count(hFloat), 2);
        msgcore_field_destroy(hFloat);
    }

    TF_CASE("blobs of every size: BLOB16 to 65,535 bytes, BLOB32 above, both read")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 8u << 20);
        std::string strBig ( 70000, '\0' );
        for (size_t i = 0; i < strBig.size(); i++) strBig[i] = (char)(i * 7 + 3);
        const int aSizes[4] = { 0, 65535, 65536, 70000 };
        for (int nSize : aSizes)
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            MsgFieldHandle h = msgcore_field_append_blob(hRoot, L"Rtf", strBig.data(), nSize);
            TF_CHECK(h != nullptr);
            TF_CHECK(h && msgcore_field_get_data_type(h) == ( nSize <= 65535 ? MSGCORE_DATA_BLOB16 : MSGCORE_DATA_BLOB32 ));
            msgcore_field_destroy(h);
            msgcore_field_destroy(hRoot);
            hRoot = msgcore_mgr_root(hMgr);
            h = msgcore_field_child_at(hRoot, msgcore_field_child_count(hRoot) - 1);
            int nRead = -1;
            const void* p = msgcore_field_get_blob(h, &nRead);
            TF_CHECK_EQ(nRead, nSize);
            TF_CHECK(nSize == 0 || ( p && memcmp(p, strBig.data(), (size_t)nSize) == 0 ));
            msgcore_field_destroy(h);
            msgcore_field_destroy(hRoot);
        }
        // declare too: 70,000 bytes failed before 4.2.0
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        MsgFieldHandle h = msgcore_field_declare_blob(hRoot, L"Big", strBig.data(), 70000, 1);
        TF_CHECK(h && msgcore_field_get_data_type(h) == MSGCORE_DATA_BLOB32);
        msgcore_field_destroy(h);
        msgcore_field_destroy(hRoot);
        hRoot = msgcore_mgr_root(hMgr);
        h = msgcore_field_child(hRoot, L"Big");
        int nRead = 0;
        TF_CHECK(msgcore_field_get_blob(h, &nRead) != nullptr && nRead == 70000);
        msgcore_field_destroy(h);
        // Not a blob
        MsgFieldHandle hInt = msgcore_field_append_int(hRoot, L"i", 1);
        nRead = 5;
        TF_CHECK(msgcore_field_get_blob(hInt, &nRead) == nullptr && nRead == 0);
        msgcore_field_destroy(hInt);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("a body with repeated names survives save and load, in order")
    {
        wchar_t szPath[MAX_PATH] = { 0 };
        MakeTempP2pPath(szPath, L"mscs_capi_uibody.p2p");
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 8u << 20);
        const wchar_t* aNames[4] = { L"Text", L"Text", L"text", L"Text" };
        for (int i = 0; i < 4; i++)
        {
            MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
            msgcore_field_destroy(msgcore_field_append_int(hRoot, aNames[i], 10 + i));
            msgcore_field_destroy(hRoot);
        }
        TF_CHECK_EQ(msgcore_mgr_save(hMgr, szPath), 1);
        msgcore_mgr_destroy(hMgr);
        MsgMgrHandle hMgr2 = msgcore_mgr_open_file(szPath);
        TF_CHECK(hMgr2 != nullptr);
        if (hMgr2)
        {
            TF_CHECK(CApiChildren(hMgr2) == L"Text=10,Text=11,text=12,Text=13,");
            msgcore_mgr_destroy(hMgr2);
        }
        _wremove(szPath);
    }

    TF_CASE("the _u8 twins: names and values in UTF-8")
    {
        MsgMgrHandle hMgr = msgcore_mgr_create_nn(MSGCORE_ADDR_64, 4096, 8u << 20);
        MsgFieldHandle hRoot = msgcore_mgr_root(hMgr);
        MsgFieldHandle h = msgcore_field_append_wstr_u8(hRoot, "Caf\xC3\xA9", "\xE4\xB8\xAD x");
        TF_CHECK(h != nullptr);
        msgcore_field_destroy(h);
        msgcore_field_destroy(hRoot);
        hRoot = msgcore_mgr_root(hMgr);
        msgcore_field_destroy(msgcore_field_append_wstr_u8(hRoot, "Caf\xC3\xA9", "two"));
        msgcore_field_destroy(hRoot);
        hRoot = msgcore_mgr_root(hMgr);
        msgcore_field_destroy(msgcore_field_append_null_u8(hRoot, "n"));
        msgcore_field_destroy(msgcore_field_append_int_u8(hRoot, "i", 1));
        msgcore_field_destroy(hRoot);
        hRoot = msgcore_mgr_root(hMgr);
        TF_CHECK_EQ(msgcore_field_child_count(hRoot), 4);
        h = msgcore_field_child_at(hRoot, 0);
        TF_CHECK(h && strcmp(msgcore_field_get_name_u8(h), "Caf\xC3\xA9") == 0);
        TF_CHECK(h && strcmp(msgcore_field_get_wstr_u8(h), "\xE4\xB8\xAD x") == 0);
        msgcore_field_destroy(h);
        TF_CHECK(msgcore_field_append_int_u8(hRoot, nullptr, 1) == nullptr);
        TF_CHECK(msgcore_field_append_wstr_u8(hRoot, "w", nullptr) == nullptr);
        msgcore_field_destroy(hRoot);
        msgcore_mgr_destroy(hMgr);
    }

    TF_CASE("msgcore_field_from_object: a C++ node, read and written through the C API")
    {
        P3PmsgItem oBody ( L"Msg", P3PmsgData() );
        oBody.r_Desc() += P3PmsgItem ( L"x", P3PmsgData((INT32)7) );
        MsgFieldHandle h = msgcore_field_from_object ( oBody.r_Object() );
        TF_CHECK(h != nullptr);
        TF_CHECK_EQ(msgcore_field_child_count(h), 1);
        msgcore_field_destroy(msgcore_field_append_int(h, L"x", 8));
        msgcore_field_destroy(h);
        TF_CHECK_EQ((int)oBody.r_Desc().GetCount(), 2);              // the write reached the C++ node
        TF_CHECK(msgcore_field_from_object ( P3PmsgObject() ) == nullptr);
    }
}

void RunMsgcoreCApiSuite()
{
    Test_CApi_TypeNames();
    Test_CApi_TypeFromName();
    Test_CApi_LiveVsDetached();
    Test_CApi_PersistThroughSaveLoad();
    Test_CApi_P2PosRoundTrip();
    Test_CApi_Inode();
    Test_CApi_Tstamp();
    Test_CApi_RenameChild();
    Test_CApi_MoveChild();
    Test_CApi_RetypeChild();
    Test_CApi_TriggerSink();
    Test_CApi_IsSole();
    Test_CApi_HandleGuards();
    Test_CApi_UiBodies();
}

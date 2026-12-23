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
//  Platform layer — narrow MFC shim.
//
//  Part of the Msgcore + Targetcore Linux port (see the Linux port plan §4.3).
//
//  The two libraries use MFC narrowly: CObject + DECLARE/IMPLEMENT_DYNCREATE (on
//  P2PeerConPlc), CString, ASSERT/VERIFY/AfxCheckMemory/
//  DEBUG_NEW. On _WIN32 real MFC is used and this shim is skipped, so both DLLs stay
//  MFC extension DLLs (no consumer disruption). On Linux the shim supplies façades
//  over std:: containers and assert().
//
//  Phase status: Windows side = skip (real MFC). Linux side is a Phase-1 deliverable;
//  the CObject/CRuntimeClass façades are declared here as scaffold and fleshed out
//  once the used member set is inventoried from the legacy call sites. (CList/CMap
//  were too, until the MFC -> std substitution removed every use - see below.)
//
#pragma once

#if defined(_WIN32)
  // Real MFC is in force (pulled by stdafx.h). Nothing to shim.
#else
  #include <cassert>
  #include <list>
  #include <vector>
  #include <unordered_map>  // no shim user left; kept for files that got it from here
  #include <ctime>
  #include <mutex>          // CMutex -> std::recursive_mutex
  #include "p2pstr.h"

  //  ASSERT / VERIFY / memory macros (§4.3). The first two, and TRACE0, are
  //  p2pdebug.h's on both platforms.
  #include "p2pdebug.h"
  #define ASSERT_VALID(p)       ((void)0)
  #define AfxCheckMemory()      (true)
  #define TRACE(...)            ((void)0)

  //  MFC calling-convention / linkage macros used on the message-map declarations
  //  (P2Pwin32.h Find*/Dispatch* protos, P2PmsgMaps.h map tables). AFXAPI is __stdcall
  //  (no-op off-Windows); AFX_COMDAT is __declspec(selectany) — a def that may appear in
  //  multiple TUs and must dedup, so map it to GCC's weak (the selectany equivalent).
  //  Undefined, AFXAPI derails every `RET AFXAPI Func(...)` proto into "expected
  //  initializer", which then suppresses the file-scope `class P2PeerTarget;` fwd-decls
  //  later in P2PmsgMaps.h — one macro clears that whole cascade.
  #ifndef AFXAPI
  #define AFXAPI
  #endif
  #ifndef AFX_CDECL
  #define AFX_CDECL
  #endif
  #ifndef AFX_COMDAT
  #define AFX_COMDAT            __attribute__((weak))
  #endif
  #ifndef AFX_MANAGE_STATE
  #define AFX_MANAGE_STATE(p)   ((void)0)
  #endif

  //  Misc MFC helpers named in the compiled set. UNUSED(x) marks a parameter used only
  //  in some builds; AfxIsValidAddress is a debug memory probe (always "valid" here, as
  //  IsBadWritePtr); CN_COMMAND is an MFC control-notification code (unused live on Linux).
  #ifndef UNUSED
  #define UNUSED(x)             ((void)(x))
  #endif
  #ifndef UNUSED_ALWAYS
  #define UNUSED_ALWAYS(x)      ((void)(x))
  #endif
  inline BOOL AfxIsValidAddress(const void* p, unsigned long, BOOL = TRUE) { return p != nullptr; }
  #ifndef CN_COMMAND
  #define CN_COMMAND 0
  #endif

  //  Neutralize any `#define new DEBUG_NEW` in a program that uses the libraries (their own
  //  headers have none since phase 2 of the MFC removal): defining NO_DEBUG_NEW
  //  skips the guarded blocks, and defining DEBUG_NEW as `new` makes an unguarded
  //  `#define new DEBUG_NEW` expand new -> DEBUG_NEW -> new (self-limiting, harmless).
  #ifndef NO_DEBUG_NEW
  #define NO_DEBUG_NEW
  #endif
  #ifndef DEBUG_NEW
  #define DEBUG_NEW new
  #endif

  //  CObject + minimal CRuntimeClass for DYNCREATE factory creation (§4.3).
  //  Keep the macro spelling identical to the legacy code.
  struct CRuntimeClass;      // Phase 1: minimal runtime-class record
  class  CObject {           // Phase 1: virtual dtor + Serialize hook subset
  public:
      virtual ~CObject() = default;
  };
  #define DECLARE_DYNCREATE(cls)   /* Phase 1 */
  #define IMPLEMENT_DYNCREATE(cls, base) /* Phase 1 */

  //  MSVC `__super::Method()` extension (GCC has no equivalent). The only live use in
  //  the compiled set is `__super::AssertValid()`, a debug-only MFC validation hook.
  //  Rather than hard-code each class's base, route __super:: to a dummy carrying the
  //  called methods as no-ops — compiles regardless of the real hierarchy, and the
  //  (debug-only) validation is simply skipped on Linux. Add methods here if new
  //  __super:: targets surface.
  struct P2P__super {
      static void AssertValid() {}
      static void Reset() {}
      static void Nullify() {}
      template <class... A> static void Print(A&&...) {}   // e.g. Print(FILE*, indent, depth)
  };
  #define __super P2P__super

  //  MFC CException base. Caught as `CException*`, may yield a message, and Delete()s
  //  itself (MFC exceptions are heap-owned).
  class CException {
  public:
      virtual ~CException() = default;
      virtual BOOL GetErrorMessage(LPTSTR buf, UINT n, PUINT /*pHelp*/ = nullptr) const {
          if (buf && n) buf[0] = 0; return TRUE; }
      virtual void Delete() { delete this; }
  };

  //  What a failed `new` throws in an MFC program, by pointer. There is one of
  //  them for the whole process, as in MFC, so Delete() leaves it alone.
  //  Nothing in the libraries throws it on Linux. tests/out_of_memory.cpp does,
  //  to show that they handle it.
  class CMemoryException : public CException {
  public:
      BOOL GetErrorMessage(LPTSTR buf, UINT n, PUINT /*pHelp*/ = nullptr) const override {
          if (buf && n) { std::wcsncpy(buf, L"Out of memory.", n); buf[n - 1] = 0; }
          return TRUE; }
      void Delete() override {}
  };
  inline void AfxThrowMemoryException() {
      static CMemoryException s_oException;
      throw &s_oException;
  }

  //  MFC CTime subset. Ctor from a 64-bit epoch-seconds value (__time64_t), plus the
  //  six field getters the TIME64 formatting path calls. Uses localtime_r (POSIX).
  class CTime {
      std::tm m_tm{};
  public:
      CTime() = default;
      CTime(__int64 secs) { std::time_t t = (std::time_t)secs; localtime_r(&t, &m_tm); }
      int GetYear()   const { return m_tm.tm_year + 1900; }
      int GetMonth()  const { return m_tm.tm_mon + 1; }
      int GetDay()    const { return m_tm.tm_mday; }
      int GetHour()   const { return m_tm.tm_hour; }
      int GetMinute() const { return m_tm.tm_min; }
      int GetSecond() const { return m_tm.tm_sec; }
  };

  //  MFC COleDateTime subset (TargetcoreLog timestamps). Only the local-time field
  //  getters + the static GetCurrentTime() the logging path uses; a std::tm backs it,
  //  same as CTime.
  class COleDateTime {
      std::tm m_tm{};
  public:
      COleDateTime() = default;
      static COleDateTime GetCurrentTime() {
          COleDateTime d; std::time_t t = std::time(nullptr); localtime_r(&t, &d.m_tm); return d; }
      int GetYear()   const { return m_tm.tm_year + 1900; }
      int GetMonth()  const { return m_tm.tm_mon + 1; }
      int GetDay()    const { return m_tm.tm_mday; }
      int GetHour()   const { return m_tm.tm_hour; }
      int GetMinute() const { return m_tm.tm_min; }
      int GetSecond() const { return m_tm.tm_sec; }
  };

  //  MFC CMutex / CSingleLock (the AfxMt sync pair). Win32 CMutex is recursive, so a
  //  std::recursive_mutex backs it (Risk #4). CSingleLock is the scoped guard the log
  //  TU uses; ctor(mutex, bInitiallyLock) + Lock()/Unlock()/IsLocked().
  class CMutex {
      std::recursive_mutex m_m;
  public:
      CMutex(BOOL = FALSE, const wchar_t* = nullptr, void* = nullptr) {}
      BOOL Lock()      { m_m.lock();   return TRUE; }
      BOOL Lock(DWORD) { m_m.lock();   return TRUE; }
      BOOL Unlock()    { m_m.unlock(); return TRUE; }
  };
  class CSingleLock {
      CMutex* m_p; bool m_locked = false;
  public:
      explicit CSingleLock(CMutex* p, BOOL bInitialLock = FALSE) : m_p(p) { if (bInitialLock) Lock(); }
      ~CSingleLock() { if (m_locked) Unlock(); }
      BOOL Lock()          { if (m_p) m_p->Lock();          m_locked = true;  return TRUE; }
      BOOL Unlock()        { if (m_p && m_locked) m_p->Unlock(); m_locked = false; return TRUE; }
      BOOL IsLocked() const { return m_locked ? TRUE : FALSE; }
  };

  //  Minimal CWinApp — the compiled set reads only m_nThreadID (P2PeerContextSwap via
  //  AfxGetApp()). A single process-wide instance suffices; m_nThreadID is the id of the
  //  first caller (the main/UI thread on Windows).
  class CWinApp {
  public:
      DWORD          m_nThreadID  = 0;
      const wchar_t* m_pszAppName = L"p2pmsg";
  };
  inline CWinApp* AfxGetApp() {
      static CWinApp app;
      if (app.m_nThreadID == 0) app.m_nThreadID = GetCurrentThreadId();
      return &app;
  }

  //  No CList or CMap. The façades that stood here (an intrusive doubly-linked
  //  list behind the POSITION cursor, and an unordered_map over insertion-ordered
  //  nodes) went with Phase 3 of the MFC -> std substitution
  //  plan: Msgcore and Targetcore use std containers, and
  //  nothing else in MSCS that builds on Linux used either. POSITION itself is
  //  still p2ptypes.h's, for MsgList/MsgVect's cursor.

#endif // _WIN32

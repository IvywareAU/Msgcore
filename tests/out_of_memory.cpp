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
//
//  out_of_memory.cpp - loading, saving and logging when memory runs out
//
//      out_of_memory <empty folder to work in>
//
//  NOTES: Every allocation of every operation below is made to fail once: alone,
//         and together with all that follow it. Both are done twice, with a
//         failed new throwing MFC's CMemoryException pointer and std::bad_alloc
//       : The operation then has to report failure in its usual way or succeed.
//         It must not let an exception out, end the program, leak, or damage a
//         store that was already on disk
//       : Refer alloc_failure.h for how an allocation is made to fail
//       : Exit code 0 when all of it holds, 1 when anything does not, 2 when a
//         file could not be written, 3 when the program was terminated
#include <afx.h>
#include <afxwin.h>

#include "Msgexception.h"
#include "P2PmsgMgr.h"
#include "P2PmsgBSTR.h"
#include "baseline/baseline_files.h"
#include "alloc_failure.h"

#include <exception>
#include <filesystem>
#include <string>

#ifdef _WIN32
CWinApp theApp;
#endif

namespace fs = std::filesystem;
using namespace alloc_failure;

static const wchar_t kValue[] = L"\u041F\u0440\u0438\u0432\u0435\u0442";    // "Privet"
static const HRESULT kNoMemory = (HRESULT)0x8007000EL;                      // E_OUTOFMEMORY

static fs::path     s_oFolder;
static std::wstring s_strStore;        // a saved store
static std::wstring s_strImage;        // a file that holds a message image
static std::wstring s_strTarget;       // what Save and Factory write
static std::string  s_strLog;
static std::string  s_strBefore;       // the target's bytes before a run

static std::string
Bytes ( const fs::path& oPath )
{
    std::string str;
    ReadAll ( oPath.string(), str );
    return str;
}

static void
Fill ( P3PmsgItem& oItem )
{
    oItem.r_Desc ( P3PmsgField::AttrCMD_Create );
    for ( int i = 0; i < 60; i++ )
      oItem.r_Desc ( ) += P3PmsgField ( ( L"Name" + std::to_wstring ( i ) ).c_str(), P3PmsgData ( kValue ) );
}

static bool
IsFilled ( P3PmsgItem& oItem )
{
    return oItem.DESC.Exists ( L"Name59" ) && !wcscmp ( oItem.DESC[L"Name59"].r_data ( ).c_wstr ( ), kValue );
}

//  One failed allocation leaves enough memory to say what happened. When all
//  fail there may be no event, but then there must not be an old one either
static const char*
CheckLastEvent ( )
{
    P2Pevent *pEVT = GetP2Pevent ( );
    if ( !pEVT )
      return s_bRunAll ? nullptr : "there is no last event";
    if ( !wcscmp ( pEVT->GetModule ( ), L"Stale" ) )
      return "the last event is an old one";
    if ( pEVT->GetHRESULT ( ) != kNoMemory )
      return "the last event does not have E_OUTOFMEMORY";
    if ( !wcsstr ( (LPCWSTR)pEVT->GetMessage ( ), L"Out of memory" ) )
      return "the last event does not say Out of memory";
    return nullptr;
}

static const char*
CheckLog ( )
{
    //  Without memory the entry can go to stderr instead
    if ( s_bRunAll || Bytes ( s_strLog ).find ( "Out of memory" ) != std::string::npos )
      return nullptr;
    return "the log does not say Out of memory";
}

static void
ClearLog ( )
{
    std::remove ( s_strLog.c_str() );
}

//  An event from earlier, which a failure must not leave as the last one
static void
SetStaleEvent ( )
{
    EVERR->Module ( L"Stale" )->Message ( L"from earlier" )->SetLast ( );
}

///////////////////////////////////////////////////////////////////////
//  Load
static void
TestLoad ( const char *pszName, const std::wstring& strFile, bool bImage )
{
    P2PmsgMgr *pMgr = nullptr;
    Sweep ( pszName
      , [&] { SetStaleEvent ( ); pMgr = new P2PmsgMgr ( ); }
      , [&] { return pMgr->Load ( strFile.c_str() ) != FALSE; }
      , [&] ( bool bOk, long ) -> const char*
        {
          if ( !bOk )
          {
            if ( const char *psz = CheckLastEvent ( ) )
              return psz;
            if ( !pMgr->Load ( strFile.c_str() ) )
              return "a second Load, with memory, failed";
          }
          if ( bImage )
            return nullptr;
          return IsFilled ( *pMgr ) ? nullptr : "the store was not read right";
        }
      , [&] { delete pMgr; pMgr = nullptr; } );
}

static void
TestFactoryOpen ( )
{
    P2PmsgMgr *pMgr = nullptr;
    Sweep ( "Factory, open"
      , [&] { SetStaleEvent ( ); }
      , [&] { pMgr = P2PmsgMgr::Factory ( s_strStore.c_str(), FILE_SHARE_READ ); return pMgr != nullptr; }
      , [&] ( bool bOk, long ) -> const char*
        {
          if ( !bOk )
            return CheckLastEvent ( );
          return IsFilled ( *pMgr ) ? nullptr : "a manager without the store was returned";
        }
      , [&] { delete pMgr; pMgr = nullptr; } );
}

static void
TestFactoryNew ( )
{
    P2PmsgMgr *pMgr = nullptr;
    Sweep ( "Factory, new file"
      , [&] { SetStaleEvent ( ); fs::remove ( s_strTarget ); }
      , [&] { pMgr = P2PmsgMgr::Factory ( s_strTarget.c_str(), VBLock_Addr32, 4096, 1u << 20 ); return pMgr != nullptr; }
      , [&] ( bool bOk, long ) -> const char* { return bOk ? nullptr : CheckLastEvent ( ); }
      , [&] { delete pMgr; pMgr = nullptr; } );
}

static void
TestIsValid ( )
{
    Sweep ( "P2PmsgMgr_IsValid"
      , [&] { ClearLog ( ); }
      , [&] { return P2PmsgMgr_IsValid ( s_strStore.c_str() ) != FALSE; }
      , [&] ( bool, long ) -> const char* { return nullptr; }
      , [&] { } );
}

///////////////////////////////////////////////////////////////////////
//  Save
static void
TestSave ( const char *pszName, bool bDefragment )
{
    P2PmsgMgr *pMgr = nullptr;
    Sweep ( pszName
      , [&]
        {
          ClearLog ( );
          WriteAll ( fs::path(s_strTarget).string(), "what was there before" );
          pMgr = new P2PmsgMgr ( );
          if ( !pMgr->Load ( s_strStore.c_str() ) )
            std::exit ( 2 );
        }
      , [&] { return pMgr->Save ( s_strTarget.c_str(), bDefragment ) != FALSE; }
      , [&] ( bool bOk, long ) -> const char*
        {
          for ( const fs::directory_entry& oFile : fs::directory_iterator ( s_oFolder ) )
            if ( oFile.path().extension() == ".tmp" || oFile.path().extension() == ".lock" )
            {
              fs::remove ( oFile.path() );
              return "a temporary file was left behind";
            }
          if ( !bOk )
          {
            if ( Bytes ( s_strTarget ) != "what was there before" )
              return "the old file was damaged";
            if ( const char *psz = CheckLog ( ) )
              return psz;
            if ( !IsFilled ( *pMgr ) )
              return "the manager lost its content";
            if ( !pMgr->Save ( s_strTarget.c_str(), bDefragment ) )
              return "a second Save, with memory, failed";
          }
          P2PmsgMgr oMgr;
          if ( !oMgr.Load ( s_strTarget.c_str() ) || !IsFilled ( oMgr ) )
            return "what was saved does not read back";
          return nullptr;
        }
      , [&] { delete pMgr; pMgr = nullptr; } );
}

///////////////////////////////////////////////////////////////////////
//  Logging, and the catch macros themselves
static void
TestCancel ( )
{
    P2Pevent *pEVT = nullptr;
    Sweep ( "Cancel, to a log file"
      , [&]
        {
          ClearLog ( );
          pEVT = EVERR->Module ( L"Reference" )->Message ( L"%ls", kValue )->Advice ( L"%ls", kValue )
                      ->SetFParam ( L"nParam", P3PmsgData ( (int)7 ) )->HResult ( kNoMemory );
        }
      , [&] { pEVT->Cancel ( ); return true; }
      , [&] ( bool, long nFailed ) -> const char*
        {
          //  A failure can cost the text of the event, but not every trace of it
          return s_bRunAll || !nFailed || !Bytes ( s_strLog ).empty ( ) ? nullptr : "nothing was logged";
        }
      , [&] { } );
}

enum Throws { Throws_Event, Throws_Memory, Throws_Other };

static void
ThrowOne ( Throws eThrows, P2Pevent *pEVT )
{
    if ( eThrows == Throws_Event )
      throw pEVT;
    if ( eThrows == Throws_Other )
      throw 1;
    if ( s_eKind == Kind_BadAlloc )
      throw std::bad_alloc ( );
    AfxThrowMemoryException ( );
}

static void
CatchAndCancel ( Throws eThrows, P2Pevent *pEVT ) noexcept
{
    try { ThrowOne ( eThrows, pEVT ); }
    catch_pP2Pevent_Cancel
    catch_pCException_Cancel
    catch_ALL_Cancel
}

static void
CatchAndSetLast ( Throws eThrows, P2Pevent *pEVT ) noexcept
{
    try { ThrowOne ( eThrows, pEVT ); }
    catch_pP2Pevent_SetLast
    catch_pCException_SetLast
    catch_ALL_SetLast
}

static void
TestMacros ( )
{
    static const struct { Throws eThrows; const char *pszCancel, *pszSetLast; } aCase[] =
      { { Throws_Event,  "catch and Cancel, an event",       "catch and SetLast, an event" }
      , { Throws_Memory, "catch and Cancel, no memory",      "catch and SetLast, no memory" }
      , { Throws_Other,  "catch and Cancel, something else", "catch and SetLast, something else" } };
    for ( const auto& oCase : aCase )
    {
      P2Pevent *pEVT = nullptr;
      const auto Prepare = [&]
      {
        ClearLog ( );
        SetStaleEvent ( );
        pEVT = oCase.eThrows == Throws_Event ? EVERR->Message ( L"thrown" ) : nullptr;
      };
      Sweep ( oCase.pszCancel, Prepare
        , [&] { CatchAndCancel ( oCase.eThrows, pEVT ); return true; }
        , [&] ( bool, long nFailed ) -> const char*
          {
            const std::string strLog = Bytes ( s_strLog );
            if ( oCase.eThrows == Throws_Memory )
              return CheckLog ( );
            return s_bRunAll || !strLog.empty ( ) || nFailed > 1 ? nullptr : "nothing was logged";
          }
        , [&] { } );
      if ( oCase.eThrows == Throws_Event )
      {
        //  Keeps the event it is given, so it has nothing to allocate
        Prepare ( );
        Arm ( 1, true );
        CatchAndSetLast ( oCase.eThrows, pEVT );
        Disarm ( );
        if ( GetP2Pevent ( ) != pEVT )
        {
          printf ( "  FAIL  %s: it is not the last event\n", oCase.pszSetLast );
          alloc_failure::s_nBad++;
        }
        delete IsolateP2Pevent ( );
        continue;
      }
      Sweep ( oCase.pszSetLast, Prepare
        , [&] { CatchAndSetLast ( oCase.eThrows, pEVT ); return true; }
        , [&] ( bool, long nFailed ) -> const char*
          {
            //  Here the handler itself is short of memory, so there may be no event
            if ( !GetP2Pevent ( ) )
              return nFailed ? nullptr : "there is no last event";
            if ( oCase.eThrows == Throws_Memory )
              return CheckLastEvent ( );
            return wcscmp ( GetP2Pevent ( )->GetModule ( ), L"Stale" ) ? nullptr : "the last event is an old one";
          }
        , [&] { } );
    }
}

///////////////////////////////////////////////////////////////////////
//  What a failed new throws out of the library, before relying on it
static bool
ThrowsKind ( Kind eKind )
{
    SetKind ( eKind );
    const char *pszGot = "nothing";
    Arm ( 1, true );
    try                         { P2PmsgMgr oMgr; }
    catch ( CMemoryException * ){ pszGot = Name ( Kind_MfcPointer ); }
    catch ( std::bad_alloc& )   { pszGot = Name ( Kind_BadAlloc ); }
    catch ( ... )               { pszGot = "something else"; }
    const long nFailed = Disarm ( );
    const bool bRight = nFailed && !strcmp ( pszGot, Name ( eKind ) );
    printf ( "  %s  a failed new in the library throws %s\n", bRight ? "ok  " : "FAIL", pszGot );
    return bRight;
}

static void
WriteFiles ( )
{
    P2PmsgMgr oMgr ( VBLock_Addr32, 4096, 1u << 20 );
    Fill ( oMgr );
    if ( !oMgr.Save ( s_strStore.c_str() ) )
      std::exit ( 2 );

    P3PmsgBSTR oMsg ( VBLock_Addr32, 2048 );
    Fill ( oMsg.InitItem ( VBLockBSTR_MSG, P3PmsgData ( (int)7 ) ) );
    oMsg.PrepareP2Piomage ( ~(DWORD)0 );
    WriteAll ( fs::path(s_strImage).string(), std::string ( (const char *)oMsg.P2Piomage ( ), oMsg.P2PiomageSize ( ) ) );
    oMsg.ReleaseP2Piomage ( );
}

int
main ( int argc, char **argv )
{
    if ( argc != 2 )
    {
      printf ( "usage: out_of_memory <empty folder to work in>\n" );
      return 2;
    }
#ifdef _WIN32
    if ( !AfxWinInit ( ::GetModuleHandle(NULL), NULL, ::GetCommandLine(), 0 ) )
      return 2;
#endif
    AssertsToStderr ( );
    std::set_terminate ( OnTerminate );
    s_oFolder = argv[1];
    fs::create_directories ( s_oFolder );
    s_strStore  = ( s_oFolder / "store.p2p"  ).wstring();
    s_strImage  = ( s_oFolder / "image.p2p"  ).wstring();
    s_strTarget = ( s_oFolder / "target.p2p" ).wstring();
    s_strLog    = ( s_oFolder / "log.txt"    ).string();
    P2Pevent::ForceTextOutput ( true );
    P2Pevent::SetLogFile ( fs::path(s_strLog).wstring().c_str() );
    WriteFiles ( );

    if ( !Install ( ) )
    {
      printf ( "  FAIL  allocations cannot be made to fail here\n" );
      return 1;
    }
    for ( const Kind eKind : { Kind_MfcPointer, Kind_BadAlloc } )
    {
      if ( !ThrowsKind ( eKind ) )
      {
        alloc_failure::s_nBad++;
        continue;
      }
      TestMacros ( );
      TestCancel ( );
      TestLoad ( "Load, a store", s_strStore, false );
      TestLoad ( "Load, a message image", s_strImage, true );
      TestFactoryOpen ( );
      TestFactoryNew ( );
      TestIsValid ( );
      TestSave ( "Save", false );
      TestSave ( "Save, defragmented", true );
    }
    P2Pevent::SetLogFile ( nullptr );
    printf ( "%d runs, %d failure(s)\n", s_nRuns, alloc_failure::s_nBad );
    return alloc_failure::s_nBad ? 1 : 0;
}

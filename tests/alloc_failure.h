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
//  alloc_failure.h - makes a chosen memory allocation fail, inside the library
//  as well as in the test program
//  NOTES: Shared by out_of_memory.cpp here and in Targetcore's baseline-check.
//         Include it in ONE source file of a program, after the library headers
//       : Only allocations of the thread that called Arm are counted, and
//         either the nth alone fails or the nth and every later one
//       : Windows: every malloc, and so every operator new whether MFC's or the
//         C runtime's, ends in a HeapAlloc call by the C runtime DLL. That
//         call is redirected here. It works in Release too, where the debug
//         allocation hook does not. One Debug-only allocation is exempt, refer
//         IsIteratorRecord
//       : Linux: operator new of the program replaces the one the shared
//         library uses. malloc itself is left alone
//       : What a failed new throws is chosen with SetKind. With MFC it is a
//         CMemoryException pointer, without MFC std::bad_alloc. Until MFC is
//         gone both can occur in one process, since CString throws MFC's
//         whatever operator new does
#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

namespace alloc_failure
{

enum Kind { Kind_BadAlloc, Kind_MfcPointer };

static thread_local bool t_bArmed   = false;
static thread_local bool t_bAll     = false;     // the nth and all after it
static thread_local long t_nToFail  = 0;
static thread_local long t_nFailed  = 0;
static Kind              s_eKind    = Kind_BadAlloc;
static int               s_nBad     = 0;         // failures found

//  Whether the allocation being made now has to fail
static bool
FailNow ( ) noexcept
{
    if ( !t_bArmed )
      return false;
    if ( t_nToFail > 1 )
    {
      t_nToFail--;
      return false;
    }
    if ( t_nToFail < 1 && !t_bAll )
      return false;
    t_nToFail = 0;
    t_nFailed++;
    return true;
}

static void
Arm ( long nToFail, bool bAll ) noexcept
{
    t_nToFail = nToFail;
    t_bAll    = bAll;
    t_nFailed = 0;
    t_bArmed  = true;
}

//  Returns how many allocations were made to fail
static long
Disarm ( ) noexcept
{
    t_bArmed = false;
    return t_nFailed;
}

}

#ifdef _WIN32

#include <dbghelp.h>
#pragma comment ( lib, "dbghelp.lib" )

namespace alloc_failure
{

typedef LPVOID (WINAPI *HeapAllocFnc)( HANDLE, DWORD, SIZE_T );
static HeapAllocFnc s_pfnHeapAlloc = nullptr;

//  Whether this is the record that a Debug standard container allocates to check
//  its iterators
//  NOTES: Constructors such as std::wstring() allocate it although they are
//         noexcept, so failing it ends the program inside the standard library,
//         whatever our code does. It is therefore never made to fail
//       : Known only by its size, so other allocations of two pointers are left
//         alone in Debug as well. Release has no such record and fails them all
static bool
IsIteratorRecord ( SIZE_T nSize ) noexcept
{
#ifdef _DEBUG
    //  What the debug heap adds: its block header, and 4 bytes after the block
    const SIZE_T nAdded = ( sizeof(void*) == 8 ? 48 : 32 ) + 4;
    return nSize == nAdded + 2 * sizeof(void*);
#else
    (void)nSize;
    return false;
#endif
}

static LPVOID WINAPI
FailingHeapAlloc ( HANDLE hHeap, DWORD dwFlags, SIZE_T nSize )
{
    if ( !IsIteratorRecord ( nSize ) && FailNow ( ) )
      return nullptr;
    return s_pfnHeapAlloc ( hHeap, dwFlags, nSize );
}

#ifdef _DEBUG
//  An ASSERT in the library is a failure too. On Linux it ends the program
static int __cdecl
OnAssert ( int nType, char *, int * )
{
    if ( nType == _CRT_ASSERT )
      s_nBad++;
    return FALSE;                      // and report it as usual
}
#endif

//  Redirects the C runtime's HeapAlloc. False when that cannot be done
static bool
Install ( )
{
#ifdef _DEBUG
    _CrtSetReportHook ( OnAssert );
    char *pBase = (char *)::GetModuleHandleW ( L"ucrtbased.dll" );
#else
    char *pBase = (char *)::GetModuleHandleW ( L"ucrtbase.dll" );
#endif
    if ( !pBase )
      return false;
    const IMAGE_NT_HEADERS *pNt = (const IMAGE_NT_HEADERS *)( pBase + ((const IMAGE_DOS_HEADER *)pBase)->e_lfanew );
    const IMAGE_DATA_DIRECTORY& oDir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if ( !oDir.VirtualAddress )
      return false;
    for ( const IMAGE_IMPORT_DESCRIPTOR *pDll = (const IMAGE_IMPORT_DESCRIPTOR *)( pBase + oDir.VirtualAddress )
        ; pDll->Name; pDll++ )
    {
      if ( !pDll->OriginalFirstThunk )
        continue;
      const IMAGE_THUNK_DATA *pName = (const IMAGE_THUNK_DATA *)( pBase + pDll->OriginalFirstThunk );
      IMAGE_THUNK_DATA       *pCall = (IMAGE_THUNK_DATA *)( pBase + pDll->FirstThunk );
      for ( ; pName->u1.AddressOfData; pName++, pCall++ )
      {
        if ( IMAGE_SNAP_BY_ORDINAL(pName->u1.Ordinal) )
          continue;
        const IMAGE_IMPORT_BY_NAME *pBy = (const IMAGE_IMPORT_BY_NAME *)( pBase + pName->u1.AddressOfData );
        if ( strcmp ( (const char *)pBy->Name, "HeapAlloc" ) != 0 )
          continue;
        DWORD dwWas = 0;
        if ( !::VirtualProtect ( &pCall->u1.Function, sizeof(pCall->u1.Function), PAGE_READWRITE, &dwWas ) )
          return false;
        s_pfnHeapAlloc = (HeapAllocFnc)pCall->u1.Function;
        pCall->u1.Function = (ULONG_PTR)&FailingHeapAlloc;
        ::VirtualProtect ( &pCall->u1.Function, sizeof(pCall->u1.Function), dwWas, &dwWas );
        return true;
      }
    }
    return false;
}

#ifdef __AFX_H__
//  In place of MFC's handler, which throws the CMemoryException pointer
static int __cdecl
ThrowBadAlloc ( size_t )
{
    throw std::bad_alloc ( );
}

static void
SetKind ( Kind eKind )
{
    static _PNH s_pfnMfc = AfxGetNewHandler ( );
    AfxSetNewHandler ( eKind == Kind_BadAlloc ? ThrowBadAlloc : s_pfnMfc );
    s_eKind = eKind;
}
#endif

//  Where the calling thread is, with names where there are symbols
static void
PrintStack ( )
{
    void *apFrame[48];
    const USHORT nFrames = ::CaptureStackBackTrace ( 1, ARRAYSIZE(apFrame), apFrame, nullptr );
    const HANDLE hProcess = ::GetCurrentProcess ( );
    ::SymSetOptions ( SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES );
    ::SymInitialize ( hProcess, nullptr, TRUE );
    for ( USHORT i = 0; i < nFrames; i++ )
    {
      const DWORD64 dwAt = (DWORD64)(ULONG_PTR)apFrame[i];
      alignas(SYMBOL_INFO) char acSymbol[sizeof(SYMBOL_INFO) + 512] = {0};
      SYMBOL_INFO *pSymbol = (SYMBOL_INFO *)acSymbol;
      pSymbol->SizeOfStruct = sizeof(SYMBOL_INFO);
      pSymbol->MaxNameLen   = 512;
      IMAGEHLP_LINE64 oLine = { sizeof(oLine) };
      DWORD64 dwInto = 0;
      DWORD   dwColumn = 0;
      const bool bName = ::SymFromAddr ( hProcess, dwAt, &dwInto, pSymbol ) != FALSE;
      const bool bLine = ::SymGetLineFromAddr64 ( hProcess, dwAt, &dwColumn, &oLine ) != FALSE;
      printf ( "    %s %s:%lu\n", bName ? pSymbol->Name : "?", bLine ? oLine.FileName : "?"
             , bLine ? oLine.LineNumber : 0UL );
    }
}

//  Not counted on Windows
static long Live ( ) noexcept { return 0; }

}

#else

#include <atomic>

namespace alloc_failure
{

static std::atomic<long> s_nLive { 0 };

static bool Install ( )                { return true; }
static void PrintStack ( )             { }          // a debugger or core file has it
static void SetKind ( Kind eKind )     { s_eKind = eKind; }
//  Blocks from operator new that have not been deleted
static long Live ( ) noexcept          { return s_nLive; }

static void*
New ( std::size_t nSize )
{
    if ( FailNow ( ) )
    {
      if ( s_eKind == Kind_MfcPointer )
        AfxThrowMemoryException ( );
      throw std::bad_alloc ( );
    }
    void *p = std::malloc ( nSize ? nSize : 1 );
    if ( !p )
      throw std::bad_alloc ( );
    s_nLive++;
    return p;
}

static void
Delete ( void *p ) noexcept
{
    if ( p )
      s_nLive--;
    std::free ( p );
}

}

void* operator new      ( std::size_t n )                   { return alloc_failure::New ( n ); }
void* operator new[]    ( std::size_t n )                   { return alloc_failure::New ( n ); }
void  operator delete   ( void *p ) noexcept                { alloc_failure::Delete ( p ); }
void  operator delete[] ( void *p ) noexcept                { alloc_failure::Delete ( p ); }
void  operator delete   ( void *p, std::size_t ) noexcept   { alloc_failure::Delete ( p ); }
void  operator delete[] ( void *p, std::size_t ) noexcept   { alloc_failure::Delete ( p ); }

#endif

//
//  Runs one operation again and again, failing its first allocation, then its
//  second and so on, until a run in which nothing was left to fail
//  NOTES: Prepare and Finish run with memory available. Act is what is tested:
//         it returns whether it succeeded, and must not throw. Verify is given
//         that answer and returns 0, or what is wrong
//
namespace alloc_failure
{

static int s_nRuns = 0;

static const char*
Name ( Kind eKind )
{
    return eKind == Kind_BadAlloc ? "bad_alloc" : "CMemoryException";
}

//  Shown instead of a silent end, so that a CI log says which run it was
static const char *s_pszRun  = "";
static long        s_nRunFail = 0;
static bool        s_bRunAll  = false;

static void
OnTerminate ( )
{
    Disarm ( );
    printf ( "  TERMINATED in %s, %s, allocation %ld%s\n", s_pszRun, Name ( s_eKind )
           , s_nRunFail, s_bRunAll ? " and all later" : "" );
    PrintStack ( );
    fflush ( stdout );
    std::_Exit ( 3 );
}

template <class PREPARE, class ACT, class VERIFY, class FINISH>
static void
Sweep ( const char *pszName, PREPARE Prepare, ACT Act, VERIFY Verify, FINISH Finish )
{
    //  Undisturbed first, so that what is kept on purpose does not look like a
    //  leak. On Linux c_wstr() keeps the last strings it returned, and there are
    //  as many of those as it takes this many runs to fill
    s_pszRun   = pszName;
    s_nRunFail = 0;
    for ( int i = 0; i < 32; i++ )
    {
      Prepare ( );
      Verify ( Act ( ), 0 );
      Finish ( );
      delete IsolateP2Pevent ( );
    }

    for ( int nAll = 0; nAll < 2; nAll++ )
    {
      s_bRunAll = nAll != 0;
      int  nBad = 0;
      long n    = 1;
      for ( ; ; n++ )
      {
        s_nRunFail = n;
        const long nLive = Live ( );
        Prepare ( );

        bool        bOk    = false;
        const char *pszBad = nullptr;
        Arm ( n, s_bRunAll );
        try                              { bOk = Act ( ); }
        catch ( const std::exception& )  { Disarm ( ); pszBad = "a std::exception got out"; }
        catch ( CException *pEx )        { Disarm ( ); pEx->Delete ( ); pszBad = "a CException got out"; }
        catch ( P2Pevent * )             { Disarm ( ); pszBad = "a P2Pevent got out"; }
        const long nFailed = Disarm ( );

        if ( !pszBad )
          pszBad = Verify ( bOk, nFailed );
        Finish ( );
        delete IsolateP2Pevent ( );
        if ( !pszBad && Live ( ) != nLive )
          pszBad = "memory was leaked";
        if ( !pszBad && !nFailed && !bOk )
          pszBad = "it failed with memory available";
        if ( pszBad )
        {
          if ( nBad++ < 10 )
            printf ( "  FAIL  %s, %s, allocation %ld%s: %s\n", pszName, Name ( s_eKind ), n
                   , s_bRunAll ? " and all later" : "", pszBad );
        }
        s_nRuns++;
        if ( !nFailed )
          break;
        if ( n >= 100000 )
        {
          printf ( "  FAIL  %s never ran to its end\n", pszName );
          nBad++;
          break;
        }
      }
      printf ( "  %s  %s, %s, each of %ld allocations%s\n", nBad ? "FAIL" : "ok  ", pszName
             , Name ( s_eKind ), n - 1, s_bRunAll ? " and all later" : "" );
      if ( !nBad && n == 1 )
      {
        printf ( "  FAIL  %s allocates nothing, so nothing was tested\n", pszName );
        nBad++;
      }
      s_nBad += nBad;
      fflush ( stdout );
    }
}

}

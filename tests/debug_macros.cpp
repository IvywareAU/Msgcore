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
//  debug_macros.cpp - ASSERT, VERIFY and TRACE0 in a program without MFC
//  NOTES: While the library is built with MFC, MFC's own three are in force
//         there and those of Platform/p2pdebug.h are not compiled at all. This
//         is the one program that uses them on Windows
//       : tests/baseline/run_baseline.ps1 builds and runs it, in Debug and in
//         Release
#include <windows.h>
#include <crtdbg.h>
#include <cstdio>
#include <cstring>

#include "Msgcore.h"

#ifdef __AFX_H__
#error This program must not include MFC: it would test MFC's macros
#endif

static int  s_nAsserts = 0;
static int  s_nTraces  = 0;
static bool s_bText    = false;        // a report carried the expected text

static int __cdecl
CountReport ( int nType, char *pszMessage, int *pnReturn )
{
    if ( nType == _CRT_ASSERT )
      s_nAsserts++;
    if ( nType == _CRT_WARN )
      s_nTraces++;
    s_bText = strstr ( pszMessage, "nValue == 2" ) || strstr ( pszMessage, "100% traced" );
    *pnReturn = 0;                     // carry on, do not break
    return TRUE;                       // handled: no dialog
}

static int s_nFailures = 0;

static void
Check ( bool bPassed, const char *pszWhat )
{
    printf ( "  %s  %s\n", bPassed ? "ok  " : "FAIL", pszWhat );
    if ( !bPassed )
      s_nFailures++;
}

int
main ( )
{
#ifdef _DEBUG
    const int nExpected = 1;
#else
    const int nExpected = 0;
#endif
    _CrtSetReportHook ( CountReport );

    int nValue = 1;
    ASSERT(nValue == 1);
    VERIFY(nValue == 1);
    Check ( s_nAsserts == 0, "a true condition reports nothing" );

    ASSERT(nValue == 2);
    Check ( s_nAsserts == nExpected, "ASSERT reports a false condition in Debug only" );
    Check ( s_bText == (nExpected == 1), "the report names the condition" );

    ASSERT(++nValue);
    Check ( nValue == 1 + nExpected, "ASSERT evaluates in Debug only" );

    nValue = 1;
    VERIFY(++nValue == 2);
    Check ( nValue == 2, "VERIFY evaluates once, in Debug and in Release" );

    s_nAsserts = 0;
    VERIFY(nValue == 3);
    Check ( s_nAsserts == nExpected, "VERIFY reports a false condition in Debug only" );

    s_bText = false;
    TRACE0("100% traced\n");
    Check ( s_nTraces == nExpected, "TRACE0 reports in Debug only" );
    Check ( s_bText == (nExpected == 1), "TRACE0 does not read its text as a format" );

    Check ( _CrtCheckMemory() != 0, "the heap is sound" );

    printf ( "%d failure(s)\n", s_nFailures );
    return s_nFailures ? 1 : 0;
}

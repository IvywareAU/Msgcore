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
//  test_mfc.h - lets one test source build as a program without MFC, which is
//  the default, and as an MFC application with MSGCORE_TEST_MFC defined
//  NOTES: Include it first. The library has no MFC, but its headers have to work
//         in both kinds of program
//       : TEST_MFC_APP goes into ONE source file of a program, at file scope.
//         MFC needs exactly one CWinApp in each program
#pragma once

#if defined(MSGCORE_TEST_MFC)
  #include <afx.h>
  #include <afxwin.h>
  #define TEST_MFC_APP CWinApp theApp;
#else
  #include <windows.h>
  #ifdef _WIN32
  #include <ole2.h>
  #include <comdef.h>
  #if defined(__AFX_H__) || defined(__CSTRINGT_H__)
  #error This build must not include MFC or ATL
  #endif
  #endif
  #define TEST_MFC_APP
#endif

//  For a console program's main. True without MFC
inline bool
TestMfcInit ( )
{
#if defined(MSGCORE_TEST_MFC)
    return AfxWinInit ( ::GetModuleHandle(NULL), NULL, ::GetCommandLine(), 0 ) != FALSE;
#else
    return true;
#endif
}

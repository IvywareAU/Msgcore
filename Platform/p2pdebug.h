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
//  Platform layer - ASSERT, VERIFY and TRACE0 without MFC.
//
//  NOTES: Msgcore.h includes this, because the public headers use ASSERT in
//         inline functions. In an MFC program afx.h has defined all three
//         already, and MFC's definitions stay
//       : On Windows they do what MFC's do, through the same C runtime report,
//         so _CrtSetReportMode and _CrtSetReportHook govern both alike. In
//         Release ASSERT and TRACE0 vanish, and VERIFY still evaluates
//       : tests/debug_macros.cpp checks the Windows half in a program that
//         has no MFC
//
#pragma once

#if defined(_WIN32)
  #include <crtdbg.h>

  #if defined(_DEBUG)
    #ifndef ASSERT
    #define ASSERT(expr)        _ASSERTE(expr)
    #endif
    #ifndef VERIFY
    #define VERIFY(expr)        ASSERT(expr)
    #endif
    #ifndef TRACE0
    #define TRACE0(sz)          _RPT0(_CRT_WARN, sz)
    #endif
  #else
    #ifndef ASSERT
    #define ASSERT(expr)        ((void)0)
    #endif
    #ifndef VERIFY
    #define VERIFY(expr)        ((void)(expr))
    #endif
    #ifndef TRACE0
    #define TRACE0(sz)          ((void)0)
    #endif
  #endif

#else
  #include <cassert>

  #ifndef ASSERT
  #define ASSERT(expr)          assert(expr)
  #endif
  #ifndef VERIFY
  #define VERIFY(expr)          ((void)(expr))
  #endif
  #ifndef TRACE0
  #define TRACE0(sz)            ((void)0)
  #endif

  //  The debug heap walk of crtdbg.h, which has no equivalent here.
  #ifndef _CrtCheckMemory
  #define _CrtCheckMemory()     (true)
  #endif
#endif // _WIN32

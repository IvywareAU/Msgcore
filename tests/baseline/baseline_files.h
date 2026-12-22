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
//  baseline_files.h - compares a file a test wrote with the one the baseline
//  release wrote
//  NOTES: Shared by reference_files.cpp here and log_reference.cpp in
//         Targetcore's baseline-check. Standard C++ only
#pragma once

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#ifdef _MSC_VER
#include <crtdbg.h>
#endif

static int s_nBad = 0;

static bool
ReadAll ( const std::string& strPath, std::string& strOut )
{
    std::ifstream oIn ( strPath.c_str(), std::ios::binary );
    if ( !oIn )
      return false;
    strOut.assign ( std::istreambuf_iterator<char>(oIn), std::istreambuf_iterator<char>() );
    return true;
}

static void
WriteAll ( const std::string& strPath, const std::string& strText )
{
    std::ofstream oOut ( strPath.c_str(), std::ios::binary | std::ios::trunc );
    oOut.write ( strText.data(), (std::streamsize)strText.size() );
    oOut.close ( );
    if ( !oOut )
    {
      printf ( "CANNOT WRITE %s\n", strPath.c_str() );
      std::exit ( 2 );
    }
}

static void
Compare ( const std::string& strOut, const std::string& strRef, const char *pszName )
{
    std::string strGot, strWant;
    if ( !ReadAll ( strOut + "/" + pszName, strGot ) )
    {
      printf ( "NOT WRITTEN %s\n", pszName );
      s_nBad++;
      return;
    }
    if ( strRef.empty() )
    {
      printf ( "written   %s (%u bytes)\n", pszName, (unsigned)strGot.size() );
      return;
    }
    if ( !ReadAll ( strRef + "/" + pszName, strWant ) )
      printf ( "NO REFERENCE %s\n", pszName );
    else if ( strGot == strWant )
    {
      printf ( "same      %s (%u bytes)\n", pszName, (unsigned)strGot.size() );
      return;
    }
    else
    {
      size_t n = 0;
      while ( n < strGot.size() && n < strWant.size() && strGot[n] == strWant[n] )
        n++;
      printf ( "DIFFERS   %s at byte %u (%u bytes, reference %u)\n", pszName
             , (unsigned)n, (unsigned)strGot.size(), (unsigned)strWant.size() );
    }
    s_nBad++;
}

//  Replaces the time at the start of a line by "<time>". In pszShape a 'd' is
//  any digit and anything else is itself; a line of another shape is kept
static void
HideTimes ( const std::string& strPath, const char *pszShape )
{
    std::string strText, strNew;
    if ( !ReadAll ( strPath, strText ) )
      return;
    for ( size_t nAt = 0; nAt < strText.size(); )
    {
      size_t nEnd = strText.find ( '\n', nAt );
      nEnd = nEnd == std::string::npos ? strText.size() : nEnd + 1;
      const std::string strLine = strText.substr ( nAt, nEnd - nAt );
      size_t i = 0;
      while ( pszShape[i] && i < strLine.size()
           && ( pszShape[i] == 'd' ? strLine[i] >= '0' && strLine[i] <= '9' : strLine[i] == pszShape[i] ) )
        i++;
      strNew += pszShape[i] ? strLine : "<time>" + strLine.substr ( i - 1 );
      nAt = nEnd;
    }
    WriteAll ( strPath, strNew );
}

//  A failed ASSERT prints, instead of showing a dialog nobody can close in CI
static void
AssertsToStderr ( )
{
#ifdef _MSC_VER
    _CrtSetReportMode ( _CRT_ASSERT, _CRTDBG_MODE_FILE );
    _CrtSetReportFile ( _CRT_ASSERT, _CRTDBG_FILE_STDERR );
#endif
}

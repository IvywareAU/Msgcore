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
//  reference_files.cpp - writes saved stores and event logs, and compares them
//  with the ones 4.2.1 wrote
//
//      reference_files <output folder> [<reference folder>]
//
//  NOTES: Stores are built through the flat C API only, so this file keeps
//         compiling when the C++ string class changes. Each is written, then
//         compared byte for byte with the reference. The REFERENCE file is then
//         loaded and printed, which shows that an old file still reads the same
//       : Logs need P2Pevent. The time that starts each entry is replaced by
//         "<time>" before the file is compared
//       : log-narrow-*.txt exist on Windows only. They are the narrow overloads
//         of Module, Message and Advice, given Cyrillic in code page 1251, with
//         the thread's locale set to Russian and to US English. CString
//         converts with the THREAD's code page, not the system's, and whatever
//         replaces it has to give the same two files
//       : A failure HRESULT is logged in those two only. It is negative on
//         Windows and prints as a large positive number on Linux
//       : Every non-ASCII character is an escape, so no compiler switch or
//         editor can change what is written
//       : Exit code 0 when all files match, 1 when any differs or is missing,
//         2 when a file could not be written
#include <afx.h>
#include <afxwin.h>

#include "Msgexception.h"
#include "Msgcore_c.h"
#include "../uicorpus/bodydump.h"
#include "baseline_files.h"

#include <cstdio>
#include <string>

#define STORE_Addr32 2
#define STORE_Addr64 3

#ifdef _WIN32
CWinApp theApp;
#endif

//  "Privet, mir", "Imya", "Znachenie", "Stroka" in Cyrillic
static const wchar_t kHello[] = L"\u041F\u0440\u0438\u0432\u0435\u0442, \u043C\u0438\u0440";
static const wchar_t kName[]  = L"\u0418\u043C\u044F";
static const wchar_t kValue[] = L"\u0417\u043D\u0430\u0447\u0435\u043D\u0438\u0435";
static const wchar_t kRow[]   = L"\u0421\u0442\u0440\u043E\u043A\u0430";
//  Outside the BMP, and a letter whose upper case is outside code page 1251
static const wchar_t kMixed[] = L"A\U0001F680\u20AC\u00DF\u0451\u0401z";

//  Every handle the calls below return is a copy that the caller destroys
static void
Drop ( MsgFieldHandle h )
{
    if ( !h )
    {
      printf ( "a field could not be added\n" );
      exit ( 2 );
    }
    msgcore_field_destroy ( h );
}

static void
WriteStore ( const std::string& strPath, unsigned char uAddr )
{
    MsgMgrHandle   hMgr  = msgcore_mgr_create_nn ( uAddr, 4096, 1u << 20 );
    MsgFieldHandle hRoot = msgcore_mgr_root ( hMgr );
    //  body_dump_file prints the tree under "Body"
    MsgFieldHandle hBody = msgcore_field_append_wstr ( hRoot, L"Body", kHello );
    unsigned char  aBlob[300];
    for ( int i = 0; i < (int)sizeof(aBlob); i++ )
      aBlob[i] = (unsigned char)( i * 7 );

    Drop ( msgcore_field_append_wstr   ( hBody, kName, kValue ) );
    Drop ( msgcore_field_append_wstr   ( hBody, L"Mixed", kMixed ) );
    Drop ( msgcore_field_append_wstr   ( hBody, L"Empty", L"" ) );
    Drop ( msgcore_field_append_wstr   ( hBody, L"Long", std::wstring ( 400, L'\u0416' ).c_str() ) );
    Drop ( msgcore_field_append_int    ( hBody, L"Int", -42 ) );
    Drop ( msgcore_field_append_double ( hBody, L"Double", 2.5 ) );
    Drop ( msgcore_field_append_bool   ( hBody, L"Bool", 1 ) );
    Drop ( msgcore_field_append_null   ( hBody, L"Null" ) );
    Drop ( msgcore_field_append_blob   ( hBody, L"Blob", aBlob, (int)sizeof(aBlob) ) );
    for ( unsigned char uType = MSGCORE_DATA_INT08; uType <= MSGCORE_DATA_UINT64; uType++ )
      Drop ( msgcore_field_append_int_typed ( hBody, L"Typed", 100 + uType, uType ) );

    //  Two children with one name, the second with a child and attributes
    Drop ( msgcore_field_append_int ( hBody, kRow, 1 ) );
    MsgFieldHandle hRow  = msgcore_field_append_int ( hBody, kRow, 2 );
    Drop ( msgcore_field_append_wstr ( hRow, kName, kHello ) );
    MsgAttrHandle  hAttr = msgcore_attr_from_field ( hRow, 1 );
    Drop ( msgcore_attr_declare_wstr ( hAttr, kName, kValue, 1 ) );
    Drop ( msgcore_attr_declare_int  ( hAttr, L"Width", 120, 1 ) );
    msgcore_attr_destroy ( hAttr );
    Drop ( hRow );
    Drop ( hBody );
    Drop ( hRoot );

    const int bSaved = msgcore_mgr_save_u8 ( hMgr, strPath.c_str() );
    msgcore_mgr_destroy ( hMgr );
    if ( !bSaved )
    {
      printf ( "CANNOT SAVE %s\n", strPath.c_str() );
      exit ( 2 );
    }
}

static void
Store ( const std::string& strOut, const std::string& strRef, const char *pszName, unsigned char uAddr )
{
    const std::string strFile = std::string(pszName) + ".p2p", strText = std::string(pszName) + ".txt";
    WriteStore ( strOut + "/" + strFile, uAddr );
    Compare ( strOut, strRef, strFile.c_str() );

    //  The reference, not the file just written: this is an old file being read
    char *psz = body_dump_file ( ( ( strRef.empty() ? strOut : strRef ) + "/" + strFile ).c_str() );
    WriteAll ( strOut + "/" + strText, psz ? psz : "(not loaded)\n" );
    body_free ( psz );
    Compare ( strOut, strRef, strText.c_str() );
}

static std::string
StartLog ( const std::string& strOut, const char *pszName )
{
    const std::string strPath = strOut + "/" + pszName;
    remove ( strPath.c_str() );        // entries are appended
    P2Pevent::SetLogFile ( std::wstring ( strPath.begin(), strPath.end() ).c_str() );
    return strPath;
}

static void
LogWide ( const std::string& strOut, const std::string& strRef )
{
    const std::string strPath = StartLog ( strOut, "log-wide.txt" );
    P2Pevent::MakeEvent ( P2Pevent_ERROR )->Module ( L"Reference::%ls", kName )
            ->Message ( L"%ls: %d, %5.2f, 0x%08X", kHello, -42, 2.5, 0xBEEF )
            ->Message ( L"%ls", kMixed )
            ->Advice  ( L"%ls\ttab", kValue )
            ->Display ( )->Cancel ( false );
    P2Pevent::MakeEvent ( P2Pevent_WARNING )->Module ( L"Reference" )
            ->SetFParam ( kName, P3PmsgData ( (int)7 ) )
            ->SetFParam ( L"strText", P3PmsgData ( kValue ) )
            ->HResult ( (HRESULT)0x00040001L, kHello )
            ->Display ( )->Cancel ( false );
    HideTimes ( strPath, "dddd-dd-dd dd:dd:dd " );
    Compare ( strOut, strRef, "log-wide.txt" );
}

#ifdef _WIN32
static void
LogNarrow ( const std::string& strOut, const std::string& strRef, const char *pszName, LANGID wLanguage )
{
    //  kHello in code page 1251
    static const char szHello[] = "\xCF\xF0\xE8\xE2\xE5\xF2, \xEC\xE8\xF0";
    const LCID oWas = ::GetThreadLocale ( );
    ::SetThreadLocale ( MAKELCID ( wLanguage, SORT_DEFAULT ) );
    const std::string strPath = StartLog ( strOut, pszName );
    P2Pevent::MakeEvent ( P2Pevent_ERROR )->Module ( "Reference::%s", szHello )
            ->Message ( "%s: %d, %5.2f", szHello, -42, 2.5 )
            ->Advice  ( szHello )
            ->HResult ( (HRESULT)0x80070005L, kHello )
            ->Display ( )->Cancel ( false );
    ::SetThreadLocale ( oWas );
    HideTimes ( strPath, "dddd-dd-dd dd:dd:dd " );
    Compare ( strOut, strRef, pszName );
}
#endif

int
main ( int argc, char **argv )
{
    if ( argc < 2 || argc > 3 )
    {
      printf ( "usage: reference_files <output folder> [<reference folder>]\n" );
      return 2;
    }
    const std::string strOut = argv[1], strRef = argc > 2 ? argv[2] : "";
#ifdef _WIN32
    if ( !AfxWinInit ( ::GetModuleHandle(NULL), NULL, ::GetCommandLine(), 0 ) )
      return 2;
#endif
    AssertsToStderr ( );
    P2Pevent::ForceTextOutput ( true );
    P2Pevent::Service ( L"Baseline" );

    Store ( strOut, strRef, "store-addr32", STORE_Addr32 );
    Store ( strOut, strRef, "store-addr64", STORE_Addr64 );
    LogWide ( strOut, strRef );
#ifdef _WIN32
    LogNarrow ( strOut, strRef, "log-narrow-russian.txt", MAKELANGID(LANG_RUSSIAN, SUBLANG_DEFAULT) );
    LogNarrow ( strOut, strRef, "log-narrow-english.txt", MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US) );
#endif
    printf ( "%d file(s) differ or are missing\n", s_nBad );
    return s_nBad ? 1 : 0;
}

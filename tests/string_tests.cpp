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
//  string_tests.cpp - P2PString, and MFC's CString beside it
//  NOTES: One set of cases runs against every string class the program has.
//         Built with MFC (MSGCORE_TEST_MFC) that is CString and P2PString, and
//         without it P2PString alone, which is also how Linux runs it
//       : The case table is for what must be the same everywhere. What depends
//         on the locale or the runtime is compared between the two classes, in
//         the "C", Russian and US English locales, and only with MFC
//       : tests/baseline/run_baseline.ps1 builds and runs it both ways
#if defined(MSGCORE_TEST_MFC)
  #include <afx.h>
  #include <afxwin.h>
  #include "Msgcore.h"
  #include "P2Pmsg.h"
#elif defined(_WIN32)
  #include <windows.h>
  #include "Platform/p2pstring.h"
  #if defined(__AFX_H__) || defined(__CSTRINGT_H__)
  #error This build must not include MFC or ATL
  #endif
#else
  #include "Platform/p2pstring.h"
#endif

#include <climits>
#include <clocale>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

static int s_nChecks   = 0;
static int s_nFailures = 0;

//  Wide text as ASCII, for a message
static std::string
Show ( const std::wstring& str )
{
    std::string strOut;
    for ( wchar_t c : str )
    {
      char szCode[16];
      if ( c >= 32 && c < 127 )
        strOut += (char)c;
      else
      {
        snprintf ( szCode, sizeof(szCode), "\\x%X", (unsigned)c );
        strOut += szCode;
      }
      if ( strOut.size() > 200 )
        return strOut + "...";
    }
    return strOut;
}

static void
Check ( bool bPassed, const char *pszClass, const char *pszWhat )
{
    s_nChecks++;
    if ( bPassed )
      return;
    s_nFailures++;
    printf ( "  FAIL  %s: %s\n", pszClass, pszWhat );
}
static void
Same ( const std::wstring& strGot, const std::wstring& strWant, const char *pszClass, const char *pszWhat )
{
    Check ( strGot == strWant, pszClass, pszWhat );
    if ( strGot != strWant )
      printf ( "        got  \"%s\"\n        want \"%s\"\n", Show(strGot).c_str(), Show(strWant).c_str() );
}
#define TRUE_(expr)       Check ( (expr), pszClass, #expr )
#define TEXT_(expr, want) Same ( std::wstring ( (const wchar_t *)(expr) ), want, pszClass, #expr )

static int Sign ( int n ) { return n < 0 ? -1 : n > 0 ? 1 : 0; }

//  Cyrillic, as escapes so that no compiler switch matters: "Zhuk", upper and lower
#define ZHUK  L"\x0416\x0423\x041A"
#define zhuk  L"\x0436\x0443\x043A"

template <class STR>
static STR
Formatted ( const wchar_t *pszFormat, ... )
{
    STR str;
    va_list ap;
    va_start ( ap, pszFormat );
    str.FormatV ( pszFormat, ap );
    va_end ( ap );
    return str;
}

///////////////////////////////////////////////////////////////////////
//  The same answer in every class, on every platform
//
template <class STR, class STRA>
static void
Cases ( const char *pszClass )
{
    //  Construction
    const STR strEmpty;
    TRUE_(strEmpty.IsEmpty());
    TRUE_(strEmpty.GetLength() == 0);
    TEXT_(strEmpty, L"");
    TEXT_(STR((const wchar_t *)nullptr), L"");
    TEXT_(STR(L"abc"), L"abc");
    TEXT_(STR(L"abcdef", 3), L"abc");
    TEXT_(STR(L"abc", 0), L"");
    TEXT_(STR(L'x', 5), L"xxxxx");
    TEXT_(STR(L'x', 0), L"");
    TEXT_(STR(L'x'), L"x");
    TEXT_(STR("narrow"), L"narrow");
    TEXT_(STR((const char *)nullptr), L"");
    TRUE_(STR(L"a\0b", 3).GetLength() == 3);

    //  Copying and assignment
    STR str = L"first";
    STR strCopy = str;
    strCopy += L" copy";
    TEXT_(str, L"first");
    TEXT_(strCopy, L"first copy");
    str = strCopy;
    TEXT_(str, L"first copy");
    str = L"wide";       TEXT_(str, L"wide");
    str = "narrow";      TEXT_(str, L"narrow");
    str = L'c';          TEXT_(str, L"c");
    str = (const wchar_t *)nullptr;
    TRUE_(str.IsEmpty());
    str = L"self";
    str = str.GetString();
    TEXT_(str, L"self");
    str = L"text";
    str.Empty();
    TRUE_(str.IsEmpty());
    STR strMoved = std::move(strCopy);
    TEXT_(strMoved, L"first copy");

    //  Characters
    str = L"abc";
    TRUE_(str[0] == L'a' && str[2] == L'c');
    TRUE_(str.GetAt(1) == L'b');
    { P2PString strSet = str; strSet.SetAt(1, L'#'); TRUE_(strSet.GetAt(1) == L'#' && str.GetAt(1) == L'b'); }
    TRUE_(str.GetString()[3] == 0);

    //  Joining
    str = L"a";
    str += L"b";  str += "c";  str += L'd';  str += STR(L"e");
    str += (const wchar_t *)nullptr;
    TEXT_(str, L"abcde");
    str += str;
    TEXT_(str, L"abcdeabcde");
    TEXT_(STR(L"a") + L"b", L"ab");
    TEXT_(L"a" + STR(L"b"), L"ab");
    TEXT_(STR(L"a") + STR(L"b"), L"ab");
    TEXT_(STR(L"a") + L'b', L"ab");

    //  Comparing
    TRUE_(STR(L"abc") == L"abc");
    TRUE_(L"abc" == STR(L"abc"));
    TRUE_(STR(L"abc") == STR(L"abc"));
    TRUE_(STR(L"abc") == "abc");
    TRUE_(STR(L"abc") != L"abd");
    TRUE_(L"abc" != STR(L"abd"));
    TRUE_(STR(L"abc") < STR(L"abd"));
    TRUE_(STR(L"abd") > L"abc");
    TRUE_(L"abc" < STR(L"abd"));
    TRUE_(STR(L"abc") <= STR(L"abc") && STR(L"abc") >= STR(L"abc"));
    TRUE_(Sign(STR(L"abc").Compare(L"abd")) == -1);
    TRUE_(Sign(STR(L"abc").Compare(L"ABC")) ==  1);
    TRUE_(Sign(STR(L"abc").Compare(L"ab"))  ==  1);
    TRUE_(STR(L"").Compare(L"") == 0);
    TRUE_(STR(L"Item23").CompareNoCase(L"iTEM23") == 0);
    TRUE_(Sign(STR(L"a").CompareNoCase(L"B")) == -1);
    TRUE_(Sign(STR(L"b").CompareNoCase(L"A")) ==  1);
    //  '_' lies between the upper and the lower case letters
    TRUE_(Sign(STR(L"_").CompareNoCase(L"A")) == -1);
    TRUE_(Sign(STR(L"_").CompareNoCase(L"a")) == -1);

    //  Case
    str = L"Hub.Pump_01 \x00E9";
    TEXT_(STR(str).MakeUpper(), L"HUB.PUMP_01 \x00E9");
    TEXT_(STR(str).MakeLower(), L"hub.pump_01 \x00E9");
    TEXT_(STR(L"").MakeUpper(), L"");
    TEXT_(STR(L"abc").MakeReverse(), L"cba");

    //  Parts
    str = L"abcdef";
    TEXT_(str.Left(2), L"ab");       TEXT_(str.Left(0), L"");
    TEXT_(str.Left(-1), L"");        TEXT_(str.Left(99), L"abcdef");
    TEXT_(str.Right(2), L"ef");      TEXT_(str.Right(0), L"");
    TEXT_(str.Right(-1), L"");       TEXT_(str.Right(99), L"abcdef");
    TEXT_(str.Mid(2), L"cdef");      TEXT_(str.Mid(6), L"");
    TEXT_(str.Mid(99), L"");         TEXT_(str.Mid(2, 2), L"cd");
    TEXT_(str.Mid(2, 0), L"");       TEXT_(str.Mid(2, -1), L"");
    TEXT_(str.Mid(-1, 2), L"ab");    TEXT_(str.Mid(4, 99), L"ef");

    //  Finding
    str = L"Root.Hub.Pump";
    TRUE_(str.Find(L"Hub") == 5);    TRUE_(str.Find(L"hub") == -1);
    TRUE_(str.Find(L'.') == 4);      TRUE_(str.Find(L'.', 5) == 8);
    TRUE_(str.Find(L'#') == -1);     TRUE_(str.Find(L".", 9) == -1);
    TRUE_(str.Find(L"") == 0);       TRUE_(str.Find(L'.', 99) == -1);
    TRUE_(str.Find(L"Hub", 5) == 5); TRUE_(str.Find(L"Hub", 99) == -1);

    //  Tokens
    const struct { const wchar_t *pszText, *pszDelims, *pszWant; } aTokens[] =
    { { L"a|b|c",       L"|",   L"[a][b][c]" }
    , { L"|a||b|",      L"|",   L"[a][b]" }
    , { L"one",         L"|",   L"[one]" }
    , { L"",            L"|",   L"" }
    , { L"|||",         L"|",   L"" }
    , { L"a, b;c",      L",; ", L"[a][b][c]" }
    , { L"Root.*|V:W.x", L"|",  L"[Root.*][V:W.x]" } };
    for ( const auto& oCase : aTokens )
    {
      const STR strText = oCase.pszText;
      std::wstring strGot;
      int iStart = 0;
      for ( STR strToken = strText.Tokenize ( oCase.pszDelims, iStart ); !strToken.IsEmpty()
          ; strToken = strText.Tokenize ( oCase.pszDelims, iStart ) )
        strGot += std::wstring ( L"[" ) + strToken.GetString() + L"]";
      Same ( strGot, oCase.pszWant, pszClass, "Tokenize" );
      Check ( iStart == -1, pszClass, "Tokenize ends at -1" );
    }
    int iStart = 0;
    str = L"ab|cd";
    str.Tokenize ( L"|", iStart );   TRUE_(iStart == 3);
    str.Tokenize ( L"|", iStart );   TRUE_(iStart == 6);

    //  Formatting
    TEXT_(Formatted<STR>(L"plain"), L"plain");
    TEXT_(Formatted<STR>(L""), L"");
    TEXT_(Formatted<STR>(L"100%%"), L"100%");
    TEXT_(Formatted<STR>(L"%s|%ls|%ws|%hs", L"w1", L"w2", L"w3", "n1"), L"w1|w2|w3|n1");
    TEXT_(Formatted<STR>(L"%c%lc%hc", L'a', L'b', 'c'), L"abc");
    TEXT_(Formatted<STR>(L"%d %i %u %x %X %05d %+d", -1, 2, 3u, 255, 255, 42, 7), L"-1 2 3 ff FF 00042 +7");
    TEXT_(Formatted<STR>(L"%I64d %I32d %lld", (long long)LLONG_MIN, -5, 1234567890123LL),
          L"-9223372036854775808 -5 1234567890123");
    TEXT_(Formatted<STR>(L"%Iu", (size_t)77), L"77");
    TEXT_(Formatted<STR>(L"%.3f|%8.2f|%-8.1f|", 1.0005, 3.14159, 2.5), L"1.000|    3.14|2.5     |");
    TEXT_(Formatted<STR>(L"%10s|%-10s|%.2s", L"right", L"left", L"cut"), L"     right|left      |cu");
    TEXT_(Formatted<STR>(L"%*d|%.*s", 5, 42, 3, L"abcdef"), L"   42|abc");
    TEXT_(Formatted<STR>(L"%02.2x", 10), L"0a");
    TEXT_(Formatted<STR>(L"%s", ZHUK), ZHUK);
    for ( int n : { 254, 255, 256, 257, 1023, 1024, 5000, 100000 } )
    {
      const std::wstring strLong ( (size_t)n, L'y' );
      Same ( (const wchar_t *)Formatted<STR> ( L"%s", strLong.c_str() ), strLong, pszClass, "Format, long text" );
    }
    str = L"before";
    str.Format ( L"%d", 1 );
    TEXT_(str, L"1");

    //  Narrow text, ASCII. The rest is up to the code page
    TRUE_(strcmp ( STRA(L"narrow"), "narrow" ) == 0);
    TRUE_(strcmp ( STRA(STR(L"narrow")), "narrow" ) == 0);
    TRUE_(STRA(L"narrow").GetLength() == 6);
    TRUE_(STRA((const wchar_t *)nullptr).IsEmpty() && STRA((const char *)nullptr).IsEmpty());
    STRA strA;
    strA.Format ( "%s-%d", "n", 5 );
    TRUE_(strcmp ( strA, "n-5" ) == 0);

    //  A real BSTR: it knows its length, and SysFreeString takes it
    BSTR bstr = STR(L"a\0b", 3).AllocSysString();
    TRUE_(SysStringLen ( bstr ) == 3);
    TRUE_(bstr[0] == L'a' && bstr[1] == 0 && bstr[2] == L'b' && bstr[3] == 0);
    SysFreeString ( bstr );
    bstr = STR().AllocSysString();
    TRUE_(bstr != nullptr && SysStringLen ( bstr ) == 0);
    SysFreeString ( bstr );
}

#if !defined(_WIN32)
///////////////////////////////////////////////////////////////////////
//  Narrow text is UTF-8 off Windows: nothing is cut down to one byte
//
static void
Utf8Cases ( )
{
    const char *pszClass = "P2PString, UTF-8";
    TRUE_(strcmp ( P2PStringA(ZHUK), "\xD0\x96\xD0\xA3\xD0\x9A" ) == 0);
    TEXT_(P2PString("\xD0\x96\xD0\xA3\xD0\x9A"), ZHUK);
    TRUE_(strcmp ( P2PStringA(L"\x20AC\x1F41E"), "\xE2\x82\xAC\xF0\x9F\x90\x9E" ) == 0);
    TEXT_(P2PString("\xF0\x9F\x90\x9E"), L"\x1F41E");
    TEXT_(P2PString("a\xFFz"), L"a\xFFFDz");
}
#endif

#if defined(MSGCORE_TEST_MFC)
///////////////////////////////////////////////////////////////////////
//  What depends on the locale: both classes must agree
//
static std::wstring
Bytes ( const char *psz, int n )
{
    std::wstring str;
    for ( int i = 0; i < n; i++ )
    {
      wchar_t szByte[4];
      swprintf_s ( szByte, L"%02X ", (unsigned char)psz[i] );
      str += szByte;
    }
    return str;
}

template <class STR, class STRA>
static std::vector<std::wstring>
Answers ( )
{
    static const wchar_t *const aText[] =
    { L"", L"abc", L"ABC", L"_", L"[", L"z", ZHUK, zhuk, L"\x0416\x0443\x043A 1", L"\x0451", L"\x0401"
    , L"\x00E9t\x00E9", L"\x00C9T\x00C9", L"stra\x00DF" L"e", L"STRASSE", L"\x0130", L"\x0131", L"\x01C5"
    , L"\x20AC 5", L"\xD83D\xDC1E", L"\xD83D", L"\x65E5\x672C", L"tab\there\r\n", L"\x2026\x2013" };
    std::vector<std::wstring> oAnswers;
    auto Add = [&oAnswers] ( const std::wstring& str ) { oAnswers.push_back ( str ); };
    for ( const wchar_t *pszText : aText )
    {
      STR str = pszText;
      Add ( STR(str).MakeUpper().GetString() );
      Add ( STR(str).MakeLower().GetString() );
      const STRA strA ( pszText );
      Add ( Bytes ( strA, strA.GetLength() ) );
      const STRA strA2 ( str );
      Add ( Bytes ( strA2, strA2.GetLength() ) );
      Add ( STR((const char *)strA).GetString() );
      Add ( Formatted<STR> ( L"%s|%10s|%.2s", pszText, pszText, pszText ).GetString() );
      Add ( Formatted<STR> ( L"%hs", (const char *)strA ).GetString() );
      STRA strF;
      strF.Format ( "%s %5.1f", (const char *)strA, 2.5 );
      Add ( Bytes ( strF, strF.GetLength() ) );
      for ( const wchar_t *pszOther : aText )
      {
        Add ( std::to_wstring ( Sign ( str.Compare ( pszOther ) ) ) );
        Add ( std::to_wstring ( Sign ( str.CompareNoCase ( pszOther ) ) ) );
        Add ( std::to_wstring ( str.Find ( pszOther ) ) );
        Add ( str == pszOther ? L"==" : L"!=" );
      }
    }
    //  Every byte, widened
    for ( int c = 1; c < 256; c++ )
    {
      const char szByte[] = { (char)c, 0 };
      Add ( STR(szByte).GetString() );
    }
    Add ( Formatted<STR> ( L"%s", (const wchar_t *)nullptr ).GetString() );
    Add ( Formatted<STR> ( L"%.2f %e %g %p", 1234.567, 1234.567, 0.0001, (void *)0x1234 ).GetString() );
    return oAnswers;
}

static void
LocaleCases ( const char *pszLocale, LCID nLocale )
{
    if ( !setlocale ( LC_ALL, pszLocale ) || !SetThreadLocale ( nLocale ) )
    {
      Check ( false, pszLocale, "the locale is not there" );
      return;
    }
    const std::vector<std::wstring> oMfc = Answers<CString, CStringA> ( );
    const std::vector<std::wstring> oP2P = Answers<P2PString, P2PStringA> ( );
    Check ( oMfc.size() == oP2P.size(), pszLocale, "as many answers" );
    for ( size_t i = 0; i < oMfc.size() && i < oP2P.size(); i++ )
    {
      char szWhat[64];
      snprintf ( szWhat, sizeof(szWhat), "answer %u is CString's", (unsigned)i );
      Same ( oP2P[i], oMfc[i], pszLocale, szWhat );
    }
    printf ( "  %u answers compared in locale %s\n", (unsigned)oMfc.size(), pszLocale );
}

///////////////////////////////////////////////////////////////////////
//  The two classes together, as an MFC program meets them
//
static P2PString    Returned ( )                      { return P2PString ( L"returned" ); }
static std::wstring TakesCString   ( const CString& s )   { return s.GetString(); }
static std::wstring TakesP2PString ( const P2PString& s ) { return s.GetString(); }

static void
MfcCases ( )
{
    const char *pszClass = "CString with P2PString";
    //  From the libraries
    CString strMfc = Returned();
    TEXT_(strMfc, L"returned");
    const P2PString strP2P = L"p2p";
    CString strMfc2 = strP2P;
    TEXT_(strMfc2, L"p2p");
    TRUE_(TakesCString ( strP2P ) == L"p2p");
    TRUE_(TakesCString ( Returned() ) == L"returned");
    strMfc2 += strP2P;
    TEXT_(strMfc2, L"p2pp2p");
    std::vector<CString> oStrings;
    oStrings.push_back ( strP2P );
    TEXT_(oStrings[0], L"p2p");

    //  To the libraries
    const CString strFrom = L"mfc";
    P2PString str = strFrom;
    TEXT_(str, L"mfc");
    P2PString str2 ( strFrom );
    TEXT_(str2, L"mfc");
    str = CString ( L"again" );
    TEXT_(str, L"again");
    str += strFrom;
    TEXT_(str, L"againmfc");
    TRUE_(TakesP2PString ( strFrom ) == L"mfc");
    TRUE_(str.Compare ( CString(L"againmfc") ) == 0);
    TRUE_(P2PString(CString(L"a\0b", 3)).GetLength() == 3);
    CString strBack = P2PString(CString(L"a\0b", 3));
    TRUE_(strBack.GetLength() == 3);

    //  Mixed
    TRUE_(strFrom == P2PString(L"mfc") && P2PString(L"mfc") == strFrom);
    TRUE_(strFrom != strP2P && strP2P != strFrom);
    TRUE_(strFrom < strP2P && strP2P > strFrom);
    TEXT_(strFrom + strP2P, L"mfcp2p");
    TEXT_(strP2P + strFrom, L"p2pmfc");

    //  The list of names, for which no conversion can be automatic
    CString              strRoot;
    std::vector<CString> oItems;
    TRUE_(P3Pmsg_SplitRootPath ( L".Root.Item@Tag", strRoot, oItems ));
    TEXT_(strRoot, L"Root");
    TRUE_(oItems.size() == 2);
    if ( oItems.size() == 2 )
    {
      TEXT_(oItems[0], L".Item");
      TEXT_(oItems[1], L"@Tag");
    }
    TRUE_(!P3Pmsg_SplitRootPath ( L"NoRoot", strRoot, oItems ));
    TRUE_(oItems.size() == 2);         // a refused path leaves the list alone

    //  What C++ itself decides
    printf ( "  CString s ( p2p ): %s.  s = p2p: %s.\n"
           , std::is_constructible<CString, P2PString>::value ? "compiles" : "does not compile"
           , std::is_assignable<CString&, P2PString>::value   ? "compiles" : "does not compile" );
}
#endif

int
main ( )
{
    Cases<P2PString, P2PStringA> ( "P2PString" );
#if !defined(_WIN32)
    Utf8Cases ( );
#endif
#if defined(MSGCORE_TEST_MFC)
    Cases<CString, CStringA> ( "CString" );
    MfcCases ( );
    LocaleCases ( "C", MAKELCID(MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), SORT_DEFAULT) );
    LocaleCases ( "Russian_Russia.1251", MAKELCID(MAKELANGID(LANG_RUSSIAN, SUBLANG_DEFAULT), SORT_DEFAULT) );
    LocaleCases ( "English_United States.1252", MAKELCID(MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), SORT_DEFAULT) );
#endif
    printf ( "%d checks, %d failure(s)\n", s_nChecks, s_nFailures );
    return s_nFailures ? 1 : 0;
}

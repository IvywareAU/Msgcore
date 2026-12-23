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
//  Platform layer - P2PString and P2PStringA, the string classes of both libraries.
//
//  NOTES: One implementation for Windows and Linux, over std::wstring and
//         std::string. It has the part of CString's interface that the
//         libraries use, and anything else is a compile error. In-memory text
//         only: stored and sent text is P2PWCHAR (p2pstr.h)
//       : It answers as CString does, which tests/string_tests.cpp checks by
//         running one set of cases against both. On Windows it calls the C
//         runtime functions that CString calls, so case and formatting follow
//         the same locale
//       : Narrow text is in the code page of the thread's locale on Windows, as
//         it is with CString, and in UTF-8 elsewhere
//       : An MFC or ATL program that includes MFC's or ATL's string header
//         before this one also gets conversions to and from CString. They are
//         inline and add no member, so the class is the same one either way
//       : CString s = str; and passing str for a const CString& both work.
//         Assigning to a CString that exists does not: str converts to CString
//         and to LPCWSTR, CString assigns from both, and C++ will not choose.
//         Write s = str.GetString();
//       : Copies are deep. CString shares its text between copies
//
#pragma once

#include <algorithm>
#include <cstdarg>
#include <cstring>
#include <cwchar>
#include <new>
#include <string>
#include <utility>

#if defined(_WIN32)
  #include <windows.h>
  #include <oleauto.h>      // SysAllocStringLen, which WIN32_LEAN_AND_MEAN leaves out
#else
  #include <cstdint>
  #include <cwctype>
  #include "p2pstr.h"       // the format rewriting and the code page functions
#endif

// ---------------------------------------------------------------------------
//  Conversion between wide and narrow text
//  NOTES: Text that cannot be converted comes back empty, as it does from
//         CString. A character the code page lacks becomes its default, "?"
// ---------------------------------------------------------------------------
#if defined(_WIN32)
constexpr UINT P2PSTRING_CODEPAGE = CP_THREAD_ACP;
#else
constexpr unsigned P2PSTRING_CODEPAGE = CP_UTF8;
#endif

inline std::wstring p2p_widen ( const char *psz, size_t n )
{
    std::wstring str;
    if ( psz == nullptr || n == 0 )
      return str;
    const int nWide = ::MultiByteToWideChar ( P2PSTRING_CODEPAGE, 0, psz, (int)n, nullptr, 0 );
    if ( nWide <= 0 )
      return str;
    str.resize ( (size_t)nWide );
    ::MultiByteToWideChar ( P2PSTRING_CODEPAGE, 0, psz, (int)n, &str[0], nWide );
    return str;
}
inline std::wstring p2p_widen ( const char *psz )
{   return p2p_widen ( psz, psz ? std::strlen ( psz ) : 0 ); }

inline std::string p2p_narrow ( const wchar_t *psz, size_t n )
{
    std::string str;
    if ( psz == nullptr || n == 0 )
      return str;
    const int nNarrow = ::WideCharToMultiByte ( P2PSTRING_CODEPAGE, 0, psz, (int)n, nullptr, 0, nullptr, nullptr );
    if ( nNarrow <= 0 )
      return str;
    str.resize ( (size_t)nNarrow );
    ::WideCharToMultiByte ( P2PSTRING_CODEPAGE, 0, psz, (int)n, &str[0], nNarrow, nullptr, nullptr );
    return str;
}
inline std::string p2p_narrow ( const wchar_t *psz )
{   return p2p_narrow ( psz, psz ? std::wcslen ( psz ) : 0 ); }

#if !defined(_WIN32)
// ---------------------------------------------------------------------------
//  BSTR allocation, as oleauto.h declares it: the byte count sits in the four
//  bytes before the text
// ---------------------------------------------------------------------------
inline BSTR SysAllocStringLen ( const wchar_t *psz, unsigned n )
{
    const std::uint32_t cb = (std::uint32_t)( n * sizeof(wchar_t) );
    char *p = (char *)std::malloc ( sizeof(cb) + cb + sizeof(wchar_t) );
    if ( p == nullptr )
      return nullptr;
    std::memcpy ( p, &cb, sizeof(cb) );
    BSTR bstr = (BSTR)( p + sizeof(cb) );
    if ( psz )
      std::wmemcpy ( bstr, psz, n );
    bstr[n] = 0;
    return bstr;
}
inline unsigned SysStringLen ( BSTR bstr )
{
    std::uint32_t cb = 0;
    if ( bstr )
      std::memcpy ( &cb, (const char *)bstr - sizeof(cb), sizeof(cb) );
    return (unsigned)( cb / sizeof(wchar_t) );
}
inline void SysFreeString ( BSTR bstr )
{
    if ( bstr )
      std::free ( (char *)bstr - sizeof(std::uint32_t) );
}
#endif

// ---------------------------------------------------------------------------
//  P2PString - wide text
// ---------------------------------------------------------------------------
class P2PString
{
    std::wstring m_s;

    static const wchar_t *Text ( const wchar_t *p ) noexcept { return p ? p : L""; }

  public:
    P2PString ( ) = default;
    P2PString ( const P2PString& ) = default;
    P2PString ( P2PString&& ) noexcept = default;
    P2PString& operator = ( const P2PString& ) = default;
    P2PString& operator = ( P2PString&& ) noexcept = default;

    P2PString ( const wchar_t *p )        : m_s(Text(p)) {}
    P2PString ( const wchar_t *p, int n ) { if ( p && n > 0 ) m_s.assign ( p, (size_t)n ); }
    P2PString ( wchar_t c, int n = 1 )    : m_s(n < 0 ? 0 : (size_t)n, c) {}
    P2PString ( const char *p )           : m_s(p2p_widen(p)) {}
    P2PString ( const std::wstring& s )   : m_s(s) {}
    P2PString ( std::wstring&& s ) noexcept : m_s(std::move(s)) {}

    P2PString& operator = ( const wchar_t *p ) { m_s = Text(p);       return *this; }
    P2PString& operator = ( const char *p )    { m_s = p2p_widen(p);  return *this; }
    P2PString& operator = ( wchar_t c )        { m_s.assign ( 1, c ); return *this; }

    //  Text
    int            GetLength ( ) const noexcept { return (int)m_s.size(); }
    bool           IsEmpty   ( ) const noexcept { return m_s.empty(); }
    void           Empty     ( ) noexcept       { m_s.clear(); }
    const wchar_t *GetString ( ) const noexcept { return m_s.c_str(); }
    operator const wchar_t * ( ) const noexcept { return m_s.c_str(); }
    wchar_t        GetAt     ( int i ) const    { return m_s[(size_t)i]; }
    wchar_t        operator [] ( int i ) const  { return m_s[(size_t)i]; }
    void           SetAt     ( int i, wchar_t ch ) { m_s[(size_t)i] = ch; }

    //  Case and order
    //  NOTES: The C runtime's locale decides which letters have a case. In the
    //         "C" locale, which a program starts in, only A to Z do
    P2PString& MakeUpper ( )
    {
#if defined(_WIN32)
        ::_wcsupr_s ( &m_s[0], m_s.size() + 1 );
#else
        for ( wchar_t& c : m_s ) c = (wchar_t)std::towupper ( (wint_t)c );
#endif
        return *this;
    }
    P2PString& MakeLower ( )
    {
#if defined(_WIN32)
        ::_wcslwr_s ( &m_s[0], m_s.size() + 1 );
#else
        for ( wchar_t& c : m_s ) c = (wchar_t)std::towlower ( (wint_t)c );
#endif
        return *this;
    }
    P2PString& MakeReverse ( ) { std::reverse ( m_s.begin(), m_s.end() ); return *this; }

    int Compare       ( const wchar_t *p ) const { return std::wcscmp ( m_s.c_str(), Text(p) ); }
    int Compare       ( const char *p ) const    { return Compare ( p2p_widen(p).c_str() ); }
    int CompareNoCase ( const wchar_t *p ) const { return _wcsicmp ( m_s.c_str(), Text(p) ); }
    int CompareNoCase ( const char *p ) const    { return CompareNoCase ( p2p_widen(p).c_str() ); }

    //  Parts
    //  NOTES: A start or count outside the text is cut to fit
    P2PString Left ( int n ) const { return P2PString ( m_s.c_str(), (std::min)( n, GetLength() ) ); }
    P2PString Right ( int n ) const
    {
        n = (std::min)( (std::max)( n, 0 ), GetLength() );
        return P2PString ( m_s.c_str() + ( GetLength() - n ), n );
    }
    P2PString Mid ( int iStart ) const { return Mid ( iStart, GetLength() ); }
    P2PString Mid ( int iStart, int n ) const
    {
        iStart = (std::min)( (std::max)( iStart, 0 ), GetLength() );
        return P2PString ( m_s.c_str() + iStart, (std::min)( n, GetLength() - iStart ) );
    }

    //  Index of the first match at or after iStart, or -1
    int Find ( const wchar_t *p, int iStart = 0 ) const
    {
        if ( p == nullptr || iStart < 0 || iStart > GetLength() )
          return -1;
        const size_t n = m_s.find ( p, (size_t)iStart );
        return n == std::wstring::npos ? -1 : (int)n;
    }
    int Find ( const char *p, int iStart = 0 ) const
    {   return p ? Find ( p2p_widen(p).c_str(), iStart ) : -1; }
    int Find ( wchar_t c, int iStart = 0 ) const
    {
        const size_t n = iStart < 0 ? std::wstring::npos : m_s.find ( c, (size_t)iStart );
        return n == std::wstring::npos ? -1 : (int)n;
    }

    //  The next token from iStart, which moves past the delimiter after it
    //  NOTES: Empty tokens are skipped. After the last one the result is empty
    //         and iStart is -1
    P2PString Tokenize ( const wchar_t *pszDelims, int& iStart ) const
    {
        const std::wstring strDelims = Text(pszDelims);
        const size_t iFrom = iStart < 0 ? std::wstring::npos
                                        : m_s.find_first_not_of ( strDelims, (size_t)iStart );
        if ( iFrom == std::wstring::npos )
        {
          iStart = -1;
          return P2PString ( );
        }
        const size_t iTo = (std::min)( m_s.find_first_of ( strDelims, iFrom ), m_s.size() );
        iStart = (int)iTo + 1;
        return P2PString ( m_s.c_str() + iFrom, (int)( iTo - iFrom ) );
    }

    //  printf formatting
    //  NOTES: %s is wide text, as in every wide format of the Windows runtime.
    //         Pass a P2PString as (LPCWSTR)str: a class object cannot go
    //         through "..."
    //       : The arguments may point into this string
    void Format ( const wchar_t *pszFormat, ... )
    {
        va_list ap;
        va_start ( ap, pszFormat );
        FormatV ( pszFormat, ap );
        va_end ( ap );
    }
    void FormatV ( const wchar_t *pszFormat, va_list ap )
    {
#if defined(_WIN32)
        const wchar_t *pszUse = Text(pszFormat);
#else
        const std::wstring strUse = p2p_fix_wformat ( Text(pszFormat) );
        const wchar_t *pszUse = strUse.c_str();
#endif
        //  Most results fit here, which saves formatting twice to measure
        wchar_t szText[256];
        va_list apTry;
        va_copy ( apTry, ap );
        int n = Print ( szText, sizeof(szText)/sizeof(szText[0]), pszUse, apTry );
        va_end ( apTry );
        if ( n >= 0 )
        {
          m_s.assign ( szText, (size_t)n );
          return;
        }

        //  Too long, or an argument that cannot be formatted. Neither runtime
        //  says which, so stop growing at 16M characters
        std::wstring strText;
        for ( size_t nSize = 1024; n < 0 && nSize <= ( (size_t)1 << 24 ); nSize *= 4 )
        {
          strText.resize ( nSize );
          va_copy ( apTry, ap );
          n = Print ( &strText[0], nSize, pszUse, apTry );
          va_end ( apTry );
        }
        m_s.assign ( strText.c_str(), n < 0 ? 0 : (size_t)n );
    }

    //  A copy for COM. The caller frees it with SysFreeString
    BSTR AllocSysString ( ) const
    {
        BSTR bstr = ::SysAllocStringLen ( m_s.c_str(), (unsigned)m_s.size() );
        if ( bstr == nullptr )
          throw std::bad_alloc ( );
        return bstr;
    }

    //  Joining
    P2PString& operator += ( const P2PString& s ) { m_s += s.m_s;         return *this; }
    P2PString& operator += ( const wchar_t *p )   { m_s += Text(p);       return *this; }
    P2PString& operator += ( const char *p )      { m_s += p2p_widen(p);  return *this; }
    P2PString& operator += ( wchar_t c )          { m_s += c;             return *this; }

    friend P2PString operator + ( P2PString a, const P2PString& b ) { a += b; return a; }
    friend P2PString operator + ( P2PString a, const wchar_t *b )   { a += b; return a; }
    friend P2PString operator + ( P2PString a, wchar_t b )          { a += b; return a; }
    friend P2PString operator + ( const wchar_t *a, const P2PString& b )
    {   P2PString s ( a ); s += b; return s; }

    //  Comparing
    //  NOTES: Friends, so that text on the left works too. As members they left
    //         L"x" == str to compare two pointers
#define P2PSTRING_COMPARE(op) \
    friend bool operator op ( const P2PString& a, const P2PString& b ) { return a.Compare ( b.GetString() ) op 0; } \
    friend bool operator op ( const P2PString& a, const wchar_t *b )   { return a.Compare ( b ) op 0; } \
    friend bool operator op ( const wchar_t *a, const P2PString& b )   { return 0 op b.Compare ( a ); }
    P2PSTRING_COMPARE(==)
    P2PSTRING_COMPARE(!=)
    P2PSTRING_COMPARE(<)
    P2PSTRING_COMPARE(>)
    P2PSTRING_COMPARE(<=)
    P2PSTRING_COMPARE(>=)
#undef P2PSTRING_COMPARE

#if defined(__CSTRINGT_H__)
    //  CString, in a program that uses it
    //  NOTES: Traits differ between MFC and ATL, and between the MFC DLL and
    //         static MFC, hence the templates
    template <class Traits>
    P2PString ( const ATL::CStringT<wchar_t, Traits>& s ) : m_s(s.GetString(), (size_t)s.GetLength()) {}
    template <class Traits>
    P2PString& operator = ( const ATL::CStringT<wchar_t, Traits>& s )
    {   m_s.assign ( s.GetString(), (size_t)s.GetLength() ); return *this; }
    template <class Traits>
    P2PString& operator += ( const ATL::CStringT<wchar_t, Traits>& s )
    {   m_s.append ( s.GetString(), (size_t)s.GetLength() ); return *this; }
    template <class Traits>
    operator ATL::CStringT<wchar_t, Traits> ( ) const
    {   return ATL::CStringT<wchar_t, Traits> ( m_s.c_str(), GetLength() ); }
#endif

  private:
    //  The length, or -1 if the text and its terminator do not fit
    static int Print ( wchar_t *psz, size_t nSize, const wchar_t *pszFormat, va_list ap )
    {
#if defined(_WIN32)
        const int n = ::_vsnwprintf_s ( psz, nSize, _TRUNCATE, pszFormat, ap );
#else
        const int n = ::vswprintf ( psz, nSize, pszFormat, ap );
#endif
        return n;
    }
};

// ---------------------------------------------------------------------------
//  P2PStringA - narrow text, for the functions that take nothing else
// ---------------------------------------------------------------------------
class P2PStringA
{
    std::string m_s;

  public:
    P2PStringA ( ) = default;
    P2PStringA ( const char *p )      : m_s(p ? p : "") {}
    P2PStringA ( const wchar_t *p )   : m_s(p2p_narrow(p)) {}
    P2PStringA ( const P2PString& s ) : m_s(p2p_narrow(s.GetString(), (size_t)s.GetLength())) {}

    int         GetLength ( ) const noexcept { return (int)m_s.size(); }
    bool        IsEmpty   ( ) const noexcept { return m_s.empty(); }
    const char *GetString ( ) const noexcept { return m_s.c_str(); }
    operator const char * ( ) const noexcept { return m_s.c_str(); }

    void Format ( const char *pszFormat, ... )
    {
#if defined(_WIN32)
        const char *pszUse = pszFormat ? pszFormat : "";
#else
        std::string strKeep;
        const char *pszUse = p2p_fix_format ( pszFormat ? pszFormat : "", strKeep );
#endif
        va_list ap, apSize;
        va_start ( ap, pszFormat );
        va_copy  ( apSize, ap );
        const int n = std::vsnprintf ( nullptr, 0, pszUse, apSize );
        va_end   ( apSize );
        std::string strText ( n < 0 ? 0 : (size_t)n + 1, '\0' );
        if ( n >= 0 )
        {
          std::vsnprintf ( &strText[0], strText.size(), pszUse, ap );
          strText.resize ( (size_t)n );
        }
        va_end ( ap );
        m_s.swap ( strText );
    }
};

#if defined(__CSTRINGT_H__)
// ---------------------------------------------------------------------------
//  The two classes in one expression. Each side converts to the other, so
//  without these the compiler cannot choose
// ---------------------------------------------------------------------------
#define P2PSTRING_COMPARE(op) \
template <class Traits> bool operator op ( const P2PString& a, const ATL::CStringT<wchar_t, Traits>& b ) \
{   return a.Compare ( b.GetString() ) op 0; } \
template <class Traits> bool operator op ( const ATL::CStringT<wchar_t, Traits>& a, const P2PString& b ) \
{   return a.Compare ( b.GetString() ) op 0; }
P2PSTRING_COMPARE(==)
P2PSTRING_COMPARE(!=)
P2PSTRING_COMPARE(<)
P2PSTRING_COMPARE(>)
P2PSTRING_COMPARE(<=)
P2PSTRING_COMPARE(>=)
#undef P2PSTRING_COMPARE
template <class Traits> ATL::CStringT<wchar_t, Traits>
operator + ( const ATL::CStringT<wchar_t, Traits>& a, const P2PString& b ) { return a + b.GetString(); }
template <class Traits> ATL::CStringT<wchar_t, Traits>
operator + ( const P2PString& a, const ATL::CStringT<wchar_t, Traits>& b ) { return a.GetString() + b; }
#endif

#if !defined(_WIN32)
// ---------------------------------------------------------------------------
//  CString's names, for programs that use them on Linux. The libraries do not
// ---------------------------------------------------------------------------
using CString  = P2PString;
using CStringW = P2PString;
using CStringA = P2PStringA;
namespace ATL { using ::CString; using ::CStringW; using ::CStringA; }
#endif

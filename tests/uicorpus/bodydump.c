// Copyright © 2026 Ivyware Pty Ltd, Khrustal & Mann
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
//  bodydump.c - see bodydump.h
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "Msgcore_c.h"
#include "bodydump.h"

typedef struct { char *psz; size_t nUsed, nSize; } Text;

static void
put ( Text *p, const char *psz )
{
    const size_t n = strlen ( psz );
    if ( p->nUsed + n + 1 > p->nSize )
    {
      p->nSize = ( p->nUsed + n + 1 ) * 2;
      p->psz   = (char*)realloc ( p->psz, p->nSize );
      if ( !p->psz )
        abort ( );
    }
    memcpy ( p->psz + p->nUsed, psz, n + 1 );
    p->nUsed += n;
}

unsigned int
body_fnv1a ( const void *pv, size_t nSize )
{
    const unsigned char *p = (const unsigned char*)pv;
    unsigned int         u = 2166136261u;
    while ( nSize-- )
      u = ( u ^ *p++ ) * 16777619u;
    return u;
}

/* A string in quotes, or its size and hash when it is long */
static void
put_string ( Text *p, const char *psz )
{
    char         sz[64];
    const size_t n = psz ? strlen ( psz ) : 0;
    size_t       i;
    if ( n > 200 )
    {
      sprintf ( sz, "<%u bytes of UTF-8, fnv1a %08x>", (unsigned)n, body_fnv1a ( psz, n ) );
      put ( p, sz );
      return;
    }
    put ( p, "\"" );
    for ( i = 0; i < n; i++ )
    {
      const unsigned char c = (unsigned char)psz[i];
      if ( c == '"' || c == '\\' )
        sprintf ( sz, "\\%c", c );
      else if ( c < 0x20 )
        sprintf ( sz, "\\u%04x", c );
      else
        sprintf ( sz, "%c", c );
      put ( p, sz );
    }
    put ( p, "\"" );
}

static void
put_value ( Text *p, MsgFieldHandle h )
{
    static const char *const aInt[9] = { "", "INT08", "UINT08", "INT16", "UINT16", "INT32", "UINT32", "INT64", "UINT64" };
    const unsigned char uType = msgcore_field_get_data_type ( h );
    char sz[80];
    if ( uType == MSGCORE_DATA_NULL )
      put ( p, "NULL" );
    else if ( ( uType >= MSGCORE_DATA_INT08 && uType <= MSGCORE_DATA_UINT64 ) || uType == MSGCORE_DATA_BOOL )
    {
      long long n = 0;
      int       bUnsigned = 0;
      if ( !msgcore_field_get_int_any ( h, &n, &bUnsigned ) )
        put ( p, "<integer not readable>" );
      else
      {
        put ( p, uType == MSGCORE_DATA_BOOL ? "BOOL" : aInt[uType] );
        sprintf ( sz, bUnsigned ? " %llu" : " %lld", n );
        put ( p, sz );
      }
    }
    else if ( uType == MSGCORE_DATA_DOUBLE )
    {
      sprintf ( sz, "DOUBLE %g", msgcore_field_get_double ( h ) );
      put ( p, sz );
    }
    else if ( uType >= 24 && uType <= 29 )
    {
      put ( p, "WSTR " );
      put_string ( p, msgcore_field_get_wstr_u8 ( h ) );
    }
    else if ( uType >= 32 && uType <= 37 )
    {
      static const char *const aBlob[6] = { "BLOB08", "BLOB08var", "BLOB16", "BLOB16var", "BLOB32", "BLOB32var" };
      int                  nSize = 0, i;
      const unsigned char *pb = (const unsigned char*)msgcore_field_get_blob ( h, &nSize );
      if ( !pb )
      {
        /* Since Msgcore 4.2.0 msgcore_field_get_blob reads every blob type;
           before, it read BLOB16 only */
        sprintf ( sz, "%s, which Msgcore_c.h did not read", aBlob[uType - 32] );
        put ( p, sz );
        return;
      }
      sprintf ( sz, "%s %d bytes fnv1a %08x", aBlob[uType - 32], nSize, body_fnv1a ( pb, (size_t)nSize ) );
      put ( p, sz );
      for ( i = 0; i < nSize && nSize <= 64; i++ )
      {
        sprintf ( sz, "%s%02x", i % 4 ? "" : " ", pb[i] );
        put ( p, sz );
      }
    }
    else
    {
      sprintf ( sz, "type %u", uType );
      put ( p, sz );
    }
}

static void put_node ( Text *p, MsgFieldHandle h, int nDepth, const char *pszMark );

/* NOTES: is_attributed and is_descendant first: asking for a collection that
   is not there may make an empty one beside the node */
static void
put_children ( Text *p, MsgCursHandle hCurs, int nDepth, const char *pszMark )
{
    const int nCount = msgcore_curs_get_count ( hCurs );
    int       i;
    for ( i = 0; i < nCount; i++ )
    {
      MsgFieldHandle h = msgcore_curs_goto_index ( hCurs, i ) ? msgcore_curs_get_field ( hCurs ) : NULL;
      if ( !h )
      {
        put ( p, "<child not readable>\n" );
        continue;
      }
      put_node ( p, h, nDepth, pszMark );
      msgcore_field_destroy ( h );
    }
    msgcore_curs_destroy ( hCurs );
}

static void
put_node ( Text *p, MsgFieldHandle h, int nDepth, const char *pszMark )
{
    int i;
    for ( i = 0; i < nDepth; i++ )
      put ( p, "  " );
    put ( p, pszMark );
    put_string ( p, msgcore_field_get_name_u8 ( h ) );
    put ( p, " = " );
    put_value ( p, h );
    put ( p, "\n" );
    if ( msgcore_field_is_attributed ( h ) )
    {
      MsgAttrHandle hAttr = msgcore_attr_from_field ( h, 0 );
      put_children ( p, msgcore_curs_from_attr ( hAttr ), nDepth + 1, "@" );
      msgcore_attr_destroy ( hAttr );
    }
    if ( msgcore_field_is_descendant ( h ) )
    {
      MsgDescHandle hDesc = msgcore_desc_from_field ( h, 0 );
      put_children ( p, msgcore_curs_from_desc ( hDesc ), nDepth + 1, "" );
      msgcore_desc_destroy ( hDesc );
    }
}

char *
body_dump_file ( const char *pszPath )
{
    Text           oText = { 0, 0, 0 };
    MsgFieldHandle hBody;
    MsgMgrHandle   hMgr = msgcore_mgr_create ( );
    if ( !hMgr )
      return NULL;
    if ( msgcore_mgr_load_u8 ( hMgr, pszPath ) )
    {
      MsgFieldHandle hRoot = msgcore_mgr_root ( hMgr );
      hBody = hRoot ? msgcore_field_child_u8 ( hRoot, "Body" ) : NULL;
      if ( hBody )
      {
        put_node ( &oText, hBody, 0, "" );
        msgcore_field_destroy ( hBody );
      }
      if ( hRoot )
        msgcore_field_destroy ( hRoot );
    }
    msgcore_mgr_destroy ( hMgr );
    return oText.psz;
}

void
body_free ( char *psz )
{
    free ( psz );
}

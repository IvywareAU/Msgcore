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
//  corpusdump.c - checks that this platform reads every corpus body as the
//  one that made it did
//
//      corpusdump <corpus folder>
//
//  NOTES: BODIES.txt names each file on a line "== path", and then holds its
//         tree as body_dump_file prints it.  Needs Msgcore only, no toolkit,
//         so it is the first thing to run on a new platform or through a new
//         binding
//       : Exit code 0 when every body reads the same, 1 otherwise
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bodydump.h"

int
main ( int argc, char **argv )
{
    char   szPath[1024], *pszAll, *pszNext;
    long   nSize;
    int    nFiles = 0, nBad = 0;
    FILE  *fd;
    if ( argc != 2 )
    {
      printf ( "usage: corpusdump <corpus folder>\n" );
      return 1;
    }
    snprintf ( szPath, sizeof(szPath), "%s/BODIES.txt", argv[1] );
    fd = fopen ( szPath, "rb" );
    if ( !fd )
    {
      printf ( "cannot open %s\n", szPath );
      return 1;
    }
    fseek ( fd, 0, SEEK_END );
    nSize = ftell ( fd );
    rewind ( fd );
    pszAll = (char*)malloc ( (size_t)nSize + 1 );
    if ( !pszAll || fread ( pszAll, 1, (size_t)nSize, fd ) != (size_t)nSize )
      return 1;
    pszAll[nSize] = 0;
    fclose ( fd );

    for ( pszNext = pszAll; pszNext && !strncmp ( pszNext, "== ", 3 ); )
    {
      char *pszName = pszNext + 3, *pszBody = strchr ( pszName, '\n' ), *pszGot;
      if ( !pszBody )
        break;
      *pszBody++ = 0;
      /* NOTES: A tree never has a line that starts with "== " */
      pszNext = strstr ( pszBody, "\n== " );
      if ( pszNext )
      {
        pszNext[0] = 0;
        ++pszNext;
      }
      else if ( strlen ( pszBody ) && pszBody[strlen(pszBody)-1] == '\n' )
        pszBody[strlen(pszBody)-1] = 0;
      snprintf ( szPath, sizeof(szPath), "%s/%s", argv[1], pszName );
      pszGot = body_dump_file ( szPath );
      if ( pszGot && strlen ( pszGot ) )
        pszGot[strlen(pszGot)-1] = 0;
      ++nFiles;
      if ( !pszGot || strcmp ( pszGot, pszBody ) )
      {
        ++nBad;
        printf ( "DIFFERS %s\n--- expected\n%s\n--- read here\n%s\n", pszName, pszBody, pszGot ? pszGot : "(not loaded)" );
      }
      body_free ( pszGot );
    }
    printf ( "%d bodies, %d differ\n", nFiles, nBad );
    free ( pszAll );
    return nFiles && !nBad ? 0 : 1;
}

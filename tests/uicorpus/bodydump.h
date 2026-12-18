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
//  bodydump.h - prints the tree inside a corpus file, through Msgcore_c.h only
//  NOTES: Plain C and no Msgcore C++ type, because this is also the proof that
//         a port in another language can read a body through the flat C API
//       : The text it prints is what corpus/BODIES.txt holds
#ifndef BODYDUMP_H
#define BODYDUMP_H

#ifdef __cplusplus
extern "C" {
#endif

/* FNV-1a, 32 bits, of nSize bytes.  Long texts and blobs are shown by it. */
unsigned int body_fnv1a ( const void *pv, size_t nSize );

/* The tree in a file, one line per node, or NULL when it cannot be loaded.
   The caller frees it with body_free. */
char *body_dump_file ( const char *pszPath );
void  body_free      ( char *psz );

#ifdef __cplusplus
}
#endif
#endif

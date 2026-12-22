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
//  class_sizes.cpp - prints sizeof every class Msgcore exports
//  NOTES: A program built against one header set and run against another DLL
//         links whenever the mangled names agree, and names carry no sizes. So
//         a changed class size fails silently, and this is what sees it
//       : run_baseline.ps1 compares the output with class-sizes-*.txt beside
//         this file, and fails if a class marked Msgcore_EXT or Msgcore_API in
//         a header is missing from the list below
#include <afx.h>
#include <afxwin.h>

#include "Msgcore.h"
#include "MsgCollectors.h"
#include "P2Pmsg.h"
#include "P2Pmsg_Ext.h"
#include "MsgAttr.h"
#include "MsgDesc.h"
#include "MsgStck.h"
#include "MsgList.h"
#include "MsgVect.h"
#include "MsgCurs.h"
#include "Msgexception.h"
#include "P2PmsgMgr.h"
#include "P2PmsgBSTR.h"
#include "MsgVBHeap.h"
#include "Kernel32_Ext.h"

#include <cstdio>

#define SIZE_OF(c) printf ( "%s %u\n", #c, (unsigned)sizeof(c) )

int
main ( )
{
    SIZE_OF(CMsgcore);
    SIZE_OF(MsgStck);
    SIZE_OF(P2PmsgCheckMemory);
    SIZE_OF(P2PmsgCheckPtrs);
    SIZE_OF(P2PmsgHeap_UntrustedGate);
    SIZE_OF(P2PmsgMgr);
    SIZE_OF(P2PmsgRecurs);
    SIZE_OF(P2PsafeCS);
    SIZE_OF(P2PsafeGlobal);
    SIZE_OF(P2PsafeHANDLE);
    SIZE_OF(P2PsafeHGLOBAL);
    SIZE_OF(P2Pevent);
    SIZE_OF(P3PmsgAttr);
    SIZE_OF(P3PmsgBSTR);
    SIZE_OF(P3PmsgCurs);
    SIZE_OF(P3PmsgData);
    SIZE_OF(P3PmsgDesc);
    SIZE_OF(P3PmsgField);
    SIZE_OF(P3PmsgField16);
    SIZE_OF(P3PmsgList);
    SIZE_OF(P3PmsgName);
    SIZE_OF(P3PmsgObject);
    SIZE_OF(P3PmsgTime);
    SIZE_OF(P3PmsgVect);
    SIZE_OF(SafeDSetPaging);
    SIZE_OF(SafeRegistrationPush);
    return 0;
}

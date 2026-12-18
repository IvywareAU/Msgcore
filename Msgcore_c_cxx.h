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
// Msgcore_c_cxx.h
// For C++ code in another library -- Targetcore -- that holds a Msgcore node
// and must hand it across the flat C ABI. Not for C, and not processed by
// jextract: it names a C++ class, and the function has C++ linkage.
//
#pragma once

#include "Msgcore_c.h"

class P3PmsgObject;

// A LIVE MsgFieldHandle to oObj's node, registered as every handle from
// Msgcore_c.h is, so every msgcore_* function accepts it. Destroy it with
// msgcore_field_destroy, which releases the handle and never the node.
// NULL for a void object, a list or a vect, or a failed allocation.
//
// The handle aliases the heap that holds the node. It must not outlive that
// heap, and rule 2 of Msgcore_c.h applies: a write that grows the heap
// invalidates it. Since 4.2.0
MSGCORE_C_API MsgFieldHandle
msgcore_field_from_object(const P3PmsgObject& oObj);

/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_VISITOR_H
#define ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_VISITOR_H

#include "ecmascript/mem/visitor.h"

namespace panda::ecmascript {

// The mark visitor the shared GCs hand to the string table's weak-update window. The GC side
// owns it; the map stores a by-value copy for the window, and the space only provides the
// underlying MarkSlot primitive.
const MarkVisitor &GetSharedStringTableMarkVisitor();

}  // namespace panda::ecmascript

#endif  // ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_VISITOR_H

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

#ifndef ECMASCRIPT_STRING_ENTRY_ALLOCATOR_H
#define ECMASCRIPT_STRING_ENTRY_ALLOCATOR_H

#include <cstdint>

namespace panda::ecmascript {

class JSThread;

// Thin seam between ChainedHashMap and the space that stores its entries: the map depends only on
// this interface, so neither the space header nor the object factory leaks into every translation
// unit that includes the map. The implementation returns an entry-slot address, or 0 when the
// backing space cannot provide another region.
class EntryAllocator {
public:
    virtual ~EntryAllocator() = default;
    virtual uintptr_t AllocateEntry(JSThread *thread) = 0;
};

}  // namespace panda::ecmascript

#endif  // ECMASCRIPT_STRING_ENTRY_ALLOCATOR_H

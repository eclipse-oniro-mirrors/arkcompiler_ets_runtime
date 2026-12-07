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

#ifndef ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_GC_ALLOCATOR_H
#define ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_GC_ALLOCATOR_H

#include <cstdint>

#include "libpandabase/macros.h"

namespace panda::ecmascript {

class StringTableSpace;

// Keep each per-thread cursor on its own cache line so concurrent taskpool threads do not
// false-share their bump pointers; 64 is the cache line size on the supported targets.
constexpr size_t STRING_TABLE_GC_ALLOCATOR_ALIGN = 64;

// Shared-heap sibling of cms_mem's SlotGCAllocator, reduced to the string table's single entry
// size class: one bump buffer per taskpool thread, carved out of the compaction to-regions
// through StringTableSpace::AllocateBufferSync(). The pass driver owns the per-thread array and
// calls Finalize() once the whole pass finished, so an unused tail goes back to its region
// instead of being dropped.
class alignas(STRING_TABLE_GC_ALLOCATOR_ALIGN) StringTableGCAllocator {
public:
    StringTableGCAllocator() = default;
    ~StringTableGCAllocator() = default;

    NO_COPY_SEMANTIC(StringTableGCAllocator);
    NO_MOVE_SEMANTIC(StringTableGCAllocator);

    // Returns an ENTRY_SLOT_SIZE-aligned slot, or 0 when the space cannot provide another region.
    inline uintptr_t Allocate(StringTableSpace *space);

    // End of the compaction pass: hands the unused tail [top_, end_) back as a well-formed free
    // segment and drops the range, so the merge that follows never publishes a region a cursor
    // still points into. The next sweep of the to-region links the segment into its free list.
    inline void Finalize();

private:
    inline uintptr_t Refill(StringTableSpace *space);

    uintptr_t top_ {0};
    uintptr_t end_ {0};
};

}  // namespace panda::ecmascript

#endif  // ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_GC_ALLOCATOR_H

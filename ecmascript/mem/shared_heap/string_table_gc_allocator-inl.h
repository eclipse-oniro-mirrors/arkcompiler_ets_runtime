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

#ifndef ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_GC_ALLOCATOR_INL_H
#define ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_GC_ALLOCATOR_INL_H

#include "ecmascript/mem/shared_heap/string_table_gc_allocator.h"

#include "ecmascript/mem/cms_mem/slot_free_segment-inl.h"
#include "ecmascript/mem/shared_heap/string_table_space.h"

namespace panda::ecmascript {

uintptr_t StringTableGCAllocator::Allocate(StringTableSpace *space)
{
    if (LIKELY(top_ < end_)) {
        uintptr_t result = top_;
        top_ += StringTableSpace::ENTRY_SLOT_SIZE;
        return result;
    }
    return Refill(space);
}

uintptr_t StringTableGCAllocator::Refill(StringTableSpace *space)
{
    // Mirrors SlotGCAllocator::Allocate: the refill carves a contiguous buffer under the space's
    // gcAllocatorMutex_, so the bump cursor below only ever moves forward through it.
    auto [bufferBegin, bufferSize] = space->AllocateBufferSync();
    top_ = bufferBegin;
    end_ = bufferBegin + bufferSize;
    uintptr_t result = Allocate(space);
    ASSERT(result != 0);
    return result;
}

void StringTableGCAllocator::Finalize()
{
    if (top_ < end_) {
        SlotFreeSegment::FillFreeSegment(top_, end_ - top_);
    }
    top_ = 0;
    end_ = 0;
}

}  // namespace panda::ecmascript

#endif  // ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_GC_ALLOCATOR_INL_H

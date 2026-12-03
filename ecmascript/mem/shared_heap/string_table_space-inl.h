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

#ifndef ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_SPACE_INL_H
#define ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_SPACE_INL_H

#include "ecmascript/mem/shared_heap/string_table_space.h"

#include "ecmascript/mem/cms_mem/slot_allocator-inl.h"

namespace panda::ecmascript {

inline uint32_t StringTableSpace::GetRegionCount() const
{
    return regionChainManager_.GetRegionCount();
}

inline uintptr_t StringTableSpace::TryAllocateFromAllocatorNoLock()
{
    return allocator_.TryAllocate([](size_t) {});
}

inline uintptr_t StringTableSpace::AllocateEntry(JSThread *thread)
{
    // One allocateLock_ covers try-allocate, expansion and the retry, so a sold-out free list
    // is expanded exactly once and the fast path takes the same lock.
    uintptr_t result = ExpandAndAllocate(thread);
    ASSERT((result & (ENTRY_SLOT_SIZE - 1)) == 0);
    return result;
}

template <size_t SIZE>
ARK_INLINE uintptr_t StringTableSpace::Allocate(JSThread *thread)
{
    static_assert(SIZE == ENTRY_SLOT_SIZE, "only 16-byte slots are supported");
    return AllocateEntry(thread);
}

}  // namespace panda::ecmascript
#endif  // ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_SPACE_INL_H

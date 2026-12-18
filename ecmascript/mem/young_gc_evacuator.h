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

#ifndef ECMASCRIPT_MEM_YOUNG_GC_EVACUATOR_H
#define ECMASCRIPT_MEM_YOUNG_GC_EVACUATOR_H

#include "ecmascript/mem/allocator.h"
#include "ecmascript/mem/gc_root.h"
#include "ecmascript/mem/mark_word.h"
#include "ecmascript/mem/visitor.h"

namespace panda::ecmascript {
class ConcurrentYoungGC;
class Heap;
class JSThread;
class Region;
class ToSpace;
class YoungToSpace;

class YoungGCTlabAllocator {
public:
    YoungGCTlabAllocator() = default;
    ~YoungGCTlabAllocator() = default;

    NO_COPY_SEMANTIC(YoungGCTlabAllocator);
    NO_MOVE_SEMANTIC(YoungGCTlabAllocator);

    void Setup(Heap *heap);
    void Initialize();
    void Finalize();
    uintptr_t Allocate(size_t size, bool promote, bool &actualPromoted);

private:
    struct AllocationBuffer {
        BumpPointerAllocator allocator {};
        Region *region {nullptr};
        ToSpace *space {nullptr};
        bool prepareOldToNew {false};
    };

    uintptr_t Allocate(AllocationBuffer &buffer, size_t size, bool allowFailure);
    void Retire(AllocationBuffer &buffer);

    Heap *heap_ {nullptr};
    AllocationBuffer survivor_ {};
    AllocationBuffer promotion_ {};
};

class YoungGCEvacuator {
public:
    YoungGCEvacuator(Heap *heap, YoungGCTlabAllocator *allocator, ConcurrentYoungGC *youngGC)
        : heap_(heap), allocator_(allocator), youngGC_(youngGC)
    {
    }
    ~YoungGCEvacuator() = default;

    NO_COPY_SEMANTIC(YoungGCEvacuator);
    NO_MOVE_SEMANTIC(YoungGCEvacuator);

    TaggedObject *Copy(TaggedObject *fromObject);

private:
    Heap *heap_ {nullptr};
    YoungGCTlabAllocator *allocator_ {nullptr};
    ConcurrentYoungGC *youngGC_ {nullptr};
};

class YoungGCUpdateRootVisitor final : public RootVisitor {
public:
    explicit YoungGCUpdateRootVisitor(YoungGCEvacuator *evacuator) : evacuator_(evacuator) {}
    ~YoungGCUpdateRootVisitor() override = default;

    void VisitRoot(Root type, ObjectSlot slot) override;
    void VisitRangeRoot(Root type, ObjectSlot start, ObjectSlot end) override;
    void VisitBaseAndDerivedRoot(Root type, ObjectSlot base, ObjectSlot derived, uintptr_t baseOldObject) override;

    size_t GetForwardedCount() const
    {
        return forwardedCount_;
    }

    size_t GetClearedCount() const
    {
        return clearedCount_;
    }

private:
    void HandleSlot(ObjectSlot slot);

    YoungGCEvacuator *evacuator_ {nullptr};
    size_t forwardedCount_ {0};
    size_t clearedCount_ {0};
};

class YoungGCConcurrentUpdateVisitor final : public BaseObjectVisitor<YoungGCConcurrentUpdateVisitor> {
public:
    explicit YoungGCConcurrentUpdateVisitor(JSThread *thread) : thread_(thread) {}
    ~YoungGCConcurrentUpdateVisitor() = default;

    void VisitObjectRangeImpl(BaseObject *root, ObjectSlot start, ObjectSlot end, VisitObjectArea area) override;

    void VisitCompressedObjectRangeImpl(BaseObject *root, CompressedObjectSlot start,
                                        CompressedObjectSlot end) override;

    template <ReferenceType refType>
    bool UpdateSlot(ObjectSlotBase<refType> slot, Region *rootRegion, bool recordDestinationRSet);

private:
    JSThread *thread_ {nullptr};
};
}  // namespace panda::ecmascript

#endif  // ECMASCRIPT_MEM_YOUNG_GC_EVACUATOR_H

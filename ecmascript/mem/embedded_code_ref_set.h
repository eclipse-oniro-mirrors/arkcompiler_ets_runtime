/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef ECMASCRIPT_MEM_EMBEDDED_CODE_REF_SET_H
#define ECMASCRIPT_MEM_EMBEDDED_CODE_REF_SET_H

#include <functional>
#include <unordered_map>
#include <vector>

#include "ecmascript/js_tagged_value.h"
#include "ecmascript/mem/embedded_code_ref.h"
#include "ecmascript/mem/visitor.h"

namespace panda::ecmascript {

class MachineCode;

struct EmbeddedCodeRefEntry {
    uint32_t codeOffset {0};
    EmbeddedCodeRefRelocKind kind {EmbeddedCodeRefRelocKind::X64_MOVABS_IMM64};
    uint8_t width {0};
    JSTaggedType target {JSTaggedValue::VALUE_UNDEFINED};
};
static_assert(sizeof(EmbeddedCodeRefEntry) == sizeof(uint64_t) * 2U);

// Owned by the ref set and published through MachineCode. Insertion/rehash
// keeps this record's address stable. Partitions change only at GC pauses.
struct EmbeddedCodeRefEntries {
    std::vector<EmbeddedCodeRefEntry> entries;
    uint32_t youngEnd {0};
    uint32_t localEnd {0};
};

class EmbeddedCodeRefSet {
public:
    EmbeddedCodeRefSet() = default;
    ~EmbeddedCodeRefSet() = default;

    NO_COPY_SEMANTIC(EmbeddedCodeRefSet);
    NO_MOVE_SEMANTIC(EmbeddedCodeRefSet);

    bool InstallOwner(JSThread *thread, MachineCode *owner, std::vector<EmbeddedCodeRefEntry> entries);
    void RemoveOwner(MachineCode *owner);
    void RemoveUnmarkedOwners();
    void Clear();

    bool IsEmpty() const
    {
        return refsByOwner_.empty();
    }

    void VisitYoungTargets(RootVisitor &visitor);
    void VisitMarkedLocalTargets(RootVisitor &visitor);
    // Trace the off-heap strong fields when the owner is popped from the mark
    // stack.
    static void VisitOwnerLocalTargets(MachineCode *owner, const std::function<void(ObjectSlot)> &visitor);
    static void VisitOwnerGlobalTargets(const MachineCode *owner, const std::function<void(ObjectSlot)> &visitor);
    void VisitSharedTargets(RootVisitor &visitor);
    void VisitMarkedGlobalTargets(RootVisitor &visitor);

    bool UpdateYoungTargets();
    bool UpdateMarkedLocalTargets();
    bool UpdateSharedTargets();

private:
    // Entries are partitioned as [young local][old local][shared].
    using OwnerEntries = EmbeddedCodeRefEntries;

    struct EntryRange {
        uint32_t begin {0};
        uint32_t end {0};
    };

    enum class TargetDomain : uint8_t {
        YOUNG,
        LOCAL,
        SHARED,
        GLOBAL,
    };

    static bool IsOwnerMarked(MachineCode *owner);
    static bool IsStrongHeapObject(JSTaggedType target);
    static bool ValidateRecord(MachineCode *owner, uint32_t codeOffset, EmbeddedCodeRefRelocKind kind, uint8_t width,
                               JSTaggedType target);
    static bool PatchRecord(MachineCode *owner, const EmbeddedCodeRefEntry &entry);
    static EntryRange GetRange(const OwnerEntries &ownerEntries, TargetDomain domain);
    static void VisitTargets(OwnerEntries &ownerEntries, EntryRange range, RootVisitor &visitor);
    static void VisitOwnerTargets(const MachineCode *owner, TargetDomain domain,
                                  const std::function<void(ObjectSlot)> &visitor);
    static void MarkInstalledTargets(JSThread *thread, const OwnerEntries &ownerEntries);
    bool UpdateTargets(TargetDomain domain, bool markedOwnersOnly);
    void CompactYoungEntries();

    // Only the owning JS thread installs records. Concurrent markers read the
    // published MachineCode pointer, never this map. Whole-table traversal,
    // removal and relocation retain their existing GC synchronization; no
    // record may be freed while a marker is scanning it.
    std::unordered_map<MachineCode *, OwnerEntries> refsByOwner_;
};

}  // namespace panda::ecmascript

#endif  // ECMASCRIPT_MEM_EMBEDDED_CODE_REF_SET_H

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

#include "ecmascript/arksteed/arksteed_codegen.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <sstream>

#include "ecmascript/arksteed/arksteed_assembler-inl.h" // IWYU pragma: keep
#include "ecmascript/arksteed/arksteed_compilation_unit.h"
#include "ecmascript/arksteed/arksteed_deopt_helper.h"
#include "ecmascript/arksteed/arksteed_dump_helper.h"
#include "ecmascript/arksteed/arksteed_inline_frame_state.h"
#include "ecmascript/arksteed/arksteed_register_merge_state.h"
#include "ecmascript/arksteed/arksteed_safepoint_table.h"
#include "ecmascript/arksteed/arksteed_write_barrier.h"
#include "ecmascript/base/bit_helper.h"
#include "ecmascript/base/config.h"
#include "ecmascript/base/number_helper.h"
#include "ecmascript/builtin_entries.h"
#include "ecmascript/byte_array.h"
#include "ecmascript/compiler/common_stub_csigns.h"
#include "ecmascript/deoptimizer/deoptimizer.h"
#include "ecmascript/dfx/vm_thread_control.h"
#include "ecmascript/global_env.h"
#include "ecmascript/global_env_constants.h"
#include "ecmascript/ic/ic_handler.h"
#include "ecmascript/ic/property_box.h"
#include "ecmascript/ic/proto_change_details.h"
#include "ecmascript/js_array.h"
#include "ecmascript/js_arraybuffer.h"
#include "ecmascript/js_arguments.h"
#include "ecmascript/js_function.h"
#include "ecmascript/js_hclass.h"
#include "ecmascript/js_native_pointer.h"
#include "ecmascript/js_object.h"
#include "ecmascript/js_tagged_value.h"
#include "ecmascript/js_typed_array.h"
#include "ecmascript/layout_info.h"
#include "ecmascript/mem/machine_code.h"
#include "ecmascript/mem/mem.h"
#include "ecmascript/mem/tagged_object.h"
#include "ecmascript/message_string.h"
#include "ecmascript/string/base_string.h"
#include "ecmascript/tagged_array.h"
#include "thread/mutator_base.h"

namespace panda::ecmascript::arksteed {

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<IdentityVertex>(IdentityVertex *)
{
    UNREACHABLE();
}

#define __ assembler_->

namespace {

int32_t StoreTaggedToCallArgSlots(ArkSteedAssembler *assembler, int32_t slot, ArkSteedRegList registers)
{
    while (registers.Count() >= 2U) {  // 2 : Paired store
        ArkSteedRegister first = registers.PopFirst();
        ArkSteedRegister second = registers.PopFirst();
        assembler->StoreCallArgPair(first, second, slot);
        slot += 2;  // 2 : Paired store
    }
    if (!registers.IsEmpty()) {
        TemporaryRegisterScope scope(assembler);
        ArkSteedRegister scratch = scope.AcquireScratch();
        assembler->LoadTaggedValue(scratch, JSTaggedValue::VALUE_UNDEFINED);
        assembler->StoreCallArgPair(registers.PopFirst(), scratch, slot);
        slot += 2;  // 2 : Paired store
    }
    return slot;
}

int32_t StoreUntaggedToCallArgSlots(ArkSteedAssembler *assembler, int32_t slot, ArkSteedRegList registers)
{
    while (registers.Count() >= 2U) {  // 2 : Paired store
        ArkSteedRegister first = registers.PopFirst();
        ArkSteedRegister second = registers.PopFirst();
        assembler->StoreCallArgPair(first, second, slot);
        slot += 2;  // 2 : Paired store
    }
    if (!registers.IsEmpty()) {
        assembler->StoreCallArg(registers.PopFirst(), slot++);
    }
    return slot;
}

int32_t StoreUntaggedToCallArgSlots(ArkSteedAssembler *assembler, int32_t slot, ArkDoubleRegList registers)
{
    while (registers.Count() >= 2U) {  // 2 : Paired store
        ArkSteedDoubleRegister first = registers.PopFirst();
        ArkSteedDoubleRegister second = registers.PopFirst();
        assembler->StoreCallArgPair(first, second, slot);
        slot += 2;  // 2 : Paired store
    }
    if (!registers.IsEmpty()) {
        assembler->StoreFloat64(assembler->GetCallArgSlot(slot++), registers.PopFirst());
    }
    return slot;
}

int32_t LoadFromCallArgSlots(ArkSteedAssembler *assembler, int32_t slot, ArkSteedRegList registers)
{
    while (registers.Count() >= 2U) {  // 2 : Paired load
        ArkSteedRegister first = registers.PopFirst();
        ArkSteedRegister second = registers.PopFirst();
        assembler->LoadCallArgPair(first, second, slot);
        slot += 2;  // 2 : Paired load
    }
    if (!registers.IsEmpty()) {
        assembler->MoveRepr(MachineRepresentation::Word64, registers.PopFirst(),
                            assembler->GetCallArgSlot(slot++));
    }
    return slot;
}

int32_t LoadFromCallArgSlots(ArkSteedAssembler *assembler, int32_t slot, ArkDoubleRegList registers)
{
    while (registers.Count() >= 2U) {  // 2 : Paired load
        ArkSteedDoubleRegister first = registers.PopFirst();
        ArkSteedDoubleRegister second = registers.PopFirst();
        assembler->LoadCallArgPair(first, second, slot);
        slot += 2;  // 2 : Paired load
    }
    if (!registers.IsEmpty()) {
        assembler->LoadFloat64(registers.PopFirst(), assembler->GetCallArgSlot(slot++));
    }
    return slot;
}

class DeferredStackOverflow final : public ArkSteedDeferredCode {
public:
    void Generate(ArkSteedAssembler *assembler) override
    {
        constexpr RuntimeStubID STUB_ID = RTSTUB_ID(ThrowStackOverflowException);
        assembler->RecordComment("Stack overflow handler");

        constexpr int stackArgCount = 2;
        assembler->ReserveCallArgSlotsWithHeader(stackArgCount, static_cast<int32_t>(STUB_ID), 0);
        assembler->CallRuntime(STUB_ID);
        assembler->FreeCallArgSlots(stackArgCount);

        assembler->Move(kReturnRegister, static_cast<uint64_t>(JSTaggedValue::Exception().GetRawData()));
        assembler->RecordComment("Epilogue of exceptional return (stack overflow)");
        assembler->Epilogue();
        assembler->Return();
    }
};

// Full JS ToInt32 fallback. DoubleToInt is a non-GC C call: preserve only
// live caller-saved registers, and only on the overflowing conversion path.
class DeferredDoubleToInt32 final : public ArkSteedDeferredCode {
public:
    DeferredDoubleToInt32(ArkSteedDoubleRegister input, ArkSteedRegister result,
                          const DeferredRegisterSnapshot &snapshot)
        : input_(input), result_(result), snapshot_(snapshot)
    {}

    Label *GetReturnLabel()
    {
        return &returnLabel_;
    }

    void Generate(ArkSteedAssembler *assembler) override
    {
        auto general = snapshot_.liveRegisters & GetNGCRuntimeCallerSavedGeneralRegisters();
        auto doubles = snapshot_.liveDoubleRegisters & GetNGCRuntimeCallerSavedDoubleRegisters();
        general.Clear(result_);
        int32_t slots = (general.Count() + doubles.Count() + 1) & ~1;
        assembler->ReserveCallArgSlots(slots);
        int32_t slot = StoreUntaggedToCallArgSlots(assembler, 0, general);
        StoreUntaggedToCallArgSlots(assembler, slot, doubles);
        assembler->Move(ArkSteedDoubleRegister::FromCode(0), input_);
        assembler->Move(ArkSteedAssembler::GetParameterRegister(0), static_cast<int64_t>(base::INT32_BITS));
        assembler->CallNGCRuntime(RTSTUB_ID(DoubleToInt));
        assembler->Move(result_, kReturnRegister);
        slot = LoadFromCallArgSlots(assembler, 0, general);
        LoadFromCallArgSlots(assembler, slot, doubles);
        assembler->FreeCallArgSlots(slots);
        assembler->Jump(&returnLabel_);
    }

private:
    ArkSteedDoubleRegister input_;
    ArkSteedRegister result_;
    DeferredRegisterSnapshot snapshot_;
    Label returnLabel_;
};

class DeferredCopyCOWElements final : public ArkSteedDeferredCode {
public:
    DeferredCopyCOWElements(ArkSteedRegister object, ArkSteedRegister result,
                            const DeferredRegisterSnapshot &snapshot,
                            ArkSteedSafepointTableBuilder *safepointBuilder)
        : object_(object), result_(result), snapshot_(snapshot), safepointBuilder_(safepointBuilder)
    {}

    Label *GetReturnLabel()
    {
        return &returnLabel_;
    }

    void Generate(ArkSteedAssembler *assembler) override
    {
        // The result replaces the first input. RA preserves that input elsewhere if it is still live.
        snapshot_.liveRegisters.Clear(result_);
        snapshot_.liveTaggedRegisters.Clear(result_);
        ArkSteedRegList untagged = snapshot_.liveRegisters - snapshot_.liveTaggedRegisters;
        // Keep raw integers/doubles above the GC root range, with a padding slot at the frame boundary.
        // Each area has an even slot count so the call remains 16-byte aligned.
        // 2: padding slots at the tagged/untagged frame boundary
        int32_t untaggedSlots = (untagged.Count() + snapshot_.liveDoubleRegisters.Count() + 2) & ~1;
        int32_t taggedSlots = (snapshot_.liveTaggedRegisters.Count() + 1) & ~1;
        int32_t totalSlots = untaggedSlots + taggedSlots;
        assembler->ReserveCallArgSlots(totalSlots);

        int32_t slot = StoreUntaggedToCallArgSlots(assembler, taggedSlots, untagged);
        StoreUntaggedToCallArgSlots(assembler, slot, snapshot_.liveDoubleRegisters);
        slot = StoreTaggedToCallArgSlots(assembler, 0, snapshot_.liveTaggedRegisters);

        // Save all live registers before setting up the stub ABI; the input may overlap either argument.
        assembler->Move(ArkSteedAssembler::GetParameterRegister(1), object_);
        assembler->LoadGlue(ArkSteedAssembler::GetParameterRegister(0));
        assembler->RecordComment("CopyCOWElements deferred call");
        assembler->CallCommonStub(kungfu::CommonStubCSigns::CopyCOWElements);
        // Steed's range scanner ends one slot below the local frame before subtracting extra slots.
        // Subtract untaggedSlots - 1 to exclude raw saves and scan only tagged saves during GC.
        safepointBuilder_->DefineSafepoint(assembler->GetPcOffset()).SetNumExtraSpillSlots(untaggedSlots - 1);
        assembler->Move(result_, kReturnRegister);

        slot = LoadFromCallArgSlots(assembler, 0, snapshot_.liveTaggedRegisters);
        slot = LoadFromCallArgSlots(assembler, taggedSlots, untagged);
        LoadFromCallArgSlots(assembler, slot, snapshot_.liveDoubleRegisters);
        assembler->FreeCallArgSlots(totalSlots);
        assembler->Jump(&returnLabel_);
    }

private:
    ArkSteedRegister object_;
    ArkSteedRegister result_;
    DeferredRegisterSnapshot snapshot_;
    ArkSteedSafepointTableBuilder *safepointBuilder_;
    Label returnLabel_;
};

// The retiring arm of ObjSizeTrackingStep: the typed No-GC stub rewrites the
// hclass in place and cannot GC, throw, or deopt, so no safepoint or
// lazy-deopt state accompanies the call; only the caller-saved registers it
// clobbers need preserving.
class DeferredFinishObjSizeTracking final : public ArkSteedDeferredCode {
public:
    DeferredFinishObjSizeTracking(ArkSteedRegister glue, ArkSteedRegister hclass,
                                  const DeferredRegisterSnapshot &snapshot)
        : glue_(glue), hclass_(hclass), snapshot_(snapshot)
    {}

    Label *GetReturnLabel()
    {
        return &returnLabel_;
    }

    void Generate(ArkSteedAssembler *assembler) override
    {
        ArkSteedRegList liveRegisters =
            snapshot_.liveRegisters & GetNGCRuntimeCallerSavedGeneralRegisters();
        ArkDoubleRegList liveDoubleRegisters =
            snapshot_.liveDoubleRegisters & GetNGCRuntimeCallerSavedDoubleRegisters();
        assembler->PushAll(liveRegisters);
        assembler->PushAll(liveDoubleRegisters);

        // Route both arguments through call-arg slots so loading the C
        // parameter registers cannot clobber an input that shares one.
        constexpr int32_t GLUE_SLOT = 0;
        constexpr int32_t HCLASS_SLOT = 1;
        assembler->ReserveCallArgSlots(2);
        assembler->StoreCallArgPair(glue_, hclass_, GLUE_SLOT);
        assembler->LoadCallArgPair(ArkSteedAssembler::GetParameterRegister(0),
                                   ArkSteedAssembler::GetParameterRegister(1), GLUE_SLOT);
        assembler->CallNGCRuntime(RTSTUB_ID(FinishObjSizeTracking));
        assembler->FreeCallArgSlots(2);
        assembler->PopAll(liveDoubleRegisters);
        assembler->PopAll(liveRegisters);
        assembler->Jump(&returnLabel_);
    }

private:
    ArkSteedRegister glue_;
    ArkSteedRegister hclass_;
    DeferredRegisterSnapshot snapshot_;
    Label returnLabel_;
};

class DeferredSafepointPoll final : public ArkSteedDeferredCode {
    static constexpr int32_t RUNTIME_ID_SLOT = 0;
    static constexpr int32_t ARGC_SLOT = 1;
    static constexpr int32_t FIRST_SAVED_SLOT = 2;

public:
    DeferredSafepointPoll(const DeferredRegisterSnapshot &snapshot,
                          ArkSteedSafepointTableBuilder *safepointBuilder,
                          Label *pendingExceptionVeneer)
        : snapshot_(snapshot),
          safepointBuilder_(safepointBuilder),
          pendingExceptionVeneer_(pendingExceptionVeneer)
    {}

    Label *GetReturnLabel()
    {
        return &returnLabel_;
    }

    void Generate(ArkSteedAssembler *assembler) override
    {
        constexpr RuntimeStubID STUB_ID = RTSTUB_ID(CheckSafePoint);
        assembler->RecordComment("Safepoint poll");

        ArkSteedRegList untagged = snapshot_.liveRegisters - snapshot_.liveTaggedRegisters;
        // 1: an odd tagged save set needs one undefined slot so argv stays even.
        int32_t taggedSlots = (snapshot_.liveTaggedRegisters.Count() + 1) & ~1;
        int32_t untaggedSlots = (untagged.Count() + snapshot_.liveDoubleRegisters.Count() + 1) & ~1;
        int32_t totalSlots = FIRST_SAVED_SLOT + taggedSlots + untaggedSlots;
        assembler->ReserveCallArgSlotsWithHeader(totalSlots, static_cast<int32_t>(STUB_ID), taggedSlots);

        int32_t slot = StoreUntaggedToCallArgSlots(assembler, FIRST_SAVED_SLOT + taggedSlots, untagged);
        StoreUntaggedToCallArgSlots(assembler, slot, snapshot_.liveDoubleRegisters);
        slot = StoreTaggedToCallArgSlots(assembler, FIRST_SAVED_SLOT, snapshot_.liveTaggedRegisters);

        assembler->CallRuntime(STUB_ID);
        safepointBuilder_->DefineSafepoint(assembler->GetPcOffset());
        // Termination is reported as a pending exception. The shared veneer leaves the frame
        // with the current sp, so the saved slots do not need to be released here.
        assembler->BranchIfPendingException(pendingExceptionVeneer_);

        slot = LoadFromCallArgSlots(assembler, FIRST_SAVED_SLOT, snapshot_.liveTaggedRegisters);
        slot = LoadFromCallArgSlots(assembler, FIRST_SAVED_SLOT + taggedSlots, untagged);
        LoadFromCallArgSlots(assembler, slot, snapshot_.liveDoubleRegisters);
        assembler->FreeCallArgSlots(totalSlots);
        assembler->Jump(&returnLabel_);
    }

private:
    DeferredRegisterSnapshot snapshot_;
    ArkSteedSafepointTableBuilder *safepointBuilder_;
    Label *pendingExceptionVeneer_;
    Label returnLabel_;
};

}  // namespace

class GapMoveResolver {
public:
    using AssignmentPair = std::pair<AllocatedState, AllocatedState>;

    explicit GapMoveResolver(Chunk *chunk, ArkSteedRegister scratchGPR, ArkSteedDoubleRegister scratchFPR)
        : scratchGPR_(scratchGPR),
          scratchFPR_(scratchFPR),
          assignments_(chunk),
          sortedList_(chunk),
          sourceOperands_(chunk),
          hasSourceOperands_(chunk),
          edges_(chunk),
          adjLists_(chunk)
    {}

    void Add(AllocatedState dest, AllocatedState src)
    {
        if (SameStorage(dest, src)) {
            return;
        }
        assignments_.emplace_back(dest, src);
    }

    template <typename EmitMoveFn, typename SaveScratchFn, typename RestoreScratchFn>
    void Resolve(EmitMoveFn &&emitMove, SaveScratchFn &&saveScratch, RestoreScratchFn &&restoreScratch)
    {
        if (assignments_.empty()) {
            return;
        }
        BuildSortedOperandList();
        BuildAdjacencyLists();

        for (uint32_t i = 0; i < sortedList_.size(); i++) {
            if (!ValueInStorage(i).IsAnyRegister()) {
                continue;
            }
            StartEmitMoveChain(i, emitMove, saveScratch, restoreScratch);
        }

        while (auto stackSourceIndex = FirstPendingStackSource()) {
            StartEmitMoveChain(*stackSourceIndex, emitMove, saveScratch, restoreScratch);
        }
    }

private:
    struct AssignmentEdge {
        AllocatedState dest;
        AllocatedState src;
        uint32_t destIndex = 0;
        uint32_t srcIndex = 0;
    };

    static uint64_t StorageKey(AllocatedState operand)
    {
        ASSERT(operand.IsAllocated());
        constexpr uint64_t LOCATION_CLASS_SHIFT = 32;
        enum LocationClass : uint64_t {
            GP_REGISTER = 0,
            FP_REGISTER = 1,
            TAGGED_STACK_SLOT = 2,
            UNTAGGED_STACK_SLOT = 3,
        };

        uint64_t locationClass = UNTAGGED_STACK_SLOT;
        if (operand.IsRegister()) {
            locationClass = GP_REGISTER;
        } else if (operand.IsDoubleRegister()) {
            locationClass = FP_REGISTER;
        } else if (operand.GetRepresentation() == MachineRepresentation::Tagged) {
            ASSERT(operand.IsAnyStackSlot());
            locationClass = TAGGED_STACK_SLOT;
        } else {
            ASSERT(operand.IsAnyStackSlot());
        }
        return (locationClass << LOCATION_CLASS_SHIFT) | static_cast<uint32_t>(operand.GetIndex());
    }

    static bool SameStorage(AllocatedState lhs, AllocatedState rhs)
    {
        return StorageKey(lhs) == StorageKey(rhs);
    }

    static MachineRepresentation MergeStorageRepresentation(MachineRepresentation lhs, MachineRepresentation rhs)
    {
        if (lhs == rhs) {
            return lhs;
        }
        if (lhs == MachineRepresentation::Float64 || rhs == MachineRepresentation::Float64) {
            ASSERT(lhs == MachineRepresentation::Float64 && rhs == MachineRepresentation::Float64);
            return MachineRepresentation::Float64;
        }
        if (lhs == MachineRepresentation::Tagged || rhs == MachineRepresentation::Tagged) {
            return MachineRepresentation::Tagged;
        }
        if (lhs == MachineRepresentation::Word64 || rhs == MachineRepresentation::Word64) {
            return MachineRepresentation::Word64;
        }
        return MachineRepresentation::Word32;
    }

    static AllocatedState MergeSourceOperand(AllocatedState oldSource, AllocatedState newSource)
    {
        MachineRepresentation rep =
            MergeStorageRepresentation(oldSource.GetRepresentation(), newSource.GetRepresentation());
        return AllocatedState(oldSource.GetLocationKind(), rep, oldSource.GetIndex());
    }

    uint32_t SortedIndexOf(AllocatedState operand) const
    {
        uint64_t key = StorageKey(operand);
        auto compFn = [](AllocatedState x, uint64_t y) { return StorageKey(x) < y; };
        auto it = std::lower_bound(sortedList_.begin(), sortedList_.end(), key, compFn);
        ASSERT(it != sortedList_.end() && StorageKey(*it) == key);
        return static_cast<uint32_t>(it - sortedList_.begin());
    }

    void BuildSortedOperandList()
    {
        sortedList_.reserve(assignments_.size() * 2);  // 2: reserve space for both src and dest
        for (auto [dest, src] : assignments_) {
            sortedList_.push_back(dest);
            sortedList_.push_back(src);
        }
        std::sort(sortedList_.begin(), sortedList_.end(),
                  [](AllocatedState x, AllocatedState y) { return StorageKey(x) < StorageKey(y); });
        sortedList_.erase(std::unique(sortedList_.begin(), sortedList_.end(), SameStorage), sortedList_.end());
    }

    void BuildAdjacencyLists()
    {
        uint32_t n = static_cast<uint32_t>(sortedList_.size());
        sourceOperands_.resize(n);
        hasSourceOperands_.resize(n);
        edges_.reserve(assignments_.size());
        adjLists_.reserve(n);
        for (uint32_t i = 0; i < n; i++) {
            adjLists_.emplace_back(GetChunk());
        }
        for (auto [dest, src] : assignments_) {
            uint32_t destIndex = SortedIndexOf(dest);
            uint32_t srcIndex = SortedIndexOf(src);
            if (hasSourceOperands_[srcIndex] != 0) {
                sourceOperands_[srcIndex] = MergeSourceOperand(sourceOperands_[srcIndex], src);
            } else {
                sourceOperands_[srcIndex] = src;
                hasSourceOperands_[srcIndex] = 1;
            }
            edges_.push_back({dest, src, destIndex, srcIndex});
            adjLists_[srcIndex].push_back(static_cast<uint32_t>(edges_.size() - 1));
        }
    }

    AllocatedState ValueInStorage(uint32_t index) const
    {
        if (hasSourceOperands_[index] != 0) {
            return sourceOperands_[index];
        }
        return sortedList_[index];
    }

    ChunkVector<uint32_t> PopTargets(uint32_t sourceIndex)
    {
        ChunkVector<uint32_t> targets(GetChunk());
        targets.swap(adjLists_[sourceIndex]);
        return targets;
    }

    std::optional<uint32_t> FirstPendingStackSource() const
    {
        for (uint32_t i = 0; i < sortedList_.size(); i++) {
            if (!ValueInStorage(i).IsAnyStackSlot()) {
                continue;
            }
            if (!adjLists_[i].empty()) {
                return i;
            }
        }
        return std::nullopt;
    }

    template <typename EmitMoveFn, typename SaveScratchFn, typename RestoreScratchFn>
    void StartEmitMoveChain(uint32_t sourceIndex, EmitMoveFn &emitMove, SaveScratchFn &saveScratch,
                            RestoreScratchFn &restoreScratch)
    {
        ASSERT(!scratchHasCycleStart_);
        cycleScratch_.reset();

        ChunkVector<uint32_t> targets = PopTargets(sourceIndex);
        if (targets.empty()) {
            return;
        }

        bool hasCycle = RecursivelyEmitMoveChainTargets(sourceIndex, targets, emitMove, saveScratch, restoreScratch);
        if (hasCycle) {
            ASSERT(cycleScratch_.has_value());
            if (!scratchHasCycleStart_) {
                restoreScratch(*cycleScratch_);
                scratchHasCycleStart_ = true;
            }
            EmitMovesFromSource(*cycleScratch_, targets, emitMove, saveScratch);
            scratchHasCycleStart_ = false;
        } else {
            EmitMovesFromSource(ValueInStorage(sourceIndex), targets, emitMove, saveScratch);
        }
        cycleScratch_.reset();
    }

    template <typename EmitMoveFn, typename SaveScratchFn, typename RestoreScratchFn>
    bool ContinueEmitMoveChain(uint32_t chainStartIndex, uint32_t sourceIndex, EmitMoveFn &emitMove,
                               SaveScratchFn &saveScratch, RestoreScratchFn &restoreScratch)
    {
        if (chainStartIndex == sourceIndex) {
            ASSERT(!cycleScratch_.has_value());
            cycleScratch_ = ScratchOperandLike(ValueInStorage(chainStartIndex));
            emitMove(*cycleScratch_, ValueInStorage(chainStartIndex));
            scratchHasCycleStart_ = true;
            return true;
        }

        ChunkVector<uint32_t> targets = PopTargets(sourceIndex);
        if (targets.empty()) {
            return false;
        }

        bool hasCycle =
            RecursivelyEmitMoveChainTargets(chainStartIndex, targets, emitMove, saveScratch, restoreScratch);
        EmitMovesFromSource(ValueInStorage(sourceIndex), targets, emitMove, saveScratch);
        return hasCycle;
    }

    template <typename EmitMoveFn, typename SaveScratchFn, typename RestoreScratchFn>
    bool RecursivelyEmitMoveChainTargets(uint32_t chainStartIndex, ChunkVector<uint32_t> &targets, EmitMoveFn &emitMove,
                                         SaveScratchFn &saveScratch, RestoreScratchFn &restoreScratch)
    {
        bool hasCycle = false;
        for (uint32_t edgeIndex : targets) {
            hasCycle |= ContinueEmitMoveChain(chainStartIndex, edges_[edgeIndex].destIndex, emitMove, saveScratch,
                                              restoreScratch);
        }
        return hasCycle;
    }

    template <typename EmitMoveFn, typename SaveScratchFn>
    void EmitMovesFromSource(AllocatedState source, ChunkVector<uint32_t> &targets, EmitMoveFn &emitMove,
                             SaveScratchFn &saveScratch)
    {
        if (source.IsAnyRegister()) {
            for (uint32_t edgeIndex : targets) {
                emitMove(edges_[edgeIndex].dest, source);
            }
            return;
        }

        ASSERT(source.IsAnyStackSlot());

        std::optional<size_t> registerTargetIndex;
        for (size_t i = 0; i < targets.size(); i++) {
            if (edges_[targets[i]].dest.IsAnyRegister()) {
                registerTargetIndex = i;
                break;
            }
        }

        AllocatedState cachedSource;
        if (registerTargetIndex.has_value()) {
            cachedSource = edges_[targets[*registerTargetIndex]].dest;
            emitMove(cachedSource, source);
        } else {
            cachedSource = ScratchOperandLike(source);
            if (scratchHasCycleStart_ && cycleScratch_.has_value() && SameStorage(*cycleScratch_, cachedSource)) {
                saveScratch(cachedSource);
                scratchHasCycleStart_ = false;
            }
            emitMove(cachedSource, source);
        }

        for (size_t i = 0; i < targets.size(); i++) {
            if (registerTargetIndex.has_value() && i == *registerTargetIndex) {
                continue;
            }
            emitMove(edges_[targets[i]].dest, cachedSource);
        }
    }

    AllocatedState ScratchOperandLike(AllocatedState input)
    {
        MachineRepresentation repr = input.GetRepresentation();
        switch (repr) {
            case MachineRepresentation::Bit:
            case MachineRepresentation::Word8:
            case MachineRepresentation::Word16:
            case MachineRepresentation::Word32:
            case MachineRepresentation::Word64:
            case MachineRepresentation::Tagged:
                return AllocatedState(AllocatedState::REGISTER, repr, scratchGPR_.Code());
            case MachineRepresentation::Float64:
                return AllocatedState(AllocatedState::REGISTER, repr, scratchFPR_.Code());
            default:
                UNREACHABLE();
        }
    }

    Chunk *GetChunk() const
    {
        return assignments_.get_allocator().chunk();
    }

    ArkSteedRegister scratchGPR_;
    ArkSteedDoubleRegister scratchFPR_;
    ChunkVector<AssignmentPair> assignments_;
    ChunkVector<AllocatedState> sortedList_;
    ChunkVector<AllocatedState> sourceOperands_;
    ChunkVector<uint8_t> hasSourceOperands_;
    ChunkVector<AssignmentEdge> edges_;
    ChunkVector<ChunkVector<uint32_t>> adjLists_;
    std::optional<AllocatedState> cycleScratch_;
    bool scratchHasCycleStart_ = false;
};

namespace {

constexpr int CALL_ARG0 = 0;
constexpr int CALL_ARG1 = CALL_ARG0 + 1;
constexpr int CALL_ARG2 = CALL_ARG1 + 1;
constexpr int32_t STEED_CALL_FIXED_SLOTS = 1 + NUM_MANDATORY_JSFUNC_ARGS;  // argc, target, newTarget, this

constexpr int32_t INT32_SIGN_BIT_INDEX = 31;

// Shared slow path of every exception-check site: prepare the frame for a lazy deopt, leave the
// frame and return with the pending exception. It is emitted once per function in the deferred
// code area; entering it with a jump leaves fp, sp and the return address identical to the inline
// form, so the frame state matches every call site.
void EmitReturnWithPendingExceptionBody(ArkSteedAssembler *assembler,
                                        ArkSteedSafepointTableBuilder *safepointBuilder)
{
    constexpr RuntimeStubID stubID = kungfu::RuntimeStubCSigns::ID_UpFrame;
    constexpr int stackArgCount = 4;
    constexpr int argCount = 1;
    constexpr int prepareExceptionLazyDeopt = 1;

    assembler->ReserveCallArgSlotsWithHeader(stackArgCount, static_cast<int32_t>(stubID), argCount);
    {
        TemporaryRegisterScope scope(assembler);
        ArkSteedRegister scratch = scope.AcquireScratch();
        assembler->Move(scratch, JSTaggedValue(prepareExceptionLazyDeopt).GetRawData());
        assembler->StoreCallArg(scratch, CALL_ARG2);
    }
    assembler->CallRuntime(stubID);
    safepointBuilder->DefineSafepoint(assembler->GetPcOffset());
    assembler->FreeCallArgSlots(stackArgCount);
    assembler->ReturnWithPendingException();
}

class DeferredReturnWithPendingException final : public ArkSteedDeferredCode {
public:
    explicit DeferredReturnWithPendingException(ArkSteedSafepointTableBuilder *safepointBuilder)
        : safepointBuilder_(safepointBuilder) {}

    void Generate(ArkSteedAssembler *assembler) override
    {
        assembler->RecordComment("Return with pending exception");
        EmitReturnWithPendingExceptionBody(assembler, safepointBuilder_);
    }

private:
    ArkSteedSafepointTableBuilder *safepointBuilder_;
};

ArkSteedRegister GetInputRegister(const Vertex *vertex, int index)
{
    const InputLocation *loc = vertex->GetInputLocation(index);
    ASSERT(loc->IsRegister());
    return loc->GetAssignedGeneralRegister();
}

ArkSteedDoubleRegister GetInputDoubleRegister(const Vertex *vertex, int index)
{
    const InputLocation *loc = vertex->GetInputLocation(index);
    ASSERT(loc->IsDoubleRegister());
    return loc->GetAssignedDoubleRegister();
}

ArkSteedRegister GetResultRegister(const ValueVertex *vertex)
{
    const ValueLocation &loc = vertex->Result();
    ASSERT(loc.IsRegister());
    return loc.GetAssignedGeneralRegister();
}

ArkSteedDoubleRegister GetResultDoubleRegister(const ValueVertex *vertex)
{
    const ValueLocation &loc = vertex->Result();
    ASSERT(loc.IsDoubleRegister());
    return loc.GetAssignedDoubleRegister();
}

bool TryGetIntPtrConstant(const ValueVertex *vertex, intptr_t *value)
{
    if (vertex == nullptr || !vertex->Is<IntPtrConstantVertex>()) {
        return false;
    }
    *value = vertex->Cast<IntPtrConstantVertex>()->GetValue();
    return true;
}

void LoadHClassBitField(ArkSteedAssembler *assembler, ArkSteedRegister dst, ArkSteedRegister value)
{
    assembler->LoadHClassFromObject(dst, value);
    assembler->LoadField(dst, dst, static_cast<int32_t>(JSHClass::BIT_FIELD_OFFSET));
}

uint32_t TypedArrayElementShift(JSType type)
{
    switch (type) {
        case JSType::JS_INT8_ARRAY:
        case JSType::JS_UINT8_ARRAY:
        case JSType::JS_UINT8_CLAMPED_ARRAY:
            return 0;
        case JSType::JS_INT16_ARRAY:
        case JSType::JS_UINT16_ARRAY:
            return 1;
        case JSType::JS_INT32_ARRAY:
        case JSType::JS_UINT32_ARRAY:
        case JSType::JS_FLOAT32_ARRAY:
            return 2;
        case JSType::JS_FLOAT64_ARRAY:
            return 3;
        default:
            UNREACHABLE();
    }
}

void BuildTypedArrayDataPointer(ArkSteedAssembler *assembler, ArkSteedRegister receiver, OnHeapMode onHeapMode,
                                ArkSteedRegister base, ArkSteedRegister backingOffset)
{
    assembler->LoadField(base, receiver, static_cast<int32_t>(JSTypedArray::VIEWED_ARRAY_BUFFER_OFFSET));
    if (OnHeap::IsOnHeap(onHeapMode)) {
        assembler->Add(base, static_cast<int32_t>(ByteArray::DATA_OFFSET));
    } else if (OnHeap::IsNotOnHeap(onHeapMode)) {
        ASSERT(backingOffset != base);
        assembler->LoadField(base, base, static_cast<int32_t>(JSArrayBuffer::DATA_OFFSET));
        assembler->LoadField(base, base, static_cast<int32_t>(JSNativePointer::POINTER_OFFSET));
        assembler->LoadInt32Field(backingOffset, receiver, static_cast<int32_t>(JSTypedArray::BYTE_OFFSET_OFFSET));
        assembler->Add(base, backingOffset);
    } else {
        ASSERT(backingOffset != base);
        Label offHeap;
        Label addressDone;
        LoadHClassBitField(assembler, backingOffset, receiver);
        assembler->And(backingOffset, static_cast<int64_t>(1U << JSHClass::IsOnHeap::START_BIT));
        assembler->Compare(backingOffset, 0);
        assembler->JumpIf(Condition::EQUAL, &offHeap);
        assembler->Add(base, static_cast<int32_t>(ByteArray::DATA_OFFSET));
        assembler->Jump(&addressDone);

        assembler->Bind(&offHeap);
        assembler->LoadField(base, base, static_cast<int32_t>(JSArrayBuffer::DATA_OFFSET));
        assembler->LoadField(base, base, static_cast<int32_t>(JSNativePointer::POINTER_OFFSET));
        assembler->LoadInt32Field(backingOffset, receiver, static_cast<int32_t>(JSTypedArray::BYTE_OFFSET_OFFSET));
        assembler->Add(base, backingOffset);
        assembler->Bind(&addressDone);
    }
}

void BuildTypedArrayElementAddress(ArkSteedAssembler *assembler, ArkSteedRegister receiver, ArkSteedRegister index,
                                   JSType type, OnHeapMode onHeapMode, ArkSteedRegister base,
                                   ArkSteedRegister byteOffset, ArkSteedRegister backingOffset)
{
    ASSERT(base != byteOffset);
    assembler->Move(byteOffset, index);
    uint32_t shift = TypedArrayElementShift(type);
    if (shift != 0) {
        assembler->ShiftLeft(byteOffset, shift);
    }
    BuildTypedArrayDataPointer(assembler, receiver, onHeapMode, base, backingOffset);
    assembler->Add(base, byteOffset);
}

void CanonicalizeNaN(ArkSteedAssembler *assembler, ArkSteedDoubleRegister value, ArkSteedDoubleRegister normalized,
                     ArkSteedRegister scratch)
{
    assembler->Move(normalized, value);
    assembler->CompareFloat64(normalized, normalized);
    Label done;
    assembler->JumpIf(Condition::NOT_PARITY, &done);
    assembler->Move(normalized, base::NAN_VALUE, scratch);
    assembler->Bind(&done);
}

template <typename T>
struct GetRegister;
template <>
struct GetRegister<ArkSteedRegister> {
    static ArkSteedRegister Get(AllocatedState target)
    {
        return target.GetRegister();
    }
};
template <>
struct GetRegister<ArkSteedDoubleRegister> {
    static ArkSteedDoubleRegister Get(AllocatedState target)
    {
        return target.GetDoubleRegister();
    }
};
bool IsGapMoveVertex(Vertex *vertex)
{
    return vertex->Is<GapMoveVertex>() || vertex->Is<ConstantGapMoveVertex>();
}

#ifndef NDEBUG
bool EagerDeoptUsesRegister(const EagerDeoptimizableMixin *vertex, ArkSteedRegister reg)
{
    for (uint32_t index = 0; index < vertex->GetDeoptFrameValueCount(); ++index) {
        const InstructionOperand &operand = vertex->GetDeoptSourceLocation(index)->GetOperand();
        ASSERT(operand.IsConstant() || operand.IsAllocated());
        if (operand.IsRegister() && AllocatedState::Cast(operand).GetRegister() == reg) {
            return true;
        }
    }
    return false;
}
#endif

ArkSteedDeoptValue MakeConstantDeopt(int32_t id, int64_t value)
{
    return {
        static_cast<kungfu::LLVMStackMapType::VRegId>(id),
        ArkSteedDeoptValueKind::CONSTANT,
        value,
    };
}

int64_t GetConstantForDeopt(const ValueVertex *value, DeoptTranslationKind valueKind)
{
    switch (value->GetOpcode()) {
        case VertexOpcode::TaggedConstant:
            ASSERT(valueKind == DeoptTranslationKind::TAGGED);
            return static_cast<int64_t>(value->Cast<TaggedConstantVertex>()->GetValue());
        case VertexOpcode::Int32Constant: {
            if (valueKind == DeoptTranslationKind::RAW_INT32) {
                return value->Cast<Int32ConstantVertex>()->GetValue();
            }
            ASSERT(valueKind == DeoptTranslationKind::INT32_TO_TAGGED ||
                   valueKind == DeoptTranslationKind::TAGGED);
            return static_cast<int64_t>(JSTaggedValue(value->Cast<Int32ConstantVertex>()->GetValue()).GetRawData());
        }
        case VertexOpcode::Int64Constant: {
            if (valueKind == DeoptTranslationKind::RAW_INT32) {
                return static_cast<int64_t>(value->Cast<Int64ConstantVertex>()->GetValue());
            }
            ASSERT(valueKind == DeoptTranslationKind::INT32_TO_TAGGED ||
                   valueKind == DeoptTranslationKind::TAGGED);
            int64_t rawValue = value->Cast<Int64ConstantVertex>()->GetValue();
            return static_cast<int64_t>(JSTaggedValue(static_cast<int>(rawValue)).GetRawData());
        }
        case VertexOpcode::Float64Constant: {
            ASSERT(valueKind == DeoptTranslationKind::FLOAT64_TO_TAGGED_DOUBLE);
            uint64_t raw = static_cast<uint64_t>(
                GetFloat64RawBits(value->Cast<Float64ConstantVertex>()->GetValue()));
            if (raw >= static_cast<uint64_t>(JSTaggedValue::TAG_INT - JSTaggedValue::DOUBLE_ENCODE_OFFSET)) {
                return static_cast<int64_t>(JSTaggedValue(base::NAN_VALUE).GetRawData());
            }
            return static_cast<int64_t>(raw + JSTaggedValue::DOUBLE_ENCODE_OFFSET);
        }
        default:
            UNREACHABLE();
    }
}

void AppendDeoptSource(std::vector<ArkSteedDeoptValue> *deopts,
                       const LazyDeoptimizableMixin::LazyDeoptFrameValue &frameValue,
                       ArkSteedAssembler *assembler, DeoptLiteralTableBuilder *literalTableBuilder)
{
    const InstructionOperand &operand = frameValue.sourceLocation.GetOperand();
    if (operand.IsConstant()) {
        if (auto *heapConstant = frameValue.value->TryCast<HeapConstantVertex>()) {
            ASSERT(literalTableBuilder != nullptr);
            deopts->push_back({
                static_cast<kungfu::LLVMStackMapType::VRegId>(frameValue.vreg),
                ArkSteedDeoptValueKind::HEAP_LITERAL,
                literalTableBuilder->GetOrAdd(heapConstant->GetHandleIndex()),
            });
        } else {
            deopts->push_back(MakeConstantDeopt(
                frameValue.vreg, GetConstantForDeopt(frameValue.value, frameValue.valueKind)));
        }
        return;
    }

    ASSERT(operand.IsAnyStackSlot());
    auto stackSlot = AllocatedState::Cast(operand);
    int32_t offset = assembler->GetFramePointerOffsetForStackSlot(stackSlot.GetIndex(), stackSlot.GetRepresentation());
    deopts->push_back({
        static_cast<kungfu::LLVMStackMapType::VRegId>(frameValue.vreg),
        ArkSteedDeoptValueKind::STACK_SLOT,
        EncodeLazyDeoptOffset(offset, frameValue.valueKind),
        static_cast<kungfu::LLVMStackMapType::DwarfRegType>(GCStackMapRegisters::FP),
    });
}

void AppendDeoptSources(std::vector<ArkSteedDeoptValue> *deopts,
                        const LazyDeoptimizableMixin *lazy,
                        ArkSteedAssembler *assembler, DeoptLiteralTableBuilder *literalTableBuilder)
{
    if (lazy == nullptr || !lazy->HasLazyDeoptFrameState()) {
        return;
    }
    for (const auto &frameValue : lazy->GetLazyDeoptFrameState()) {
        AppendDeoptSource(deopts, frameValue, assembler, literalTableBuilder);
    }
}

// Works for CallBaseConstructorVertex and CallBaseConstructorSpreadVertex alike:
// the BASE_CTOR kind marker plus the bound-this spill slot is argument-delivery
// agnostic, and the only vertex-specific bit — the THIS input's index, which
// differs because the spread vertex carries a FUNC prefix — resolves through
// the template parameter.
template <typename VertexT>
void AppendBaseConstructorSources(std::vector<ArkSteedDeoptValue> *deopts,
                                  const VertexT *call, ArkSteedAssembler *assembler)
{
    deopts->push_back(MakeConstantDeopt(
        static_cast<int32_t>(SpecVregIndex::DEOPT_CONTINUATION_KIND_INDEX),
        static_cast<int64_t>(EncodeDeoptContinuationKind(DeoptContinuationKind::BASE_CTOR))));
    const InstructionOperand &thisOperand = call->GetInputLocation(VertexT::THIS_INDEX)->GetOperand();
    ASSERT(thisOperand.IsAnyStackSlot());
    auto thisSlot = AllocatedState::Cast(thisOperand);
    deopts->push_back({
        static_cast<kungfu::LLVMStackMapType::VRegId>(SpecVregIndex::BASE_CONSTRUCTOR_THIS_INDEX),
        ArkSteedDeoptValueKind::STACK_SLOT,
        EncodeLazyDeoptOffset(
            assembler->GetFramePointerOffsetForStackSlot(thisSlot.GetIndex(), thisSlot.GetRepresentation()),
            DeoptTranslationKind::TAGGED),
        static_cast<kungfu::LLVMStackMapType::DwarfRegType>(GCStackMapRegisters::FP),
    });
}

// Shared by the non-spread and spread derived variants: only the DERIVED_CTOR
// kind marker, no vertex state.
void AppendDerivedConstructorSources(std::vector<ArkSteedDeoptValue> *deopts, const Vertex *call)
{
    (void)call;
    deopts->push_back(MakeConstantDeopt(
        static_cast<int32_t>(SpecVregIndex::DEOPT_CONTINUATION_KIND_INDEX),
        static_cast<int64_t>(EncodeDeoptContinuationKind(DeoptContinuationKind::DERIVED_CTOR))));
}

template <class NodeT>
bool HasLazyDeoptSafepointFor(const NodeT *vertex)
{
    if constexpr (std::is_base_of_v<LazyDeoptimizableMixin, NodeT>) {
        return static_cast<const LazyDeoptimizableMixin *>(vertex)->HasLazyDeoptFrameState();
    }
    return false;
}

bool HasLazyDeoptSafepoint(const Vertex *vertex)
{
    switch (vertex->GetOpcode()) {
#define CHECK_LAZY_DEOPT_INPUTS(type)                   \
        case VertexOpcode::type:                        \
            return HasLazyDeoptSafepointFor(vertex->Cast<type##Vertex>());
        ALL_VERTEX_LIST(CHECK_LAZY_DEOPT_INPUTS)
#undef CHECK_LAZY_DEOPT_INPUTS
        default:
            UNREACHABLE();
    }
}

template <class NodeT>
void EmitLazyDeoptSafepoint(ArkSteedAssembler *assembler,
                            ArkSteedSafepointTableBuilder *safepointBuilder,
                            DeoptLiteralTableBuilder *literalTableBuilder, const NodeT *vertex)
{
    static_assert(std::is_base_of_v<LazyDeoptimizableMixin, NodeT>);
    ASSERT(safepointBuilder != nullptr);
    const auto *lazy = static_cast<const LazyDeoptimizableMixin *>(vertex);
    ASSERT(lazy->HasLazyDeoptFrameState());

    std::vector<ArkSteedDeoptValue> deopts;
    AppendDeoptSources(&deopts, lazy, assembler, literalTableBuilder);
    if constexpr (std::is_same_v<NodeT, CallBaseConstructorVertex> ||
                  std::is_same_v<NodeT, CallBaseConstructorSpreadVertex> ||
                  std::is_same_v<NodeT, CallBaseConstructorForwardAllArgsVertex>) {
        AppendBaseConstructorSources(&deopts, vertex, assembler);
    }
    if constexpr (std::is_same_v<NodeT, CallDerivedConstructorVertex> ||
                  std::is_same_v<NodeT, CallDerivedConstructorSpreadVertex> ||
                  std::is_same_v<NodeT, CallDerivedConstructorForwardAllArgsVertex>) {
        AppendDerivedConstructorSources(&deopts, vertex);
    }

    ExceptionHandlerKind exceptionHandlerKind = ExceptionHandlerKind::NONE;
    if constexpr (std::is_base_of_v<ThrowableMixin, NodeT>) {
        if (!vertex->HasCatchBlock() && vertex->HasExceptionLazyDeopt()) {
            exceptionHandlerKind = ExceptionHandlerKind::LAZY_DEOPT;
        }
    }
    safepointBuilder->DefineDeoptSafepoint(assembler->GetPcOffset(), std::move(deopts), exceptionHandlerKind);
}

void EmitTaggedBooleanFromCondition(ArkSteedAssembler *assembler_, ArkSteedRegister dst, Condition trueCondition)
{
#if defined(PANDA_TARGET_ARM64)
    __ SetTaggedBoolean(dst, trueCondition);
#else
    Label trueLabel;
    Label done;
    __ JumpIf(trueCondition, &trueLabel);
    __ LoadTaggedValue(dst, JSTaggedValue::False().GetRawData());
    __ Jump(&done);
    __ Bind(&trueLabel);
    __ LoadTaggedValue(dst, JSTaggedValue::True().GetRawData());
    __ Bind(&done);
#endif
}

void EmitTaggedBooleanFromDoubleBits(ArkSteedAssembler *assembler_, ArkSteedRegister dst, ArkSteedRegister bits,
                                     bool trueIfNonZero)
{
    // For magnitude m, ((2m - 2) >>> 52) + 2, shifted by 12, is 1 exactly for zero or NaN.
    // The initial shift discards the sign, so both signed zeros and both NaN signs are handled.
    __ ShiftLeft(bits, 1);
    __ Sub(bits, 2);  // 2: move zero below the smallest nonzero magnitude after the sign-discarding shift.
    __ ShiftRightLogical(bits, base::DOUBLE_SIGNIFICAND_SIZE);
    __ Add(bits, 2);                 // 2: move the zero and NaN ranges across the final result-bit boundary.
    __ ShiftRightLogical(bits, 12);  // 12: extract the zero-or-NaN indicator after the boundary adjustment.
    if (trueIfNonZero) {
        __ Move(dst, static_cast<int32_t>(JSTaggedValue::VALUE_TRUE));
        __ Sub(dst, bits);
    } else {
        __ Move(dst, static_cast<int32_t>(JSTaggedValue::VALUE_FALSE));
        __ Add(dst, bits);
    }
}

void EmitTaggedBooleanFromTaggedDouble(ArkSteedAssembler *assembler_, ArkSteedRegister dst, ArkSteedRegister input,
                                       ArkSteedRegister bits, ArkSteedRegister scratch, bool trueIfNonZero)
{
    __ Move(bits, input);
    __ Move(scratch, static_cast<uint64_t>(JSTaggedValue::DOUBLE_ENCODE_OFFSET));
    __ Sub(bits, scratch);
    EmitTaggedBooleanFromDoubleBits(assembler_, dst, bits, trueIfNonZero);
}

void EmitTaggedBooleanFromTaggedInt(ArkSteedAssembler *assembler_, ArkSteedRegister dst, ArkSteedRegister input,
                                    ArkSteedRegister bits, bool trueIfNonZero)
{
    // (v | -v) >>> 31 is 1 exactly when the low 32 bits are nonzero.
    __ Move(bits, input);
    __ Int32Neg(bits, bits);
    __ Int32Or(bits, input);
    __ ShiftRightLogical32(bits, INT32_SIGN_BIT_INDEX);
    if (trueIfNonZero) {
        __ Move(dst, static_cast<int32_t>(JSTaggedValue::VALUE_FALSE));
        __ Add(dst, bits);
    } else {
        __ Move(dst, static_cast<int32_t>(JSTaggedValue::VALUE_TRUE));
        __ Sub(dst, bits);
    }
}

Condition OrderedFloat64Condition(Condition condition)
{
    switch (condition) {
        case Condition::EQUAL:
            return Condition::EQUAL;
        case Condition::NOT_EQUAL:
            return Condition::NOT_EQUAL;
        case Condition::LESS_THAN:
            return Condition::BELOW;
        case Condition::LESS_THAN_OR_EQUAL:
            return Condition::BELOW_OR_EQUAL;
        case Condition::GREATER_THAN:
#if defined(PANDA_TARGET_ARM64)
            return Condition::GREATER_THAN;
#else
            return Condition::ABOVE;
#endif
        case Condition::GREATER_THAN_OR_EQUAL:
#if defined(PANDA_TARGET_ARM64)
            return Condition::GREATER_THAN_OR_EQUAL;
#else
            return Condition::ABOVE_OR_EQUAL;
#endif
        default:
            UNREACHABLE();
    }
}

void EmitTaggedBooleanFromFloat64Compare(ArkSteedAssembler *assembler_, ArkSteedRegister dst,
                                         Condition condition)
{
#if defined(PANDA_TARGET_ARM64)
    EmitTaggedBooleanFromCondition(assembler_, dst, OrderedFloat64Condition(condition));
#else
    Label trueLabel;
    Label falseLabel;
    Label done;
    if (condition == Condition::NOT_EQUAL) {
        __ JumpIf(Condition::PARITY, &trueLabel);
        __ JumpIf(OrderedFloat64Condition(condition), &trueLabel);
        __ Jump(&falseLabel);
    } else {
        __ JumpIf(Condition::PARITY, &falseLabel);
        __ JumpIf(OrderedFloat64Condition(condition), &trueLabel);
        __ Jump(&falseLabel);
    }
    __ Bind(&trueLabel);
    __ LoadTaggedValue(dst, JSTaggedValue::True().GetRawData());
    __ Jump(&done);
    __ Bind(&falseLabel);
    __ LoadTaggedValue(dst, JSTaggedValue::False().GetRawData());
    __ Bind(&done);
#endif
}

void BranchOnFloat64Compare(ArkSteedAssembler *assembler_, Condition condition, Label *ifTrue, Label *ifFalse,
                            bool trueIsFallthrough = false, bool falseIsFallthrough = false)
{
#if defined(PANDA_TARGET_ARM64)
    __ Branch(OrderedFloat64Condition(condition), ifTrue, trueIsFallthrough, ifFalse, falseIsFallthrough);
#else
    if (condition == Condition::NOT_EQUAL) {
        __ JumpIf(Condition::PARITY, ifTrue);
    } else {
        __ JumpIf(Condition::PARITY, ifFalse);
    }
    __ Branch(OrderedFloat64Condition(condition), ifTrue, trueIsFallthrough, ifFalse, falseIsFallthrough);
#endif
}
}  // namespace

namespace {
void StoreUndefinedCallArgSlot(ArkSteedAssembler *assembler, int32_t slot)
{
    TemporaryRegisterScope scope(assembler);
    ArkSteedRegister scratch = scope.AcquireScratch();
    assembler->Move(scratch, static_cast<uint64_t>(JSTaggedValue::VALUE_UNDEFINED));
    assembler->MoveRepr(MachineRepresentation::Tagged, assembler->GetCallArgSlot(slot), scratch);
}

void LoadBuiltinArgvAddress(ArkSteedAssembler *assembler, ArkSteedRegister dst, uint32_t baseSlot, uint32_t actualArgc)
{
    if (actualArgc == 0) {
        assembler->Move(dst, static_cast<int32_t>(0));
        return;
    }
    int32_t firstArgSlot = static_cast<int32_t>(baseSlot + actualArgc - 1U);
    int32_t argvOffset = assembler->GetFramePointerOffsetForStackSlot(firstArgSlot, MachineRepresentation::Tagged);
    assembler->Move(dst, kFramePointerRegister);
    assembler->Add(dst, argvOffset);
}

template <typename GetConstant>
bool TryEmitZeroCompareBranch(ArkSteedAssembler *assembler, const Vertex *vertex, Condition condition, Label *target,
                              GetConstant getConstant, bool isInt32)
{
    constexpr uint32_t leftIndex = 0;
    constexpr uint32_t rightIndex = 1;
    uint32_t constantIndex = rightIndex;
    auto constant = getConstant(vertex->GetInput(rightIndex));
    if (!constant || !ArkSteedAssembler::CanUseCompareImmediate(*constant)) {
        constant = getConstant(vertex->GetInput(leftIndex));
        auto swapped = SwapCompareCondition(condition);
        if (!constant || !ArkSteedAssembler::CanUseCompareImmediate(*constant) || !swapped) {
            return false;
        }
        constantIndex = leftIndex;
        condition = *swapped;
    }
    if (*constant != 0) {
        return false;
    }
    return assembler->TryJumpOnZeroCompare(GetInputRegister(vertex, 1U - constantIndex), condition, target, isInt32);
}
}  // namespace

void ArkSteedCodeGenerator::EmitInt32Arithmetic(const ValueVertex *vertex, bool isAdd, bool setFlags)
{
    constexpr uint32_t LEFT_INDEX = 0;
    constexpr uint32_t RIGHT_INDEX = 1;
    auto dst = GetResultRegister(vertex);
    auto right = TryGetInt32Constant(vertex->GetInput(RIGHT_INDEX));
    if (right && ArkSteedAssembler::CanUseAddSubImmediate(*right)) {
        auto src = GetInputRegister(vertex, LEFT_INDEX);
        if (isAdd) {
            __ Int32Add(dst, src, *right, setFlags);
        } else {
            __ Int32Sub(dst, src, *right, setFlags);
        }
        return;
    }
    auto left = TryGetInt32Constant(vertex->GetInput(LEFT_INDEX));
    if (left && isAdd && ArkSteedAssembler::CanUseAddSubImmediate(*left)) {
        __ Int32Add(dst, GetInputRegister(vertex, RIGHT_INDEX), *left, setFlags);
        return;
    }
    if (left && !isAdd && *left == 0) {
        auto src = GetInputRegister(vertex, RIGHT_INDEX);
#if defined(PANDA_TARGET_ARM64)
        if (setFlags) {
            __ Int32Sub(dst, aarch64::wzr, src);
        } else {
            __ Int32Neg(dst, src);
        }
#else
        if (dst != src) {
            __ Move(dst, src);
        }
        __ Int32Neg(dst, dst);
#endif
        return;
    }
    auto lhs = GetInputRegister(vertex, LEFT_INDEX);
    auto rhs = GetInputRegister(vertex, RIGHT_INDEX);
    if (isAdd) {
        __ Int32Add(dst, lhs, rhs);
    } else {
        __ Int32Sub(dst, lhs, rhs);
    }
}

void ArkSteedCodeGenerator::EmitInt32Branch(const Vertex *vertex, Condition condition, Label *target)
{
    if (TryEmitZeroCompareBranch(assembler_, vertex, condition, target, TryGetInt32Constant, true)) {
        return;
    }
    __ JumpIf(EmitInt32Compare(vertex, condition), target);
}

void ArkSteedCodeGenerator::EmitInt64Branch(const Vertex *vertex, Condition condition, Label *target)
{
    if (TryEmitZeroCompareBranch(assembler_, vertex, condition, target, TryGetInt64Constant, false)) {
        return;
    }
    __ JumpIf(EmitInt64Compare(vertex, condition), target);
}

Condition ArkSteedCodeGenerator::EmitInt32Compare(const Vertex *vertex, Condition condition)
{
    constexpr uint32_t LEFT_INDEX = 0;
    constexpr uint32_t RIGHT_INDEX = 1;
    auto right = TryGetInt32Constant(vertex->GetInput(RIGHT_INDEX));
    if (right && ArkSteedAssembler::CanUseCompareImmediate(*right)) {
        __ CompareInt32(GetInputRegister(vertex, LEFT_INDEX), *right);
        return condition;
    }
    auto left = TryGetInt32Constant(vertex->GetInput(LEFT_INDEX));
    auto swapped = SwapCompareCondition(condition);
    if (left && ArkSteedAssembler::CanUseCompareImmediate(*left) && swapped) {
        __ CompareInt32(GetInputRegister(vertex, RIGHT_INDEX), *left);
        return *swapped;
    }
    __ CompareInt32(GetInputRegister(vertex, LEFT_INDEX), GetInputRegister(vertex, RIGHT_INDEX));
    return condition;
}

Condition ArkSteedCodeGenerator::EmitInt64Compare(const Vertex *vertex, Condition condition)
{
    constexpr uint32_t LEFT_INDEX = 0;
    constexpr uint32_t RIGHT_INDEX = 1;
    auto right = TryGetInt64Constant(vertex->GetInput(RIGHT_INDEX));
    if (right && ArkSteedAssembler::CanUseCompareImmediate(*right)) {
        __ Compare(GetInputRegister(vertex, LEFT_INDEX), *right);
        return condition;
    }
    auto left = TryGetInt64Constant(vertex->GetInput(LEFT_INDEX));
    auto swapped = SwapCompareCondition(condition);
    if (left && ArkSteedAssembler::CanUseCompareImmediate(*left) && swapped) {
        __ Compare(GetInputRegister(vertex, RIGHT_INDEX), *left);
        return *swapped;
    }
    __ Compare(GetInputRegister(vertex, LEFT_INDEX), GetInputRegister(vertex, RIGHT_INDEX));
    return condition;
}

Condition ArkSteedCodeGenerator::EmitTaggedCompare(const Vertex *vertex, Condition condition)
{
    constexpr uint32_t LEFT_INDEX = 0;
    constexpr uint32_t RIGHT_INDEX = 1;
    auto right = TryGetTaggedConstant(vertex->GetInput(RIGHT_INDEX));
    if (right && ArkSteedAssembler::CanUseCompareImmediate(*right)) {
        __ Compare(GetInputRegister(vertex, LEFT_INDEX), base::bit_cast<int64_t>(*right));
        return condition;
    }
    auto left = TryGetTaggedConstant(vertex->GetInput(LEFT_INDEX));
    auto swapped = SwapCompareCondition(condition);
    if (left && ArkSteedAssembler::CanUseCompareImmediate(*left) && swapped) {
        __ Compare(GetInputRegister(vertex, RIGHT_INDEX), base::bit_cast<int64_t>(*left));
        return *swapped;
    }
    __ Compare(GetInputRegister(vertex, LEFT_INDEX), GetInputRegister(vertex, RIGHT_INDEX));
    return condition;
}

Label *ArkSteedCodeGenerator::RecordEagerDeoptTarget(
    const EagerDeoptimizableMixin *vertex, kungfu::DeoptType type)
{
    ASSERT(safepointBuilder_ != nullptr);
    ASSERT(translationBuilder_ != nullptr);

    auto [body, inserted] = eagerDeoptBodies_.try_emplace(vertex, 0U);
    if (inserted) {
        auto inputs = BuildDeoptTranslationInputs(assembler_, vertex, deoptLiteralTableBuilder_);
        body->second = translationBuilder_->GetOrAddBody(vertex->GetBytecodeOffset(), std::move(inputs));
    }
    DeoptId deoptId = translationBuilder_->AddTranslationForBody(body->second, type);

    if (deoptId.value >= eagerDeoptTargetsById_.size()) {
        eagerDeoptTargetsById_.resize(static_cast<size_t>(deoptId.value) + 1U, nullptr);
    }
    EagerDeoptTarget *target = eagerDeoptTargetsById_[deoptId.value];
    if (target == nullptr) {
        target = graph_->GetChunk()->New<EagerDeoptTarget>(deoptId);
        eagerDeoptTargetsById_[deoptId.value] = target;
    } else {
        ASSERT(target->deoptId == deoptId);
    }
    return &target->label;
}

void ArkSteedCodeGenerator::BranchToEagerDeoptTarget(
    Condition condition, const EagerDeoptimizableMixin *vertex, kungfu::DeoptType type)
{
    __ JumpIf(condition, RecordEagerDeoptTarget(vertex, type));
}

void ArkSteedCodeGenerator::EmitEagerDeoptExit(
    const EagerDeoptimizableMixin *vertex, kungfu::DeoptType type)
{
    __ Jump(RecordEagerDeoptTarget(vertex, type));
}

void ArkSteedCodeGenerator::EmitEagerDeoptStackOverflow()
{
    constexpr auto stubId = kungfu::RuntimeStubCSigns::ID_ThrowStackOverflowException;
    constexpr int stackArgCount = CALL_ARG2;
    __ ReserveCallArgSlotsWithHeader(stackArgCount, static_cast<int32_t>(stubId), 0);
    __ CallRuntime(stubId);
    safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    __ FreeCallArgSlots(stackArgCount);
    EmitReturnWithPendingException();
}

void ArkSteedCodeGenerator::EmitQueuedEagerDeoptExits()
{
    if (eagerDeoptTargetsById_.empty()) {
        return;
    }

    Label deoptVeneer;

    // Every fixed exit calls this one function-local veneer. Until the global
    // entry owns the snapshot, the veneer may touch only the two
    // architecture-reserved eager-deopt registers.
    __ Bind(&deoptVeneer);
    __ CallArkSteedDeoptimizationEntry();
    __ NormalizeEagerDeoptOverflowLink();
    EmitEagerDeoptStackOverflow();

    constexpr uint32_t exitSize = ARKSTEED_EAGER_DEOPT_EXIT_SIZE;
    CHECK(eagerDeoptTargetsById_.size() <=
          static_cast<size_t>(std::numeric_limits<uint32_t>::max() / exitSize));
    uint32_t exitClusterSize =
        static_cast<uint32_t>(eagerDeoptTargetsById_.size() * exitSize);
#if defined(PANDA_TARGET_ARM64)
    // No pool may be emitted inside the fixed-size exit cluster.
    __ CheckCodePools(false, exitClusterSize);
#endif

    uint32_t exitStartOffset = __ GetPcOffset();
    for (size_t index = 0; index < eagerDeoptTargetsById_.size(); ++index) {
        EagerDeoptTarget *target = eagerDeoptTargetsById_[index];
        ASSERT(target->deoptId.value == static_cast<uint32_t>(index));
        __ Bind(&target->label);
        CHECK(target->label.GetPos() ==
              exitStartOffset + static_cast<uint32_t>(index) * exitSize);
        uint32_t before = __ GetPcOffset();
        __ Call(&deoptVeneer);
        CHECK(__ GetPcOffset() - before == exitSize);
    }
    CHECK(__ GetPcOffset() - exitStartOffset == exitClusterSize);
}

template <class VertexT>
void ArkSteedCodeGenerator::VisitNonControlVertex(VertexT *vertex)
{
    std::ostringstream out;
    vertex->Dump(out);
    LOG_COMPILER(FATAL) << "Unimplemented assembly generation for vertex: " << out.str();
    UNREACHABLE();
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<PhiVertex>(PhiVertex *vertex)
{
}

// ========================================= Common Value Opcode =========================================

void ArkSteedCodeGenerator::LoadConstantToRegister(const ValueVertex *constVertex, ArkSteedRegister reg)
{
    ASSERT(constVertex != nullptr);
    switch (constVertex->GetOpcode()) {
        case VertexOpcode::Int32Constant:
            constVertex->Cast<Int32ConstantVertex>()->DoLoadToRegister(assembler_, reg);
            break;
        case VertexOpcode::Int64Constant:
            constVertex->Cast<Int64ConstantVertex>()->DoLoadToRegister(assembler_, reg);
            break;
        case VertexOpcode::TaggedConstant:
            constVertex->Cast<TaggedConstantVertex>()->DoLoadToRegister(assembler_, reg);
            break;
        case VertexOpcode::HeapConstant:
            constVertex->Cast<HeapConstantVertex>()->DoLoadToRegister(assembler_, reg);
            break;
        default:
            UNREACHABLE();
    }
}

void ArkSteedCodeGenerator::StoreStubStackArgument(const Vertex *callVertex, int paramIdx,
                                                   ArkSteedAssembler::MemoryOperand destMem)
{
    const InputLocation *loc = callVertex->GetInputLocation(paramIdx);
    const InstructionOperand &operand = loc->GetOperand();
    if (operand.IsAnyRegister()) {
        ArkSteedRegister src = AllocatedState::Cast(operand).GetRegister();
        __ MoveRepr(MachineRepresentation::Tagged, destMem, src);
    } else if (operand.IsAnyStackSlot()) {
        ArkSteedAssembler::MemoryOperand srcMem = __ ToMemOperand(operand);
        __ MoveRepr(MachineRepresentation::Tagged, destMem, srcMem);
    } else if (operand.IsConstant()) {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister scratch = scope.AcquireScratch();
        LoadConstantToRegister(callVertex->Arg(paramIdx).vertex(), scratch);
        __ MoveRepr(MachineRepresentation::Tagged, destMem, scratch);
    } else {
        UNREACHABLE();
    }
}

// Marshals stack arguments for a stub call whose inputs are pinned by constraints.
// The caller's vertices never carry glue as an IR input: input i is expected to
// land in stub parameter i+1, while parameter 0 (glue) is installed by
// ArkSteedAssembler::CallCommonStub from the glue root register. This holds
// for every CallCommonStubVertex and for the dedicated-stub vertices
// (StringEqualVertex, EnsurePropertiesCapacityVertex) sharing this marshalling.
int ArkSteedCodeGenerator::PrepareCommonStubStackArguments(const Vertex *callVertex)
{
    // +1: stub parameter 0 is the codegen-installed glue.
    const int stubParamCount = static_cast<int>(callVertex->GetInputCount()) + 1;
    const int stackArgCount = std::max(0, stubParamCount - ArkSteedAssembler::NUM_ARG_REGISTERS);
    // Keep the stack 16-byte aligned at each call site by reserving an even number of slots.
    const int reservedSlotCount = (stackArgCount + 1) & ~1;  // ~1: round down to even number (2-slot alignment)
    __ ReserveCallArgSlots(reservedSlotCount);
    // Input i lands in stub parameter i + 1, so the stack arguments are the
    // contiguous input range [NUM_ARG_REGISTERS - 1, stubParamCount - 1).
    if (stackArgCount > 0) {
        StoreKnownCallArgs(callVertex, static_cast<uint32_t>(ArkSteedAssembler::NUM_ARG_REGISTERS - 1), 0,
                           static_cast<uint32_t>(stackArgCount));
    }
    if (reservedSlotCount > stackArgCount) {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister scratch = scope.AcquireScratch();
        __ Move(scratch, static_cast<int64_t>(JSTaggedValue::VALUE_UNDEFINED));
        __ MoveRepr(MachineRepresentation::Tagged, __ GetCallArgSlot(stackArgCount), scratch);
    }
    return reservedSlotCount;
}

int ArkSteedCodeGenerator::PrepareRuntimeStubStackArguments(const Vertex *callVertex, int argCount, int runtimeId)
{
    const int stackArgCount = argCount + CALL_ARG2;
    const int reservedSlotCount = (stackArgCount + 1) & ~1;  // ~1: round down to even number (2-slot alignment)
    __ ReserveCallArgSlotsWithHeader(reservedSlotCount, runtimeId, argCount);

    for (int paramIdx = 0; paramIdx < argCount; paramIdx++) {
        ArkSteedAssembler::MemoryOperand destMem =
            __ GetCallArgSlot(paramIdx + CALL_ARG2);
        StoreStubStackArgument(callVertex, paramIdx, destMem);
    }
    return reservedSlotCount;
}

void ArkSteedCodeGenerator::LoadSteedExpectedArgc(ArkSteedRegister target, ArkSteedRegister expectedArgc)
{
    __ LoadField(expectedArgc, target, JSFunction::METHOD_OFFSET);
    __ LoadField(expectedArgc, expectedArgc, Method::CALL_FIELD_OFFSET);
    __ ExtractBitField(expectedArgc, Method::NumArgsBits::START_BIT, Method::NumArgsBits::SIZE);
}

template <typename CallVertexT>
void ArkSteedCodeGenerator::ComputeSteedCallSlotCount(CallVertexT *call, ArkSteedRegister slotCount)
{
    uint32_t userArgc = call->GetActualArgc();

    Label countDone;
    __ Compare(slotCount, static_cast<int32_t>(userArgc));
    __ JumpIf(Condition::GREATER_THAN, &countDone);
    __ Move(slotCount, static_cast<int32_t>(userArgc));

    __ Bind(&countDone);
    // 2: argc slot plus even-alignment rounding
    __ Add(slotCount, static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS + 2));
    __ And(slotCount, static_cast<int32_t>(~1));
}

template <typename CallVertexT>
void ArkSteedCodeGenerator::PrepareArkSteedCall(CallVertexT *call, ArkSteedRegister target, ArkSteedRegister scratch)
{
    ASSERT(target != scratch);
    const uint32_t userArgc = call->GetActualArgc();
    const uint32_t totalArgc = userArgc + NUM_MANDATORY_JSFUNC_ARGS;

    LoadSteedExpectedArgc(target, scratch);
    ComputeSteedCallSlotCount(call, scratch);
    __ ReserveCallArgSlots(scratch);
    __ Sub(scratch, static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS + 1 + userArgc));

    if constexpr (CallVertexT::NEW_TARGET_INDEX == CallVertexT::TARGET_INDEX + 1U &&
                  CallVertexT::THIS_INDEX == CallVertexT::TARGET_INDEX + 2U &&
                  CallVertexT::FIRST_ARG_INDEX == CallVertexT::TARGET_INDEX + 3U) {
        StoreKnownCallArgs(call, CallVertexT::TARGET_INDEX, CallVertexT::TARGET_INDEX + CALL_ARG1, totalArgc);
    } else {
        StoreStubStackArgument(call, CallVertexT::TARGET_INDEX,
                               __ GetCallArgSlot(CallVertexT::TARGET_INDEX + CALL_ARG1));
        StoreStubStackArgument(call, CallVertexT::NEW_TARGET_INDEX,
                               __ GetCallArgSlot(CallVertexT::NEW_TARGET_INDEX + CALL_ARG1));
        StoreStubStackArgument(call, CallVertexT::THIS_INDEX,
                               __ GetCallArgSlot(CallVertexT::THIS_INDEX + CALL_ARG1));
        for (uint32_t i = 0; i < userArgc; i++) {
            StoreStubStackArgument(call, CallVertexT::FIRST_ARG_INDEX + i,
                                   __ GetCallArgSlot(CallVertexT::FIRST_ARG_INDEX + CALL_ARG1 + i));
        }
    }

    __ PushUndefinedForSteedCall(scratch, userArgc);
    __ Move(scratch, static_cast<uint64_t>(totalArgc));
    __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(CALL_ARG0), scratch);
}

void ArkSteedCodeGenerator::PrepareKnownCallArguments(const Vertex *call, uint32_t actualArgc, uint32_t expectedArgc,
                                                      uint32_t firstArgIndex)
{
    // 5U: argc slot plus target/newTarget/this slots, rounded up to even
    const uint32_t reservedSlots = (std::max(actualArgc, expectedArgc) + 5U) & ~1U;
    __ ReserveCallArgSlots(static_cast<int32_t>(reservedSlots));
    {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister scratch = scope.AcquireScratch();
        __ Move(scratch, static_cast<uint64_t>(actualArgc + NUM_MANDATORY_JSFUNC_ARGS));
        __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(0), scratch);
    }
    // All three known-call forms have target, newTarget and this in inputs 0..2.
    if (firstArgIndex == NUM_MANDATORY_JSFUNC_ARGS) {
        // Input i lands in slot i + 1, so mandatory inputs and user args form one
        // contiguous range.
        StoreKnownCallArgs(call, 0, 1, static_cast<uint32_t>(NUM_MANDATORY_JSFUNC_ARGS + actualArgc));
    } else {
        // CallSelfVertex keeps its context input (index 3) out of argv, so the
        // mandatory prefix and the user args are marshalled as two ranges.
        StoreKnownCallArgs(call, 0, 1, NUM_MANDATORY_JSFUNC_ARGS);
        StoreKnownCallArgs(call, static_cast<uint32_t>(firstArgIndex), 4, actualArgc);  // 4 : First index of user args
    }
    if (actualArgc + 4U < reservedSlots) {  // 4U: argc + target/newTarget/this slots
        int32_t fillStart = static_cast<int32_t>(actualArgc + 4U);
        int32_t fillCount = static_cast<int32_t>(reservedSlots - (actualArgc + 4U));
        int32_t fillSlot = fillStart;
        for (; fillSlot + 1 < fillStart + fillCount; fillSlot += 2) {  // 2 : Fills by pair
            __ FillCallArgPairWithUndefined(fillSlot);
        }
        if (fillSlot < fillStart + fillCount) {
            TemporaryRegisterScope scope(assembler_);
            ArkSteedRegister scratch = scope.AcquireScratch();
            __ LoadTaggedValue(scratch, JSTaggedValue::VALUE_UNDEFINED);
            __ StoreCallArg(scratch, fillSlot);
        }
    }
}

void ArkSteedCodeGenerator::PrepareArkSteedSelfCall(CallSelfVertex *call)
{
    PrepareKnownCallArguments(call, call->GetActualArgc(), call->GetExpectedParameterCount(),
                              CallSelfVertex::FIRST_ARG_INDEX);
}

template <typename CallVertexT>
void ArkSteedCodeGenerator::PrepareArkSteedSpreadCall(CallVertexT *call, ArkSteedRegister target,
                                                      ArkSteedRegister scratch, ArkSteedRegister elements,
                                                      ArkSteedRegister elementsLength)
{
    // Slot layout mirrors PrepareArkSteedCall: [argc][target][newTarget][this][args...].
    // The mandatory prefix comes from the vertex's input locations (the spread
    // vertex's TARGET/NEW_TARGET/THIS indices — FUNC sits at index 0), the user
    // args from the admitted array by a pure slot copy (holes mapped to undefined
    // inside the helper), and the argc from the JSArray length field (reloaded
    // at the argc-slot write — the x64 RA pool left for this visitor fits only
    // three GPR temporaries). The copy, the
    // reservation and the optional-arg fill run by the elements backing's own
    // length — the interpreter's argv-buffer sizing (CopyJSArrayToTaggedArrayArgs
    // loops by GetLengthOfTaggedArray); slots beyond the length field are
    // holes, so the fill covers [mandatory+1+elementsLength, reserved) and the
    // hole-mapped undefineds between the argc and the fill keep a callee
    // expecting more arguments reading undefined.
    LoadSteedExpectedArgc(target, scratch);
    // Reserve the fixed slots and max(expectedArgc, elementsLength), rounded up to an even slot count.
    Label countDone;
    __ Compare(scratch, elementsLength);
    __ JumpIf(Condition::GREATER_THAN, &countDone);
    __ Move(scratch, elementsLength);
    __ Bind(&countDone);
    __ Add(scratch, STEED_CALL_FIXED_SLOTS + 1);
    __ And(scratch, static_cast<int32_t>(~1));

    __ ReserveCallArgSlots(scratch);

    // Steed-layout mandatory slots: target at CallVertex::TARGET_INDEX(0)+CALL_ARG1,
    // newTarget at 1+CALL_ARG1, this at 2+CALL_ARG1; the input indices come from
    // CallVertexT (whose FUNC occupies index 0, shifting TARGET to 1).
    static_assert(CallVertexT::TARGET_INDEX + 1 == CallVertexT::NEW_TARGET_INDEX &&
                  CallVertexT::NEW_TARGET_INDEX + 1 == CallVertexT::THIS_INDEX);
    StoreKnownCallArgs(call, static_cast<uint32_t>(CallVertexT::TARGET_INDEX),
                       static_cast<uint32_t>(CallVertex::TARGET_INDEX + CALL_ARG1), NUM_MANDATORY_JSFUNC_ARGS);

    // fillCount = reserved - (mandatory + 1 + elementsLength); the argc slot carries it
    // temporarily (the same dance as the non-spread variant: the fill helper wants a
    // counter register and the real argc overwrites the slot afterwards).
    __ Sub(scratch, static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS + 1));
    __ Sub(scratch, elementsLength);
    __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(CALL_ARG0), scratch);

    // The copy clobbers `elements` (advanced past the TaggedArray header on arm64).
    // First user-arg slot in the steed layout: argc + NUM_MANDATORY_JSFUNC_ARGS.
    __ CopySpreadElementsToCallArgSlots(elements, elementsLength, NUM_MANDATORY_JSFUNC_ARGS + 1);

    // Optional-arg fill: lastIndex = elementsLength + mandatory + fillCount (the
    // pre-summed slot index the fill helper counts down from).
    __ Move(elements, elementsLength);
    __ Add(elements, static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS));
    __ Add(elements, scratch);
    __ PushUndefinedForSteedSpreadCall(scratch, elements);

    // The real argc: JSArray length field + mandatory, reloaded from the array
    // input register (still live and untouched — the copy and the fill above
    // run no code that can run JS or move the array).
    ArkSteedRegister array = GetInputRegister(call, CallVertexT::ARRAY_INDEX);
    __ LoadInt32Field(scratch, array, static_cast<int32_t>(JSArray::LENGTH_OFFSET));
    __ Add(scratch, static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS));
    __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(CALL_ARG0), scratch);
}

void ArkSteedCodeGenerator::StoreKnownCallArgs(
    const Vertex *call, uint32_t firstInput, uint32_t firstSlot, uint32_t count)
{
    for (uint32_t i = 0; i < count;) {
        const uint32_t input = firstInput + i;
        const int32_t slot = static_cast<int32_t>(firstSlot + i);
        if (i + 1U < count) {
            const auto &first = call->GetInputLocation(input)->GetOperand();
            const auto &second = call->GetInputLocation(input + 1U)->GetOperand();
            if (first.IsConstant() && second.IsConstant() && call->GetInput(input) == call->GetInput(input + 1U)) {
                TemporaryRegisterScope scope(assembler_);
                auto scratch = scope.AcquireScratch();
                LoadConstantToRegister(call->GetInput(input), scratch);
                __ StoreCallArgPair(scratch, scratch, slot);
                i += 2U;
                continue;
            }
            if (__ TryCopyCallArgPair(first, second, slot)) {
                i += 2U;
                continue;
            }
            if (first.IsRegister() && second.IsRegister()) {
                __ StoreCallArgPair(AllocatedState::Cast(first).GetRegister(),
                                    AllocatedState::Cast(second).GetRegister(), slot);
                i += 2U;
                continue;
            }
        }
        StoreStubStackArgument(call, input, __ GetCallArgSlot(slot));
        ++i;
    }
}

void ArkSteedCodeGenerator::PrepareKnownArkSteedCall(CallKnownJSFunctionVertex *call, ArkSteedRegister target)
{
    const uint32_t userArgc = call->GetActualArgc();
    const uint32_t expectedArgc = call->GetExpectedArgc();
    const uint32_t frameArgc = std::max(userArgc, expectedArgc);
    const uint32_t totalArgc = userArgc + NUM_MANDATORY_JSFUNC_ARGS;
    // 2U: argc slot and even-alignment padding
    const uint32_t slotCount = (frameArgc + NUM_MANDATORY_JSFUNC_ARGS + 2U) & ~1U;
    const uint32_t fillSlotCount = slotCount - (userArgc + NUM_MANDATORY_JSFUNC_ARGS + 1U);
    constexpr uint32_t MAX_UNROLLED_FILL_SLOTS = 4U;

    __ ReserveCallArgSlots(static_cast<int32_t>(slotCount));
    static_assert(CallKnownJSFunctionVertex::FIRST_ARG_INDEX ==
                  CallKnownJSFunctionVertex::TARGET_INDEX + NUM_MANDATORY_JSFUNC_ARGS);
    StoreKnownCallArgs(call, CallKnownJSFunctionVertex::TARGET_INDEX,
                       CallKnownJSFunctionVertex::TARGET_INDEX + CALL_ARG1, totalArgc);
    bool targetClobbered = false;
    if (fillSlotCount > 0U && fillSlotCount <= MAX_UNROLLED_FILL_SLOTS) {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister scratch = scope.AcquireScratch();
        __ Move(scratch, static_cast<int64_t>(JSTaggedValue::VALUE_UNDEFINED));
        int32_t slot = static_cast<int32_t>(totalArgc + CALL_ARG1);
        uint32_t remaining = fillSlotCount;
        constexpr int32_t PAIR_SLOT_COUNT = 2;
        while (remaining >= PAIR_SLOT_COUNT) {
            // StoreCallArgPair falls back to two single stores out of STP range,
            // so every pair can use it.
            __ StoreCallArgPair(scratch, scratch, slot);
            slot += PAIR_SLOT_COUNT;
            remaining -= PAIR_SLOT_COUNT;
        }
        for (uint32_t i = 0; i < remaining; ++i) {
            __ MoveRepr(MachineRepresentation::Tagged, __ GetCallArgSlot(slot + static_cast<int32_t>(i)), scratch);
        }
    } else if (fillSlotCount != 0U) {
        __ Move(target, static_cast<uint64_t>(fillSlotCount));
        __ PushUndefinedForSteedCall(target, userArgc);
        targetClobbered = true;
    }

    {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister scratch = scope.AcquireScratch();
        __ Move(scratch, static_cast<uint64_t>(totalArgc));
        __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(CALL_ARG0), scratch);
    }
    if (targetClobbered) {
        __ MoveRepr(MachineRepresentation::Tagged, target,
                    __ GetCallArgSlot(CallKnownJSFunctionVertex::TARGET_INDEX + CALL_ARG1));
    }
}

template <typename CallVertexT>
void ArkSteedCodeGenerator::FreeArkSteedCallFrame(CallVertexT *call)
{
    (void)call;
    __ RestoreStackPointerToFrameBottom(graph_);
}

template <class CallT>
void ArkSteedCodeGenerator::EmitPreparedArkSteedCall(CallT *call, ArkSteedRegister target, Label *exit)
{
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister codeEntry = scope.AcquireScratch();
    __ PrepareSteedCalleeContext(target, codeEntry);
    __ Call(codeEntry);
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    FreeArkSteedCallFrame(call);
    __ Jump(exit);
}

template <typename CallVertexT>
void ArkSteedCodeGenerator::EmitKnownArgsArkSteedCall(CallVertexT *call, Label *exit)
{
    ASSERT(call->HasKnownExpectedParameterCount());
    ASSERT(call->GetExpectedParameterCount() == call->GetActualArgc());
    ArkSteedRegister target = GetInputRegister(call, CallVertexT::TARGET_INDEX);
    PrepareKnownCallArguments(call, call->GetActualArgc(), call->GetExpectedParameterCount(),
                              CallVertexT::FIRST_ARG_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister codeEntry = scope.AcquireScratch();
    __ PrepareSteedCalleeContext(target, codeEntry);
    __ Call(codeEntry);
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    FreeArkSteedCallFrame(call);
    __ Jump(exit);
}

template <typename CallVertexT>
void ArkSteedCodeGenerator::EmitCallArkSteedSpread(ArkSteedRegister target, ArkSteedRegister scratch,
                                                   ArkSteedRegister elements, ArkSteedRegister elementsLength,
                                                   CallVertexT *call, Label *exit)
{
    PrepareArkSteedSpreadCall(call, target, scratch, elements, elementsLength);
    {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister codeEntry = scope.AcquireScratch();
        __ PrepareSteedCalleeContext(target, codeEntry);
        __ Call(codeEntry);
        if (HasLazyDeoptSafepoint(call)) {
            EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
        } else {
            safepointBuilder_->DefineSafepoint(__ GetPcOffset());
        }
    }
    __ RestoreStackPointerToFrameBottom(graph_);
    __ Jump(exit);
}

template <typename CallVertexT>
void ArkSteedCodeGenerator::EmitCallArkSteed(CallVertexT *call, ArkSteedRegister target, ArkSteedRegister scratch,
                                             Label *exit)
{
    PrepareArkSteedCall(call, target, scratch);
    EmitPreparedArkSteedCall(call, target, exit);
}

void ArkSteedCodeGenerator::EmitCallKnownArkSteed(CallKnownJSFunctionVertex *call, ArkSteedRegister target,
                                                  Label *exit)
{
    PrepareKnownArkSteedCall(call, target);
    EmitPreparedArkSteedCall(call, target, exit);
}

template <class CallT>
void ArkSteedCodeGenerator::EmitCallGeneric(CallT *call, ArkSteedRegister scratch)
{
    int stackArgCount = PrepareTrampolineArguments(call, scratch);
    __ CallTrampoline(RTSTUB_ID(JSCall));
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(stackArgCount);
}

template <typename CallVertexT>
void ArkSteedCodeGenerator::EmitCallConstructorSpreadGeneric(CallVertexT *call, ArkSteedRegister scratch,
                                                             ArkSteedRegister elements,
                                                             ArkSteedRegister elementsLength)
{
    // The JSCallNew trampoline layout: [argc][argv=0][target][newTarget][this][args...],
    // mirroring PrepareTrampolineArguments with the compile-time user argc replaced by
    // the runtime argc. Like the interpreter's SUPERCALL_SPREAD_WITH_ARGV (argvLen from
    // the JSArray length field, argv buffer sized by the elements backing), the argc
    // slot carries the length field while the copy fills the whole backing: slots past
    // the length field are holes mapped to undefined — a dead argv tail the trampoline
    // never pushes. No optional-arg undefined fill: the trampoline pushes exactly the
    // given args and the callee-side convention handles the shortfall.
    // scratch = elementsLength + mandatory + 2 (the argc and argv slots), rounded even.
    __ Move(scratch, elementsLength);
    __ Add(scratch, static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS + CALL_ARG2 + 1));
    __ And(scratch, static_cast<int32_t>(~1));
    __ ReserveCallArgSlots(scratch);

    // The argc slot: JSArray length field + mandatory, reloaded from the array
    // input register (holding it live across the element copy would need a
    // sixth temporary; nothing between the visitor's loads and here runs JS or
    // moves the array, so the reload reads the same length).
    ArkSteedRegister array = GetInputRegister(call, CallVertexT::ARRAY_INDEX);
    __ LoadInt32Field(scratch, array, static_cast<int32_t>(JSArray::LENGTH_OFFSET));
    __ Add(scratch, static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS));
    __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(CALL_ARG0), scratch);
    __ Move(scratch, 0);
    __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(CALL_ARG1), scratch);

    // Input indices from CallVertexT (FUNC at 0 shifts TARGET to 1); trampoline
    // layout slots: target at 0+CALL_ARG2, newTarget at 1+CALL_ARG2, this at 2+CALL_ARG2.
    static_assert(CallVertexT::TARGET_INDEX + 1 == CallVertexT::NEW_TARGET_INDEX &&
                  CallVertexT::NEW_TARGET_INDEX + 1 == CallVertexT::THIS_INDEX);
    StoreKnownCallArgs(call, static_cast<uint32_t>(CallVertexT::TARGET_INDEX),
                       static_cast<uint32_t>(CallVertex::TARGET_INDEX + CALL_ARG2), NUM_MANDATORY_JSFUNC_ARGS);

    // Spread elements into the user-arg slots (first user slot in the trampoline
    // layout: argc + argv + mandatory). The copy clobbers `elements` (arm64).
    constexpr int32_t trampolineFirstUserArgSlot = NUM_MANDATORY_JSFUNC_ARGS + CALL_ARG2;
    __ CopySpreadElementsToCallArgSlots(elements, elementsLength, trampolineFirstUserArgSlot);

    __ CallTrampoline(RTSTUB_ID(JSCallNew));
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    // Free by recomputing sp from the frame pointer, like the steed arm above:
    // the reservation count (and `elementsLength` itself) lived in RA temporaries drawn
    // from a pool that is mostly caller-saved on both arches (x64:
    // rax/rcx/rdx/rsi/rdi/r8/r9/r11; arm64: x0-x15), so no register may be
    // trusted after the trampoline.
    __ RestoreStackPointerToFrameBottom(graph_);
}

template <typename CallVertexT>
void ArkSteedCodeGenerator::EmitCallConstructorGeneric(CallVertexT *call, ArkSteedRegister scratch)
{
    int stackArgCount = PrepareTrampolineArguments(call, scratch);
    __ CallTrampoline(RTSTUB_ID(JSCallNew));
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(stackArgCount);
}

void ArkSteedCodeGenerator::EmitReturnWithPendingException()
{
    EmitReturnWithPendingExceptionBody(assembler_, safepointBuilder_);
}

void ArkSteedCodeGenerator::EmitReturnIfPendingException()
{
    RecordComment("Exception check: return if pending");
    // Inverted branch (jne): the common (no-exception) case falls through
    // instead of taking a jump; only the rare exception path branches to
    // the shared method-tail exit.
    __ BranchIfPendingException(GetReturnWithPendingExceptionVeneer());
}

Label *ArkSteedCodeGenerator::GetReturnWithPendingExceptionVeneer()
{
    if (returnIfPendingVeneer_ == nullptr) {
        returnIfPendingVeneer_ = graph_->GetChunk()->New<DeferredReturnWithPendingException>(safepointBuilder_);
        deferredCode_.push_back(returnIfPendingVeneer_);
    }
    return returnIfPendingVeneer_->GetEntryLabel();
}

int ArkSteedCodeGenerator::PrepareTrampolineArguments(const Vertex *call, uint32_t userArgc,
                                                      uint32_t targetIndex, uint32_t newTargetIndex,
                                                      uint32_t receiverIndex, uint32_t firstArgIndex,
                                                      ArkSteedRegister scratch)
{
    uint32_t totalArgc = userArgc + NUM_MANDATORY_JSFUNC_ARGS;
    // stack layout: totalArgc, actualArgV, target, newTarget, this, userArgs
    uint32_t stackArgCount = totalArgc + CALL_ARG2;
    uint32_t reservedSlotCount = (stackArgCount + 1) & ~1U;
    __ ReserveCallArgSlotsWithHeader(static_cast<int32_t>(reservedSlotCount),
                                     static_cast<int32_t>(totalArgc), 0);

    if (newTargetIndex == targetIndex + 1U && receiverIndex == targetIndex + 2U && firstArgIndex == targetIndex + 3U) {
        StoreKnownCallArgs(call, targetIndex, CallVertex::TARGET_INDEX + CALL_ARG2, totalArgc);
    } else {
        StoreStubStackArgument(call, targetIndex, __ GetCallArgSlot(CallVertex::TARGET_INDEX + CALL_ARG2));
        StoreStubStackArgument(call, newTargetIndex, __ GetCallArgSlot(CallVertex::NEW_TARGET_INDEX + CALL_ARG2));
        StoreStubStackArgument(call, receiverIndex, __ GetCallArgSlot(CallVertex::THIS_INDEX + CALL_ARG2));
        for (uint32_t i = 0; i < userArgc; i++) {
            StoreStubStackArgument(call, firstArgIndex + i,
                                   __ GetCallArgSlot(CallVertex::FIRST_ARG_INDEX + CALL_ARG2 + i));
        }
    }
    return static_cast<int>(reservedSlotCount);
}

template <class CallT>
int ArkSteedCodeGenerator::PrepareTrampolineArguments(CallT *call, ArkSteedRegister scratch)
{
    return PrepareTrampolineArguments(call, call->GetActualArgc(), CallT::TARGET_INDEX, CallT::NEW_TARGET_INDEX,
                                      CallT::THIS_INDEX, CallT::FIRST_ARG_INDEX, scratch);
}

int ArkSteedCodeGenerator::PrepareKnownBuiltinStubArguments(CallKnownBuiltinVertex *call)
{
    ASSERT(call->UsesFastStub());
    int reservedSlotCount = static_cast<int>(call->GetReservedCallSlotCount());
    __ ReserveCallArgSlots(reservedSlotCount);

    constexpr uint32_t FIRST_USER_ARG_PARAMETER = static_cast<uint32_t>(kungfu::BuiltinsArgs::ARG0_OR_ARGV);
    constexpr uint32_t MAX_FAST_BUILTIN_ARGS = 3;
    const auto actualFastArgs = std::min(call->GetActualArgc(), MAX_FAST_BUILTIN_ARGS);
    const int32_t firstUndefinedSlot = std::max(
        0, static_cast<int32_t>(FIRST_USER_ARG_PARAMETER + actualFastArgs) - ArkSteedAssembler::NUM_ARG_REGISTERS);
    const bool filledUndefinedPair = reservedSlotCount - firstUndefinedSlot == 2;
    if (filledUndefinedPair) {
        __ FillCallArgPairWithUndefined(firstUndefinedSlot);
    }
    // Spill stack-passed inputs before writing C argument registers. A stack-passed input may currently live in one
    // of those registers even though its final ABI location is on the outgoing stack.
    for (uint32_t index = 0; index < MAX_FAST_BUILTIN_ARGS; index++) {
        uint32_t parameterIndex = FIRST_USER_ARG_PARAMETER + index;
        bool isRegisterArgument = parameterIndex < static_cast<uint32_t>(ArkSteedAssembler::NUM_ARG_REGISTERS);
        if (index < call->GetActualArgc()) {
            if (!isRegisterArgument) {
                int32_t slotIndex = static_cast<int32_t>(parameterIndex) - ArkSteedAssembler::NUM_ARG_REGISTERS;
                StoreStubStackArgument(call, CallKnownBuiltinVertex::FIRST_ARG_INDEX + index,
                                       __ GetCallArgSlot(slotIndex));
            }
            continue;
        }
        if (isRegisterArgument) {
            __ Move(ArkSteedAssembler::GetParameterRegister(static_cast<int>(parameterIndex)),
                    static_cast<uint64_t>(JSTaggedValue::VALUE_UNDEFINED));
        } else if (!filledUndefinedPair) {
            int32_t slotIndex = static_cast<int32_t>(parameterIndex) - ArkSteedAssembler::NUM_ARG_REGISTERS;
            StoreUndefinedCallArgSlot(assembler_, slotIndex);
        }
    }

    constexpr int BUILTIN_STACK_ARG_COUNT =
        static_cast<int>(kungfu::BuiltinsArgs::NUM_OF_INPUTS) - ArkSteedAssembler::NUM_ARG_REGISTERS;
    for (int32_t slot = BUILTIN_STACK_ARG_COUNT; !filledUndefinedPair && slot < reservedSlotCount; ++slot) {
        StoreUndefinedCallArgSlot(assembler_, slot);
    }

    ArkSteedRegister glue = ArkSteedAssembler::GetParameterRegister(static_cast<int>(kungfu::BuiltinsArgs::GLUE));
    ArkSteedRegister nativeCode =
        ArkSteedAssembler::GetParameterRegister(static_cast<int>(kungfu::BuiltinsArgs::NATIVECODE));
    ArkSteedRegister target = GetInputRegister(call, CallKnownBuiltinVertex::TARGET_INDEX);
    __ LoadGlue(glue);
    __ LoadField(nativeCode, target, JSFunction::CODE_ENTRY_OFFSET);
    __ Move(ArkSteedAssembler::GetParameterRegister(static_cast<int>(kungfu::BuiltinsArgs::NUMARGS)),
            static_cast<int32_t>(call->GetActualArgc()));
    return reservedSlotCount;
}

int ArkSteedCodeGenerator::PrepareKnownBuiltinStubWithArgvArguments(CallKnownBuiltinVertex *call)
{
    ASSERT(call->UsesFastStubWithArgv());
    int reservedSlotCount = static_cast<int>(call->GetReservedCallSlotCount());
    __ ReserveCallArgSlots(reservedSlotCount);

    uint32_t actualArgc = call->GetActualArgc();
    uint32_t baseSlot = graph_->GetBuiltinArgvBaseSlot();
    ASSERT(actualArgc <= graph_->GetBuiltinArgvSlotCount());
    ASSERT(baseSlot + actualArgc <= graph_->GetTaggedStackSlots());

    // Spill user arguments into the dedicated GC-scanned tagged argv stack slots
    // before writing C argument registers, because user inputs use UseAny and may
    // currently reside in caller-saved parameter registers. Tagged stack slots grow
    // downward from FP, so store arg i at slot (baseSlot + actualArgc - 1 - i) to
    // form a contiguous ascending JSTaggedType argv[0..actualArgc-1] array.
    for (uint32_t index = 0; index < actualArgc; index++) {
        uint32_t slotIndex = baseSlot + (actualArgc - 1U - index);
        AllocatedState slotState(AllocatedState::LocationKind::STACK_SLOT, MachineRepresentation::Tagged,
                                 static_cast<int32_t>(slotIndex));
        StoreStubStackArgument(call, static_cast<int>(CallKnownBuiltinVertex::FIRST_ARG_INDEX + index),
                               __ GetStackSlot(slotState));
    }

    ArkSteedRegister glue = ArkSteedAssembler::GetParameterRegister(static_cast<int>(kungfu::BuiltinsArgs::GLUE));
    ArkSteedRegister nativeCode =
        ArkSteedAssembler::GetParameterRegister(static_cast<int>(kungfu::BuiltinsArgs::NATIVECODE));
    ArkSteedRegister target = GetInputRegister(call, CallKnownBuiltinVertex::TARGET_INDEX);
    __ LoadGlue(glue);
    __ LoadField(nativeCode, target, JSFunction::CODE_ENTRY_OFFSET);
    __ Move(ArkSteedAssembler::GetParameterRegister(static_cast<int>(kungfu::BuiltinsArgs::NUMARGS)),
            static_cast<int32_t>(actualArgc));

    constexpr uint32_t argvParameter = static_cast<uint32_t>(kungfu::BuiltinsArgs::ARG0_OR_ARGV);
    if constexpr (argvParameter < static_cast<uint32_t>(ArkSteedAssembler::NUM_ARG_REGISTERS)) {
        ArkSteedRegister argvReg = ArkSteedAssembler::GetParameterRegister(static_cast<int>(argvParameter));
        LoadBuiltinArgvAddress(assembler_, argvReg, baseSlot, actualArgc);
    } else {
        int32_t argvSlot = static_cast<int32_t>(argvParameter) - ArkSteedAssembler::NUM_ARG_REGISTERS;
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister scratch = scope.AcquireScratch();
        LoadBuiltinArgvAddress(assembler_, scratch, baseSlot, actualArgc);
        __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(argvSlot), scratch);
        if (reservedSlotCount > argvSlot + 1) {
            __ Move(scratch, static_cast<uint64_t>(JSTaggedValue::VALUE_UNDEFINED));
            for (int32_t slot = argvSlot + 1; slot < reservedSlotCount; ++slot) {
                __ MoveRepr(MachineRepresentation::Tagged, __ GetCallArgSlot(slot), scratch);
            }
        }
    }
    return reservedSlotCount;
}

void ArkSteedCodeGenerator::ClearKnownBuiltinArgvSlots(CallKnownBuiltinVertex *call)
{
    ASSERT(call->UsesFastStubWithArgv());
    uint32_t actualArgc = call->GetActualArgc();
    if (actualArgc == 0) {
        return;
    }
    uint32_t baseSlot = graph_->GetBuiltinArgvBaseSlot();
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratch = scope.AcquireScratch();
    __ Move(scratch, static_cast<uint64_t>(JSTaggedValue::VALUE_UNDEFINED));
    for (uint32_t index = 0; index < actualArgc; index++) {
        AllocatedState slotState(AllocatedState::LocationKind::STACK_SLOT, MachineRepresentation::Tagged,
                                 static_cast<int32_t>(baseSlot + index));
        __ MoveRepr(MachineRepresentation::Tagged, __ GetStackSlot(slotState), scratch);
    }
}

int ArkSteedCodeGenerator::PrepareKnownBuiltinNativeArguments(CallKnownBuiltinVertex *call)
{
    ASSERT(call->GetEntryKind() == BuiltinCallEntryKind::NATIVE_CPP);
    int reservedSlotCount = static_cast<int>(call->GetReservedCallSlotCount());
    __ ReserveCallArgSlots(reservedSlotCount);

    {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister scratch = scope.AcquireScratch();
        __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(0),
                    ArkSteedAssembler::GLUE_ROOT_REGISTER);
        uint32_t totalArgc = call->GetActualArgc() + NUM_MANDATORY_JSFUNC_ARGS;
        __ Move(scratch, static_cast<int64_t>(totalArgc));
        __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(1), scratch);
    }
    for (uint32_t index = 0; index < call->GetInputCount(); index++) {
        StoreStubStackArgument(call, index, __ GetCallArgSlot(static_cast<int32_t>(index + 2U)));
    }
    if (reservedSlotCount > static_cast<int>(call->GetInputCount() + 2U)) {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister scratch = scope.AcquireScratch();
        __ Move(scratch, static_cast<uint64_t>(JSTaggedValue::VALUE_UNDEFINED));
        __ MoveRepr(MachineRepresentation::Tagged,
                    __ GetCallArgSlot(static_cast<int32_t>(call->GetInputCount() + 2U)), scratch);
    }
    return reservedSlotCount;
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<NumberToStringVertex>(NumberToStringVertex *call)
{
    constexpr int32_t argumentSlot = 2;
    constexpr int32_t paddingSlot = argumentSlot + 1;
    constexpr int32_t slotCount = paddingSlot + 1;  // Runtime id, argc, argument, alignment padding.
    __ ReserveCallArgSlots(slotCount);
    {
        TemporaryRegisterScope scope(assembler_);
        auto scratch = scope.Acquire();
        __ Move(scratch, static_cast<int64_t>(RTSTUB_ID(NumberToString)));
        __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(0), scratch);
        __ Move(scratch, static_cast<int64_t>(1));
        __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(1), scratch);
        if (call->GetInput(0)->IsFloat64()) {
            __ Move(scratch, GetInputDoubleRegister(call, 0));
            Label pureDouble;
            Label tagged;
            __ Compare(scratch, static_cast<int64_t>(JSTaggedValue::TAG_INT - JSTaggedValue::DOUBLE_ENCODE_OFFSET));
            __ JumpIf(Condition::BELOW, &pureDouble);
            __ LoadTaggedValue(scratch, JSTaggedValue(base::NAN_VALUE).GetRawData());
            __ Jump(&tagged);
            __ Bind(&pureDouble);
            __ Add(scratch, static_cast<int64_t>(JSTaggedValue::DOUBLE_ENCODE_OFFSET));
            __ Bind(&tagged);
        } else if (call->GetInput(0)->IsInt32()) {
            __ SignExtendInt32ToInt64(scratch, GetInputRegister(call, 0));
            __ Or(scratch, static_cast<int64_t>(JSTaggedValue::TAG_INT));
        } else {
            __ Move(scratch, GetInputRegister(call, 0));
        }
        __ MoveRepr(MachineRepresentation::Tagged, __ GetCallArgSlot(argumentSlot), scratch);
        __ LoadTaggedValue(scratch, JSTaggedValue::VALUE_UNDEFINED);
        __ MoveRepr(MachineRepresentation::Tagged, __ GetCallArgSlot(paddingSlot), scratch);
    }
    __ CallRuntime(RTSTUB_ID(NumberToString));
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(slotCount);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallRuntimeVertex>(CallRuntimeVertex *callRuntime)
{
    int stackArgCount = PrepareRuntimeStubStackArguments(
        callRuntime, callRuntime->GetArgCount(), static_cast<int>(callRuntime->GetRuntimeStubID()));
    __ CallRuntime(callRuntime->GetRuntimeStubID());
    if (HasLazyDeoptSafepoint(callRuntime)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, callRuntime);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(stackArgCount);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<ObjSizeTrackingStepVertex>(ObjSizeTrackingStepVertex *step)
{
    ArkSteedRegister glue = ArkSteedAssembler::GLUE_ROOT_REGISTER;
    ArkSteedRegister hclass = GetInputRegister(step, ObjSizeTrackingStepVertex::HCLASS_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bitField = scope.Acquire();

    // The admission proved the counter nonzero, so subtracting its weight from
    // BIT_FIELD is SetConstructionCounter(count - 1): the layout bits below
    // the counter field can never borrow.
    constexpr uint32_t counterMask = ((1U << JSHClass::ConstructionCounterBits::SIZE) - 1U)
                                     << JSHClass::ConstructionCounterBits::START_BIT;
    __ RecordComment("ObjSizeTrackingStep counter decrement");
    __ LoadInt32Field(bitField, hclass, static_cast<int32_t>(JSHClass::BIT_FIELD_OFFSET));
    __ Int32Sub(bitField, bitField,
                static_cast<int32_t>(1U << JSHClass::ConstructionCounterBits::START_BIT));
    __ StoreInt32Field(bitField, hclass, static_cast<int32_t>(JSHClass::BIT_FIELD_OFFSET));
    // A counter field that the decrement zeroed means this construction
    // retires the slack layout.
    __ Int32And(bitField, static_cast<int32_t>(counterMask));
    __ CompareInt32(bitField, 0);
    // RA records liveness at the node boundary; the deferred call below still
    // reads both inputs, so preserve their physical registers explicitly.
    DeferredRegisterSnapshot snapshot = step->GetRegallocInfo()->GetDeferredRegisterSnapshot();
    snapshot.liveRegisters.Set(hclass);
    auto *deferred = graph_->GetChunk()->New<DeferredFinishObjSizeTracking>(glue, hclass, snapshot);
    deferredCode_.push_back(deferred);
    __ JumpIf(Condition::EQUAL, deferred->GetEntryLabel());
    __ Bind(deferred->GetReturnLabel());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallVertex>(CallVertex *call)
{
    Label callGeneric;
    Label exit;
    ArkSteedRegister target = GetInputRegister(call, CallVertex::TARGET_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratch = scope.Acquire();
    __ JumpIfNotTaggedHeapObject(target, &callGeneric);
    __ JumpIfNotNonClassJSFunction(target, &callGeneric);
    __ JumpIfFunctionNotCompiled(target, &callGeneric);
    EmitCallArkSteed(call, target, scratch, &exit);
    __ Bind(&callGeneric);
    EmitCallGeneric(call, scratch);
    __ Bind(&exit);
}

template<>
void ArkSteedCodeGenerator::VisitNonControlVertex<CanAllocateInYoungVertex>(CanAllocateInYoungVertex* vertex)
{
    auto size = GetInputRegister(vertex, CanAllocateInYoungVertex::SIZE_INDEX);
    auto result = GetResultRegister(vertex);
    TemporaryRegisterScope scope(assembler_);
    auto top = scope.Acquire();
    auto end = scope.Acquire();
    Label done;
    __ RecordComment("CanAllocateInYoung capacity predicate");
    // Unsupported allocation protocols return false before reading bump pointers.
    __ LoadTaggedValue(result, JSTaggedValue::False().GetRawData());
#if defined(ARK_ASAN_ON)
    return;
#endif
    __ JumpIfCMSGCEnabled(&done);
    __ JumpIfCMCGCEnabled(ArkSteedAssembler::GLUE_ROOT_REGISTER, top, &done);
#ifdef ECMASCRIPT_SUPPORT_HEAPSAMPLING
    __ JumpIfHeapSamplingActive(ArkSteedAssembler::GLUE_ROOT_REGISTER, top, &done);
#endif
    // Bound the full INT64 size before adding it to a heap address. Huge
    // objects use the runtime allocator even when the bump region has space.
    static_assert(MAX_REGULAR_HEAP_OBJECT_SIZE <= static_cast<size_t>(std::numeric_limits<int32_t>::max()));
    __ Compare(size, static_cast<int32_t>(MAX_REGULAR_HEAP_OBJECT_SIZE));
    __ JumpIf(Condition::ABOVE, &done);
    __ LoadField(top, ArkSteedAssembler::GLUE_ROOT_REGISTER,
                 static_cast<int32_t>(JSThread::GlueData::GetNewSpaceAllocationTopAddressOffset(false)));
    __ LoadField(top, top, 0);
    __ LoadField(end, ArkSteedAssembler::GLUE_ROOT_REGISTER,
                 static_cast<int32_t>(JSThread::GlueData::GetNewSpaceAllocationEndAddressOffset(false)));
    __ LoadField(end, end, 0);
    // A trusted regular-object size cannot overflow a valid heap address.
    __ Add(top, size);
    __ Compare(top, end);
    EmitTaggedBooleanFromCondition(assembler_, result, Condition::BELOW_OR_EQUAL);
    __ Bind(&done);
}

template<>
void ArkSteedCodeGenerator::VisitNonControlVertex<AllocateInYoungVertex>(AllocateInYoungVertex* vertex)
{
    ArkSteedRegister size = GetInputRegister(vertex, AllocateInYoungVertex::SIZE_INDEX);
    ArkSteedRegister result = GetResultRegister(vertex);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister temp = scope.Acquire();
    ASSERT(size != result);
    ASSERT(size != temp);
    ASSERT(result != temp);

    __ RecordComment("AllocateInYoung bump allocation");
    // BranchIfTrue consumed a fresh CanAllocateInYoung predicate proving that
    // top + size fits into the bump region. Only this thread advances top, and
    // no call or safepoint separates the check from the commit below.
    __ LoadField(result, ArkSteedAssembler::GLUE_ROOT_REGISTER,
                 static_cast<int32_t>(JSThread::GlueData::GetNewSpaceAllocationTopAddressOffset(false)));
    __ LoadField(result, result, 0);
    // Match the interpreter allocator: the trusted regular-object size cannot overflow a valid heap address.
    __ Add(result, size);
    // Publishing top commits the allocation. Initialize immediately without calls, safepoints or deopt.
    __ LoadField(temp, ArkSteedAssembler::GLUE_ROOT_REGISTER,
                 static_cast<int32_t>(JSThread::GlueData::GetNewSpaceAllocationTopAddressOffset(false)));
    __ StoreField(result, temp, 0);
    __ Sub(result, size);
}

template<>
void ArkSteedCodeGenerator::VisitNonControlVertex<InitializeEmptyObjectVertex>(InitializeEmptyObjectVertex* vertex)
{
    ArkSteedRegister hclass = GetInputRegister(vertex, InitializeEmptyObjectVertex::HCLASS_INDEX);
    ArkSteedRegister result = GetResultRegister(vertex);
    ASSERT(result == GetInputRegister(vertex, InitializeEmptyObjectVertex::ALLOCATION_INDEX));
    uint32_t objectSize = vertex->GetObjectSize();
    ASSERT(objectSize >= JSObject::SIZE && objectSize % JSTaggedValue::TaggedTypeSize() == 0);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister temp = scope.Acquire();
    if (JSObject::SIZE < objectSize) {
        __ Move(temp, static_cast<uint64_t>(JSTaggedValue::VALUE_UNDEFINED));
        __ FillTaggedFields(result, JSObject::SIZE, objectSize, temp);
    }
    __ InitializeObjectHeader(ArkSteedAssembler::GLUE_ROOT_REGISTER, result, temp);
    __ StoreHeaderRelease(hclass, result);
}

template<>
void ArkSteedCodeGenerator::VisitNonControlVertex<GetObjectSizeFromHClassVertex>(
    GetObjectSizeFromHClassVertex* vertex)
{
    ArkSteedRegister hclass = GetInputRegister(vertex, GetObjectSizeFromHClassVertex::HCLASS_INDEX);
    ArkSteedRegister result = GetResultRegister(vertex);
    ASSERT(hclass != result);
    // ObjectSizeInWordsBits holds words, so the byte size is
    // ((bitField1 >> START) & ((1 << SIZE) - 1)) * TaggedTypeSize. The constant
    // refold — the word-to-byte scaling migrating into the field extraction —
    // expresses it as one shift and one mask.
    static_assert(static_cast<size_t>(JSHClass::ObjectSizeInWordsBits::START_BIT) >=
                  static_cast<size_t>(TAGGED_TYPE_SIZE_LOG));
    constexpr uint32_t sizeShift =
        static_cast<uint32_t>(JSHClass::ObjectSizeInWordsBits::START_BIT) - TAGGED_TYPE_SIZE_LOG;
    constexpr int32_t sizeMask = static_cast<int32_t>(
        ((1U << JSHClass::ObjectSizeInWordsBits::SIZE) - 1U) << TAGGED_TYPE_SIZE_LOG);
    __ RecordComment("GetObjectSizeFromHClass");
    __ LoadInt32Field(result, hclass, static_cast<int32_t>(JSHClass::BIT_FIELD1_OFFSET));
    __ Int32ShiftRightLogical(result, sizeShift);
    __ Int32And(result, sizeMask);
    __ SignExtendInt32ToInt64(result, result);
}

template<>
void ArkSteedCodeGenerator::VisitNonControlVertex<IsObjSizeTrackingInProgressVertex>(
    IsObjSizeTrackingInProgressVertex* vertex)
{
    ArkSteedRegister hclass = GetInputRegister(vertex, IsObjSizeTrackingInProgressVertex::HCLASS_INDEX);
    ArkSteedRegister result = GetResultRegister(vertex);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bitField = scope.Acquire();
    // ConstructionCounterBits of BIT_FIELD holds the slack-tracking count;
    // any nonzero field means the layout is still being shaped.
    constexpr int32_t counterMask = static_cast<int32_t>(
        ((1U << JSHClass::ConstructionCounterBits::SIZE) - 1U)
        << JSHClass::ConstructionCounterBits::START_BIT);
    __ RecordComment("IsObjSizeTrackingInProgress");
    __ LoadInt32Field(bitField, hclass, static_cast<int32_t>(JSHClass::BIT_FIELD_OFFSET));
    __ Int32And(bitField, counterMask);
    __ CompareInt32(bitField, 0);
    EmitTaggedBooleanFromCondition(assembler_, result, Condition::NOT_EQUAL);
}

template<>
void ArkSteedCodeGenerator::VisitNonControlVertex<InitializeEmptyObjectWithSizeVertex>(
    InitializeEmptyObjectWithSizeVertex* vertex)
{
    ArkSteedRegister glue = ArkSteedAssembler::GLUE_ROOT_REGISTER;
    ArkSteedRegister hclass = GetInputRegister(vertex, InitializeEmptyObjectWithSizeVertex::HCLASS_INDEX);
    ArkSteedRegister fill = GetInputRegister(vertex, InitializeEmptyObjectWithSizeVertex::INIT_VALUE_INDEX);
    ArkSteedRegister result = GetResultRegister(vertex);
    ASSERT(result == GetInputRegister(vertex, InitializeEmptyObjectWithSizeVertex::ALLOCATION_INDEX));
    ArkSteedRegister size = GetInputRegister(vertex, InitializeEmptyObjectWithSizeVertex::SIZE_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister work = scope.Acquire();
    ArkSteedRegister end = scope.Acquire();
    // A top-tested loop fills [JSObject::SIZE, size) from the SIZE input with
    // the FILL_VALUE input, so a field-less hclass (size == JSObject::SIZE)
    // writes nothing. The fill value is the interpreter fill ladder's
    // selection: the free-object hclass while a slack-tracking counter shapes
    // the layout — keeping the not-yet-stored slack walkable once the layout
    // settles — and undefined after.
    __ Move(work, result);
    __ Add(work, static_cast<int32_t>(JSObject::SIZE));
    __ Move(end, result);
    __ Add(end, size);
    Label fillLoop {};
    Label fillLoopDone {};
    __ Bind(&fillLoop);
    __ Compare(work, end);
    __ JumpIf(Condition::ABOVE_OR_EQUAL, &fillLoopDone);
    __ StoreField(fill, work, 0);
    __ Add(work, static_cast<int32_t>(JSTaggedValue::TaggedTypeSize()));
    __ Jump(&fillLoop);
    __ Bind(&fillLoopDone);
    __ InitializeObjectHeader(glue, result, work);
    __ StoreHeaderRelease(hclass, result);
}

template<>
void ArkSteedCodeGenerator::VisitNonControlVertex<InitializeObjectWithBufferVertex>(
    InitializeObjectWithBufferVertex* vertex)
{
    ArkSteedRegister hclass = GetInputRegister(vertex, InitializeObjectWithBufferVertex::HCLASS_INDEX);
    ArkSteedRegister result = GetResultRegister(vertex);
    ASSERT(result == GetInputRegister(vertex, InitializeObjectWithBufferVertex::ALLOCATION_INDEX));
    const auto& info = vertex->GetInfo();
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister temp = scope.Acquire();
    const uint32_t firstUndefinedOffset = JSObject::SIZE + info.fieldCount * JSTaggedValue::TaggedTypeSize();
    if (firstUndefinedOffset < info.objectSize) {
        __ Move(temp, static_cast<uint64_t>(JSTaggedValue::VALUE_UNDEFINED));
        __ FillTaggedFields(result, firstUndefinedOffset, info.objectSize, temp);
    }
    __ InitializeObjectHeader(ArkSteedAssembler::GLUE_ROOT_REGISTER, result, temp);
    for (uint32_t i = 0; i < info.fieldCount; ++i) {
        __ Move(temp, info.fieldValues[i]);
        __ StoreField(temp, result, static_cast<int32_t>(JSObject::SIZE + i * JSTaggedValue::TaggedTypeSize()));
    }
    __ StoreHeaderRelease(hclass, result);
}

template<>
void ArkSteedCodeGenerator::VisitNonControlVertex<InitializeEmptyArrayVertex>(InitializeEmptyArrayVertex* vertex)
{
    ArkSteedRegister result = GetResultRegister(vertex);
    ASSERT(result == GetInputRegister(vertex, InitializeEmptyArrayVertex::ALLOCATION_INDEX));
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister hclass = GetInputRegister(vertex, InitializeEmptyArrayVertex::HCLASS_INDEX);
    ArkSteedRegister value = scope.Acquire();
    __ InitializeArrayFields(
        ArkSteedAssembler::GLUE_ROOT_REGISTER, result, vertex->GetObjectSize(), value);
    __ StoreHeaderRelease(hclass, result);
}

template<>
void ArkSteedCodeGenerator::VisitNonControlVertex<InitializeArrayWithBufferVertex>(
    InitializeArrayWithBufferVertex* vertex)
{
    ArkSteedRegister result = GetResultRegister(vertex);
    ArkSteedRegister literal = GetInputRegister(vertex, InitializeArrayWithBufferVertex::LITERAL_INDEX);
    ASSERT(result == GetInputRegister(vertex, InitializeArrayWithBufferVertex::ALLOCATION_INDEX));
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister hclass = GetInputRegister(vertex, InitializeArrayWithBufferVertex::HCLASS_INDEX);
    ArkSteedRegister value = scope.Acquire();
    __ InitializeArrayFields(ArkSteedAssembler::GLUE_ROOT_REGISTER,
                             result,
                             vertex->GetObjectSize(),
                             value);
    __ LoadField(value, literal, JSObject::ELEMENTS_OFFSET);
    __ StoreField(value, result, static_cast<int32_t>(JSObject::ELEMENTS_OFFSET));
    __ LoadInt32Field(value, literal, JSArray::LENGTH_OFFSET);
    __ StoreInt32Field(value, result, static_cast<int32_t>(JSArray::LENGTH_OFFSET));
    __ StoreHeaderRelease(hclass, result);
}

template<>
void ArkSteedCodeGenerator::VisitNonControlVertex<InitializeUnmappedArgumentsElementsVertex>(
    InitializeUnmappedArgumentsElementsVertex *initialize)
{
    ArkSteedRegister result = GetResultRegister(initialize);
    ArkSteedRegister argc =
        GetInputRegister(initialize, InitializeUnmappedArgumentsElementsVertex::NUM_ARGS_INDEX);
    ArkSteedRegister rawAddress
        = GetInputRegister(initialize, InitializeUnmappedArgumentsElementsVertex::ALLOCATION_INDEX);
    ArkSteedRegister hclass =
        GetInputRegister(initialize, InitializeUnmappedArgumentsElementsVertex::HCLASS_INDEX);

    constexpr int32_t mandatoryArgc = NUM_MANDATORY_JSFUNC_ARGS;
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister value = scope.Acquire();
    ASSERT(value != argc);
    ASSERT(value != rawAddress);
    ASSERT(value != hclass);

    __ Move(value, argc);
    __ Sub(value, mandatoryArgc);
    __ StoreInt32Field(value, rawAddress, static_cast<int32_t>(TaggedArray::LENGTH_OFFSET));
    __ Move(value, 0);
    __ StoreInt32Field(value, rawAddress, static_cast<int32_t>(TaggedArray::EXTRA_LENGTH_OFFSET));

    // TAGGED_ARRAY_CLASS_INDEX is allocated in shared read-only space, so
    // installing it does not require a write barrier.
    __ StoreHeaderRelease(hclass, rawAddress);

    // Define the result only after all inputs have been consumed, so the
    // register allocator may safely reuse an input register for the result.
    __ Move(result, rawAddress);
    RecordComment("InitializeUnmappedArgumentsElements");
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreArraySpreadFastVertex>(StoreArraySpreadFastVertex *store)
{
    ArkSteedRegister array = GetInputRegister(store, StoreArraySpreadFastVertex::ARRAY_INDEX);
    ArkSteedRegister value = GetInputRegister(store, StoreArraySpreadFastVertex::VALUE_INDEX);
    ArkSteedRegister newElements = GetInputRegister(store, StoreArraySpreadFastVertex::ALLOCATION_INDEX);
    ArkSteedRegister length = GetInputRegister(store, StoreArraySpreadFastVertex::LENGTH_INDEX);
    ArkSteedRegister hclass = GetInputRegister(store, StoreArraySpreadFastVertex::HCLASS_INDEX);
    auto result = GetResultRegister(store);

    TemporaryRegisterScope scope(assembler_);
    auto index = scope.Acquire();
    auto offset = scope.AcquireSpecific(ArkSteedAssembler::GetParameterRegister(2));
    auto element = scope.AcquireSpecific(ArkSteedAssembler::GetParameterRegister(3));
    Label copyDone;

    // TaggedArray header on the freshly allocated backing: LENGTH from the
    // input, EXTRA_LENGTH zero, the canonical hclass from the input.
    __ Move(element, 0);
    __ StoreInt32Field(element, newElements, static_cast<int32_t>(TaggedArray::EXTRA_LENGTH_OFFSET));
    __ StoreInt32Field(length, newElements, static_cast<int32_t>(TaggedArray::LENGTH_OFFSET));
    __ StoreHeaderRelease(hclass, newElements);

    DeferredRegisterSnapshot snapshot = store->GetRegallocInfo()->GetDeferredRegisterSnapshot();
    ArkSteedWriteBarrierEmitter barrier(assembler_, graph_->GetChunk(), &deferredCode_, snapshot);
    const auto savedFP = snapshot.liveDoubleRegisters & GetASMFastWriteBarrierClobberedDoubleRegisters();
    __ PushAll(savedFP);
    const auto scratch = hclass; // The barrier overwrites parameter 0 with glue.
    __ Move(index, 0);
    Label copyHead;
    __ Bind(&copyHead);
    __ Compare(index, length);
    __ JumpIf(Condition::ABOVE_OR_EQUAL, &copyDone);
    __ LoadField(scratch, value, static_cast<int32_t>(JSObject::ELEMENTS_OFFSET));
    __ LoadTaggedElement(element, scratch, index);
    __ Move(offset, index);
    __ ShiftLeft(offset, TAGGED_TYPE_SIZE_LOG);
    __ Add(offset, static_cast<int32_t>(TaggedArray::DATA_OFFSET));
    barrier.StoreTaggedElement(newElements, offset, element, scratch, ArkSteedWriteBarrierValueKind::Unknown);
    __ Add(index, 1);
    __ Jump(&copyHead);
    __ Bind(&copyDone);
    __ PopAll(savedFP);

    // Reuse the dead element and offset registers for the publication barrier.
    scope.Include({offset, element});
    // RA records liveness at the node boundary, where the length input dies in
    // this vertex; the publish below still reads the array and length inputs
    // after the deferred barrier call, so preserve those registers explicitly.
    for (ArkSteedRegister reg : {array, length}) {
        snapshot.liveRegisters.Set(reg);
    }
    EmitStoreTaggedFieldWithBarrier(snapshot, array,
                                    newElements, static_cast<int32_t>(JSObject::ELEMENTS_OFFSET),
                                    ArkSteedWriteBarrierValueKind::Unknown);
    __ StoreInt32Field(length, array, static_cast<int32_t>(JSArray::LENGTH_OFFSET));
    __ SignExtendInt32ToInt64(result, length);
    __ Or(result, static_cast<int64_t>(JSTaggedValue::TAG_INT));
    RecordComment("StoreArraySpreadFast");
}

void ArkSteedCodeGenerator::EmitInitializeHClassWithBarrier(
    const DeferredRegisterSnapshot &snapshot, ArkSteedRegister object, ArkSteedRegister hclass)
{
    // Acquire the barrier work registers from the temporaries declared by the current vertex.
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister objectRegionScratch = scope.Acquire();
    ArkSteedRegister hclassRegionScratch = scope.Acquire();
    ASSERT(objectRegionScratch != hclassRegionScratch);
    ASSERT(objectRegionScratch != object);
    ASSERT(objectRegionScratch != hclass);
    ASSERT(hclassRegionScratch != object);
    ASSERT(hclassRegionScratch != hclass);

    DeferredRegisterSnapshot barrierSnapshot = snapshot;
    barrierSnapshot.liveRegisters.Set(objectRegionScratch);
    barrierSnapshot.liveRegisters.Set(hclassRegionScratch);
    ArkSteedWriteBarrierEmitter(assembler_, graph_->GetChunk(), &deferredCode_, barrierSnapshot)
        .InitializeHClass(object, hclass, objectRegionScratch, hclassRegionScratch);
}

void ArkSteedCodeGenerator::EmitStoreTaggedFieldWithBarrier(
    const DeferredRegisterSnapshot &snapshot, ArkSteedRegister object,
    ArkSteedRegister value, int32_t offset, ArkSteedWriteBarrierValueKind valueKind)
{
    // Acquire the barrier work registers from the temporaries declared by the current vertex.
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister objectRegionScratch = scope.Acquire();
    ArkSteedRegister valueRegionScratch = scope.Acquire();
    ASSERT(objectRegionScratch != valueRegionScratch);
    ASSERT(objectRegionScratch != object);
    ASSERT(objectRegionScratch != value);
    ASSERT(valueRegionScratch != object);
    ASSERT(valueRegionScratch != value);

    DeferredRegisterSnapshot barrierSnapshot = snapshot;
    barrierSnapshot.liveRegisters.Set(objectRegionScratch);
    barrierSnapshot.liveRegisters.Set(valueRegionScratch);
    ArkSteedWriteBarrierEmitter(assembler_, graph_->GetChunk(), &deferredCode_, barrierSnapshot)
        .StoreTaggedField(object, value, offset, ArkSteedWriteBarrierKind::GENERIC_BARRIER,
                          objectRegionScratch, valueRegionScratch, valueKind);
}

template<>
void ArkSteedCodeGenerator::VisitNonControlVertex<InitializeUnmappedArgumentsVertex>(
    InitializeUnmappedArgumentsVertex *initialize)
{
    ArkSteedRegister result = GetResultRegister(initialize);
    ArkSteedRegister argc =
        GetInputRegister(initialize, InitializeUnmappedArgumentsVertex::NUM_ARGS_INDEX);
    ArkSteedRegister rawAddress = GetInputRegister(initialize, InitializeUnmappedArgumentsVertex::ALLOCATION_INDEX);
    ArkSteedRegister elements =
        GetInputRegister(initialize, InitializeUnmappedArgumentsVertex::ELEMENTS_INDEX);
    ArkSteedRegister globalEnv =
        GetInputRegister(initialize, InitializeUnmappedArgumentsVertex::GLOBAL_ENV_INDEX);
    ArkSteedRegister hclass =
        GetInputRegister(initialize, InitializeUnmappedArgumentsVertex::HCLASS_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister value = scope.Acquire();
    ASSERT(value != argc);
    ASSERT(value != rawAddress);
    ASSERT(value != elements);
    ASSERT(value != globalEnv);
    ASSERT(value != hclass);

    // RA records liveness at the node boundary. This composite node has
    // several deferred barriers and continues reading its own inputs and work
    // registers between them, so preserve those physical registers explicitly.
    DeferredRegisterSnapshot snapshot = initialize->GetRegallocInfo()->GetDeferredRegisterSnapshot();
    for (ArkSteedRegister reg : {argc, rawAddress, elements, globalEnv, hclass, value}) {
        snapshot.liveRegisters.Set(reg);
    }

    constexpr int32_t mandatoryArgc = NUM_MANDATORY_JSFUNC_ARGS;
    constexpr int32_t lengthOffset =
        static_cast<int32_t>(JSArguments::GetInlinedPropertyOffset(JSArguments::LENGTH_INLINE_PROPERTY_INDEX));
    constexpr int32_t iteratorOffset =
        static_cast<int32_t>(JSArguments::GetInlinedPropertyOffset(JSArguments::ITERATOR_INLINE_PROPERTY_INDEX));
    constexpr int32_t callerOffset =
        static_cast<int32_t>(JSArguments::GetInlinedPropertyOffset(JSArguments::CALLER_INLINE_PROPERTY_INDEX));
    constexpr int32_t calleeOffset =
        static_cast<int32_t>(JSArguments::GetInlinedPropertyOffset(JSArguments::CALLEE_INLINE_PROPERTY_INDEX));
    constexpr size_t emptyArrayOffset =
        static_cast<size_t>(ConstantIndex::EMPTY_ARRAY_OBJECT_INDEX) * JSTaggedValue::TaggedTypeSize();
    constexpr size_t iteratorValueOffset =
        GlobalEnv::HEADER_SIZE +
        static_cast<size_t>(GlobalEnv::ARRAY_PROTO_VALUES_FUNCTION_INDEX) * JSTaggedValue::TaggedTypeSize();
    constexpr size_t callerAccessorOffset =
        GlobalEnv::HEADER_SIZE +
        static_cast<size_t>(GlobalEnv::ARGUMENTS_CALLER_ACCESSOR) * JSTaggedValue::TaggedTypeSize();
    constexpr size_t calleeAccessorOffset =
        GlobalEnv::HEADER_SIZE +
        static_cast<size_t>(GlobalEnv::ARGUMENTS_CALLEE_ACCESSOR) * JSTaggedValue::TaggedTypeSize();
    static_assert(emptyArrayOffset <= static_cast<size_t>(std::numeric_limits<int32_t>::max()));
    static_assert(iteratorValueOffset <= static_cast<size_t>(std::numeric_limits<int32_t>::max()));
    static_assert(callerAccessorOffset <= static_cast<size_t>(std::numeric_limits<int32_t>::max()));
    static_assert(calleeAccessorOffset <= static_cast<size_t>(std::numeric_limits<int32_t>::max()));

    __ Move(value, static_cast<uint64_t>(JSTaggedValue::VALUE_ZERO));
    __ StoreField(value, rawAddress, static_cast<int32_t>(ECMAObject::HASH_OFFSET));
    __ LoadField(value, ArkSteedAssembler::GLUE_ROOT_REGISTER,
                 static_cast<int32_t>(JSThread::GlueData::GetGlobalConstOffset(false)));
    __ LoadField(value, value, static_cast<int32_t>(emptyArrayOffset));
    __ StoreField(value, rawAddress, static_cast<int32_t>(JSObject::PROPERTIES_OFFSET));

    __ Move(value, argc);
    __ Sub(value, mandatoryArgc);
    __ Or(value, static_cast<int64_t>(JSTaggedValue::TAG_INT));
    __ StoreField(value, rawAddress, lengthOffset);

    EmitInitializeHClassWithBarrier(snapshot, rawAddress, hclass);

    EmitStoreTaggedFieldWithBarrier(snapshot, rawAddress, elements,
                                    static_cast<int32_t>(JSObject::ELEMENTS_OFFSET),
                                    ArkSteedWriteBarrierValueKind::HeapObject);
    __ LoadField(value, globalEnv, static_cast<int32_t>(iteratorValueOffset));
    EmitStoreTaggedFieldWithBarrier(snapshot, rawAddress, value, iteratorOffset,
                                    ArkSteedWriteBarrierValueKind::HeapObject);
    __ LoadField(value, globalEnv, static_cast<int32_t>(callerAccessorOffset));
    EmitStoreTaggedFieldWithBarrier(snapshot, rawAddress, value, callerOffset,
                                    ArkSteedWriteBarrierValueKind::HeapObject);
    __ LoadField(value, globalEnv, static_cast<int32_t>(calleeAccessorOffset));
    EmitStoreTaggedFieldWithBarrier(snapshot, rawAddress, value, calleeOffset,
                                    ArkSteedWriteBarrierValueKind::HeapObject);

    // Define the result only after all inputs have been consumed. This keeps
    // the node safe when the result reuses an input register.
    __ Move(result, rawAddress);
    RecordComment("InitializeUnmappedArgumentsObject");
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadBuiltinObjectVertex>(LoadBuiltinObjectVertex *load)
{
    auto result = GetResultRegister(load);
    size_t offset = JSThread::GlueData::GetBuiltinEntriesOffset(false) +
                    BuiltinIndex::GetInstance().GetBuiltinBoxOffset(load->GetBuiltinIndex());
    ASSERT(offset <= static_cast<size_t>(std::numeric_limits<int32_t>::max()));
    __ LoadField(result, ArkSteedAssembler::GLUE_ROOT_REGISTER, static_cast<int32_t>(offset));
    // An uninitialized builtin cache has no PropertyBox. Preserve Hole so
    // the existing BUILTINISHOLE1 guard can deopt before any dereference.
    Label done;
    __ Compare(result, static_cast<int32_t>(JSTaggedValue::VALUE_HOLE));
    __ JumpIf(Condition::EQUAL, &done);
    __ LoadField(result, result, static_cast<int32_t>(PropertyBox::VALUE_OFFSET));
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfECMAObjectVertex>(BranchIfECMAObjectVertex *branch)
{
    __ JumpIfNotECMAObject(GetInputRegister(branch, 0), branch->IfFalse()->GetLabel());
    if (!IsNextBlockInLayout(branch->IfTrue())) {
        __ Jump(branch->IfTrue()->GetLabel());
    }
}

template <typename ConstructorVertexT>
void ArkSteedCodeGenerator::EmitConstructorBodyStubCall(ConstructorVertexT *call)
{
    using Inputs = kungfu::ArkSteedCallConstructorBodyInputs;
    static_assert(Inputs::NUM_INPUTS <= ArkSteedAssembler::NUM_ARG_REGISTERS);
    const uint32_t argc = call->GetActualArgc();
    const uint32_t reservedSlots = (argc + 1U) & ~1U;
    __ ReserveCallArgSlots(static_cast<int32_t>(reservedSlots));
    // Complete the rooted argv before clobbering registers holding any user
    // arguments. The arguments start at slot 0 and are contiguous.
    StoreKnownCallArgs(call, static_cast<uint32_t>(ConstructorVertexT::FIRST_ARG_INDEX), 0, argc);
    if (reservedSlots > argc) {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister scratch = scope.AcquireScratch();
        __ Move(scratch, static_cast<int64_t>(JSTaggedValue::VALUE_UNDEFINED));
        __ MoveRepr(MachineRepresentation::Tagged, __ GetCallArgSlot(static_cast<int32_t>(argc)), scratch);
    }
    if constexpr (ConstructorVertexT::IS_BASE_CONSTRUCTOR) {
        const auto &receiverOperand = call->GetInputLocation(ConstructorVertexT::THIS_INDEX)->GetOperand();
        ASSERT(receiverOperand.IsAnyStackSlot());
        __ MoveRepr(MachineRepresentation::Tagged, ArkSteedAssembler::GetParameterRegister(Inputs::RECEIVER),
                    __ GetStackSlot(AllocatedState::Cast(receiverOperand)));
    }
    __ Move(ArkSteedAssembler::GetParameterRegister(Inputs::ARGC), static_cast<uint64_t>(argc));
    ArkSteedRegister argv = ArkSteedAssembler::GetParameterRegister(Inputs::ARGV);
    if (argc == 0) {
        __ Move(argv, static_cast<uint64_t>(0));
    } else {
        __ LoadCallArgv(argv);
    }
    __ CallCommonStub(CommonStubID::ArkSteedCallConstructorBody);
    // This PC still receives a raw body result, including when the caller was
    // invalidated in the body.
    EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    __ FreeCallArgSlots(static_cast<int32_t>(reservedSlots));
}

template <typename ConstructorVertexT>
void ArkSteedCodeGenerator::EmitNewObjRangeConstructorBodyCall(ConstructorVertexT *call)
{
    if (call->UsesCommonStub()) {
        EmitConstructorBodyStubCall(call);
        return;
    }
    Label callGeneric;
    Label exit;
    ArkSteedRegister target = GetInputRegister(call, ConstructorVertexT::TARGET_INDEX);
    ASSERT(target == ArkSteedAssembler::CALLEE_TARGET_REGISTER);
    // A stale MachineCode can survive invalidation. Check both the entry and its
    // ABI.
    __ JumpIfFunctionNotCompiled(target, &callGeneric);
    {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister code = scope.Acquire();
        __ LoadField(code, target, JSFunction::MACHINECODE_OFFSET);
        __ JumpIfNotStrongHeapObject(code, &callGeneric);
        ArkSteedRegister bits = scope.Acquire();
        // JSFunction::MachineCode is initialized to Undefined and published only as
        // MachineCode by SetJitCompiledFuncEntry/InstallCodeByCompilerTier. The
        // weak cache is a different field on ProfileTypeInfoCell. After the
        // strong-value check no HClass type load is needed.
        __ LoadUint8Field(bits, code, MachineCode::BIT_FIELD_OFFSET);
        __ Int32And(bits, MachineCode::IsArkSteedCodeBits::Mask());
        __ Compare(bits, 0);
        __ JumpIf(Condition::EQUAL, &callGeneric);
    }
    {
        if (call->HasKnownExpectedParameterCount() && call->GetExpectedParameterCount() == call->GetActualArgc()) {
            PrepareKnownCallArguments(call, call->GetActualArgc(), call->GetExpectedParameterCount(),
                                      ConstructorVertexT::FIRST_ARG_INDEX);
        } else {
            TemporaryRegisterScope scope(assembler_);
            ArkSteedRegister scratch = scope.Acquire();
            PrepareArkSteedCall(call, target, scratch);
        }
    }
    __ LoadField(ArkSteedAssembler::CALLEE_CONTEXT_REGISTER, target, JSFunction::LEXICAL_ENV_OFFSET);
    {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister entry = scope.AcquireScratch();
        __ LoadField(entry, target, JSFunction::CODE_ENTRY_OFFSET);
        __ Call(entry);
    }
    EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    __ RestoreStackPointerToFrameBottom(graph_);
    __ Jump(&exit);

    __ Bind(&callGeneric);
    TemporaryRegisterScope scope(assembler_);
    int stackArgCount = PrepareTrampolineArguments(
        call, call->GetActualArgc(), ConstructorVertexT::TARGET_INDEX, ConstructorVertexT::NEW_TARGET_INDEX,
        ConstructorVertexT::RECEIVER_INDEX, ConstructorVertexT::FIRST_ARG_INDEX, scope.Acquire());
    // JSCallNew preserves the supplied receiver and returns the raw bytecode
    // result.
    __ CallTrampoline(RTSTUB_ID(JSCallNew));
    EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    __ FreeCallArgSlots(stackArgCount);
    __ Bind(&exit);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallNewObjRangeBaseVertex>(CallNewObjRangeBaseVertex *call)
{
    EmitNewObjRangeConstructorBodyCall(call);
    // Keep the result normalization aligned with PR98's corresponding constructor
    // tail.
    ArkSteedRegister result = GetResultRegister(call);
    const InstructionOperand &thisOperand = call->GetInputLocation(CallNewObjRangeBaseVertex::THIS_INDEX)->GetOperand();
    ASSERT(thisOperand.IsAnyStackSlot());
    ArkSteedAssembler::MemoryOperand thisSlot = __ GetStackSlot(AllocatedState::Cast(thisOperand));
    Label notObject;
    Label exit;
    __ JumpIfNotTaggedHeapObject(result, &notObject);
    __ JumpIfNotEcmaObject(result, &notObject);
    __ Jump(&exit);  // result already holds the value
    __ Bind(&notObject);
    __ MoveRepr(MachineRepresentation::Tagged, result, thisSlot);
    __ Bind(&exit);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallNewObjRangeDerivedVertex>(CallNewObjRangeDerivedVertex *call)
{
    EmitNewObjRangeConstructorBodyCall(call);
    // Keep the result normalization aligned with PR98's corresponding constructor
    // tail.
    ArkSteedRegister result = GetResultRegister(call);
    Label notObject;
    Label exit;
    __ JumpIfNotTaggedHeapObject(result, &notObject);
    __ JumpIfNotEcmaObject(result, &notObject);
    __ Jump(&exit);  // result already holds the value
    __ Bind(&notObject);
    // Cold arm: throw TypeError. The throw runtime takes no JS arguments; the
    // exception dispatch matches the parked pc exactly, so this call site needs
    // its own lazy-deopt kind (an exception settlement skips the continuation
    // branch, and the derived variant carries no ctor/this sources anyway).
    int stackArgCount =
        PrepareRuntimeStubStackArguments(call, 0, static_cast<int>(RTSTUB_ID(ThrowNonConstructorException)));
    __ CallRuntime(RTSTUB_ID(ThrowNonConstructorException));
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(stackArgCount);
    __ Bind(&exit);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallKnownBuiltinVertex>(CallKnownBuiltinVertex *call)
{
    int reservedSlotCount = 0;
    if (call->UsesFastStub() || call->UsesFastStubWithArgv()) {
        reservedSlotCount = call->UsesFastStub() ? PrepareKnownBuiltinStubArguments(call)
                                                 : PrepareKnownBuiltinStubWithArgvArguments(call);
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister entry = scope.AcquireScratch();
        __ LoadBuiltinStubEntry(entry, ArkSteedAssembler::GLUE_ROOT_REGISTER,
                                static_cast<uint32_t>(call->GetBuiltinId()));
        __ Call(entry);
    } else {
        reservedSlotCount = PrepareKnownBuiltinNativeArguments(call);
        ArkSteedRegister target = GetInputRegister(call, CallKnownBuiltinVertex::TARGET_INDEX);
        ArkSteedRegister nativeCode = GetResultRegister(call);
        __ LoadField(nativeCode, target, JSFunction::CODE_ENTRY_OFFSET);
        __ CallNativeBuiltinTrampoline(nativeCode);
    }
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(reservedSlotCount);
    if (call->UsesFastStubWithArgv()) {
        ClearKnownBuiltinArgvSlots(call);
    }
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallSelfVertex>(CallSelfVertex *call)
{
    ArkSteedRegister target = GetInputRegister(call, CallSelfVertex::TARGET_INDEX);
    ArkSteedRegister context = GetInputRegister(call, CallSelfVertex::CONTEXT_INDEX);
    ASSERT(target == ArkSteedAssembler::CALLEE_TARGET_REGISTER);
    ASSERT(context == ArkSteedAssembler::CALLEE_CONTEXT_REGISTER);

    PrepareArkSteedSelfCall(call);
    __ Call(&entryLabel_);
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ RestoreStackPointerToFrameBottom(graph_);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfReferenceNotEqualVertex>(DeoptIfReferenceNotEqualVertex *guard)
{
    auto condition = EmitTaggedCompare(guard, Condition::NOT_EQUAL);
    BranchToEagerDeoptTarget(condition, guard, guard->GetDeoptType());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallBaseConstructorVertex>(CallBaseConstructorVertex *call)
{
    Label callConstructor;
    Label checkDone;
    ArkSteedRegister target = GetInputRegister(call, CallBaseConstructorVertex::TARGET_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratch = scope.Acquire();
    // The graph builder has already guaranteed the target is a base constructor
    // (the BranchIfBase split, with the BranchIfJSConstructorFunction guard or the
    // speculation identity deopt in the monomorphic shape before it) and produced
    // the bound this object, so unlike CallVertex no callee-type guards are needed;
    // only the compiled-code state stays runtime variable. Uncompiled supers
    // (builtin constructors, interpreted callees) take the generic [[Construct]]
    // fallback, which already returns a normalized result.
    __ JumpIfFunctionNotCompiled(target, &callConstructor);
    if (call->HasKnownExpectedParameterCount() && call->GetExpectedParameterCount() == call->GetActualArgc()) {
        EmitKnownArgsArkSteedCall(call, &checkDone);
    } else {
        EmitCallArkSteed(call, target, scratch, &checkDone);
    }
    __ Bind(&callConstructor);
    EmitCallConstructorGeneric(call, scratch);
    // Inline the base-variant result tail (what JSFunction::ConstructInternal and
    // the BaseConstructResultCheck stub implement for base targets): an explicit
    // EcmaObject return replaces this, any other value keeps thisObj. The only live
    // undefined path is the callee's explicit `return undefined` (the frontend
    // compiles a base constructor's implicit return as `lda a2; return`, i.e. this);
    // null and other primitives ride the same fallback, so the tree is a pure
    // select: no ctor read, no kind check, no cold path — it cannot throw. The raw
    // result sits in the result register; thisObj is read from its spill slot (the
    // calls clobber every register), so the fast path costs two tests and one
    // slot load on the fallback arm — no moves on the object arm.
    __ Bind(&checkDone);
    ArkSteedRegister result = GetResultRegister(call);
    const InstructionOperand &thisOperand =
        call->GetInputLocation(CallBaseConstructorVertex::THIS_INDEX)->GetOperand();
    ASSERT(thisOperand.IsAnyStackSlot());
    ArkSteedAssembler::MemoryOperand thisSlot = __ GetStackSlot(AllocatedState::Cast(thisOperand));
    Label notObject;
    Label exit;
    __ JumpIfNotTaggedHeapObject(result, &notObject);
    __ JumpIfNotEcmaObject(result, &notObject);
    __ Jump(&exit);  // result already holds the value
    __ Bind(&notObject);
    __ MoveRepr(MachineRepresentation::Tagged, result, thisSlot);
    __ Bind(&exit);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallDerivedConstructorVertex>(CallDerivedConstructorVertex *call)
{
    Label callConstructor;
    Label checkDone;
    ArkSteedRegister target = GetInputRegister(call, CallDerivedConstructorVertex::TARGET_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratch = scope.Acquire();
    // The graph builder has already guaranteed the target is a derived (or builtin)
    // constructor (the BranchIfBase split, with the BranchIfJSConstructorFunction
    // guard or the speculation identity deopt in the monomorphic shape before it)
    // and passed an undefined placeholder this (the callee's own super chain
    // re-initializes it), so unlike CallVertex no callee-type guards are needed;
    // only the compiled-code state stays runtime variable. Uncompiled supers take
    // the generic [[Construct]] fallback, which already returns a normalized result.
    __ JumpIfFunctionNotCompiled(target, &callConstructor);
    if (call->HasKnownExpectedParameterCount() && call->GetExpectedParameterCount() == call->GetActualArgc()) {
        EmitKnownArgsArkSteedCall(call, &checkDone);
    } else {
        EmitCallArkSteed(call, target, scratch, &checkDone);
    }
    __ Bind(&callConstructor);
    EmitCallConstructorGeneric(call, scratch);
    // Inline the derived-variant result tail: an explicit EcmaObject return passes
    // through, anything else throws. There is no undefined arm and no this fallback
    // because the frontend guarantees a derived constructor never returns undefined
    // across the call boundary (implicit returns and `return undefined` are
    // rewritten to `return this` in bytecode; the stricteq guard in explicit returns
    // only swaps undefined), so the only values reaching the throw arm are raw
    // primitives. The fast path is two tests and a jump; the cold arm throws.
    __ Bind(&checkDone);
    ArkSteedRegister result = GetResultRegister(call);
    Label notObject;
    Label exit;
    __ JumpIfNotTaggedHeapObject(result, &notObject);
    __ JumpIfNotEcmaObject(result, &notObject);
    __ Jump(&exit);  // result already holds the value
    __ Bind(&notObject);
    // Cold arm: throw TypeError. The throw runtime takes no JS arguments; the
    // exception dispatch matches the parked pc exactly, so this call site needs
    // its own lazy-deopt kind (an exception settlement skips the continuation
    // branch, and the derived variant carries no ctor/this sources anyway).
    int stackArgCount = PrepareRuntimeStubStackArguments(
        call, 0, static_cast<int>(RTSTUB_ID(ThrowNonConstructorException)));
    __ CallRuntime(RTSTUB_ID(ThrowNonConstructorException));
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(stackArgCount);
    __ Bind(&exit);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallBaseConstructorSpreadVertex>(
    CallBaseConstructorSpreadVertex *call)
{
    ArkSteedRegister target = GetInputRegister(call, CallBaseConstructorSpreadVertex::TARGET_INDEX);
    ArkSteedRegister array = GetInputRegister(call, CallBaseConstructorSpreadVertex::ARRAY_INDEX);
    Label callGeneric;
    Label checkDone;
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratch = scope.Acquire();
    ArkSteedRegister elements = scope.Acquire();
    ArkSteedRegister elementsLength = scope.Acquire();
    // Like the non-spread variants, the only branch-worthy callee state is the
    // compiled-code bit; uncompiled supers take the generic [[Construct]]
    // fallback below. The array passed BranchIfFastSpreadArray, so these two
    // plain field reads (the elements backing and the backing's own length —
    // the copy/fill/reservation source of both arms, like the interpreter's
    // argv buffer) must precede the branch: the generic arm consumes them too.
    // The JSArray length field (the argc source) is not kept live — the three
    // held registers plus the element copy's index/element pair already peak
    // at the five granted temporaries — so each arm reloads it at its argc-
    // slot write (nothing in between runs JS or moves the array). The runtime-sized slot reservations in both arms stay
    // unguarded (the other tiers' call sites check sp nowhere either), but are
    // bounded up front: the BranchIfFastSpreadArray admission rejects arrays
    // whose elements backing exceeds ArkSteedAssembler::MAX_FAST_SPREAD_ELEMENTS
    // to the runtime slow path, so the reservation tops out around
    // max(expectedArgc, cap) slots.
    __ LoadField(elements, array, static_cast<int32_t>(JSObject::ELEMENTS_OFFSET));
    __ LoadInt32Field(elementsLength, elements, static_cast<int32_t>(TaggedArray::LENGTH_OFFSET));
    __ JumpIfFunctionNotCompiled(target, &callGeneric);
    EmitCallArkSteedSpread(target, scratch, elements, elementsLength, call, &checkDone);
    __ Bind(&callGeneric);
    EmitCallConstructorSpreadGeneric(call, scratch, elements, elementsLength);
    __ Jump(&checkDone);
    // The base-variant result tail: identical to the non-spread variant (an
    // explicit EcmaObject return replaces this, any other value keeps thisObj
    // read from its spill slot).
    __ Bind(&checkDone);
    ArkSteedRegister result = GetResultRegister(call);
    const InstructionOperand &thisOperand =
        call->GetInputLocation(CallBaseConstructorSpreadVertex::THIS_INDEX)->GetOperand();
    ASSERT(thisOperand.IsAnyStackSlot());
    ArkSteedAssembler::MemoryOperand thisSlot = __ GetStackSlot(AllocatedState::Cast(thisOperand));
    Label notObject;
    Label exit;
    __ JumpIfNotTaggedHeapObject(result, &notObject);
    __ JumpIfNotEcmaObject(result, &notObject);
    __ Jump(&exit);  // result already holds the value
    __ Bind(&notObject);
    __ MoveRepr(MachineRepresentation::Tagged, result, thisSlot);
    __ Bind(&exit);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallDerivedConstructorSpreadVertex>(
    CallDerivedConstructorSpreadVertex *call)
{
    ArkSteedRegister target = GetInputRegister(call, CallDerivedConstructorSpreadVertex::TARGET_INDEX);
    ArkSteedRegister array = GetInputRegister(call, CallDerivedConstructorSpreadVertex::ARRAY_INDEX);
    Label callGeneric;
    Label checkDone;
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratch = scope.Acquire();
    ArkSteedRegister elements = scope.Acquire();
    ArkSteedRegister elementsLength = scope.Acquire();
    // Like the non-spread variants, the only branch-worthy callee state is the
    // compiled-code bit; uncompiled supers take the generic [[Construct]]
    // fallback below. The array passed BranchIfFastSpreadArray, so these two
    // plain field reads (the elements backing and the backing's own length —
    // the copy/fill/reservation source of both arms, like the interpreter's
    // argv buffer) must precede the branch: the generic arm consumes them too.
    // The JSArray length field (the argc source) is not kept live — the three
    // held registers plus the element copy's index/element pair already peak
    // at the five granted temporaries — so each arm reloads it at its argc-
    // slot write (nothing in between runs JS or moves the array). The runtime-sized slot reservations in both arms stay
    // unguarded (the other tiers' call sites check sp nowhere either), but are
    // bounded up front: the BranchIfFastSpreadArray admission rejects arrays
    // whose elements backing exceeds ArkSteedAssembler::MAX_FAST_SPREAD_ELEMENTS
    // to the runtime slow path, so the reservation tops out around
    // max(expectedArgc, cap) slots.
    __ LoadField(elements, array, static_cast<int32_t>(JSObject::ELEMENTS_OFFSET));
    __ LoadInt32Field(elementsLength, elements, static_cast<int32_t>(TaggedArray::LENGTH_OFFSET));
    __ JumpIfFunctionNotCompiled(target, &callGeneric);
    EmitCallArkSteedSpread(target, scratch, elements, elementsLength, call, &checkDone);
    __ Bind(&callGeneric);
    EmitCallConstructorSpreadGeneric(call, scratch, elements, elementsLength);
    __ Jump(&checkDone);
    // The derived-variant result tail: identical to the non-spread variant (an
    // explicit EcmaObject return passes through, anything else throws — the
    // frontend's no-undefined-across-the-boundary guarantee is
    // argument-delivery agnostic).
    __ Bind(&checkDone);
    ArkSteedRegister result = GetResultRegister(call);
    Label notObject;
    Label exit;
    __ JumpIfNotTaggedHeapObject(result, &notObject);
    __ JumpIfNotEcmaObject(result, &notObject);
    __ Jump(&exit);  // result already holds the value
    __ Bind(&notObject);
    // Cold arm: throw TypeError (see the non-spread variant for the lazy-deopt
    // kind rationale).
    int stackArgCount =
        PrepareRuntimeStubStackArguments(call, 0, static_cast<int>(RTSTUB_ID(ThrowNonConstructorException)));
    __ CallRuntime(RTSTUB_ID(ThrowNonConstructorException));
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(stackArgCount);
    __ Bind(&exit);
}

// Fast arm of the forward-all-args delivery: slot layout and mandatory slots
// mirror PrepareArkSteedSpreadCall, the user args come from the caller frame's
// own argument area by a pure slot copy (no holes, no undefined mapping), and
// the argc slot carries the full frame argc.
template <typename CallVertexT>
void ArkSteedCodeGenerator::PrepareArkSteedForwardAllArgsCall(CallVertexT *call, ArkSteedRegister target,
                                                              ArkSteedRegister scratch, ArkSteedRegister userArgc)
{
    ArkSteedRegister argc = GetInputRegister(call, CallVertexT::ARGC_INDEX);
    LoadSteedExpectedArgc(target, scratch);
    Label countDone;
    __ Compare(scratch, userArgc);
    __ JumpIf(Condition::GREATER_THAN, &countDone);
    __ Move(scratch, userArgc);
    __ Bind(&countDone);
    __ Add(scratch, STEED_CALL_FIXED_SLOTS + 1);
    __ And(scratch, static_cast<int32_t>(~1));

    __ ReserveCallArgSlots(scratch);

    // Steed-layout mandatory slots: target at CallVertex::TARGET_INDEX(0)+CALL_ARG1,
    // newTarget at 1+CALL_ARG1, this at 2+CALL_ARG1; input indices come from
    // CallVertexT (whose ARGC sits at index 3, after the mandatory prefix).
    StoreStubStackArgument(call, CallVertexT::TARGET_INDEX,
                           __ GetCallArgSlot(CallVertex::TARGET_INDEX + CALL_ARG1));
    StoreStubStackArgument(call, CallVertexT::NEW_TARGET_INDEX,
                           __ GetCallArgSlot(CallVertex::NEW_TARGET_INDEX + CALL_ARG1));
    StoreStubStackArgument(call, CallVertexT::THIS_INDEX,
                           __ GetCallArgSlot(CallVertex::THIS_INDEX + CALL_ARG1));

    // scratch = fillCount = reserved - (mandatory + 1) - userArgc; it stays live
    // across the copy as the undefined-fill counter.
    __ Sub(scratch, static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS + 1));
    __ Sub(scratch, userArgc);

    // First user-arg slot in the steed layout: argc + NUM_MANDATORY_JSFUNC_ARGS.
    __ CopyCallerArgsToCallArgSlots(userArgc, NUM_MANDATORY_JSFUNC_ARGS + 1);

    // Optional-arg fill: lastIndex = userArgc + mandatory + fillCount (the
    // pre-summed slot index the fill helper counts down from).
    __ Add(userArgc, static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS));
    __ Add(userArgc, scratch);
    __ PushUndefinedForSteedSpreadCall(scratch, userArgc);

    // The real argc: the full frame argc (user args + mandatory).
    __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(CALL_ARG0), argc);
}

template <typename CallVertexT>
void ArkSteedCodeGenerator::EmitCallArkSteedForwardAllArgs(ArkSteedRegister target, ArkSteedRegister scratch,
                                                           ArkSteedRegister userArgc, CallVertexT *call, Label *exit)
{
    PrepareArkSteedForwardAllArgsCall(call, target, scratch, userArgc);
    {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister codeEntry = scope.AcquireScratch();
        __ PrepareSteedCalleeContext(target, codeEntry);
        __ Call(codeEntry);
        if (HasLazyDeoptSafepoint(call)) {
            EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
        } else {
            safepointBuilder_->DefineSafepoint(__ GetPcOffset());
        }
    }
    __ RestoreStackPointerToFrameBottom(graph_);
    __ Jump(exit);
}

// Runtime-argc variant of the generic [[Construct]] fallback: the JSCallNew
// trampoline layout ([argc][argv][target][newTarget][this][args]) with the full
// frame argc in the argc slot and the caller-frame arguments copied into the
// user-arg slots. Mirrors EmitCallConstructorSpreadGeneric.
template <typename CallVertexT>
void ArkSteedCodeGenerator::EmitCallConstructorForwardAllArgsGeneric(CallVertexT *call, ArkSteedRegister scratch,
                                                                     ArkSteedRegister userArgc)
{
    ArkSteedRegister argc = GetInputRegister(call, CallVertexT::ARGC_INDEX);
    __ Move(scratch, userArgc);
    __ Add(scratch, static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS + CALL_ARG2 + 1));
    __ And(scratch, static_cast<int32_t>(~1));
    __ ReserveCallArgSlots(scratch);

    __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(CALL_ARG0), argc);
    __ Move(scratch, 0);
    __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(CALL_ARG1), scratch);

    StoreStubStackArgument(call, CallVertexT::TARGET_INDEX,
                           __ GetCallArgSlot(CallVertex::TARGET_INDEX + CALL_ARG2));
    StoreStubStackArgument(call, CallVertexT::NEW_TARGET_INDEX,
                           __ GetCallArgSlot(CallVertex::NEW_TARGET_INDEX + CALL_ARG2));
    StoreStubStackArgument(call, CallVertexT::THIS_INDEX,
                           __ GetCallArgSlot(CallVertex::THIS_INDEX + CALL_ARG2));

    // First user-arg slot in the trampoline layout: argc + argv + mandatory.
    constexpr int32_t trampolineFirstUserArgSlot = NUM_MANDATORY_JSFUNC_ARGS + CALL_ARG2;
    __ CopyCallerArgsToCallArgSlots(userArgc, trampolineFirstUserArgSlot);

    __ CallTrampoline(RTSTUB_ID(JSCallNew));
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    // The trampoline clobbers every caller-saved register, so the slot count
    // cannot be re-derived from userArgc after the call; the reservation is
    // dead here, restore the frame bottom instead (as the steed-call arm does).
    __ RestoreStackPointerToFrameBottom(graph_);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallBaseConstructorForwardAllArgsVertex>(
    CallBaseConstructorForwardAllArgsVertex *call)
{
    ArkSteedRegister target = GetInputRegister(call, CallBaseConstructorForwardAllArgsVertex::TARGET_INDEX);
    Label callGeneric;
    Label checkDone;
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratch = scope.Acquire();
    ArkSteedRegister userArgc = scope.Acquire();
    // The frame argc includes the mandatory arguments, so derive the user count
    // before the branch — both arms consume it (reservation formula, copy loop,
    // undefined fill). Like the spread variants, the only branch-worthy callee
    // state is the compiled-code bit: uncompiled supers take the generic
    // [[Construct]] fallback below, and the runtime-sized slot reservations in
    // both arms stay unguarded, bounded up front by the caller frame's own argc.
    ArkSteedRegister argc = GetInputRegister(call, CallBaseConstructorForwardAllArgsVertex::ARGC_INDEX);
    __ Move(userArgc, argc);
    __ Sub(userArgc, static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS));
    __ JumpIfFunctionNotCompiled(target, &callGeneric);
    EmitCallArkSteedForwardAllArgs(target, scratch, userArgc, call, &checkDone);
    __ Bind(&callGeneric);
    EmitCallConstructorForwardAllArgsGeneric(call, scratch, userArgc);
    __ Jump(&checkDone);
    // The base-variant result tail: identical to the non-spread and spread
    // variants (an explicit EcmaObject return replaces this, any other value
    // keeps thisObj read from its spill slot).
    __ Bind(&checkDone);
    ArkSteedRegister result = GetResultRegister(call);
    const InstructionOperand &thisOperand =
        call->GetInputLocation(CallBaseConstructorForwardAllArgsVertex::THIS_INDEX)->GetOperand();
    ASSERT(thisOperand.IsAnyStackSlot());
    ArkSteedAssembler::MemoryOperand thisSlot = __ GetStackSlot(AllocatedState::Cast(thisOperand));
    Label notObject;
    Label exit;
    __ JumpIfNotTaggedHeapObject(result, &notObject);
    __ JumpIfNotEcmaObject(result, &notObject);
    __ Jump(&exit);  // result already holds the value
    __ Bind(&notObject);
    __ MoveRepr(MachineRepresentation::Tagged, result, thisSlot);
    __ Bind(&exit);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallDerivedConstructorForwardAllArgsVertex>(
    CallDerivedConstructorForwardAllArgsVertex *call)
{
    ArkSteedRegister target = GetInputRegister(call, CallDerivedConstructorForwardAllArgsVertex::TARGET_INDEX);
    Label callGeneric;
    Label checkDone;
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratch = scope.Acquire();
    ArkSteedRegister userArgc = scope.Acquire();
    // The frame argc includes the mandatory arguments, so derive the user count
    // before the branch — both arms consume it (reservation formula, copy loop,
    // undefined fill). Like the spread variants, the only branch-worthy callee
    // state is the compiled-code bit: uncompiled supers take the generic
    // [[Construct]] fallback below, and the runtime-sized slot reservations in
    // both arms stay unguarded, bounded up front by the caller frame's own argc.
    ArkSteedRegister argc = GetInputRegister(call, CallDerivedConstructorForwardAllArgsVertex::ARGC_INDEX);
    __ Move(userArgc, argc);
    __ Sub(userArgc, static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS));
    __ JumpIfFunctionNotCompiled(target, &callGeneric);
    EmitCallArkSteedForwardAllArgs(target, scratch, userArgc, call, &checkDone);
    __ Bind(&callGeneric);
    EmitCallConstructorForwardAllArgsGeneric(call, scratch, userArgc);
    __ Jump(&checkDone);
    // The derived-variant result tail: identical to the non-spread and spread
    // variants (an explicit EcmaObject return passes through, anything else
    // throws — the frontend's no-undefined-across-the-boundary guarantee is
    // argument-delivery agnostic).
    __ Bind(&checkDone);
    ArkSteedRegister result = GetResultRegister(call);
    Label notObject;
    Label exit;
    __ JumpIfNotTaggedHeapObject(result, &notObject);
    __ JumpIfNotEcmaObject(result, &notObject);
    __ Jump(&exit);  // result already holds the value
    __ Bind(&notObject);
    // Cold arm: throw TypeError (the same lazy-deopt kind rationale as the
    // other derived variants).
    int stackArgCount = PrepareRuntimeStubStackArguments(
        call, 0, static_cast<int>(RTSTUB_ID(ThrowNonConstructorException)));
    __ CallRuntime(RTSTUB_ID(ThrowNonConstructorException));
    if (HasLazyDeoptSafepoint(call)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, call);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(stackArgCount);
    __ Bind(&exit);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallKnownJSFunctionVertex>(CallKnownJSFunctionVertex *call)
{
    Label callGeneric;
    Label exit;
    ArkSteedRegister target = GetInputRegister(call, CallKnownJSFunctionVertex::TARGET_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratch = scope.Acquire();
    __ JumpIfFunctionNotCompiled(target, &callGeneric);
    EmitCallKnownArkSteed(call, target, &exit);
    __ Bind(&callGeneric);
    EmitCallGeneric(call, scratch);
    __ Bind(&exit);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfHClassMismatchVertex>(DeoptIfHClassMismatchVertex *checkHClass)
{
    ASSERT(safepointBuilder_ != nullptr);
    auto receiver = GetInputRegister(checkHClass, DeoptIfHClassMismatchVertex::RECEIVER_INDEX);
    auto *deopt = RecordEagerDeoptTarget(checkHClass, kungfu::DeoptType::KEYMISSMATCH);
    __ CheckHClass(receiver, checkHClass->GetExpectedHClassHandleIndex(), deopt);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfHClassNotInVertex>(DeoptIfHClassNotInVertex *checkHClass)
{
    ASSERT(safepointBuilder_ != nullptr);
    ArkSteedRegister receiver = GetInputRegister(checkHClass, DeoptIfHClassNotInVertex::RECEIVER_INDEX);
    Label *deopt = RecordEagerDeoptTarget(checkHClass, kungfu::DeoptType::KEYMISSMATCH);
    const auto &expected = checkHClass->GetExpectedHClassHandleIndices();
    __ CheckHClassIn(receiver, expected.data(), static_cast<uint32_t>(expected.size()), deopt);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfPrototypeChangedVertex>(
    DeoptIfPrototypeChangedVertex *checkPrototype)
{
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister current = scope.Acquire();
    ArkSteedRegister scratch = scope.Acquire();
    ArkSteedRegister receiver = GetInputRegister(checkPrototype, DeoptIfPrototypeChangedVertex::RECEIVER_INDEX);
    Label protoMarkerDeopt;
    Label prototypeHClassDeopt;
    Label pass;

    auto loadHClassAddress = [this](ArkSteedRegister dst, ArkSteedRegister object) {
        __ LoadHClassFromObject(dst, object);
    };

    if (checkPrototype->ShouldCheckNotPrototype()) {
        loadHClassAddress(current, receiver);
        __ LoadInt32Field(current, current, static_cast<int32_t>(JSHClass::BIT_FIELD_OFFSET));
        constexpr int32_t isPrototypeMask = 1U << JSHClass::IsPrototypeBit::START_BIT;
        __ AndSetZeroCondition(current, isPrototypeMask);
        __ JumpIf(Condition::NOT_EQUAL, &prototypeHClassDeopt);
    }

    if (checkPrototype->ShouldCheckProtoChangeMarker()) {
        loadHClassAddress(current, receiver);
        __ LoadField(current, current, static_cast<int32_t>(JSHClass::PROTOTYPE_OFFSET));
        __ Move(scratch, current);
        __ And(scratch, static_cast<int64_t>(JSTaggedValue::TAG_HEAPOBJECT_MASK));
        __ Compare(scratch, 0);
        __ JumpIf(Condition::NOT_EQUAL, &protoMarkerDeopt);

        loadHClassAddress(current, current);
        __ LoadField(current, current, static_cast<int32_t>(JSHClass::PROTO_CHANGE_MARKER_OFFSET));
        __ Move(scratch, current);
        __ And(scratch, static_cast<int64_t>(JSTaggedValue::TAG_HEAPOBJECT_MASK));
        __ Compare(scratch, 0);
        __ JumpIf(Condition::NOT_EQUAL, &protoMarkerDeopt);

        __ LoadInt32Field(current, current, static_cast<int32_t>(ProtoChangeMarker::BIT_FIELD_OFFSET));
        constexpr int32_t invalidatingChangeMask =
            (1U << (ProtoChangeMarker::HAS_CHANGED_BITS - 1U)) |
            (1U << ProtoChangeMarker::AccessorHasChangedBits::START_BIT);
        __ AndSetZeroCondition(current, invalidatingChangeMask);
        __ JumpIf(Condition::NOT_EQUAL, &protoMarkerDeopt);
    }
    __ Jump(&pass);

    if (checkPrototype->ShouldCheckProtoChangeMarker()) {
        __ Bind(&protoMarkerDeopt);
        EmitEagerDeoptExit(checkPrototype, kungfu::DeoptType::PROTOTYPECHANGED2);
    }
    if (checkPrototype->ShouldCheckNotPrototype()) {
        __ Bind(&prototypeHClassDeopt);
        EmitEagerDeoptExit(checkPrototype, kungfu::DeoptType::PROTOTYPECHANGED3);
    }
    __ Bind(&pass);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfTaggedConditionVertex>(
    DeoptIfTaggedConditionVertex *check)
{
    // Known-call guards (target and method identity checks) deopt with
    // NOTCALLTARGETHEAPOBJECT; mark them so the code comments show where an
    // inlined call is protected.
    if (check->GetDeoptType() == kungfu::DeoptType::NOTCALLTARGETHEAPOBJECT) {
        RecordComment("EagerInline guard");
    }
    auto condition = EmitTaggedCompare(check, check->GetCondition());
    BranchToEagerDeoptTarget(condition, check, check->GetDeoptType());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfInt32ConditionVertex>(DeoptIfInt32ConditionVertex *check)
{
    EmitInt32Branch(check, check->GetCondition(), RecordEagerDeoptTarget(check, check->GetDeoptType()));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfFloat64ConditionVertex>(
    DeoptIfFloat64ConditionVertex *check)
{
    auto left = GetInputDoubleRegister(check, DeoptIfFloat64ConditionVertex::LEFT_INDEX);
    auto right = GetInputDoubleRegister(check, DeoptIfFloat64ConditionVertex::RIGHT_INDEX);
    Label *deopt = RecordEagerDeoptTarget(check, check->GetDeoptType());
    Label done;
    __ CompareFloat64(left, right);
    BranchOnFloat64Compare(assembler_, check->GetCondition(), deopt, &done, false, true);
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfNotNumberVertex>(DeoptIfNotNumberVertex *check)
{
    auto value = GetInputRegister(check, DeoptIfNotNumberVertex::VALUE_INDEX);
    Label *deopt = RecordEagerDeoptTarget(check, kungfu::DeoptType::NOTNUMBER1);
    __ CheckTaggedNumber(value, deopt);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfNotBooleanVertex>(DeoptIfNotBooleanVertex *check)
{
    auto value = GetInputRegister(check, DeoptIfNotBooleanVertex::VALUE_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bits = scope.AcquireScratch();
    Label *deopt = RecordEagerDeoptTarget(check, kungfu::DeoptType::NOTBOOL1);
    // (value | 1) == VALUE_TRUE accepts exactly {VALUE_FALSE, VALUE_TRUE}: the
    // OR-immediate replaces the movabs+AND mask sequence and also rejects
    // internal sentinels (VALUE_EXCEPTION, VALUE_OPTIMIZED_OUT) that share the
    // boolean tag bits.
    static_assert((JSTaggedValue::VALUE_FALSE | 1ULL) == JSTaggedValue::VALUE_TRUE);
    __ Or(bits, value, int64_t {1});
    __ Compare(bits, static_cast<int32_t>(JSTaggedValue::VALUE_TRUE));
    __ JumpIf(Condition::NOT_EQUAL, deopt);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfNotBigIntVertex>(DeoptIfNotBigIntVertex *check)
{
    auto value = GetInputRegister(check, DeoptIfNotBigIntVertex::VALUE_INDEX);
    auto *deopt = RecordEagerDeoptTarget(check, kungfu::DeoptType::NOT_BIG_INT);
    __ JumpIfNotTaggedHeapObject(value, deopt);
    TemporaryRegisterScope scope(assembler_);
#if defined(PANDA_TARGET_ARM64)
    ArkSteedRegister scratch = scope.AcquireScratch();
#else
    ArkSteedRegister scratch = scope.Acquire();
#endif
    __ LoadObjectType(scratch, value);
    __ Compare(scratch, static_cast<int32_t>(JSType::BIGINT));
    __ JumpIf(Condition::NOT_EQUAL, deopt);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfNotUndefinedOrNullVertex>(
    DeoptIfNotUndefinedOrNullVertex *check)
{
    auto value = GetInputRegister(check, DeoptIfNotUndefinedOrNullVertex::VALUE_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bits = scope.AcquireScratch();
#if defined(PANDA_TARGET_AMD64)
    Label *deopt = RecordEagerDeoptTarget(check, kungfu::DeoptType::NOT_UNDEFINED_OR_NULL);
#else
    Label deoptLabel;
    Label *deopt = &deoptLabel;
#endif
    Label done;
    // (value | 1) == VALUE_NULL accepts exactly {VALUE_UNDEFINED, VALUE_NULL}:
    // the OR-immediate replaces the movabs+AND mask sequence and also rejects
    // internal sentinels (VALUE_EXCEPTION, VALUE_OPTIMIZED_OUT) that share the
    // special tag bits.
    __ Move(bits, value);
    __ Or(bits, 1);
    __ Compare(bits, static_cast<int32_t>(JSTaggedValue::VALUE_NULL));
    __ JumpIf(Condition::NOT_EQUAL, deopt);
#if !defined(PANDA_TARGET_AMD64)
    __ Jump(&done);
    __ Bind(deopt);
    EmitEagerDeoptExit(check, kungfu::DeoptType::NOT_UNDEFINED_OR_NULL);
#endif
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfNotHeapObjectVertex>(DeoptIfNotHeapObjectVertex *check)
{
    auto value = GetInputRegister(check, DeoptIfNotHeapObjectVertex::VALUE_INDEX);
#if defined(PANDA_TARGET_AMD64)
    Label *deopt = RecordEagerDeoptTarget(check, kungfu::DeoptType::NOTHEAPOBJECT1);
#else
    Label deoptLabel;
    Label *deopt = &deoptLabel;
#endif
    Label done;
    __ JumpIfNotTaggedHeapObject(value, deopt);
    __ Jump(&done);
#if !defined(PANDA_TARGET_AMD64)
    __ Bind(deopt);
    EmitEagerDeoptExit(check, kungfu::DeoptType::NOTHEAPOBJECT1);
#endif
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfNotJSHClassVertex>(DeoptIfNotJSHClassVertex *check)
{
    auto value = GetInputRegister(check, DeoptIfNotJSHClassVertex::VALUE_INDEX);
#if defined(PANDA_TARGET_AMD64)
    Label *deopt = RecordEagerDeoptTarget(check, check->GetDeoptType());
#else
    Label deoptLabel;
    Label *deopt = &deoptLabel;
#endif
    Label done;
    __ JumpIfNotStrongHeapObject(value, deopt);
    TemporaryRegisterScope scope(assembler_);
#if defined(PANDA_TARGET_ARM64)
    auto hclass = scope.AcquireScratch();
#else
    auto hclass = scope.Acquire();
#endif
    __ LoadHClassFromObject(hclass, value);
    __ LoadUint8Field(hclass, hclass, JSHClass::BIT_FIELD_OFFSET);
    __ Compare(hclass, static_cast<int32_t>(JSType::HCLASS));
    __ JumpIf(Condition::NOT_EQUAL, deopt);
    __ Jump(&done);
#if !defined(PANDA_TARGET_AMD64)
    __ Bind(deopt);
    EmitEagerDeoptExit(check, check->GetDeoptType());
#endif
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfArrayBufferDetachedVertex>(
    DeoptIfArrayBufferDetachedVertex *check)
{
    auto receiver = GetInputRegister(check, DeoptIfArrayBufferDetachedVertex::RECEIVER_INDEX);
    TemporaryRegisterScope scope(assembler_);
#if defined(PANDA_TARGET_ARM64)
    ArkSteedRegister scratch = scope.AcquireScratch();
#else
    ArkSteedRegister scratch = scope.Acquire();
#endif
    Label done;

    if (!OnHeap::IsNotOnHeap(check->GetOnHeapMode())) {
        LoadHClassBitField(assembler_, scratch, receiver);
        __ AndSetZeroCondition(scratch, static_cast<int64_t>(1U << JSHClass::IsOnHeap::START_BIT));
        __ JumpIf(Condition::NOT_EQUAL, &done);
    }

    __ LoadField(scratch, receiver, static_cast<int32_t>(JSTypedArray::VIEWED_ARRAY_BUFFER_OFFSET));
    __ LoadField(scratch, scratch, static_cast<int32_t>(JSArrayBuffer::DATA_OFFSET));
    __ Compare(scratch, static_cast<int64_t>(JSTaggedValue::VALUE_NULL));
    BranchToEagerDeoptTarget(Condition::EQUAL, check, kungfu::DeoptType::ARRAYBUFFERISDETACHED);
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfCOWElementsVertex>(DeoptIfCOWElementsVertex *check)
{
    auto elements = GetInputRegister(check, DeoptIfCOWElementsVertex::ELEMENTS_INDEX);
    TemporaryRegisterScope scope(assembler_);
#if defined(PANDA_TARGET_ARM64)
    ArkSteedRegister objectType = scope.AcquireScratch();
#else
    ArkSteedRegister objectType = scope.Acquire();
#endif
    __ LoadObjectType(objectType, elements);
    __ Compare(objectType, static_cast<int32_t>(JSType::TAGGED_ARRAY));
    __ JumpIf(Condition::NOT_EQUAL, RecordEagerDeoptTarget(check, kungfu::DeoptType::INCONSISTENTELEMENTSKIND));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DeoptIfElementsUnstableVertex>(
    DeoptIfElementsUnstableVertex *check)
{
    auto receiver = GetInputRegister(check, DeoptIfElementsUnstableVertex::RECEIVER_INDEX);
    auto *deopt = RecordEagerDeoptTarget(check, kungfu::DeoptType::NOTSARRAY2);
    __ CheckStableElements(receiver, deopt);
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<DeoptVertex>(DeoptVertex *deopt)
{
    EmitEagerDeoptExit(deopt, deopt->GetDeoptType());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<InitialValueVertex>(InitialValueVertex *initialValue)
{
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<ActualArgcVertex>(ActualArgcVertex *actualArgc)
{
    auto dst = GetResultRegister(actualArgc);
    __ LoadActualArgc(dst);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadActualArgumentVertex>(LoadActualArgumentVertex *load)
{
    auto dst = GetResultRegister(load);
    auto index = GetInputRegister(load, LoadActualArgumentVertex::INDEX_INDEX);
    TemporaryRegisterScope scope(assembler_);
    auto scratch = scope.Acquire();
    __ LoadActualArgument(dst, index, scratch);
}

// ========================================= Slow Value Opcode =========================================

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadGlueTaggedFieldVertex>(LoadGlueTaggedFieldVertex *loadField)
{
    auto dst = GetResultRegister(loadField);
    __ LoadField(dst, ArkSteedAssembler::GLUE_ROOT_REGISTER, loadField->GetOffset());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadGlueI32FieldVertex>(LoadGlueI32FieldVertex *loadField)
{
    auto dst = GetResultRegister(loadField);
    __ LoadField(dst, ArkSteedAssembler::GLUE_ROOT_REGISTER, loadField->GetOffset());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadTaggedFromAddressVertex>(LoadTaggedFromAddressVertex *loadField)
{
    auto dst = GetResultRegister(loadField);
    auto obj = GetInputRegister(loadField, LoadTaggedFromAddressVertex::OBJECT_INDEX);
    __ LoadField(dst, obj, loadField->GetOffset());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadI32FromAddressVertex>(LoadI32FromAddressVertex *loadField)
{
    auto dst = GetResultRegister(loadField);
    auto obj = GetInputRegister(loadField, LoadI32FromAddressVertex::OBJECT_INDEX);
    __ LoadField(dst, obj, loadField->GetOffset());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadI64FromAddressVertex>(LoadI64FromAddressVertex *loadField)
{
    auto dst = GetResultRegister(loadField);
    auto obj = GetInputRegister(loadField, LoadI64FromAddressVertex::OBJECT_INDEX);
    __ LoadField(dst, obj, loadField->GetOffset());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadF64FromAddressVertex>(LoadF64FromAddressVertex *loadField)
{
    auto dst = GetResultDoubleRegister(loadField);
    auto obj = GetInputRegister(loadField, LoadF64FromAddressVertex::OBJECT_INDEX);
    __ LoadFloat64(dst, ArkSteedAssembler::MemoryOperand(obj, loadField->GetOffset()));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadExceptionVertex>(LoadExceptionVertex *loadException)
{
    auto dst = GetResultRegister(loadException);
    __ LoadAndClearPendingException(dst, ArkSteedAssembler::GLUE_ROOT_REGISTER);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadTaggedFieldVertex>(LoadTaggedFieldVertex *loadField)
{
    auto dst = GetResultRegister(loadField);
    auto obj = GetInputRegister(loadField, LoadTaggedFieldVertex::OBJECT_INDEX);
    __ LoadField(dst, obj, loadField->GetOffset());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadInt32FieldVertex>(LoadInt32FieldVertex *loadField)
{
    auto dst = GetResultRegister(loadField);
    auto obj = GetInputRegister(loadField, LoadInt32FieldVertex::OBJECT_INDEX);
    __ LoadInt32Field(dst, obj, loadField->GetOffset());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadTaggedElementVertex>(LoadTaggedElementVertex *loadElement)
{
    auto dst = GetResultRegister(loadElement);
    auto elements = GetInputRegister(loadElement, LoadTaggedElementVertex::ELEMENTS_INDEX);
    auto index = TryGetInt32Constant(loadElement->GetInput(LoadTaggedElementVertex::INDEX_INDEX));
    auto offset = index ? ArkSteedAssembler::TryGetTaggedElementOffset(*index) : std::nullopt;
    if (offset) {
        __ LoadField(dst, elements, *offset);
    } else {
        __ LoadTaggedElement(dst, elements, GetInputRegister(loadElement, LoadTaggedElementVertex::INDEX_INDEX));
    }
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadSingleCharTableElementVertex>(
    LoadSingleCharTableElementVertex *loadElement)
{
    auto dst = GetResultRegister(loadElement);
    auto index = TryGetInt32Constant(loadElement->GetInput(LoadSingleCharTableElementVertex::CHAR_CODE_INDEX));
    auto offset = index ? ArkSteedAssembler::TryGetTaggedElementOffset(*index) : std::nullopt;
    TemporaryRegisterScope scope(assembler_);
    auto table = scope.Acquire();
    constexpr int32_t tableOffset = static_cast<int32_t>(ConstantIndex::SINGLE_CHAR_TABLE_INDEX) *
                                    static_cast<int32_t>(JSTaggedValue::TaggedTypeSize());
    __ LoadField(table, ArkSteedAssembler::GLUE_ROOT_REGISTER,
                 static_cast<int32_t>(JSThread::GlueData::GetGlobalConstOffset(false)));
    __ LoadField(table, table, tableOffset);
    if (offset) {
        __ LoadField(dst, table, *offset);
    } else {
        auto indexReg = GetInputRegister(loadElement, LoadSingleCharTableElementVertex::CHAR_CODE_INDEX);
        __ LoadTaggedElement(dst, table, indexReg);
    }
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadFunctionPrototypeVertex>(
    LoadFunctionPrototypeVertex *loadPrototype)
{
    auto dst = GetResultRegister(loadPrototype);
    auto function = GetInputRegister(loadPrototype, LoadFunctionPrototypeVertex::FUNCTION_INDEX);
    TemporaryRegisterScope scope(assembler_);
    auto scratch = scope.Acquire();
    Label done;
    __ LoadField(dst, function, JSFunction::PROTO_OR_DYNCLASS_OFFSET);
    __ JumpIfNotTaggedHeapObject(dst, scratch, &done);
    __ LoadObjectType(scratch, dst);
    __ Compare(scratch, static_cast<int32_t>(JSType::HCLASS));
    __ JumpIf(Condition::NOT_EQUAL, &done);
    __ LoadField(dst, dst, JSHClass::PROTOTYPE_OFFSET);
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadPrototypeFromNonJSProxyObjectVertex>(
    LoadPrototypeFromNonJSProxyObjectVertex *loadPrototype)
{
    auto dst = GetResultRegister(loadPrototype);
    auto obj = GetInputRegister(loadPrototype, LoadPrototypeFromNonJSProxyObjectVertex::OBJECT_INDEX);
    __ LoadHClassFromObject(dst, obj);
    __ LoadField(dst, dst, JSHClass::PROTOTYPE_OFFSET);
}

struct ArkSteedCodeGenerator::HasInPrototypeChainContext {
    HasInPrototypeChainVertex *walk;
    ArkSteedRegister current;
    ArkSteedRegister hClass;
    ArkSteedRegister typeBits;
    ArkSteedRegister depth;
    ArkSteedRegister expected;
    ArkSteedRegister result;
    Label loop;
    Label returnFalse;
    Label returnTrue;
    Label returnFallback;
    Label pass;
    Label *deopt;
};

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<HasInPrototypeChainVertex>(HasInPrototypeChainVertex *walk)
{
    ASSERT(safepointBuilder_ != nullptr);
    TemporaryRegisterScope scope(assembler_);
    HasInPrototypeChainContext context {
        .walk = walk,
        .current = scope.Acquire(),
        .hClass = scope.Acquire(),
        .typeBits = scope.Acquire(),
        .depth = GetInputRegister(walk, HasInPrototypeChainVertex::DEPTH_INDEX),
        .expected = GetInputRegister(walk, HasInPrototypeChainVertex::PROTOTYPE_INDEX),
        .result = GetResultRegister(walk),
        .deopt = nullptr,
    };
#if defined(PANDA_TARGET_AMD64)
    context.deopt = RecordEagerDeoptTarget(walk, kungfu::DeoptType::KEYMISSMATCH);
#else
    Label deoptLabel;
    context.deopt = &deoptLabel;
#endif

    ArkSteedRegister object = GetInputRegister(walk, HasInPrototypeChainVertex::OBJECT_INDEX);
    __ Move(context.current, object);
    __ Move(context.typeBits, context.current);
    __ And(context.typeBits, static_cast<int64_t>(JSTaggedValue::TAG_HEAPOBJECT_MASK));
    __ Compare(context.typeBits, 0);
    __ JumpIf(Condition::NOT_EQUAL, &context.returnFalse);
    EmitHasInPrototypeChainLoop(context);

    Label done;
    __ Bind(&context.returnTrue);
    __ Move(context.result, static_cast<int64_t>(JSTaggedValue::VALUE_TRUE));
    __ Jump(&done);
    __ Bind(&context.returnFalse);
    __ Move(context.result, static_cast<int64_t>(JSTaggedValue::VALUE_FALSE));
    __ Jump(&done);
    __ Bind(&context.returnFallback);
    __ Move(context.result, static_cast<int64_t>(JSTaggedValue::VALUE_HOLE));
    __ Bind(&done);
}

void ArkSteedCodeGenerator::EmitHasInPrototypeChainLoop(HasInPrototypeChainContext &context)
{
    constexpr int64_t MAX_INLINE_PROTO_DEPTH = 32;
    __ Bind(&context.loop);
    __ LoadField(context.hClass, context.current, TaggedObject::HCLASS_OFFSET);
    __ And(context.hClass, static_cast<int64_t>(TaggedStateWord::ADDRESS_MASK));
    __ LoadInt32Field(context.typeBits, context.hClass, static_cast<int32_t>(JSHClass::BIT_FIELD_OFFSET));
    __ And(context.typeBits, static_cast<int64_t>((1U << JSHClass::ObjectTypeBits::SIZE) - 1));
    __ Compare(context.typeBits, static_cast<int64_t>(JSType::JS_OBJECT));
    __ JumpIf(Condition::BELOW, &context.returnFalse);
    __ Sub(context.typeBits, static_cast<int64_t>(JSType::JS_OBJECT));
    __ Compare(context.typeBits, static_cast<int64_t>(JSType::JS_PROXY) - static_cast<int64_t>(JSType::JS_OBJECT));
    __ JumpIf(Condition::ABOVE, &context.returnFalse);
#if defined(PANDA_TARGET_AMD64)
    __ JumpIf(Condition::EQUAL, &context.returnFallback);
#else
    __ JumpIf(Condition::BELOW, &context.pass);
    __ Jump(&context.returnFallback);
    __ Bind(context.deopt);
    EmitEagerDeoptExit(context.walk, kungfu::DeoptType::KEYMISSMATCH);
    __ Bind(&context.pass);
#endif
    __ LoadField(context.result, context.hClass, JSHClass::PROTOTYPE_OFFSET);
    __ Compare(context.result, static_cast<int64_t>(JSTaggedValue::VALUE_NULL));
    __ JumpIf(Condition::EQUAL, &context.returnFalse);
    __ Compare(context.result, context.expected);
    __ JumpIf(Condition::EQUAL, &context.returnTrue);
    __ Move(context.current, context.result);
    __ Add(context.depth, 1);
    __ Compare(context.depth, MAX_INLINE_PROTO_DEPTH);
    __ JumpIf(Condition::ABOVE_OR_EQUAL, context.deopt);
    __ Jump(&context.loop);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadPrototypeHolderByHClassVertex>(
    LoadPrototypeHolderByHClassVertex *loadHolder)
{
    constexpr int RECEIVER_INDEX = static_cast<int>(LoadPrototypeHolderByHClassVertex::RECEIVER_INDEX);
    ASSERT(safepointBuilder_ != nullptr);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister currentHClass = scope.Acquire();
    ArkSteedRegister expectedHClass = scope.Acquire();
    ArkSteedRegister receiver = GetInputRegister(loadHolder, RECEIVER_INDEX);
    ArkSteedRegister holder = GetResultRegister(loadHolder);
    Label protoChanged;
    Label deopt;
    Label pass;

    __ LoadHClassFromObject(currentHClass, receiver);
    __ LoadField(holder, currentHClass, JSHClass::PROTOTYPE_OFFSET);

    __ Move(expectedHClass, static_cast<int64_t>(JSTaggedValue::VALUE_NULL));
    __ Compare(holder, expectedHClass);
    __ JumpIf(Condition::EQUAL, &deopt);
    __ LoadHClassFromObject(currentHClass, holder);
    __ LoadField(expectedHClass, currentHClass, JSHClass::PROTO_CHANGE_MARKER_OFFSET);
    __ Move(currentHClass, static_cast<int64_t>(JSTaggedValue::VALUE_NULL));
    __ Compare(expectedHClass, currentHClass);
    __ JumpIf(Condition::EQUAL, &protoChanged);
    __ And(expectedHClass, static_cast<int64_t>(TaggedStateWord::ADDRESS_MASK));
    __ LoadField(currentHClass, expectedHClass, ProtoChangeMarker::BIT_FIELD_OFFSET);
    __ AndSetZeroCondition(currentHClass, static_cast<int64_t>((1LLU << (ProtoChangeMarker::HAS_CHANGED_BITS - 1))));
    __ JumpIf(Condition::NOT_EQUAL, &protoChanged);

    for (uint32_t i = 0; i < loadHolder->GetHolderDepth(); ++i) {
        __ Move(expectedHClass, static_cast<int64_t>(JSTaggedValue::VALUE_NULL));
        __ Compare(holder, expectedHClass);
        __ JumpIf(Condition::EQUAL, &deopt);
        __ LoadHClassFromObject(currentHClass, holder);
        __ MoveEmbeddedTagged(expectedHClass, loadHolder->GetExpectedHClassHandleIndex(i));
        __ Compare(currentHClass, expectedHClass);
        __ JumpIf(Condition::NOT_EQUAL, &protoChanged);
        if (i + 1 < loadHolder->GetHolderDepth()) {
            __ LoadField(holder, currentHClass, JSHClass::PROTOTYPE_OFFSET);
        }
    }
    __ Jump(&pass);

    __ Bind(&protoChanged);
    EmitEagerDeoptExit(loadHolder, kungfu::DeoptType::PROTOTYPECHANGED2);

    __ Bind(&deopt);
    EmitEagerDeoptExit(loadHolder, kungfu::DeoptType::INCONSISTENTHCLASS2);
    __ Bind(&pass);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<ConvertHoleToUndefinedVertex>(
    ConvertHoleToUndefinedVertex *convert)
{
    auto dst = GetResultRegister(convert);
    auto value = GetInputRegister(convert, ConvertHoleToUndefinedVertex::VALUE_INDEX);
    Label done;
    if (dst != value) {
        __ Move(dst, value);
    }
    __ Compare(dst, static_cast<int64_t>(JSTaggedValue::Hole().GetRawData()));
    __ JumpIf(Condition::NOT_EQUAL, &done);
    __ Move(dst, static_cast<int64_t>(JSTaggedValue::VALUE_UNDEFINED));
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoadHClassAddressVertex>(LoadHClassAddressVertex *loadHClass)
{
    auto dst = GetResultRegister(loadHClass);
    auto object = GetInputRegister(loadHClass, LoadHClassAddressVertex::OBJECT_INDEX);
    __ LoadHClassFromObject(dst, object);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreTaggedToAddressVertex>(StoreTaggedToAddressVertex *storeField)
{
    auto addressBase = GetInputRegister(storeField, StoreTaggedToAddressVertex::OBJECT_INDEX);
    auto constant = TryGetTaggedConstant(storeField->GetInput(StoreTaggedToAddressVertex::VALUE_INDEX));
    if (constant && ArkSteedAssembler::CanStoreConstant(*constant)) {
        auto immediate = base::bit_cast<int32_t>(static_cast<uint32_t>(*constant));
        __ StoreField(immediate, addressBase, storeField->GetOffset());
    } else {
        auto value = GetInputRegister(storeField, StoreTaggedToAddressVertex::VALUE_INDEX);
        __ StoreField(value, addressBase, storeField->GetOffset());
    }
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreI32ToAddressVertex>(StoreI32ToAddressVertex *storeField)
{
    auto base = GetInputRegister(storeField, StoreI32ToAddressVertex::OBJECT_INDEX);
    auto constant = TryGetInt32Constant(storeField->GetInput(StoreI32ToAddressVertex::VALUE_INDEX));
    if (constant && ArkSteedAssembler::CanStoreConstant(*constant)) {
        __ StoreInt32Field(*constant, base, storeField->GetOffset());
    } else {
        auto value = GetInputRegister(storeField, StoreI32ToAddressVertex::VALUE_INDEX);
        __ StoreInt32Field(value, base, storeField->GetOffset());
    }
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<EnsureWritableElementsVertex>(EnsureWritableElementsVertex *ensure)
{
    ArkSteedRegister elements = GetInputRegister(ensure, EnsureWritableElementsVertex::ELEMENTS_INDEX);
    ArkSteedRegister object = GetInputRegister(ensure, EnsureWritableElementsVertex::OBJECT_INDEX);
    ASSERT(GetResultRegister(ensure) == elements);
    // RA rounds local tagged slots to odd and untagged slots to even, so the frame has no extra padding.
    ASSERT((graph_->GetTaggedStackSlots() & 1U) != 0);
    ASSERT((graph_->GetUntaggedStackSlots() & 1U) == 0);
    auto *copy = graph_->GetChunk()->New<DeferredCopyCOWElements>(
        object, elements, ensure->GetRegallocInfo()->GetDeferredRegisterSnapshot(), safepointBuilder_);
    deferredCode_.push_back(copy);

    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister objectType = scope.Acquire();
    __ LoadHClassFromObject(objectType, elements);
    __ LoadField(objectType, objectType, static_cast<int32_t>(JSHClass::BIT_FIELD_OFFSET));
    static_assert(JSHClass::ObjectTypeBits::START_BIT == 0);
    __ And(objectType, static_cast<int32_t>((1U << JSHClass::ObjectTypeBits::SIZE) - 1));
    __ Compare(objectType, static_cast<int32_t>(JSType::TAGGED_ARRAY));
    __ JumpIf(Condition::NOT_EQUAL, copy->GetEntryLabel());
    __ Bind(copy->GetReturnLabel());
}

void ArkSteedCodeGenerator::EmitGCSafepointPoll(Vertex *poll)
{
    ASSERT(safepointBuilder_ != nullptr);
    Label *pendingExceptionVeneer = GetReturnWithPendingExceptionVeneer();
    auto *deferred = graph_->GetChunk()->New<DeferredSafepointPoll>(
        poll->GetRegallocInfo()->GetDeferredRegisterSnapshot(), safepointBuilder_, pendingExceptionVeneer);
    deferredCode_.push_back(deferred);

    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratch = scope.AcquireScratch();
    // Note: The following implementation is aligned with AOT (SlowPathLowering::LowerCheckSafePoint(), etc.).
    // The interrupt vector's low byte is exactly CheckSafePointBit (bits 1-7 are unused),
    // so compare it directly against VM_NEED_SUSPENSION.
    __ LoadUint8Field(scratch, ArkSteedAssembler::GLUE_ROOT_REGISTER,
                      static_cast<int32_t>(JSThread::GlueData::GetInterruptVectorOffset(false)));
    __ Compare(scratch, static_cast<int32_t>(VmThreadControl::VM_NEED_SUSPENSION));
    __ JumpIf(Condition::EQUAL, deferred->GetEntryLabel());

    __ Bind(deferred->GetReturnLabel());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<MethodSafepointPollVertex>(
    MethodSafepointPollVertex *poll)
{
    {
        auto *stackOverflow = chunk_->New<DeferredStackOverflow>();
        deferredCode_.push_back(stackOverflow);

        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister scratch = scope.AcquireScratch();
        __ CheckStackOverflow(stackOverflow->GetEntryLabel(), scratch);
    }
    if (poll->PollsGC()) {
        EmitGCSafepointPoll(poll);
    }
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LoopSafepointPollVertex>(LoopSafepointPollVertex *poll)
{
    EmitGCSafepointPoll(poll);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreI64ToAddressVertex>(StoreI64ToAddressVertex *storeField)
{
    auto obj = GetInputRegister(storeField, StoreI64ToAddressVertex::OBJECT_INDEX);
    auto value = GetInputRegister(storeField, StoreI64ToAddressVertex::VALUE_INDEX);
    __ StoreField(value, obj, storeField->GetOffset());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreF64ToAddressVertex>(StoreF64ToAddressVertex *storeField)
{
    auto obj = GetInputRegister(storeField, StoreF64ToAddressVertex::OBJECT_INDEX);
    auto value = GetInputDoubleRegister(storeField, StoreF64ToAddressVertex::VALUE_INDEX);
    __ StoreFloat64(ArkSteedAssembler::MemoryOperand(obj, storeField->GetOffset()), value);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreTaggedFieldVertex>(StoreTaggedFieldVertex *storeField)
{
    auto addressBase = GetInputRegister(storeField, StoreTaggedFieldVertex::OBJECT_INDEX);
    auto constant = TryGetTaggedConstant(storeField->GetInput(StoreTaggedFieldVertex::VALUE_INDEX));
    if (constant && ArkSteedAssembler::CanStoreConstant(*constant)) {
        auto immediate = base::bit_cast<int32_t>(static_cast<uint32_t>(*constant));
        __ StoreField(immediate, addressBase, storeField->GetOffset());
    } else {
        auto value = GetInputRegister(storeField, StoreTaggedFieldVertex::VALUE_INDEX);
        __ StoreField(value, addressBase, storeField->GetOffset());
    }
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreTaggedFieldWithBarrierVertex>(
    StoreTaggedFieldWithBarrierVertex *storeField)
{
    auto object = GetInputRegister(storeField, StoreTaggedFieldWithBarrierVertex::OBJECT_INDEX);
    auto value = GetInputRegister(storeField, StoreTaggedFieldWithBarrierVertex::VALUE_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister objectRegionScratch = scope.Acquire();
    ArkSteedRegister valueRegionScratch = scope.Acquire();
    ASSERT(objectRegionScratch != valueRegionScratch);
    ArkSteedWriteBarrierEmitter(assembler_, graph_->GetChunk(), &deferredCode_,
                                storeField->GetRegallocInfo()->GetDeferredRegisterSnapshot())
        .StoreTaggedField(object, value, storeField->GetOffset(), ArkSteedWriteBarrierKind::GENERIC_BARRIER,
                          objectRegionScratch, valueRegionScratch, storeField->GetValueKind());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreTaggedElementVertex>(StoreTaggedElementVertex *store)
{
    auto elements = GetInputRegister(store, StoreTaggedElementVertex::OBJECT_INDEX);
    auto index = TryGetInt32Constant(store->GetInput(StoreTaggedElementVertex::INDEX_INDEX));
    auto offset = index ? ArkSteedAssembler::TryGetTaggedElementOffset(*index) : std::nullopt;
    auto bits = TryGetTaggedConstant(store->GetInput(StoreTaggedElementVertex::VALUE_INDEX));
    std::optional<int32_t> constant;
    if (bits && ArkSteedAssembler::CanStoreConstant(*bits)) {
        constant = base::bit_cast<int32_t>(static_cast<uint32_t>(*bits));
    }
    if (offset) {
        if (constant) {
            __ StoreField(*constant, elements, *offset);
        } else {
            __ StoreField(GetInputRegister(store, StoreTaggedElementVertex::VALUE_INDEX), elements, *offset);
        }
        return;
    }
    auto indexReg = GetInputRegister(store, StoreTaggedElementVertex::INDEX_INDEX);
#if defined(PANDA_TARGET_ARM64)
    TemporaryRegisterScope scope(assembler_);
    auto scratch = scope.Acquire();
    if (constant) {
        __ StoreTaggedElement(elements, indexReg, *constant, scratch);
    } else {
        auto value = GetInputRegister(store, StoreTaggedElementVertex::VALUE_INDEX);
        __ StoreTaggedElement(elements, indexReg, value, scratch);
    }
#else
    if (constant) {
        __ StoreTaggedElement(elements, indexReg, *constant);
    } else {
        __ StoreTaggedElement(elements, indexReg, GetInputRegister(store, StoreTaggedElementVertex::VALUE_INDEX));
    }
#endif
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreTaggedElementWithBarrierVertex>(
    StoreTaggedElementWithBarrierVertex *store)
{
    auto object = GetInputRegister(store, StoreTaggedElementWithBarrierVertex::OBJECT_INDEX);
    auto value = GetInputRegister(store, StoreTaggedElementWithBarrierVertex::VALUE_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister byteOffset = scope.AcquireSpecific(ArkSteedAssembler::GetParameterRegister(2));
    ArkSteedRegister tagScratch = scope.Acquire();
    ASSERT(tagScratch != byteOffset);
    auto constantIndex = TryGetInt32Constant(store->GetInput(StoreTaggedElementWithBarrierVertex::INDEX_INDEX));
    if (auto offset = ArkSteedAssembler::TryGetTaggedElementBarrierOffset(constantIndex)) {
        __ Move(byteOffset, *offset);
    } else {
        auto index = GetInputRegister(store, StoreTaggedElementWithBarrierVertex::INDEX_INDEX);
        __ ComputeTaggedElementByteOffset(byteOffset, index);
    }
    ArkSteedWriteBarrierEmitter(assembler_, graph_->GetChunk(), &deferredCode_,
                                store->GetRegallocInfo()->GetDeferredRegisterSnapshot())
        .StoreTaggedElement(object, byteOffset, value, tagScratch, store->GetValueKind());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreIntTypedArrayElementVertex>(
    StoreIntTypedArrayElementVertex *store)
{
    auto receiver = GetInputRegister(store, StoreIntTypedArrayElementVertex::RECEIVER_INDEX);
    auto value = GetInputRegister(store, StoreIntTypedArrayElementVertex::VALUE_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister data = scope.Acquire();
    OnHeapMode onHeapMode = store->GetOnHeapMode();
    ArkSteedRegister backingOffset = OnHeap::IsOnHeap(onHeapMode) ? data : scope.Acquire();
    BuildTypedArrayDataPointer(assembler_, receiver, onHeapMode, data, backingOffset);
    uint32_t shift = TypedArrayElementShift(store->GetType());
    auto constantIndex = TryGetInt32Constant(store->GetInput(StoreIntTypedArrayElementVertex::INDEX_INDEX));
    if (auto offset = ArkSteedAssembler::TryGetScaledElementOffset(constantIndex, shift)) {
        constexpr uint32_t ELEMENT_SHIFT_32_BIT = 2;
        switch (shift) {
            case 0:
                __ StoreInt8Field(value, data, *offset);
                return;
            case 1:
                __ StoreInt16Field(value, data, *offset);
                return;
            case ELEMENT_SHIFT_32_BIT:
                __ StoreInt32Field(value, data, *offset);
                return;
            default:
                UNREACHABLE();
        }
    }
    auto index = GetInputRegister(store, StoreIntTypedArrayElementVertex::INDEX_INDEX);
    __ StoreTypedArrayIntElement(value, data, index, store->GetType());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreFloatTypedArrayElementVertex>(
    StoreFloatTypedArrayElementVertex *store)
{
    auto receiver = GetInputRegister(store, StoreFloatTypedArrayElementVertex::RECEIVER_INDEX);
    auto value = GetInputDoubleRegister(store, StoreFloatTypedArrayElementVertex::VALUE_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister base = scope.Acquire();
    ArkSteedRegister byteOffset = scope.Acquire();
    OnHeapMode onHeapMode = store->GetOnHeapMode();
    ArkSteedRegister backingOffset = OnHeap::IsOnHeap(onHeapMode) ? base : scope.Acquire();
    int32_t offset = 0;
    auto constantIndex = TryGetInt32Constant(store->GetInput(StoreFloatTypedArrayElementVertex::INDEX_INDEX));
    auto immediate = ArkSteedAssembler::TryGetScaledElementOffset(
        constantIndex, TypedArrayElementShift(store->GetType()));
    if (immediate) {
        BuildTypedArrayDataPointer(assembler_, receiver, onHeapMode, base, backingOffset);
        offset = *immediate;
    } else {
        auto index = GetInputRegister(store, StoreFloatTypedArrayElementVertex::INDEX_INDEX);
        BuildTypedArrayElementAddress(assembler_, receiver, index, store->GetType(), onHeapMode, base, byteOffset,
                                      backingOffset);
    }
    ArkSteedDoubleRegister normalized = scope.AcquireDouble();
    CanonicalizeNaN(assembler_, value, normalized, byteOffset);
    if (store->GetType() == JSType::JS_FLOAT32_ARRAY) {
        __ StoreFloat32Field(normalized, normalized, base, offset);
        return;
    }
    ASSERT(store->GetType() == JSType::JS_FLOAT64_ARRAY);
    __ StoreFloat64Field(normalized, base, offset);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreSharedFieldWithBarrierVertex>(
    StoreSharedFieldWithBarrierVertex *storeField)
{
    auto object = GetInputRegister(storeField, StoreSharedFieldWithBarrierVertex::OBJECT_INDEX);
    auto value = GetInputRegister(storeField, StoreSharedFieldWithBarrierVertex::VALUE_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister objectRegionScratch = scope.Acquire();
    ArkSteedRegister valueRegionScratch = scope.Acquire();
    ASSERT(objectRegionScratch != valueRegionScratch);
    ArkSteedWriteBarrierEmitter(assembler_, graph_->GetChunk(), &deferredCode_,
                                storeField->GetRegallocInfo()->GetDeferredRegisterSnapshot())
        .StoreTaggedField(object, value, storeField->GetOffset(), ArkSteedWriteBarrierKind::SHARED_BARRIER,
                          objectRegionScratch, valueRegionScratch, storeField->GetValueKind());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<TransitionHClassWithBarrierVertex>(
    TransitionHClassWithBarrierVertex *transition)
{
    auto object = GetInputRegister(transition, TransitionHClassWithBarrierVertex::OBJECT_INDEX);
    auto hclass = GetInputRegister(transition, TransitionHClassWithBarrierVertex::HCLASS_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister objectRegionScratch = scope.Acquire();
    ArkSteedRegister hclassRegionScratch = scope.Acquire();
    ASSERT(objectRegionScratch != hclassRegionScratch);
    ArkSteedWriteBarrierEmitter(assembler_, graph_->GetChunk(), &deferredCode_,
                                transition->GetRegallocInfo()->GetDeferredRegisterSnapshot())
        .TransitionHClass(object, hclass, objectRegionScratch, hclassRegionScratch);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<PrepareSharedStoreFieldVertex>(
    PrepareSharedStoreFieldVertex *prepareField)
{
    uint64_t handlerInfo = prepareField->GetHandlerInfo();
    ASSERT(HandlerBase::IsStoreShared(handlerInfo));
    ASSERT(!HandlerBase::IsAccessor(handlerInfo));
    uint32_t fieldType = static_cast<uint32_t>(HandlerBase::GetFieldType(handlerInfo));
    auto value = GetInputRegister(prepareField, PrepareSharedStoreFieldVertex::VALUE_INDEX);
    auto result = GetResultRegister(prepareField);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratch = scope.Acquire();
    Label done;
    Label publishTreeString;
    Label typeMismatch;

    __ Move(result, value);
    __ LoadTaggedValue(scratch, JSTaggedValue::Undefined().GetRawData());
    __ Compare(value, scratch);
    __ JumpIf(Condition::EQUAL, &done);

    if ((fieldType & static_cast<uint32_t>(SharedFieldType::NUMBER)) != 0) {
        Label checkNext;
        __ Move(scratch, value);
        __ And(scratch, static_cast<int64_t>(JSTaggedValue::TAG_MARK));
        __ Compare(scratch, static_cast<int32_t>(JSTaggedValue::TAG_OBJECT));
        __ JumpIf(Condition::EQUAL, &checkNext);
        __ Jump(&done);
        __ Bind(&checkNext);
    }
    if ((fieldType & static_cast<uint32_t>(SharedFieldType::BOOLEAN)) != 0) {
        Label checkNext;
        __ Move(scratch, value);
        __ And(scratch, static_cast<int64_t>(JSTaggedValue::TAG_HEAPOBJECT_MASK));
        __ Compare(scratch, static_cast<int32_t>(JSTaggedValue::TAG_BOOLEAN_MASK));
        __ JumpIf(Condition::NOT_EQUAL, &checkNext);
        __ Jump(&done);
        __ Bind(&checkNext);
    }
    if ((fieldType & static_cast<uint32_t>(SharedFieldType::NULL_TYPE)) != 0) {
        __ LoadTaggedValue(scratch, JSTaggedValue::Null().GetRawData());
        __ Compare(value, scratch);
        __ JumpIf(Condition::EQUAL, &done);
    }
    if ((fieldType & static_cast<uint32_t>(SharedFieldType::UNDEFINED)) != 0) {
        __ LoadTaggedValue(scratch, JSTaggedValue::Undefined().GetRawData());
        __ Compare(value, scratch);
        __ JumpIf(Condition::EQUAL, &done);
    }
    if ((fieldType & static_cast<uint32_t>(SharedFieldType::STRING)) != 0) {
        Label checkNext;
        __ LoadTaggedValue(scratch, JSTaggedValue::Null().GetRawData());
        __ Compare(value, scratch);
        __ JumpIf(Condition::EQUAL, &done);
        __ Move(scratch, value);
        __ And(scratch, static_cast<int64_t>(JSTaggedValue::TAG_HEAPOBJECT_MASK));
        __ Compare(scratch, 0);
        __ JumpIf(Condition::NOT_EQUAL, &checkNext);
        __ LoadObjectType(scratch, value);
        __ Compare(scratch, static_cast<int32_t>(JSType::STRING_FIRST));
        __ JumpIf(Condition::LESS_THAN, &checkNext);
        __ Compare(scratch, static_cast<int32_t>(JSType::STRING_LAST));
        __ JumpIf(Condition::GREATER_THAN, &checkNext);
        __ Compare(scratch, static_cast<int32_t>(JSType::TREE_STRING));
        __ JumpIf(Condition::EQUAL, &publishTreeString);
        __ Jump(&done);
        __ Bind(&checkNext);
    }
    if ((fieldType & static_cast<uint32_t>(SharedFieldType::BIG_INT)) != 0) {
        Label checkNext;
        __ Move(scratch, value);
        __ And(scratch, static_cast<int64_t>(JSTaggedValue::TAG_HEAPOBJECT_MASK));
        __ Compare(scratch, 0);
        __ JumpIf(Condition::NOT_EQUAL, &checkNext);
        __ LoadObjectType(scratch, value);
        __ Compare(scratch, static_cast<int32_t>(JSType::BIGINT));
        __ JumpIf(Condition::EQUAL, &done);
        __ Bind(&checkNext);
    }
    if ((fieldType & static_cast<uint32_t>(SharedFieldType::SENDABLE)) != 0) {
        Label checkNext;
        __ LoadTaggedValue(scratch, JSTaggedValue::Null().GetRawData());
        __ Compare(value, scratch);
        __ JumpIf(Condition::EQUAL, &done);
        __ Move(scratch, value);
        __ And(scratch, static_cast<int64_t>(JSTaggedValue::TAG_HEAPOBJECT_MASK));
        __ Compare(scratch, 0);
        __ JumpIf(Condition::NOT_EQUAL, &checkNext);
        LoadHClassBitField(assembler_, scratch, value);
        __ AndSetZeroCondition(scratch, static_cast<int64_t>(1U << JSHClass::IsJSSharedBit::START_BIT));
        __ JumpIf(Condition::NOT_EQUAL, &done);
        __ Bind(&checkNext);
    }
    if (fieldType == static_cast<uint32_t>(SharedFieldType::NONE) ||
        (fieldType & static_cast<uint32_t>(SharedFieldType::GENERIC)) != 0) {
        Label checkShared;
        __ Move(scratch, value);
        __ And(scratch, static_cast<int64_t>(JSTaggedValue::TAG_HEAPOBJECT_MASK));
        __ Compare(scratch, 0);
        __ JumpIf(Condition::NOT_EQUAL, &done);
        __ Jump(&checkShared);
        __ Bind(&checkShared);
        LoadHClassBitField(assembler_, scratch, value);
        __ AndSetZeroCondition(scratch, static_cast<int64_t>(1U << JSHClass::IsJSSharedBit::START_BIT));
        __ JumpIf(Condition::NOT_EQUAL, &done);
    }

    __ Jump(&typeMismatch);

    __ Bind(&publishTreeString);
    int stackArgCount = PrepareRuntimeStubStackArguments(
        prepareField, 1, RTSTUB_ID(SlowSharedObjectStoreBarrier));
    __ CallRuntime(RTSTUB_ID(SlowSharedObjectStoreBarrier));
    if (HasLazyDeoptSafepoint(prepareField)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, prepareField);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(stackArgCount);
    __ Jump(&done);

    __ Bind(&typeMismatch);
    constexpr int32_t runtimeArgCount = 1;
    constexpr int32_t runtimeStackArgCount = runtimeArgCount + CALL_ARG2;
    constexpr int32_t reservedSlotCount = (runtimeStackArgCount + 1) & ~1;
    __ ReserveCallArgSlots(reservedSlotCount);
    __ Move(scratch, static_cast<int64_t>(RTSTUB_ID(ThrowTypeError)));
    __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(CALL_ARG0), scratch);
    __ Move(scratch, static_cast<int64_t>(runtimeArgCount));
    __ MoveRepr(MachineRepresentation::Word64, __ GetCallArgSlot(CALL_ARG1), scratch);
    __ LoadTaggedValue(
        scratch, JSTaggedValue(GET_MESSAGE_STRING_ID(SetTypeMismatchedSharedProperty)).GetRawData());
    __ MoveRepr(MachineRepresentation::Tagged, __ GetCallArgSlot(CALL_ARG2), scratch);
    __ CallRuntime(RTSTUB_ID(ThrowTypeError));
    if (HasLazyDeoptSafepoint(prepareField)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, prepareField);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(reservedSlotCount);
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreInt32FieldVertex>(StoreInt32FieldVertex *storeField)
{
    auto base = GetInputRegister(storeField, StoreInt32FieldVertex::STORE_TARGET_INDEX);
    auto constant = TryGetInt32Constant(storeField->GetInput(StoreInt32FieldVertex::VALUE_INDEX));
    if (constant && ArkSteedAssembler::CanStoreConstant(*constant)) {
        __ StoreInt32Field(*constant, base, storeField->GetOffset());
    } else {
        auto value = GetInputRegister(storeField, StoreInt32FieldVertex::VALUE_INDEX);
        __ StoreInt32Field(value, base, storeField->GetOffset());
    }
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreDoubleFieldVertex>(StoreDoubleFieldVertex *storeField)
{
    auto storeTarget = GetInputRegister(storeField, StoreDoubleFieldVertex::STORE_TARGET_INDEX);
    auto value = GetInputDoubleRegister(storeField, StoreDoubleFieldVertex::VALUE_INDEX);
    __ StoreFloat64Field(value, storeTarget, storeField->GetOffset());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreInt32FieldWithRepVertex>(
    StoreInt32FieldWithRepVertex *storeField)
{
    auto storeTarget = GetInputRegister(storeField, StoreInt32FieldWithRepVertex::STORE_TARGET_INDEX);
    auto value = GetInputRegister(storeField, StoreInt32FieldWithRepVertex::VALUE_INDEX);

    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister tag = scope.Acquire();
    ArkSteedRegister expectedTag = scope.Acquire();
    ASSERT(tag != expectedTag);
    __ Move(tag, value);
    __ Move(expectedTag, static_cast<uint64_t>(JSTaggedValue::TAG_MARK));
    __ And(tag, expectedTag);
    __ Move(expectedTag, static_cast<uint64_t>(JSTaggedValue::TAG_INT));
    __ Compare(tag, expectedTag);

    Label deopt;
    Label done;
    __ JumpIf(Condition::NOT_EQUAL, &deopt);
    __ StoreInt32Field(value, storeTarget, storeField->GetOffset());
    __ Jump(&done);

    __ Bind(&deopt);
    EmitEagerDeoptExit(storeField, kungfu::DeoptType::NOTINT1);
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreDoubleFieldWithRepVertex>(
    StoreDoubleFieldWithRepVertex *storeField)
{
    auto storeTarget = GetInputRegister(storeField, StoreDoubleFieldWithRepVertex::STORE_TARGET_INDEX);
    auto value = GetInputRegister(storeField, StoreDoubleFieldWithRepVertex::VALUE_INDEX);

    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister tag = scope.Acquire();
    ArkSteedRegister expectedTag = scope.Acquire();
    ASSERT(tag != expectedTag);
    __ Move(tag, value);
    __ Move(expectedTag, static_cast<uint64_t>(JSTaggedValue::TAG_MARK));
    __ And(tag, expectedTag);

    Label deopt;
    Label intValue;
    Label done;
    __ Move(expectedTag, static_cast<uint64_t>(JSTaggedValue::TAG_INT));
    __ Compare(tag, expectedTag);
    __ JumpIf(Condition::EQUAL, &intValue);
    __ Move(expectedTag, static_cast<uint64_t>(JSTaggedValue::TAG_OBJECT));
    __ Compare(tag, expectedTag);
    __ JumpIf(Condition::EQUAL, &deopt);

    __ Move(tag, value);
    __ Move(expectedTag, static_cast<uint64_t>(JSTaggedValue::DOUBLE_ENCODE_OFFSET));
    __ Sub(tag, expectedTag);
    __ StoreField(tag, storeTarget, storeField->GetOffset());
    __ Jump(&done);

    __ Bind(&intValue);
    {
        ArkSteedDoubleRegister doubleValue = scope.AcquireDoubleScratch();
        __ ConvertInt32ToDouble(doubleValue, value);
        __ StoreFloat64Field(doubleValue, storeTarget, storeField->GetOffset());
    }
    __ Jump(&done);

    __ Bind(&deopt);
    EmitEagerDeoptExit(storeField, kungfu::DeoptType::NOTNUMBER1);
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<EnsurePropertiesCapacityVertex>(
    EnsurePropertiesCapacityVertex *ensureCapacity)
{
    auto object = GetInputRegister(ensureCapacity, EnsurePropertiesCapacityVertex::OBJECT_INDEX);
    auto result = GetResultRegister(ensureCapacity);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister properties = scope.Acquire();
    ArkSteedRegister length = scope.Acquire();
    ASSERT(properties != object);
    ASSERT(length != object);
    ASSERT(properties != length);
    Label grow;
    Label done;

    __ LoadField(properties, object, JSObject::PROPERTIES_OFFSET);
    __ LoadField(length, properties, TaggedArray::LENGTH_OFFSET);
    __ And(length, static_cast<int64_t>(0xFFFFFFFF));
    __ Compare(length, ensureCapacity->GetFieldIndex());
    __ JumpIf(Condition::LESS_THAN_OR_EQUAL, &grow);
    __ Move(result, properties);
    __ Jump(&done);

    __ Bind(&grow);
    int stackArgCount = PrepareCommonStubStackArguments(ensureCapacity);
    __ CallCommonStub(kungfu::CommonStubCSigns::EnsurePropertiesCapacity);
    if (HasLazyDeoptSafepoint(ensureCapacity)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, ensureCapacity);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(stackArgCount);
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreTaggedFieldByHClassVertex>(
    StoreTaggedFieldByHClassVertex *storeByHClass)
{
    auto object = GetInputRegister(storeByHClass, StoreTaggedFieldByHClassVertex::OBJECT_INDEX);
    auto value = GetInputRegister(storeByHClass, StoreTaggedFieldByHClassVertex::VALUE_INDEX);
    ASSERT(!storeByHClass->GetCases().empty());
    std::vector<Label> caseLabels(storeByHClass->GetCases().size());
    Label deopt;
    Label done;
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister actualHClass = scope.Acquire();
    ArkSteedRegister expectedHClass = scope.Acquire();
    ArkSteedRegister valueRegionScratch = scope.Acquire();
    ASSERT(actualHClass != expectedHClass);
    ASSERT(actualHClass != valueRegionScratch);
    ASSERT(expectedHClass != valueRegionScratch);

    __ Move(actualHClass, object);
    __ Move(expectedHClass, static_cast<uint64_t>(JSTaggedValue::TAG_HEAPOBJECT_MASK));
    __ AndSetZeroCondition(actualHClass, expectedHClass);
    __ JumpIf(Condition::NOT_EQUAL, &deopt);

    __ LoadHClassFromObject(actualHClass, object);
    for (size_t i = 0; i < storeByHClass->GetCases().size(); ++i) {
        __ MoveEmbeddedTagged(expectedHClass, storeByHClass->GetCases()[i].expectedHClassHandleIndex);
        __ Compare(actualHClass, expectedHClass);
        __ JumpIf(Condition::EQUAL, &caseLabels[i]);
    }
    __ Jump(&deopt);

    __ Bind(&deopt);
    EmitEagerDeoptExit(storeByHClass, kungfu::DeoptType::KEYMISSMATCH);

    for (size_t i = 0; i < storeByHClass->GetCases().size(); ++i) {
        const auto &storeCase = storeByHClass->GetCases()[i];
        __ Bind(&caseLabels[i]);
        ArkSteedRegister storeTarget = object;
        if (storeCase.propertiesArray) {
            __ LoadField(actualHClass, object, JSObject::PROPERTIES_OFFSET);
            storeTarget = actualHClass;
        }
        ArkSteedWriteBarrierEmitter(assembler_, graph_->GetChunk(), &deferredCode_,
                                    storeByHClass->GetRegallocInfo()->GetDeferredRegisterSnapshot())
            .StoreTaggedField(storeTarget, value, storeCase.fieldOffset,
                              ArkSteedWriteBarrierKind::GENERIC_BARRIER, expectedHClass,
                              valueRegionScratch, storeByHClass->GetValueKind());
        __ Jump(&done);
    }
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StoreEnvSlotVertex>(StoreEnvSlotVertex *storeEnvSlot)
{
    auto env = GetInputRegister(storeEnvSlot, StoreEnvSlotVertex::ENV_INDEX);
    auto value = GetInputRegister(storeEnvSlot, StoreEnvSlotVertex::VALUE_INDEX);
    __ StoreField(value, env, storeEnvSlot->GetOffset());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<SetValueWithBarrierVertex>(
    SetValueWithBarrierVertex *setValueWithBarrier)
{
    auto value = GetInputRegister(setValueWithBarrier, SetValueWithBarrierVertex::VALUE_INDEX);
    Label done;
    {
        TemporaryRegisterScope scope(assembler_);
        ArkSteedRegister scratch = scope.AcquireScratch();
        __ Move(scratch, static_cast<int64_t>(JSTaggedValue::TAG_HEAPOBJECT_MASK));
        __ AndSetZeroCondition(scratch, value);
        __ JumpIf(Condition::NOT_ZERO, &done);
    }
    __ Move(ArkSteedAssembler::GetParameterRegister(2), static_cast<int64_t>(setValueWithBarrier->GetOffset()));
    __ CallCommonStub(kungfu::CommonStubCSigns::SetValueWithBarrier);
    safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    __ Bind(&done);
}

// ========================================= Non-Value Opcode =========================================

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<GapMoveVertex>(GapMoveVertex *gapMove)
{
    const AllocatedState &source = gapMove->GetSource();
    const AllocatedState &target = gapMove->GetTarget();
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratchGPR = scope.AcquireScratch();
    ArkSteedDoubleRegister scratchFPR = scope.AcquireDoubleScratch();
    ExecuteGapMove(target, source, &scratchGPR, &scratchFPR);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<ConstantGapMoveVertex>(ConstantGapMoveVertex *constGapMove)
{
    auto target = constGapMove->GetTarget();
    auto vertex = constGapMove->GetVertex();

    switch (vertex->GetOpcode()) {
        // clang-format off
#define CONST_GAP_CASE(Name)                                                                                     \
        case VertexOpcode::Name: {                                                                               \
            auto *v = vertex->Cast<Name##Vertex>();                                                              \
            ExecuteConstantMove(target, v);                                                                      \
            break;                                                                                               \
        }
        CONSTANT_VALUE_VERTEX_LIST(CONST_GAP_CASE)
#undef CONST_GAP_CASE
        // clang-format on
        default:
            UNREACHABLE();
    }
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32ToTaggedIntVertex>(I32ToTaggedIntVertex *toTaggedInt)
{
    auto dst = GetResultRegister(toTaggedInt);
    auto src = GetInputRegister(toTaggedInt, I32ToTaggedIntVertex::INPUT_INDEX);
    __ SignExtendInt32ToInt64(dst, src);
    __ Or(dst, static_cast<int64_t>(JSTaggedValue::TAG_INT));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<U32ToTaggedNumberVertex>(U32ToTaggedNumberVertex *convert)
{
    auto dst = GetResultRegister(convert);
    auto src = GetInputRegister(convert, U32ToTaggedNumberVertex::INPUT_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedDoubleRegister number = scope.AcquireDouble();
    Label asDouble;
    Label done;
    __ SignExtendInt32ToInt64(dst, src);
    __ Compare(dst, 0);
    __ JumpIf(Condition::LESS_THAN, &asDouble);
    __ Or(dst, static_cast<int64_t>(JSTaggedValue::TAG_INT));
    __ Jump(&done);
    __ Bind(&asDouble);
    __ Uint32ToFloat64(number, src);
    __ Move(dst, number);
    __ Add(dst, static_cast<int64_t>(JSTaggedValue::DOUBLE_ENCODE_OFFSET));
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I64ToTaggedIntVertex>(I64ToTaggedIntVertex *toTaggedInt)
{
    auto dst = GetResultRegister(toTaggedInt);
    auto src = GetInputRegister(toTaggedInt, I64ToTaggedIntVertex::INPUT_INDEX);
    if (dst != src) {
        __ Move(dst, src);
    }
    __ Or(dst, static_cast<int64_t>(JSTaggedValue::TAG_INT));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<TaggedToRawI64Vertex>(TaggedToRawI64Vertex *convert)
{
    ASSERT(GetResultRegister(convert) == GetInputRegister(convert, TaggedToRawI64Vertex::INPUT_INDEX));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I64AddVertex>(I64AddVertex *op)
{
    auto dst = GetResultRegister(op);
    auto left = GetInputRegister(op, I64AddVertex::LEFT_INDEX);
    auto right = GetInputRegister(op, I64AddVertex::RIGHT_INDEX);
    __ Add(dst, left, right);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I64SubVertex>(I64SubVertex *op)
{
    auto dst = GetResultRegister(op);
    auto left = GetInputRegister(op, I64SubVertex::LEFT_INDEX);
    auto right = GetInputRegister(op, I64SubVertex::RIGHT_INDEX);
    __ Sub(dst, left, right);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I64ShiftLeftVertex>(I64ShiftLeftVertex *op)
{
    auto dst = GetResultRegister(op);
    auto input = GetInputRegister(op, I64ShiftLeftVertex::INPUT_INDEX);
    __ ShiftLeft(dst, input, op->GetShift());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I64ShiftRightLogicalVertex>(I64ShiftRightLogicalVertex *op)
{
    auto dst = GetResultRegister(op);
    auto input = GetInputRegister(op, I64ShiftRightLogicalVertex::INPUT_INDEX);
    __ ShiftRightLogical(dst, input, op->GetShift());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I64BitwiseBinaryVertex>(I64BitwiseBinaryVertex *op)
{
    auto dst = GetResultRegister(op);
    uint32_t sourceIndex = I64BitwiseBinaryVertex::LEFT_INDEX;
    auto constant = TryGetInt64Constant(op->GetInput(I64BitwiseBinaryVertex::RIGHT_INDEX));
    if (!constant || !ArkSteedAssembler::CanUseLogicalImmediate(static_cast<uint64_t>(*constant))) {
        constant = TryGetInt64Constant(op->GetInput(I64BitwiseBinaryVertex::LEFT_INDEX));
        sourceIndex = I64BitwiseBinaryVertex::RIGHT_INDEX;
    }
    if (constant && ArkSteedAssembler::CanUseLogicalImmediate(static_cast<uint64_t>(*constant))) {
        auto src = GetInputRegister(op, sourceIndex);
        switch (op->GetKind()) {
            case IntBitwiseKind::BITWISE_AND:
                __ And(dst, src, *constant);
                return;
            case IntBitwiseKind::BITWISE_OR:
                __ Or(dst, src, *constant);
                return;
            default:
                UNREACHABLE();
        }
    }
    auto left = GetInputRegister(op, I64BitwiseBinaryVertex::LEFT_INDEX);
    auto right = GetInputRegister(op, I64BitwiseBinaryVertex::RIGHT_INDEX);
    switch (op->GetKind()) {
        case IntBitwiseKind::BITWISE_AND:
            __ And(dst, left, right);
            break;
        case IntBitwiseKind::BITWISE_OR:
            __ Or(dst, left, right);
            break;
        default:
            UNREACHABLE();
    }
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<TaggedIntToI32Vertex>(TaggedIntToI32Vertex *convert)
{
    auto dst = GetResultRegister(convert);
    auto src = GetInputRegister(convert, TaggedIntToI32Vertex::INPUT_INDEX);
    __ SignExtendInt32ToInt64(dst, src);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CheckedTaggedIntToI32Vertex>(CheckedTaggedIntToI32Vertex *convert)
{
    auto dst = GetResultRegister(convert);
    auto src = GetInputRegister(convert, CheckedTaggedIntToI32Vertex::INPUT_INDEX);
    TemporaryRegisterScope scope(assembler_);
#if defined(PANDA_TARGET_ARM64)
    ArkSteedRegister scratch = scope.AcquireScratch();
#else
    ArkSteedRegister scratch = scope.Acquire();
#endif
    __ JumpIfNotTaggedInt(src, scratch, RecordEagerDeoptTarget(convert, kungfu::DeoptType::NOTINT1));
    __ SignExtendInt32ToInt64(dst, src);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CheckedTaggedStringVertex>(CheckedTaggedStringVertex *check)
{
    auto value = GetInputRegister(check, CheckedTaggedStringVertex::INPUT_INDEX);
    ASSERT(GetResultRegister(check) == value);

    Label *deopt = RecordEagerDeoptTarget(check, kungfu::DeoptType::NOTSTRING1);
    __ JumpIfNotTaggedHeapObject(value, deopt);

    TemporaryRegisterScope scope(assembler_);
#if defined(PANDA_TARGET_ARM64)
    ArkSteedRegister scratch = scope.AcquireScratch();
#else
    ArkSteedRegister scratch = scope.Acquire();
#endif
    static_assert(static_cast<uint32_t>(JSType::STRING_LAST) >= static_cast<uint32_t>(JSType::STRING_FIRST));
    constexpr int32_t STRING_TYPE_FIRST = static_cast<int32_t>(JSType::STRING_FIRST);
    constexpr int32_t STRING_TYPE_SPAN = static_cast<int32_t>(JSType::STRING_LAST) - STRING_TYPE_FIRST;
    __ LoadObjectType(scratch, value);
    __ Sub(scratch, STRING_TYPE_FIRST);
    __ Compare(scratch, STRING_TYPE_SPAN);
    __ JumpIf(Condition::ABOVE, deopt);
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfTaggedNumberVertex>(BranchIfTaggedNumberVertex *jumpIf)
{
    auto value = GetInputRegister(jumpIf, BranchIfTaggedNumberVertex::VALUE_INDEX);
    Label *ifTrue = jumpIf->IfTrue()->GetLabel();
    Label *ifFalse = jumpIf->IfFalse()->GetLabel();

    __ TestTaggedNumber(value);
    __ Branch(Condition::NOT_EQUAL, ifTrue, IsNextBlockInLayout(jumpIf->IfTrue()), ifFalse,
              IsNextBlockInLayout(jumpIf->IfFalse()));
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfTaggedBooleanVertex>(BranchIfTaggedBooleanVertex *jumpIf)
{
    auto value = GetInputRegister(jumpIf, BranchIfTaggedBooleanVertex::VALUE_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bits = scope.AcquireScratch();
    static_assert((JSTaggedValue::VALUE_FALSE | 1ULL) == JSTaggedValue::VALUE_TRUE);
    __ Or(bits, value, int64_t {1});
    __ Compare(bits, static_cast<int32_t>(JSTaggedValue::VALUE_TRUE));
    __ JumpIf(Condition::EQUAL, jumpIf->IfTrue()->GetLabel());
    __ Jump(jumpIf->IfFalse()->GetLabel());
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfTaggedStringVertex>(BranchIfTaggedStringVertex *jumpIf)
{
    auto value = GetInputRegister(jumpIf, BranchIfTaggedStringVertex::VALUE_INDEX);
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    __ JumpIfNotTaggedHeapObject(value, ifFalse->GetLabel());

    TemporaryRegisterScope scope(assembler_);
#if defined(PANDA_TARGET_ARM64)
    ArkSteedRegister scratch = scope.AcquireScratch();
#else
    ArkSteedRegister scratch = scope.Acquire();
#endif
    static_assert(static_cast<uint32_t>(JSType::STRING_LAST) >= static_cast<uint32_t>(JSType::STRING_FIRST));
    constexpr int32_t STRING_TYPE_FIRST = static_cast<int32_t>(JSType::STRING_FIRST);
    constexpr int32_t STRING_TYPE_SPAN = static_cast<int32_t>(JSType::STRING_LAST) - STRING_TYPE_FIRST;
    __ LoadObjectType(scratch, value);
    __ Sub(scratch, STRING_TYPE_FIRST);
    __ Compare(scratch, STRING_TYPE_SPAN);
    __ JumpIf(Condition::ABOVE, ifFalse->GetLabel());
    __ Jump(ifTrue->GetLabel());
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfHClassInVertex>(BranchIfHClassInVertex *jumpIf)
{
    auto value = GetInputRegister(jumpIf, BranchIfHClassInVertex::VALUE_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister actualHClass = jumpIf->InputIsHClassAddress() ? value : scope.Acquire();
    ArkSteedRegister expectedHClass = scope.Acquire();
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();

    if (!jumpIf->InputIsHClassAddress()) {
        __ Move(actualHClass, value);
        __ Move(expectedHClass, static_cast<uint64_t>(JSTaggedValue::TAG_HEAPOBJECT_MASK));
        __ AndSetZeroCondition(actualHClass, expectedHClass);
        __ JumpIf(Condition::NOT_EQUAL, ifFalse->GetLabel());
        __ LoadHClassFromObject(actualHClass, value);
    }
    for (uint32_t i = 0; i < jumpIf->GetExpectedHClassCount(); ++i) {
        __ MoveEmbeddedTagged(expectedHClass, jumpIf->GetExpectedHClassHandleIndex(i));
        __ Compare(actualHClass, expectedHClass);
        __ JumpIf(Condition::EQUAL, ifTrue->GetLabel());
    }
    __ Jump(ifFalse->GetLabel());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32ConditionCheckVertex>(I32ConditionCheckVertex *check)
{
    auto dst = GetResultRegister(check);
    auto condition = EmitInt32Compare(check, check->GetCondition());
    EmitTaggedBooleanFromCondition(assembler_, dst, condition);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I64ConditionCheckVertex>(I64ConditionCheckVertex *check)
{
    auto dst = GetResultRegister(check);
    auto condition = EmitInt64Compare(check, check->GetCondition());
    EmitTaggedBooleanFromCondition(assembler_, dst, condition);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<F64ConditionCheckVertex>(F64ConditionCheckVertex *check)
{
    auto dst = GetResultRegister(check);
    auto left = GetInputDoubleRegister(check, F64ConditionCheckVertex::LEFT_INDEX);
    auto right = GetInputDoubleRegister(check, F64ConditionCheckVertex::RIGHT_INDEX);
    __ CompareFloat64(left, right);
    EmitTaggedBooleanFromFloat64Compare(assembler_, dst, check->GetCondition());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<Float64ToBooleanVertex>(Float64ToBooleanVertex *op)
{
    auto dst = GetResultRegister(op);
    auto src = GetInputDoubleRegister(op, Float64ToBooleanVertex::INPUT_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bits = scope.Acquire();
    __ Move(bits, src);
    EmitTaggedBooleanFromDoubleBits(assembler_, dst, bits, op->IsTrueIfNonZero());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<NumberToBooleanVertex>(NumberToBooleanVertex *op)
{
    auto dst = GetResultRegister(op);
    auto input = GetInputRegister(op, NumberToBooleanVertex::INPUT_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bits = scope.Acquire();
    ArkSteedRegister scratch = scope.Acquire();
    Label intCase;
    Label done;

    // NUMBER proves that the non-int arm is a tagged double.
    __ Move(bits, input);
    __ Move(scratch, JSTaggedValue::TAG_MARK);
    __ Word64And(bits, scratch);
    __ Compare(bits, scratch);
    __ JumpIf(Condition::EQUAL, &intCase);
    EmitTaggedBooleanFromTaggedDouble(assembler_, dst, input, bits, scratch, op->IsTrueIfNonZero());
    __ Jump(&done);
    __ Bind(&intCase);
    EmitTaggedBooleanFromTaggedInt(assembler_, dst, input, bits, op->IsTrueIfNonZero());
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DoubleToBooleanVertex>(DoubleToBooleanVertex *op)
{
    auto dst = GetResultRegister(op);
    auto input = GetInputRegister(op, DoubleToBooleanVertex::INPUT_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bits = scope.Acquire();
    ArkSteedRegister scratch = scope.Acquire();
    EmitTaggedBooleanFromTaggedDouble(assembler_, dst, input, bits, scratch, op->IsTrueIfNonZero());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StringToBooleanVertex>(StringToBooleanVertex *op)
{
    auto dst = GetResultRegister(op);
    auto input = GetInputRegister(op, StringToBooleanVertex::INPUT_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister length = scope.Acquire();
    __ LoadInt32Field(length, input, static_cast<int32_t>(BaseString::LENGTH_AND_FLAGS_OFFSET));
    __ ShiftRightLogical32(length, BaseString::LengthBits::START_BIT);
    __ CompareInt32(length, 0);
    EmitTaggedBooleanFromCondition(assembler_, dst, op->IsTrueIfNonZero() ? Condition::NOT_EQUAL : Condition::EQUAL);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<TaggedNumberToBooleanVertex>(TaggedNumberToBooleanVertex *op)
{
    auto dst = GetResultRegister(op);
    auto input = GetInputRegister(op, TaggedNumberToBooleanVertex::INPUT_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bits = scope.Acquire();
    ArkSteedRegister scratch = scope.Acquire();
    Label intCase;
    Label done;

    // The tag dispatch doubles as the NOTNUMBER1 guard, mirroring
    // CheckedNumberToF64Vertex: high16 == 0xFFFF is a TaggedInt, high16 == 0x0000
    // is a non-number and deopts, anything else is a TaggedDouble.
    __ Move(bits, input);
    __ Move(scratch, JSTaggedValue::TAG_MARK);
    __ Word64And(bits, scratch);
    __ Compare(bits, scratch);
    __ JumpIf(Condition::EQUAL, &intCase);
    __ Compare(bits, static_cast<int64_t>(JSTaggedValue::TAG_OBJECT));
    BranchToEagerDeoptTarget(Condition::EQUAL, op, kungfu::DeoptType::NOTNUMBER1);

    EmitTaggedBooleanFromTaggedDouble(assembler_, dst, input, bits, scratch, op->IsTrueIfNonZero());
    __ Jump(&done);

    __ Bind(&intCase);
    EmitTaggedBooleanFromTaggedInt(assembler_, dst, input, bits, op->IsTrueIfNonZero());

    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<TaggedDoubleToBooleanVertex>(TaggedDoubleToBooleanVertex *op)
{
    auto dst = GetResultRegister(op);
    auto input = GetInputRegister(op, TaggedDoubleToBooleanVertex::INPUT_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bits = scope.Acquire();
    ArkSteedRegister scratch = scope.Acquire();

    // The tag check is the NOTDOUBLE1 guard: high16 == 0xFFFF is a TaggedInt and
    // high16 == 0x0000 is a heap object - both deopt, anything else is a TaggedDouble.
    __ Move(bits, input);
    __ Move(scratch, JSTaggedValue::TAG_MARK);
    __ Word64And(bits, scratch);
    __ Compare(bits, scratch);
    BranchToEagerDeoptTarget(Condition::EQUAL, op, kungfu::DeoptType::NOTDOUBLE1);
    __ Compare(bits, static_cast<int64_t>(JSTaggedValue::TAG_OBJECT));
    BranchToEagerDeoptTarget(Condition::EQUAL, op, kungfu::DeoptType::NOTDOUBLE1);

    EmitTaggedBooleanFromTaggedDouble(assembler_, dst, input, bits, scratch, op->IsTrueIfNonZero());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<TaggedEqualVertex>(TaggedEqualVertex *op)
{
    auto dst = GetResultRegister(op);
    auto condition = EmitTaggedCompare(op, Condition::EQUAL);
    EmitTaggedBooleanFromCondition(assembler_, dst, condition);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<TaggedNotEqualVertex>(TaggedNotEqualVertex *op)
{
    auto dst = GetResultRegister(op);
    auto condition = EmitTaggedCompare(op, Condition::NOT_EQUAL);
    EmitTaggedBooleanFromCondition(assembler_, dst, condition);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<StringEqualVertex>(StringEqualVertex *op)
{
    auto dst = GetResultRegister(op);
    int stackArgCount = PrepareCommonStubStackArguments(op);
    __ CallCommonStub(kungfu::CommonStubCSigns::FastStringEqual);
    safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    __ FreeCallArgSlots(stackArgCount);
    static_assert((JSTaggedValue::VALUE_FALSE & 1ULL) == 0ULL &&
                  (JSTaggedValue::VALUE_FALSE | 1ULL) == JSTaggedValue::VALUE_TRUE);
    __ And(dst, 1);
    __ Or(dst, static_cast<int32_t>(JSTaggedValue::VALUE_FALSE));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32AddWithOverflowVertex>(I32AddWithOverflowVertex *op)
{
    EmitInt32Arithmetic(op, true, true);
    ASSERT(!EagerDeoptUsesRegister(op, GetResultRegister(op)));
    BranchToEagerDeoptTarget(Condition::OVERFLOWS, op, kungfu::DeoptType::INT32OVERFLOW1);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32SubWithOverflowVertex>(I32SubWithOverflowVertex *op)
{
    EmitInt32Arithmetic(op, false, true);
    ASSERT(!EagerDeoptUsesRegister(op, GetResultRegister(op)));
    BranchToEagerDeoptTarget(Condition::OVERFLOWS, op, kungfu::DeoptType::INT32OVERFLOW1);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32AddVertex>(I32AddVertex *op)
{
    EmitInt32Arithmetic(op, true, false);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32SubVertex>(I32SubVertex *op)
{
    EmitInt32Arithmetic(op, false, false);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32MulVertex>(I32MulVertex *op)
{
    auto dst = GetResultRegister(op);
    auto left = GetInputRegister(op, I32MulVertex::LEFT_INDEX);
    if (std::optional<int32_t> immediate = TryGetInt32Constant(op->GetInput(I32MulVertex::RIGHT_INDEX))) {
        __ Int32Mul(dst, left, *immediate);
        return;
    }
    auto right = GetInputRegister(op, I32MulVertex::RIGHT_INDEX);
    __ Int32Mul(dst, left, right);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32MulWithOverflowVertex>(I32MulWithOverflowVertex *op)
{
    auto dst = GetResultRegister(op);
    auto left = GetInputRegister(op, I32MulWithOverflowVertex::LEFT_INDEX);
    auto right = GetInputRegister(op, I32MulWithOverflowVertex::RIGHT_INDEX);

    ASSERT(!EagerDeoptUsesRegister(op, dst));
    auto *overflow = RecordEagerDeoptTarget(op, kungfu::DeoptType::INT32OVERFLOW1);
    auto *negativeZero = RecordEagerDeoptTarget(op, kungfu::DeoptType::PRODUCTISNEGATIVEZERO);
    __ Int32MulWithOverflow(dst, left, right, overflow, negativeZero);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32DivWithOverflowVertex>(I32DivWithOverflowVertex *op)
{
    auto dst = GetResultRegister(op);
    auto left = GetInputRegister(op, I32DivWithOverflowVertex::LEFT_INDEX);
    auto right = GetInputRegister(op, I32DivWithOverflowVertex::RIGHT_INDEX);

    auto *divideZero = RecordEagerDeoptTarget(op, kungfu::DeoptType::DIVZERO1);
    auto *overflow = RecordEagerDeoptTarget(op, kungfu::DeoptType::INT32OVERFLOW1);
    auto *notInt = RecordEagerDeoptTarget(op, kungfu::DeoptType::NOTINT5);
    auto *negativeZero = RecordEagerDeoptTarget(op, kungfu::DeoptType::DIVZERO2);
    __ CheckedInt32Div(dst, left, right, divideZero, overflow, notInt, negativeZero);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32DivByConstWithCheckVertex>(I32DivByConstWithCheckVertex *op)
{
    auto dst = GetResultRegister(op);
    auto dividend = GetInputRegister(op, I32DivByConstWithCheckVertex::INPUT_INDEX);
    const int32_t divisor = op->GetDivisor();

    Label *negativeZero = nullptr;
    if (divisor < 0) {
        negativeZero = RecordEagerDeoptTarget(op, kungfu::DeoptType::DIVZERO2);
    }
    auto *notInt = RecordEagerDeoptTarget(op, kungfu::DeoptType::NOTINT5);
    __ Int32DivByConstWithCheck(dst, dividend, divisor, op->GetMagic(), op->GetShift(), negativeZero, notInt);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32DivVertex>(I32DivVertex *div)
{
    auto dst = GetResultRegister(div);
    auto left = GetInputRegister(div, I32DivVertex::LEFT_INDEX);
    auto right = GetInputRegister(div, I32DivVertex::RIGHT_INDEX);
    __ Int32Div(dst, left, right);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CheckedI32ModVertex>(CheckedI32ModVertex *mod)
{
    auto dst = GetResultRegister(mod);
    auto left = GetInputRegister(mod, CheckedI32ModVertex::LEFT_INDEX);
    auto mask = ArkSteedAssembler::TryGetInt32PowerOfTwoMask(
        TryGetInt32Constant(mod->GetInput(CheckedI32ModVertex::RIGHT_INDEX)));
    std::optional<ArkSteedRegister> right;
    Label *divideZero = nullptr;
    Label *overflow = nullptr;
    if (!mask) {
        right = GetInputRegister(mod, CheckedI32ModVertex::RIGHT_INDEX);
        divideZero = RecordEagerDeoptTarget(mod, kungfu::DeoptType::MODZERO1);
        overflow = RecordEagerDeoptTarget(mod, kungfu::DeoptType::INT32OVERFLOW1);
    }
    auto *negativeZero = RecordEagerDeoptTarget(mod, kungfu::DeoptType::REMAINDERISNEGATIVEZERO);
    __ CheckedInt32Mod(dst, left, right, mask, divideZero, overflow, negativeZero);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CheckedNonNegativeI32ToTaggedIntVertex>(
    CheckedNonNegativeI32ToTaggedIntVertex *convert)
{
    auto dst = GetResultRegister(convert);
    auto src = GetInputRegister(convert, CheckedNonNegativeI32ToTaggedIntVertex::INPUT_INDEX);

    __ CompareInt32(src, 0);
    BranchToEagerDeoptTarget(Condition::LESS_THAN, convert, kungfu::DeoptType::NOTINT5);
    __ SignExtendInt32ToInt64(dst, src);
    __ Or(dst, static_cast<int64_t>(JSTaggedValue::TAG_INT));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32BitwiseBinaryVertex>(I32BitwiseBinaryVertex *op)
{
    auto dst = GetResultRegister(op);
    auto left = GetInputRegister(op, I32BitwiseBinaryVertex::LEFT_INDEX);
    if (std::optional<int32_t> rightConstant = TryGetInt32Constant(op->GetInput(I32BitwiseBinaryVertex::RIGHT_INDEX))) {
        __ Int32BitwiseBinary(dst, left, *rightConstant, op->GetKind());
        return;
    }
    auto right = GetInputRegister(op, I32BitwiseBinaryVertex::RIGHT_INDEX);
#if defined(PANDA_TARGET_ARM64)
    switch (op->GetKind()) {
        case IntBitwiseKind::BITWISE_AND:
            __ Int32And(dst, left, right);
            break;
        case IntBitwiseKind::BITWISE_OR:
            __ Int32Or(dst, left, right);
            break;
        case IntBitwiseKind::BITWISE_XOR:
            __ Int32Xor(dst, left, right);
            break;
        case IntBitwiseKind::SHIFT_LEFT:
            __ Int32ShiftLeftByRegister(dst, left, right);
            break;
        case IntBitwiseKind::SHIFT_RIGHT_LOGICAL:
            __ Int32ShiftRightLogicalByRegister(dst, left, right);
            break;
        case IntBitwiseKind::SHIFT_RIGHT_ARITHMETIC:
            __ Int32ShiftRightArithmeticByRegister(dst, left, right);
            break;
        default:
            UNREACHABLE();
    }
#else
    ASSERT(dst == left);
    switch (op->GetKind()) {
        case IntBitwiseKind::BITWISE_AND:
            __ Int32And(dst, right);
            break;
        case IntBitwiseKind::BITWISE_OR:
            __ Int32Or(dst, right);
            break;
        case IntBitwiseKind::BITWISE_XOR:
            __ Int32Xor(dst, right);
            break;
        case IntBitwiseKind::SHIFT_LEFT:
            __ Int32ShiftLeftByRegister(dst, right);
            break;
        case IntBitwiseKind::SHIFT_RIGHT_LOGICAL:
            __ Int32ShiftRightLogicalByRegister(dst, right);
            break;
        case IntBitwiseKind::SHIFT_RIGHT_ARITHMETIC:
            __ Int32ShiftRightArithmeticByRegister(dst, right);
            break;
        default:
            UNREACHABLE();
    }
#endif
    __ SignExtendInt32ToInt64(dst, dst);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32ToF64Vertex>(I32ToF64Vertex *convert)
{
    __ Int32ToFloat64(GetResultDoubleRegister(convert), GetInputRegister(convert, I32ToF64Vertex::INPUT_INDEX));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32ToI64Vertex>(I32ToI64Vertex *convert)
{
    __ SignExtendInt32ToInt64(GetResultRegister(convert), GetInputRegister(convert, I32ToI64Vertex::INPUT_INDEX));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<TaggedDoubleToF64Vertex>(TaggedDoubleToF64Vertex *convert)
{
    auto dst = GetResultDoubleRegister(convert);
    auto input = GetInputRegister(convert, TaggedDoubleToF64Vertex::INPUT_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bits = scope.Acquire();
    ArkSteedRegister scratch = scope.Acquire();
    __ Move(bits, input);
    __ Move(scratch, static_cast<uint64_t>(JSTaggedValue::DOUBLE_ENCODE_OFFSET));
    __ Sub(bits, scratch);
    __ Move(dst, bits);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<U32ToF64Vertex>(U32ToF64Vertex *convert)
{
    __ Uint32ToFloat64(GetResultDoubleRegister(convert),
                       GetInputRegister(convert, U32ToF64Vertex::INPUT_INDEX));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<TaggedNumberToF64Vertex>(TaggedNumberToF64Vertex *convert)
{
    auto dst = GetResultDoubleRegister(convert);
    auto input = GetInputRegister(convert, TaggedNumberToF64Vertex::INPUT_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bits = scope.Acquire();
    ArkSteedRegister scratch = scope.Acquire();
    Label intCase;
    Label done;

    __ Move(bits, input);
    __ Move(scratch, JSTaggedValue::TAG_MARK);
    __ Word64And(bits, scratch);
    __ Compare(bits, scratch);
    __ JumpIf(Condition::EQUAL, &intCase);

    __ Move(bits, input);
    __ Move(scratch, static_cast<uint64_t>(JSTaggedValue::DOUBLE_ENCODE_OFFSET));
    __ Sub(bits, scratch);
    __ Move(dst, bits);
    __ Jump(&done);

    __ Bind(&intCase);
    __ SignExtendInt32ToInt64(bits, input);
    __ Int32ToFloat64(dst, bits);
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CheckedNumberToF64Vertex>(CheckedNumberToF64Vertex *convert)
{
    auto dst = GetResultDoubleRegister(convert);
    auto input = GetInputRegister(convert, CheckedNumberToF64Vertex::INPUT_INDEX);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister bits = scope.Acquire();
    ArkSteedRegister scratch = scope.Acquire();
    Label intCase;
    Label done;

    __ Move(bits, input);
    __ Move(scratch, JSTaggedValue::TAG_MARK);
    __ Word64And(bits, scratch);
    __ Compare(bits, scratch);
    __ JumpIf(Condition::EQUAL, &intCase);
    __ Compare(bits, static_cast<int64_t>(JSTaggedValue::TAG_OBJECT));
    BranchToEagerDeoptTarget(Condition::EQUAL, convert, kungfu::DeoptType::NOTNUMBER1);

    __ DecodeTaggedDouble(bits, input, scratch);
    __ Move(dst, bits);
    __ Jump(&done);

    __ Bind(&intCase);
    __ SignExtendInt32ToInt64(bits, input);
    __ Int32ToFloat64(dst, bits);
    __ Jump(&done);

    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CheckedF64ToI32Vertex>(CheckedF64ToI32Vertex *convert)
{
    auto input = GetInputDoubleRegister(convert, CheckedF64ToI32Vertex::INPUT_INDEX);
    auto result = GetResultRegister(convert);
    TemporaryRegisterScope scope(assembler_);
    auto originalBits = scope.Acquire();
    auto convertedBits = scope.Acquire();
    auto roundTrip = scope.AcquireDouble();
    __ TruncateFloat64ToInt32(result, input);
    __ SignExtendInt32ToInt64(result, result);
    __ Int32ToFloat64(roundTrip, result);
    // Bit equality also rejects -0 and NaN; a numeric comparison alone would
    // accept -0. The round trip rejects fractions and values outside int32.
    __ Move(originalBits, input);
    __ Move(convertedBits, roundTrip);
    __ Compare(originalBits, convertedBits);
    BranchToEagerDeoptTarget(Condition::NOT_EQUAL, convert, kungfu::DeoptType::NOTINT1);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<UnsafeF64ToI32Vertex>(UnsafeF64ToI32Vertex *op)
{
    __ TruncateFloat64ToInt32(GetResultRegister(op), GetInputDoubleRegister(op, 0));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DoubleToInt32Vertex>(DoubleToInt32Vertex *op)
{
    auto dst = GetResultRegister(op);
    auto input = GetInputDoubleRegister(op, DoubleToInt32Vertex::INPUT_INDEX);
    if (__ TryConvertFloat64ToInt32(dst, input)) {
        return;
    }
    auto *convert = graph_->GetChunk()->New<DeferredDoubleToInt32>(
        input, dst, op->GetRegallocInfo()->GetDeferredRegisterSnapshot());
    deferredCode_.push_back(convert);
    __ TruncateFloat64ToInt32OrSlow(dst, input, convert->GetEntryLabel());
    __ Bind(convert->GetReturnLabel());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32ToUint8ClampedVertex>(I32ToUint8ClampedVertex *op)
{
    auto value = GetInputRegister(op, I32ToUint8ClampedVertex::INPUT_INDEX);
    auto result = GetResultRegister(op);
    ASSERT(value == result);
    Label min;
    Label done;
    __ CompareInt32(result, 0);
    __ JumpIf(Condition::LESS_THAN_OR_EQUAL, &min);
    __ CompareInt32(result, static_cast<int32_t>(std::numeric_limits<uint8_t>::max()));
    __ JumpIf(Condition::LESS_THAN_OR_EQUAL, &done);
    __ Move(result, static_cast<int32_t>(std::numeric_limits<uint8_t>::max()));
    __ Jump(&done);
    __ Bind(&min);
    __ Move(result, 0);
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<F64ToUint8ClampedVertex>(F64ToUint8ClampedVertex *op)
{
    auto value = GetInputDoubleRegister(op, F64ToUint8ClampedVertex::INPUT_INDEX);
    auto result = GetResultRegister(op);
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratch = scope.Acquire();
#if defined(PANDA_TARGET_AMD64)
    ArkSteedRegister halfBits = scope.Acquire();
#endif
    ArkSteedDoubleRegister temporary = scope.AcquireDouble();

    Label positive;
    Label inRange;
#if defined(PANDA_TARGET_AMD64)
    Label tie;
    Label roundUp;
#endif
    Label min;
    Label max;
    Label done;

    __ Move(temporary, 0.0, scratch);
    __ CompareFloat64(value, temporary);
    BranchOnFloat64Compare(assembler_, Condition::GREATER_THAN, &positive, &min, true, false);

    __ Bind(&positive);
    __ Move(temporary, static_cast<double>(std::numeric_limits<uint8_t>::max()), scratch);
    __ CompareFloat64(value, temporary);
    BranchOnFloat64Compare(assembler_, Condition::LESS_THAN, &inRange, &max, true, false);

    __ Bind(&inRange);
#if defined(PANDA_TARGET_ARM64)
    __ RoundFloat64ToNearestInt32(result, value, temporary);
#else
    __ TruncateFloat64ToInt32(result, value);
    __ Int32ToFloat64(temporary, result);
    // For values in (0, 255), floor(value) - value is in (-1, 0]. Its IEEE bits
    // order around -0.5 lets us distinguish below-half, tie and above-half.
    __ Float64Sub(temporary, value);
    __ Move(scratch, temporary);
    __ Move(halfBits, base::bit_cast<int64_t>(-0.5));
    __ Compare(scratch, halfBits);
    __ JumpIf(Condition::BELOW, &done);
    __ JumpIf(Condition::EQUAL, &tie);
    __ Jump(&roundUp);

    __ Bind(&tie);
    __ Move(scratch, result);
    __ Int32And(scratch, 1);
    __ CompareInt32(scratch, 0);
    __ JumpIf(Condition::EQUAL, &done);

    __ Bind(&roundUp);
    __ Move(scratch, 1);
    __ Int32Add(result, result, scratch);
#endif
    __ Jump(&done);

    __ Bind(&min);
    __ Move(result, 0);
    __ Jump(&done);

    __ Bind(&max);
    __ Move(result, static_cast<int32_t>(std::numeric_limits<uint8_t>::max()));
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<DoubleToInt32CallVertex>(DoubleToInt32CallVertex *op)
{
    ASSERT(GetInputDoubleRegister(op, DoubleToInt32CallVertex::INPUT_INDEX).Code() == 0);
    __ Move(ArkSteedAssembler::GetParameterRegister(0), static_cast<int64_t>(base::INT32_BITS));
    __ CallNGCRuntime(RTSTUB_ID(DoubleToInt));
}

#define DEFINE_I32_UNARY_WITH_OVERFLOW_CODEGEN(Name, AsmOp, DeoptType, NeedZeroCheck)          \
    template <>                                                                            \
    void ArkSteedCodeGenerator::VisitNonControlVertex<I32##Name##WithOverflowVertex>(        \
        I32##Name##WithOverflowVertex *op)                                                   \
    {                                                                                      \
        auto dst = GetResultRegister(op);                                                  \
        auto input = GetInputRegister(op, I32##Name##WithOverflowVertex::VALUE_INDEX);       \
        ASSERT(!EagerDeoptUsesRegister(op, dst));                                            \
        auto *target = RecordEagerDeoptTarget(op, DeoptType);                                \
        __ Int32UnaryWithOverflow(dst, input, &ArkSteedAssembler::AsmOp, NeedZeroCheck, target); \
    }

DEFINE_I32_UNARY_WITH_OVERFLOW_CODEGEN(Neg, Int32Neg, kungfu::DeoptType::NOTNEGOV1, true)
DEFINE_I32_UNARY_WITH_OVERFLOW_CODEGEN(Inc, Int32Inc, kungfu::DeoptType::INT32OVERFLOW1, false)
DEFINE_I32_UNARY_WITH_OVERFLOW_CODEGEN(Dec, Int32Dec, kungfu::DeoptType::INT32OVERFLOW1, false)
#undef DEFINE_I32_UNARY_WITH_OVERFLOW_CODEGEN

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32IncVertex>(I32IncVertex *op)
{
    __ Int32Inc(GetResultRegister(op), GetInputRegister(op, I32IncVertex::VALUE_INDEX));
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<I32BNotVertex>(I32BNotVertex *op)
{
    auto dst = GetResultRegister(op);
    auto src = GetInputRegister(op, I32BNotVertex::VALUE_INDEX);
    __ Int32BNot(dst, src);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<F64NegVertex>(F64NegVertex *op)
{
    auto dst = GetResultDoubleRegister(op);
    auto value = GetInputDoubleRegister(op, F64NegVertex::VALUE_INDEX);
    __ Float64Neg(dst, value);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<NumberToTaggedVertex>(NumberToTaggedVertex *convert)
{
    auto dst = GetResultRegister(convert);
    auto kind = convert->GetKind();
    TemporaryRegisterScope scope(assembler_);
    auto bits = scope.Acquire();
    auto roundBits = scope.Acquire();
    auto temporary = scope.AcquireDouble();
    if (convert->GetInput(0)->IsInt32()) {
        auto input = GetInputRegister(convert, 0);
        if (kind != NumberTaggingKind::DOUBLE) {
            __ SignExtendInt32ToInt64(dst, input);
            __ Or(dst, static_cast<int64_t>(JSTaggedValue::TAG_INT));
            return;
        }
        __ Int32ToFloat64(temporary, input);
        __ Move(dst, temporary);
        __ Add(dst, static_cast<int64_t>(JSTaggedValue::DOUBLE_ENCODE_OFFSET));
        return;
    }
    auto input = GetInputDoubleRegister(convert, 0);
    if (kind == NumberTaggingKind::INT32) {
        __ TruncateFloat64ToInt32(dst, input);
        __ SignExtendInt32ToInt64(dst, dst);
        __ Or(dst, static_cast<int64_t>(JSTaggedValue::TAG_INT));
        return;
    }
    Label asDouble;
    Label pureDouble;
    Label done;
    __ Move(bits, input);
    if (kind == NumberTaggingKind::NUMBER) {
        __ TruncateFloat64ToInt32(dst, input);
        __ SignExtendInt32ToInt64(dst, dst);
        __ Int32ToFloat64(temporary, dst);
        __ Move(roundBits, temporary);
        __ Compare(bits, roundBits);  // Keeps -0 a double; excludes NaN and out-of-range values.
        __ JumpIf(Condition::NOT_EQUAL, &asDouble);
        __ Or(dst, static_cast<int64_t>(JSTaggedValue::TAG_INT));
        __ Jump(&done);
    }
    __ Bind(&asDouble);
    __ Move(dst, bits);
    __ Compare(dst, static_cast<int64_t>(JSTaggedValue::TAG_INT - JSTaggedValue::DOUBLE_ENCODE_OFFSET));
    __ JumpIf(Condition::BELOW, &pureDouble);
    __ LoadTaggedValue(dst, JSTaggedValue(base::NAN_VALUE).GetRawData());
    __ Jump(&done);
    __ Bind(&pureDouble);
    __ Add(dst, static_cast<int64_t>(JSTaggedValue::DOUBLE_ENCODE_OFFSET));
    __ Bind(&done);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<F64ToTaggedDoubleVertex>(F64ToTaggedDoubleVertex *convert)
{
    auto dst = GetResultRegister(convert);
    auto input = GetInputDoubleRegister(convert, F64ToTaggedDoubleVertex::INPUT_INDEX);
    __ EncodeTaggedDouble(dst, input);
}

#define DEFINE_F64_BINOP_CODEGEN(Name, Op)                                                        \
    template <>                                                                                    \
    void ArkSteedCodeGenerator::VisitNonControlVertex<F64##Name##Vertex>(F64##Name##Vertex *op)   \
    {                                                                                              \
        auto dst = GetResultDoubleRegister(op);                                                    \
        auto left = GetInputDoubleRegister(op, F64##Name##Vertex::LEFT_INDEX);                     \
        auto right = GetInputDoubleRegister(op, F64##Name##Vertex::RIGHT_INDEX);                   \
        __ Op(dst, left, right);                                                                         \
    }

DEFINE_F64_BINOP_CODEGEN(Add, Float64Add)
DEFINE_F64_BINOP_CODEGEN(Sub, Float64Sub)
DEFINE_F64_BINOP_CODEGEN(Mul, Float64Mul)
DEFINE_F64_BINOP_CODEGEN(Div, Float64Div)
#undef DEFINE_F64_BINOP_CODEGEN

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<CallCommonStubVertex>(CallCommonStubVertex *callCommonStub)
{
    int stackArgCount = PrepareCommonStubStackArguments(callCommonStub);
    __ CallCommonStub(callCommonStub->GetCommonStubID());
    if (HasLazyDeoptSafepoint(callCommonStub)) {
        EmitLazyDeoptSafepoint(assembler_, safepointBuilder_, deoptLiteralTableBuilder_, callCommonStub);
    } else {
        safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    }
    __ FreeCallArgSlots(stackArgCount);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<LineStringLoadElementVertex>(LineStringLoadElementVertex *load)
{
    auto dst = GetResultRegister(load);
    auto string = GetInputRegister(load, LineStringLoadElementVertex::STRING_INDEX);
    auto index = GetInputRegister(load, LineStringLoadElementVertex::ELEMENT_INDEX);
    auto lengthAndFlags = GetInputRegister(load, LineStringLoadElementVertex::LENGTH_AND_FLAGS_INDEX);
    __ LoadLineStringCharCode(dst, string, index, lengthAndFlags);
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<TypedArrayIntLoadElementVertex>(TypedArrayIntLoadElementVertex *load)
{
    auto dst = GetResultRegister(load);
    auto receiver = GetInputRegister(load, TypedArrayIntLoadElementVertex::RECEIVER_INDEX);
    auto storage = GetInputRegister(load, TypedArrayIntLoadElementVertex::STORAGE_INDEX);
    TemporaryRegisterScope scope(assembler_);
    auto data = scope.Acquire();
    auto scratch = scope.Acquire();
    __ LoadTypedArrayDataPointer(data, receiver, storage, scratch, load->IsOnHeap());

    std::optional<int32_t> constantIndex = TryGetInt32Constant(
        load->GetInput(TypedArrayIntLoadElementVertex::ELEMENT_INDEX));
    std::optional<int32_t> offset = ArkSteedAssembler::TryGetScaledElementOffset(
        constantIndex, TypedArrayElementShift(load->GetElementType()));
    if (offset) {
        __ LoadTypedArrayIntElementByOffset(dst, data, *offset, load->GetElementType());
        return;
    }
    auto index = GetInputRegister(load, TypedArrayIntLoadElementVertex::ELEMENT_INDEX);
    __ LoadTypedArrayIntElementByIndex(dst, data, index, load->GetElementType());
}

template <>
void ArkSteedCodeGenerator::VisitNonControlVertex<TypedArrayDoubleLoadElementVertex>(
    TypedArrayDoubleLoadElementVertex *load)
{
    auto dst = GetResultDoubleRegister(load);
    auto receiver = GetInputRegister(load, TypedArrayDoubleLoadElementVertex::RECEIVER_INDEX);
    auto storage = GetInputRegister(load, TypedArrayDoubleLoadElementVertex::STORAGE_INDEX);
    TemporaryRegisterScope scope(assembler_);
    auto data = scope.Acquire();
    auto scratch = scope.Acquire();
    __ LoadTypedArrayDataPointer(data, receiver, storage, scratch, load->IsOnHeap());

    std::optional<int32_t> constantIndex = TryGetInt32Constant(
        load->GetInput(TypedArrayDoubleLoadElementVertex::ELEMENT_INDEX));
    std::optional<int32_t> offset = ArkSteedAssembler::TryGetScaledElementOffset(
        constantIndex, TypedArrayElementShift(load->GetElementType()));
    if (offset) {
        __ LoadTypedArrayDoubleElementByOffset(dst, data, *offset, scratch, load->GetElementType());
        return;
    }
    auto index = GetInputRegister(load, TypedArrayDoubleLoadElementVertex::ELEMENT_INDEX);
    __ LoadTypedArrayDoubleElementByIndex(dst, data, index, scratch, load->GetElementType());
}

bool ArkSteedCodeGenerator::AllPredecessorsDeferred(BB *block) const
{
    bool allDeferred = true;
    block->ForEachPredecessor([&allDeferred](BB *predecessor) {
        if (!predecessor->IsDeferred()) {
            allDeferred = false;
        }
    });
    return allDeferred;
}

bool ArkSteedCodeGenerator::AllSuccessorsDeferred(BB *block)
{
    bool allDeferred = true;
    block->ForEachSuccessor([&allDeferred](BB *successor) {
        ASSERT(successor != nullptr);
        if (!successor->IsDeferred()) {
            allDeferred = false;
        }
    });
    return allDeferred;
}

int ArkSteedCodeGenerator::ComputeDeferredBlocks()
{
    int deferredCount = 0;
    ChunkVector<BB *> workQueue(graph_->GetChunk());
    // (fixme): Seed deferred blocks when cold throw/deopt paths are modelled.
    for (BB *block : *graph_) {
        if (block->IsDeferred()) {
            ++deferredCount;
            workQueue.push_back(block);
        }
    }

    while (!workQueue.empty()) {
        BB *block = workQueue.back();
        workQueue.pop_back();
        ASSERT(block->IsDeferred());

        block->ForEachSuccessor([this, &workQueue, &deferredCount](BB *successor) {
            if (!successor->IsDeferred() && AllPredecessorsDeferred(successor)) {
                successor->SetDeferred(true);
                ++deferredCount;
                workQueue.push_back(successor);
            }
        });

        block->ForEachPredecessor([this, &workQueue, &deferredCount](BB *predecessor) {
            if (!predecessor->IsDeferred() && AllSuccessorsDeferred(predecessor)) {
                predecessor->SetDeferred(true);
                ++deferredCount;
                workQueue.push_back(predecessor);
            }
        });
    }
    return deferredCount;
}

void ArkSteedCodeGenerator::ReorderDeferredBlocks(int deferredCount)
{
    if (deferredCount == 0) {
        return;
    }
    // If we deferred the first block, un-defer it. This can happen because we
    // defer a block if all its successors are deferred (i.e., lead to an
    // unconditional deopt). E.g., if we only executed exception throwing code
    // paths, the non-exception code paths might be untaken, and thus contain
    // unconditional deopts, so we end up deferring all non-exception code
    // paths, including the first block.
    if ((*graph_)[0]->IsDeferred()) {
        (*graph_)[0]->SetDeferred(false);
        --deferredCount;
    }
    std::stable_partition(graph_->begin(), graph_->end(), [](BB *block) { return !block->IsDeferred(); });
}

bool ArkSteedCodeGenerator::IsNextBlockInLayout(BB *target) const
{
    ASSERT(target != nullptr);
    return target == currentLayoutNextBlock_;
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<JumpVertex>(JumpVertex *jump)
{
    bool isFallthrough = IsNextBlockInLayout(jump->Target());
    if (!isFallthrough) {
        __ Jump(jump->Target()->GetLabel());
    }
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<JumpLoopVertex>(JumpLoopVertex *jumpLoop)
{
    __ Jump(jumpLoop->Target()->GetLabel());
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfTrueVertex>(BranchIfTrueVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    bool trueBranchIsFallthrough = IsNextBlockInLayout(ifTrue);
    bool falseBranchIsFallthrough = IsNextBlockInLayout(ifFalse);

    auto cond = GetInputRegister(jumpIf, 0);
    __ CompareTaggedTrue(cond);

    __ Branch(Condition::ZERO,
              ifTrue->GetLabel(),
              trueBranchIsFallthrough,
              ifFalse->GetLabel(),
              falseBranchIsFallthrough);
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfInt32CompareVertex>(BranchIfInt32CompareVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    if (IsNextBlockInLayout(ifTrue)) {
        EmitInt32Branch(jumpIf, NegateCondition(jumpIf->GetCondition()), ifFalse->GetLabel());
    } else {
        EmitInt32Branch(jumpIf, jumpIf->GetCondition(), ifTrue->GetLabel());
        if (!IsNextBlockInLayout(ifFalse)) {
            __ Jump(ifFalse->GetLabel());
        }
    }
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfInt64CompareVertex>(BranchIfInt64CompareVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    if (IsNextBlockInLayout(ifTrue)) {
        EmitInt64Branch(jumpIf, NegateCondition(jumpIf->GetCondition()), ifFalse->GetLabel());
    } else {
        EmitInt64Branch(jumpIf, jumpIf->GetCondition(), ifTrue->GetLabel());
        if (!IsNextBlockInLayout(ifFalse)) {
            __ Jump(ifFalse->GetLabel());
        }
    }
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfFloat64CompareVertex>(BranchIfFloat64CompareVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();

    auto left = GetInputDoubleRegister(jumpIf, BranchIfFloat64CompareVertex::LEFT_INDEX);
    auto right = GetInputDoubleRegister(jumpIf, BranchIfFloat64CompareVertex::RIGHT_INDEX);
    __ CompareFloat64(left, right);
    BranchOnFloat64Compare(assembler_, jumpIf->GetCondition(), ifTrue->GetLabel(), ifFalse->GetLabel(),
                           IsNextBlockInLayout(ifTrue), IsNextBlockInLayout(ifFalse));
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfTaggedHeapObjectVertex>(BranchIfTaggedHeapObjectVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    bool trueBranchIsFallthrough = IsNextBlockInLayout(ifTrue);
    bool falseBranchIsFallthrough = IsNextBlockInLayout(ifFalse);

    auto value = GetInputRegister(jumpIf, BranchIfTaggedHeapObjectVertex::VALUE_INDEX);
    TemporaryRegisterScope scope(assembler_);
#if defined(PANDA_TARGET_ARM64)
    ArkSteedRegister scratch = scope.AcquireScratch();
#else
    ArkSteedRegister scratch = scope.Acquire();
#endif
    __ Move(scratch, value);
    __ AndSetZeroCondition(scratch, static_cast<int64_t>(JSTaggedValue::TAG_HEAPOBJECT_MASK));
    __ Branch(Condition::EQUAL,
              ifTrue->GetLabel(),
              trueBranchIsFallthrough,
              ifFalse->GetLabel(),
              falseBranchIsFallthrough);
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfJSConstructorFunctionVertex>(
    BranchIfJSConstructorFunctionVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    auto value = GetInputRegister(jumpIf, BranchIfJSConstructorFunctionVertex::VALUE_INDEX);
    __ JumpIfNotJSConstructorFunction(value, ifFalse->GetLabel());
    if (!IsNextBlockInLayout(ifTrue)) {
        __ Jump(ifTrue->GetLabel());
    }
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfNewTargetHClassReadyVertex>(
    BranchIfNewTargetHClassReadyVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    auto value = GetInputRegister(jumpIf, BranchIfNewTargetHClassReadyVertex::VALUE_INDEX);
    __ JumpIfNewTargetHClassNotReady(value, ifFalse->GetLabel());
    if (!IsNextBlockInLayout(ifTrue)) {
        __ Jump(ifTrue->GetLabel());
    }
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfBaseVertex>(BranchIfBaseVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    auto value = GetInputRegister(jumpIf, BranchIfBaseVertex::VALUE_INDEX);
    __ JumpIfConstructorIsBase(value, ifTrue->GetLabel());
    if (!IsNextBlockInLayout(ifFalse)) {
        __ Jump(ifFalse->GetLabel());
    }
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfFastSpreadArrayVertex>(BranchIfFastSpreadArrayVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    auto value = GetInputRegister(jumpIf, BranchIfFastSpreadArrayVertex::VALUE_INDEX);
    auto globalEnv = GetInputRegister(jumpIf, BranchIfFastSpreadArrayVertex::GLOBAL_ENV_INDEX);
    __ JumpIfNotFastSpreadArray(value, globalEnv, ifFalse->GetLabel(), jumpIf->CheckHoles());
    if (!IsNextBlockInLayout(ifTrue)) {
        __ Jump(ifTrue->GetLabel());
    }
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfStoreArraySpreadAdmittedVertex>(
    BranchIfStoreArraySpreadAdmittedVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    auto array = GetInputRegister(jumpIf, BranchIfStoreArraySpreadAdmittedVertex::ARRAY_INDEX);
    auto value = GetInputRegister(jumpIf, BranchIfStoreArraySpreadAdmittedVertex::VALUE_INDEX);
    auto globalEnv = GetInputRegister(jumpIf, BranchIfStoreArraySpreadAdmittedVertex::GLOBAL_ENV_INDEX);
    __ JumpIfStoreArraySpreadNotAdmitted(array, value, globalEnv, ifFalse->GetLabel());
    if (!IsNextBlockInLayout(ifTrue)) {
        __ Jump(ifTrue->GetLabel());
    }
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfReferenceEqualVertex>(BranchIfReferenceEqualVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    bool trueBranchIsFallthrough = IsNextBlockInLayout(ifTrue);
    bool falseBranchIsFallthrough = IsNextBlockInLayout(ifFalse);

    auto condition = EmitTaggedCompare(jumpIf, Condition::EQUAL);
    __ Branch(condition, ifTrue->GetLabel(), trueBranchIsFallthrough, ifFalse->GetLabel(), falseBranchIsFallthrough);
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfCallableVertex>(BranchIfCallableVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    bool trueBranchIsFallthrough = IsNextBlockInLayout(ifTrue);
    bool falseBranchIsFallthrough = IsNextBlockInLayout(ifFalse);

    auto value = GetInputRegister(jumpIf, BranchIfCallableVertex::VALUE_INDEX);
    __ JumpIfNotTaggedHeapObject(value, ifFalse->GetLabel());
    TemporaryRegisterScope scope(assembler_);
#if defined(PANDA_TARGET_ARM64)
    ArkSteedRegister scratch = scope.AcquireScratch();
#else
    ArkSteedRegister scratch = scope.Acquire();
#endif
    __ LoadHClassFromObject(scratch, value);
    __ LoadInt32Field(scratch, scratch, static_cast<int32_t>(JSHClass::BIT_FIELD_OFFSET));
    __ BranchOnBitSet(scratch, JSHClass::CallableBit::START_BIT, ifTrue->GetLabel(), trueBranchIsFallthrough,
                      ifFalse->GetLabel(), falseBranchIsFallthrough);
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<BranchIfObjectTypeVertex>(BranchIfObjectTypeVertex *jumpIf)
{
    BB *ifTrue = jumpIf->IfTrue();
    BB *ifFalse = jumpIf->IfFalse();
    bool trueBranchIsFallthrough = IsNextBlockInLayout(ifTrue);
    bool falseBranchIsFallthrough = IsNextBlockInLayout(ifFalse);

    ArkSteedRegister value = GetInputRegister(jumpIf, BranchIfObjectTypeVertex::VALUE_INDEX);
    TemporaryRegisterScope scope(assembler_);
#if defined(PANDA_TARGET_ARM64)
    ArkSteedRegister objectType = scope.AcquireScratch();
#else
    ArkSteedRegister objectType = scope.Acquire();
#endif
    __ LoadHClassFromObject(objectType, value);
    __ LoadField(objectType, objectType, static_cast<int32_t>(JSHClass::BIT_FIELD_OFFSET));
    static_assert(JSHClass::ObjectTypeBits::START_BIT == 0);
    __ And(objectType, static_cast<int32_t>((1U << JSHClass::ObjectTypeBits::SIZE) - 1));
    __ Compare(objectType, static_cast<int32_t>(jumpIf->GetExpectedType()));
    __ Branch(Condition::EQUAL, ifTrue->GetLabel(), trueBranchIsFallthrough,
              ifFalse->GetLabel(), falseBranchIsFallthrough);
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<ReturnVertex>(ReturnVertex *returns)
{
    RecordComment("Epilogue of normal return");
    __ Epilogue();
    __ Return();
}

template <>
void ArkSteedCodeGenerator::VisitControlVertex<ThrowVertex>(ThrowVertex *throws)
{
    int stackArgCount =
        PrepareRuntimeStubStackArguments(throws, throws->GetArgCount(), static_cast<int>(throws->GetRuntimeStubID()));
    __ CallRuntime(throws->GetRuntimeStubID());
    safepointBuilder_->DefineSafepoint(__ GetPcOffset());
    __ FreeCallArgSlots(stackArgCount);

    BB *catchBlock = CatchBlockOf(throws);
    if (catchBlock != nullptr) {
        uint32_t catchPredId = CatchPredecessorIndexOf(throws);
        DeconstructPhisInSuccessor(catchBlock, catchPredId);
        __ Jump(catchBlock->GetLabel());
    } else {
        // The pending exception is guaranteed after a throw; jump to the
        // shared method-tail exit instead of inlining it.
        __ Jump(GetReturnWithPendingExceptionVeneer());
    }
}

int32_t ArkSteedCodeGenerator::ComputeFrameSize(Graph *graph)
{
    uint32_t tagged = graph->GetTaggedStackSlots();
    uint32_t untagged = graph->GetUntaggedStackSlots();
    return static_cast<int32_t>((tagged + untagged) * sizeof(uint64_t));
}

void ArkSteedCodeGenerator::Generate()
{
    int deferredCount = ComputeDeferredBlocks();
    ReorderDeferredBlocks(deferredCount);

    // Compute block colors only when code comments are enabled
    // This minimizes JIT compilation overhead when comments are disabled
    if (__ IsCommentEnabled()) {
        ComputeBlockColors();
    }

    __ RecordCodeEntry();

    __ Bind(&entryLabel_);
    __ Prologue(graph_);
#if defined(PANDA_TARGET_ARM64)
    __ CheckCodePools(true);
#endif

    EmitScheduledBlocks();
    // An inline region may extend to the last block of the layout.
    RecordInlineTransitionComment(nullptr);
    EmitDeferredCode();
    // Eager-deopt exit decoding relies on the fixed-size exit cluster being the
    // final bytes of the function. Flush ARM64 embedded literals before it.
    __ FinalizeEmbeddedRefs();
    EmitQueuedEagerDeoptExits();
#if defined(PANDA_TARGET_ARM64)
    __ FinalizeVeneers();
#endif
}

void ArkSteedCodeGenerator::EmitScheduledBlocks()
{
    for (uint32_t i = 0, numBlocks = graph_->NumBlocks(); i < numBlocks; ++i) {
        BB *curBlock = (*graph_)[i];
        currentLayoutNextBlock_ = (i + 1 < numBlocks) ? (*graph_)[i + 1] : nullptr;
        currentPositionUnit_ = curBlock->GetInlineOwnerUnit();
        currentPositionCallerFrame_ = curBlock->GetInlineCallerFrame();
        if (currentPositionUnit_ == nullptr) {
            currentPositionUnit_ = topLevelUnit_;
        }

        RecordBlockComment(curBlock);
        RecordInlineTransitionComment(curBlock);
        __ Bind(curBlock->GetLabel());

        if (curBlock->HasPhi()) {
            for (PhiVertex *phi : curBlock->GetPhis()) {
                ProcessNonControlVertex(phi);
#if defined(PANDA_TARGET_ARM64)
                __ CheckCodePools(true);
#endif
            }
        }
        for (NonControlVertex *vertex : curBlock->GetVertices()) {
            ProcessNonControlVertex(vertex);
#if defined(PANDA_TARGET_ARM64)
            __ CheckCodePools(true);
#endif
        }
        ControlVertex *controlVertex = curBlock->GetControlVertex();
        // Precondition: All critical edges have been split before.
        if (JumpVertex *jump = controlVertex->TryCast<JumpVertex>(); jump != nullptr) {
            DeconstructPhisInSuccessor(jump->Target(), jump->GetPredecessorId());
        } else if (JumpLoopVertex *jumpLoop = controlVertex->TryCast<JumpLoopVertex>(); jumpLoop != nullptr) {
            DeconstructPhisInSuccessor(jumpLoop->Target(), jumpLoop->GetPredecessorId());
        }

        ProcessControlVertex(controlVertex);
#if defined(PANDA_TARGET_ARM64)
        __ CheckCodePools(true);
#endif
    }
}

void ArkSteedCodeGenerator::EmitDeferredCode()
{
    for (size_t i = 0; i < deferredCode_.size(); ++i) {
        ArkSteedDeferredCode *deferred = deferredCode_[i];
        __ RecordComment("Deferred block");
        __ Bind(deferred->GetEntryLabel());
        deferred->Generate(assembler_);
#if defined(PANDA_TARGET_ARM64)
        __ CheckCodePools(true);
#endif
    }
}

void ArkSteedCodeGenerator::ProcessValueVertex(ValueVertex *valueVertex)
{
    RegallocValueVertexInfo *vertexInfo = valueVertex->GetRegallocInfo();
    if (vertexInfo->HasValidLiveRange() && vertexInfo->IsSpilled()) {
        const AllocatedState &source = AllocatedState::Cast(vertexInfo->GetResult().GetOperand());
        // We shouldn't spill vertices which already output to the stack.
        if (!source.IsAnyStackSlot()) {
            RecordSpillComment();
            auto spillSlot = AllocatedState::Cast(vertexInfo->GetSpillSlot());
            if (source.IsRegister()) {
                __ MoveRepr(source.GetRepresentation(), __ GetStackSlot(spillSlot), source.GetRegister());
            } else if (source.IsDoubleRegister()) {
                __ StoreFloat64(__ GetStackSlot(spillSlot), source.GetDoubleRegister());
            } else {
                UNREACHABLE();
            }
        } else {
            // Otherwise, the result source stack slot should be equal to the spill slot.
            auto spillSlot = AllocatedState::Cast(vertexInfo->GetSpillSlot());
            ASSERT(source.GetIndex() == spillSlot.GetIndex());
        }
    }
}

void ArkSteedCodeGenerator::ProcessNonControlVertex(NonControlVertex *vertex)
{
    if (vertex->Is<ValueVertex>() && vertex->Cast<ValueVertex>()->IsUnusedPureValue()) {
        return;
    }
    uint32_t pcBefore = __ GetPcOffset();
    TemporaryRegisterScope temporaryScope(assembler_);
    temporaryScope.Include(vertex->GetRegallocInfo()->GetGeneralTemporaries());
    temporaryScope.IncludeDouble(vertex->GetRegallocInfo()->GetDoubleTemporaries());
    temporaryScope.IncludeSpecific(vertex->GetRegallocInfo()->GetRequiredSpecificGPRs());
    temporaryScope.IncludeSpecificDouble(vertex->GetRegallocInfo()->GetRequiredSpecificFPRs());

    switch (vertex->GetOpcode()) {
#define PROCESS_VERTEX_CASE(Type)                                \
        case VertexOpcode::Type:                                 \
            VisitNonControlVertex(vertex->Cast<Type##Vertex>()); \
            break;
        NON_CONTROL_VERTEX_LIST(PROCESS_VERTEX_CASE)
#undef PROCESS_VERTEX_CASE
        default:
            UNREACHABLE();
            break;
    }

    // Handle spilling for ValueVertices with valid live range that need to be spilled.
    if (vertex->Is<ValueVertex>()) {
        ValueVertex *valueVertex = vertex->Cast<ValueVertex>();
        ProcessValueVertex(valueVertex);
    }

    // Allocation returns an uninitialized object, even when its HClass is installed.
    // Do not add an exit before initialization; reentry recovery is outside this contract.
    if (vertex->CanThrow() && !IsUninitializedAllocation(vertex)) {
        if (HasExceptionLazyDeopt(vertex)) {
            ASSERT(CatchBlockOf(vertex) == nullptr);
            if (__ GetPcOffset() > pcBefore) {
                RecordVertexComment(pcBefore, vertex);
                RecordPositionBoundary(pcBefore, vertex->BytecodeOffset());
            }
            return;
        }
        if (BB *catchBlock = CatchBlockOf(vertex)) {
            Label noException;
            __ BranchIfNoPendingException(&noException);
            DeconstructPhisInSuccessor(catchBlock, CatchPredecessorIndexOf(vertex));
            __ Jump(catchBlock->GetLabel());
            __ Bind(&noException);
        } else {
            EmitReturnIfPendingException();
        }
    }

    if (__ GetPcOffset() > pcBefore) {
        RecordVertexComment(pcBefore, vertex);
        RecordPositionBoundary(pcBefore, vertex->BytecodeOffset());
    }
}

void ArkSteedCodeGenerator::ProcessControlVertex(ControlVertex *vertex)
{
    uint32_t pcBefore = __ GetPcOffset();
    TemporaryRegisterScope temporaryScope(assembler_);
    temporaryScope.Include(vertex->GetRegallocInfo()->GetGeneralTemporaries());
    temporaryScope.IncludeDouble(vertex->GetRegallocInfo()->GetDoubleTemporaries());
    temporaryScope.IncludeSpecific(vertex->GetRegallocInfo()->GetRequiredSpecificGPRs());
    temporaryScope.IncludeSpecificDouble(vertex->GetRegallocInfo()->GetRequiredSpecificFPRs());

    switch (vertex->GetOpcode()) {
#define PROCESS_VERTEX_CASE(Type)                             \
        case VertexOpcode::Type:                              \
            VisitControlVertex(vertex->Cast<Type##Vertex>()); \
            break;
        CONTROL_VERTEX_LIST(PROCESS_VERTEX_CASE)
#undef PROCESS_VERTEX_CASE
        default:
            UNREACHABLE();
            break;
    }

    if (__ GetPcOffset() > pcBefore) {
        RecordVertexComment(pcBefore, vertex);
        RecordPositionBoundary(pcBefore, vertex->BytecodeOffset());
    }
}

void ArkSteedCodeGenerator::DeconstructPhisInSuccessor(BB *successor, uint32_t predecessorId)
{
    if (!successor->HasPhi() && !successor->HasRegisterMergeState()) {
        return;
    }
    // Gap moves are part of the current block's code (preparing for jump to successor)
    // so we use the current block color, not the successor's color
    if (__ IsCommentEnabled()) {
        std::ostringstream gapMovesSs;
        WITH_ANSI_COLOR_SCOPE(NthBrightColor(gapMovesSs, currentBlockColorIndex_, withColors_)) {
            gapMovesSs << "--   Gap moves:";
        }
        RecordComment(gapMovesSs.str().c_str());
    }
    TemporaryRegisterScope scope(assembler_);
    ArkSteedRegister scratchGPR = scope.AcquireScratch();
    ArkSteedDoubleRegister scratchFPR = scope.AcquireDoubleScratch();

    GapMoveResolver generalResolver(graph_->GetChunk(), scratchGPR, scratchFPR);
    GapMoveResolver doubleResolver(graph_->GetChunk(), scratchGPR, scratchFPR);
    ChunkVector<std::pair<AllocatedState, ValueVertex *>> constantMoves(graph_->GetChunk());
    ArkSteedRegList registersSetByPhis;
    ArkDoubleRegList doubleRegistersSetByPhis;
    CollectPhiMoves(&generalResolver, &doubleResolver, successor, predecessorId,
                    &registersSetByPhis, &doubleRegistersSetByPhis,
                    &constantMoves);
    CollectRegisterStateMoves(&generalResolver, &doubleResolver, successor, predecessorId,
                              registersSetByPhis, doubleRegistersSetByPhis, &constantMoves);

    generalResolver.Resolve(
        [&](AllocatedState dest, AllocatedState src) {
            RecordGapMoveComment(src, dest, nullptr);
            ExecuteGapMove(dest, src, &scratchGPR, &scratchFPR);
        },
        [&](AllocatedState) {
            __ Push(scratchGPR);
        },
        [&](AllocatedState) {
            __ Pop(scratchGPR);
        });
    doubleResolver.Resolve(
        [&](AllocatedState dest, AllocatedState src) {
            RecordGapMoveComment(src, dest, nullptr);
            ExecuteGapMove(dest, src, &scratchGPR, &scratchFPR);
        },
        [&](AllocatedState) {
            __ Push(scratchFPR);
        },
        [&](AllocatedState) {
            __ Pop(scratchFPR);
        });
    for (auto [dest, constVertex] : constantMoves) {
        ExecuteConstantMove(dest, constVertex, &scratchGPR, &scratchFPR);
    }
}

void ArkSteedCodeGenerator::CollectPhiMoves(GapMoveResolver *generalResolver, GapMoveResolver *doubleResolver,
                                            BB *successor, int predecessorId,
                                            ArkSteedRegList *registersSetByPhis,
                                            ArkDoubleRegList *doubleRegistersSetByPhis,
                                            ChunkVector<std::pair<AllocatedState, ValueVertex *>> *constantMoves)
{
    if (!successor->HasPhi()) {
        return;
    }
    for (PhiVertex *phi : successor->GetPhis()) {
        // dest <- src: In-degree of dest = 1 at most
        InstructionOperand dest = phi->Result().GetOperand();
        InstructionOperand src = phi->GetInputLocation(predecessorId)->GetOperand();
        if (!dest.IsAllocated()) {
            // to do: Possibly a bug. To be investigated.
            LOG_COMPILER(WARN) << "Skips unallocated Phi v" << phi->GetId();
            continue;
        }
        if (src.IsConstant()) {
            constantMoves->emplace_back(AllocatedState::Cast(dest), phi->GetInput(predecessorId));
        } else {
            AllocatedState allocatedDest = AllocatedState::Cast(dest);
            if (allocatedDest.GetRepresentation() == MachineRepresentation::Float64) {
                doubleResolver->Add(allocatedDest, AllocatedState::Cast(src));
            } else {
                generalResolver->Add(allocatedDest, AllocatedState::Cast(src));
            }
        }

        auto target = AllocatedState::Cast(dest);
        if (target.IsRegister()) {
            registersSetByPhis->Set(target.GetRegister());
        } else if (target.IsDoubleRegister()) {
            doubleRegistersSetByPhis->Set(target.GetDoubleRegister());
        }
    }
}

void ArkSteedCodeGenerator::CollectRegisterStateMoves(GapMoveResolver *generalResolver, GapMoveResolver *doubleResolver,
    BB *successor, int predecessorId,
    const ArkSteedRegList &registersSetByPhis, const ArkDoubleRegList &doubleRegistersSetByPhis,
    ChunkVector<std::pair<AllocatedState, ValueVertex *>> *constantMoves)
{
    if (!successor->HasRegisterMergeState()) {
        return;
    }
    RegisterMergeState &registerState = *successor->GetRegisterMergeState();
    // Exception handler blocks may have an uninitialized merge state since
    // they receive values from the frame/glue, not through registers.
    if (!registerState.IsInitialized()) {
        return;
    }
    registerState.ForEachGeneralRegister([&](ArkSteedRegister reg, RegisterState &state) {
        if (registersSetByPhis.Has(reg)) {
            return;
        }

        ValueVertex *vertex = nullptr;
        RegisterMergeInfo *mergeInfo = nullptr;
        if (!state.LoadMergeState(&vertex, &mergeInfo) || mergeInfo == nullptr) {
            return;
        }

        ASSERT(vertex != nullptr);
        MachineRepresentation repr = vertex->GetMachineRepresentation();
        ASSERT(!IsFloatingPoint(repr));

        InstructionOperand src = mergeInfo->Operand(predecessorId);
        AllocatedState dest(LocationState::LocationKind::REGISTER, repr, reg.Code());
        if (src.IsConstant()) {
            constantMoves->emplace_back(dest, vertex);
        } else if (src != dest) {
            generalResolver->Add(dest, AllocatedState::Cast(src));
        }
    });

    registerState.ForEachDoubleRegister([&](ArkSteedDoubleRegister reg, RegisterState &state) {
        if (doubleRegistersSetByPhis.Has(reg)) {
            return;
        }

        ValueVertex *vertex = nullptr;
        RegisterMergeInfo *mergeInfo = nullptr;
        if (!state.LoadMergeState(&vertex, &mergeInfo) || mergeInfo == nullptr) {
            return;
        }

        InstructionOperand src = mergeInfo->Operand(predecessorId);
        AllocatedState dest(LocationState::LocationKind::REGISTER, MachineRepresentation::Float64, reg.Code());
        if (src.IsConstant()) {
            constantMoves->emplace_back(dest, vertex);
        } else if (src != dest) {
            doubleResolver->Add(dest, AllocatedState::Cast(src));
        }
    });
}

void ArkSteedCodeGenerator::ExecuteConstantMove(const AllocatedState &dest, ValueVertex *constVertex,
                                                const ArkSteedRegister *scratchGPR,
                                                const ArkSteedDoubleRegister *scratchFPR)
{
    ASSERT(constVertex != nullptr);

    ArkSteedRegister localGPR = ArkSteedRegister::Invalid();
    ArkSteedDoubleRegister localFPR = ArkSteedDoubleRegister::Invalid();
    TemporaryRegisterScope scope(assembler_);

    auto getScratchGPR = [&]() {
        if (scratchGPR == nullptr) {
            localGPR = scope.AcquireScratch();
            scratchGPR = &localGPR;
        }
        return *scratchGPR;
    };
    auto getScratchFPR = [&]() {
        if (scratchFPR == nullptr) {
            localFPR = scope.AcquireDoubleScratch();
            scratchFPR = &localFPR;
        }
        return *scratchFPR;
    };

    auto loadConstant = [&](ArkSteedRegister reg) {
        if (constVertex->Is<HeapConstantVertex>()) {
            LoadConstantToRegister(constVertex, reg);
            return;
        }
        if (dest.GetRepresentation() == MachineRepresentation::Tagged) {
            DeoptTranslationKind valueKind = constVertex->Is<Float64ConstantVertex>()
                ? DeoptTranslationKind::FLOAT64_TO_TAGGED_DOUBLE
                : DeoptTranslationKind::TAGGED;
            __ Move(reg, GetConstantForDeopt(constVertex, valueKind));
            return;
        }
        LoadConstantToRegister(constVertex, reg);
    };

    if (dest.IsRegister()) {
        loadConstant(dest.GetRegister());
        return;
    }
    if (dest.IsDoubleRegister()) {
        Float64ConstantVertex *f64const = constVertex->Cast<Float64ConstantVertex>();
        __ Move(dest.GetDoubleRegister(), f64const->GetValue(), getScratchGPR());
        return;
    }
    ASSERT(dest.IsAnyStackSlot());

    if (dest.GetRepresentation() == MachineRepresentation::Float64) {
        Float64ConstantVertex *f64const = constVertex->Cast<Float64ConstantVertex>();
        __ StoreFloat64Constant(__ ToMemOperand(dest), f64const->GetValue(), getScratchGPR(), getScratchFPR());
        return;
    }

    ArkSteedRegister scratch = getScratchGPR();
    loadConstant(scratch);
    __ MoveRepr(dest.GetRepresentation(), __ ToMemOperand(dest), scratch);
}

void ArkSteedCodeGenerator::ExecuteGapMove(const InstructionOperand &dest, const InstructionOperand &src,
                                           const ArkSteedRegister *scratchGPR,
                                           const ArkSteedDoubleRegister *scratchFPR)
{
    ASSERT(dest.IsAllocated() && src.IsAllocated());
    const AllocatedState &destOp = AllocatedState::Cast(dest);
    const AllocatedState &srcOp = AllocatedState::Cast(src);

    // to do: Figure out why we have moves between different representations and whether we can avoid them.
    ASSERT((destOp.GetRepresentation() == srcOp.GetRepresentation()) ||
           ((destOp.GetRepresentation() == MachineRepresentation::Tagged ||
             destOp.GetRepresentation() == MachineRepresentation::Word64) &&
            (srcOp.GetRepresentation() == MachineRepresentation::Tagged ||
             srcOp.GetRepresentation() == MachineRepresentation::Word64)));

    MachineRepresentation repr = destOp.GetRepresentation();

    if (srcOp.IsRegister()) {
        if (destOp.IsRegister()) {
            __ MoveRepr(repr, destOp.GetRegister(), srcOp.GetRegister());
        } else if (destOp.IsAnyStackSlot()) {
            __ MoveRepr(repr, __ ToMemOperand(destOp), srcOp.GetRegister());
        } else {
            UNREACHABLE();
        }
    } else if (srcOp.IsDoubleRegister()) {
        if (destOp.IsDoubleRegister()) {
            __ Move(destOp.GetDoubleRegister(), srcOp.GetDoubleRegister());
        } else if (destOp.IsAnyStackSlot()) {
            __ StoreFloat64(__ ToMemOperand(destOp), srcOp.GetDoubleRegister());
        } else {
            UNREACHABLE();
        }
    } else if (srcOp.IsAnyStackSlot()) {
        ArkSteedAssembler::MemoryOperand srcMem = __ ToMemOperand(srcOp);
        if (destOp.IsRegister()) {
            __ MoveRepr(repr, destOp.GetRegister(), srcMem);
        } else if (destOp.IsDoubleRegister()) {
            __ LoadFloat64(destOp.GetDoubleRegister(), srcMem);
        } else {
            ASSERT(destOp.IsAnyStackSlot());
            if (repr == MachineRepresentation::Float64) {
                ASSERT(scratchFPR != nullptr);
                __ LoadFloat64(*scratchFPR, srcMem);
                __ StoreFloat64(__ ToMemOperand(destOp), *scratchFPR);
            } else if (scratchGPR != nullptr) {
                __ MoveRepr(repr, *scratchGPR, srcMem);
                __ MoveRepr(repr, __ ToMemOperand(destOp), *scratchGPR);
            } else {
                __ MoveRepr(repr, __ ToMemOperand(destOp), srcMem);
            }
        }
    }
}

// -------------------------------------------------------------------------
// Comment recording helpers
// -------------------------------------------------------------------------

void ArkSteedCodeGenerator::RecordComment(const char *msg)
{
    if (!__ IsCommentEnabled()) {
        return;
    }
    __ RecordComment(msg);
}

void ArkSteedCodeGenerator::RecordBlockComment(BB *block)
{
    if (!__ IsCommentEnabled()) {
        return;
    }
    // Set current block color for subsequent IR lines
    currentBlockColorIndex_ = GetBlockColorIndex(block->GetId());
    std::ostringstream ss;
    WITH_ANSI_COLOR_SCOPE(NthBrightColor(ss, currentBlockColorIndex_, withColors_)) {
        ss << "-- Block b" << block->GetId();
        if (block->IsDeferred()) {
            ss << " (deferred)";
        }

        // Print predecessors for merge blocks with their colors
        if (block->HasRegisterMergeState()) {
            const auto &predecessors = block->GetPredecessors();
            if (!predecessors.empty()) {
                ss << " <-- [";
                for (size_t i = 0; i < predecessors.size(); ++i) {
                    // Use predecessor's color for the block reference
                    int colorIndex = GetBlockColorIndex(predecessors[i]->GetId());
                    WITH_ANSI_COLOR_SCOPE(NthBrightColor(ss, colorIndex, withColors_)) {
                        ss << "b" << predecessors[i]->GetId();
                    }
                    ss << ", ";
                }
                ss << "]";
            }
        }
    }
    RecordComment(ss.str().c_str());
}

void ArkSteedCodeGenerator::RecordInlineTransitionComment(BB *block)
{
    if (!__ IsCommentEnabled()) {
        return;
    }
    const ArkSteedCompilationUnit *cur = (block == nullptr) ? nullptr : block->GetInlineOwnerUnit();
    if (cur == prevInlineUnit_) {
        return;
    }
    if (prevInlineUnit_ != nullptr) {
        std::ostringstream ss;
        ss << "EagerInline end "
           << MethodLiteral::ParseFunctionName(prevInlineUnit_->GetJSPandaFile(),
                                               prevInlineUnit_->GetMethod()->GetMethodId());
        RecordComment(ss.str().c_str());
    }
    if (cur != nullptr) {
        std::ostringstream ss;
        ss << "EagerInline begin "
           << MethodLiteral::ParseFunctionName(cur->GetJSPandaFile(), cur->GetMethod()->GetMethodId());
        RecordComment(ss.str().c_str());
    }
    prevInlineUnit_ = cur;
}

// The vertex comment is anchored at pcBefore (just before the vertex's first
// instruction) but only recorded after emission, so vertices that produce no
// machine code (e.g. InitialValue, constants, elided fallthrough jumps) are
// filtered out instead of piling up empty comment lines.
void ArkSteedCodeGenerator::RecordVertexComment(uint32_t pcBefore, Vertex *vertex)
{
    if (!__ IsCommentEnabled()) {
        return;
    }
    std::ostringstream ss;
    WITH_ANSI_COLOR_SCOPE(NthBrightColor(ss, currentBlockColorIndex_, withColors_)) {
        ss << "--   ";
    }
    ss << vertex->Dump(withColors_);
    AppendVertexSuccessorInfo(&ss, vertex);
    __ RecordCommentAt(pcBefore, ss.str().c_str());
}

void ArkSteedCodeGenerator::AppendVertexSuccessorInfo(std::ostringstream *ss, Vertex *vertex)
{
    if (!vertex->Is<ControlVertex>()) {
        return;
    }
    ControlVertex *control = vertex->Cast<ControlVertex>();
    auto blockRef = [this, ss](BB *block) {
        int colorIndex = GetBlockColorIndex(block->GetId());
        WITH_ANSI_COLOR_SCOPE(NthBrightColor(*ss, colorIndex, withColors_)) {
            *ss << "b" << block->GetId();
        }
    };
    if (auto *jump = control->TryCast<JumpVertex>(); jump != nullptr) {
        *ss << " --> [";
        blockRef(jump->Target());
        *ss << "]";
    } else if (auto *jumpLoop = control->TryCast<JumpLoopVertex>(); jumpLoop != nullptr) {
        *ss << " --> [";
        blockRef(jumpLoop->Target());
        *ss << "] (loop back)";
    } else if (auto *branch = control->TryCast<BranchControlVertex>(); branch != nullptr) {
        *ss << " --> [";
        blockRef(branch->IfTrue());
        if (IsNextBlockInLayout(branch->IfTrue())) {
            *ss << " (fallthrough)";
        }
        *ss << " if true, ";
        blockRef(branch->IfFalse());
        if (IsNextBlockInLayout(branch->IfFalse())) {
            *ss << " (fallthrough)";
        }
        *ss << " if false]";
    }
}

void ArkSteedCodeGenerator::RecordGapMoveComment(const InstructionOperand &src, const InstructionOperand &dest,
                                                 PhiVertex *phi)
{
    if (!__ IsCommentEnabled()) {
        return;
    }
    std::ostringstream ss;
    WITH_ANSI_COLOR_SCOPE(NthBrightColor(ss, currentBlockColorIndex_, withColors_)) {
        ss << "--   * " << src.Description() << " -> " << dest.Description();
        if (phi != nullptr) {
            std::string label = FormatVertexLabel(phi);
            // Phi vertices should be labelled during graph building
            ASSERT(label != "<unregistered>");
            ss << " (" << label << ")";
        }
    }
    RecordComment(ss.str().c_str());
}

void ArkSteedCodeGenerator::RecordSpillComment()
{
    if (__ IsCommentEnabled()) {
        std::ostringstream ss;
        WITH_ANSI_COLOR_SCOPE(NthBrightColor(ss, currentBlockColorIndex_, withColors_)) {
            ss << "--   Spill:";
        }
        RecordComment(ss.str().c_str());
    }
}

// Get color index for a block - uses graph coloring if computed, otherwise falls back to the raw block id.
int ArkSteedCodeGenerator::GetBlockColorIndex(int blockId) const
{
    if (blockColorsComputed_ && blockId >= 0 && static_cast<size_t>(blockId) < blockColorAssignment_.size()) {
        return blockColorAssignment_[blockId];
    }
    // Fallback to simple modulo when graph coloring is not computed
    return blockId;
}

// Compute graph coloring to ensure adjacent blocks have different colors
// Adjacent means: predecessor/successor relationship OR shared predecessor (branch targets)
// Only called when code comments are enabled to minimize JIT compilation overhead
void ArkSteedCodeGenerator::ComputeBlockColors()
{
    uint32_t numBlocks = graph_->NumBlocks();
    if (numBlocks <= 0) {
        return;
    }

    blockColorAssignment_.resize(numBlocks, -1);
    std::vector<std::vector<int>> adjacentBlocks;
    adjacentBlocks.resize(numBlocks);
    BuildBlockAdjacencyList(&adjacentBlocks);
    AssignBlockColors(adjacentBlocks);
    blockColorsComputed_ = true;
}

void ArkSteedCodeGenerator::BuildBlockAdjacencyList(std::vector<std::vector<int>> *adjacentBlocks)
{
    uint32_t numBlocks = graph_->NumBlocks();
    for (uint32_t i = 0; i < numBlocks; ++i) {
        BB *block = (*graph_)[i];
        int blockId = block->GetId();

        ControlVertex *control = block->GetControlVertex();
        if (control == nullptr) {
            continue;
        }

        ChunkVector<int> successorIds(graph_->GetChunk());
        if (auto *jump = control->TryCast<JumpVertex>(); jump != nullptr) {
            if (jump->Target() != nullptr) {
                successorIds.push_back(jump->Target()->GetId());
            }
        } else if (auto *jumpLoop = control->TryCast<JumpLoopVertex>(); jumpLoop != nullptr) {
            if (jumpLoop->Target() != nullptr) {
                successorIds.push_back(jumpLoop->Target()->GetId());
            }
        } else if (auto *branch = control->TryCast<BranchControlVertex>(); branch != nullptr) {
            if (branch->IfTrue() != nullptr) {
                successorIds.push_back(branch->IfTrue()->GetId());
            }
            if (branch->IfFalse() != nullptr) {
                successorIds.push_back(branch->IfFalse()->GetId());
            }
        }

        for (int succId : successorIds) {
            if (succId != blockId) {
                (*adjacentBlocks)[blockId].push_back(succId);
                (*adjacentBlocks)[succId].push_back(blockId);
            }
        }

        for (size_t j = 0; j < successorIds.size(); ++j) {
            for (size_t k = j + 1; k < successorIds.size(); ++k) {
                int succ1 = successorIds[j];
                int succ2 = successorIds[k];
                if (succ1 != succ2) {
                    (*adjacentBlocks)[succ1].push_back(succ2);
                    (*adjacentBlocks)[succ2].push_back(succ1);
                }
            }
        }
    }
}

void ArkSteedCodeGenerator::AssignBlockColors(const std::vector<std::vector<int>> &adjacentBlocks)
{
    uint32_t numBlocks = graph_->NumBlocks();
    for (uint32_t i = 0; i < numBlocks; ++i) {
        BB *block = (*graph_)[i];
        int blockId = block->GetId();

        bool usedColors[AnsiColorScope::NUM_BRIGHT_COLORS] = {false};
        for (int adjId : adjacentBlocks[blockId]) {
            if (adjId >= 0 && static_cast<size_t>(adjId) < blockColorAssignment_.size() && adjId < blockId &&
                blockColorAssignment_[adjId] >= 0) {
                usedColors[blockColorAssignment_[adjId]] = true;
            }
        }

        size_t color = 0;
        while (color < AnsiColorScope::NUM_BRIGHT_COLORS && usedColors[color]) {
            ++color;
        }

        blockColorAssignment_[blockId] = color % AnsiColorScope::NUM_BRIGHT_COLORS;
    }
}

uint32_t ArkSteedCodeGenerator::GetOrCreateInlineSite(const ArkSteedCompilationUnit *unit,
                                                      const ArkSteedInlinedCallerFrame *callerFrame)
{
    ASSERT(unit != nullptr);
    if (unit->IsTopLevel()) {
        if (inlineSiteUnits_.empty()) {
            inlineSiteUnits_.push_back({unit, 0, INVALID_INLINE_SITE_PARENT});
            uint32_t rootId = positionTableBuilder_->RegisterInlineSite({
                unit->GetMethodOffset(),
                static_cast<uint64_t>(reinterpret_cast<uintptr_t>(unit->GetMethodPcStart())),
                INVALID_INLINE_SITE_PARENT,
                0,
                unit->GetInlineDepth(),
            });
            ASSERT(rootId == TOP_LEVEL_INLINE_SITE_ID);
        }
        return TOP_LEVEL_INLINE_SITE_ID;
    }

    ASSERT(callerFrame != nullptr);
    ASSERT(callerFrame->GetCompilationUnit() == unit->GetCaller());
    uint32_t callerBcOffset = callerFrame->GetResumeBcOffset();
    uint32_t parentSiteId =
        GetOrCreateInlineSite(unit->GetCaller(), callerFrame->GetParent());
    for (size_t i = 0; i < inlineSiteUnits_.size(); ++i) {
        const InlineSiteKey &key = inlineSiteUnits_[i];
        if (key.unit == unit && key.callerBcOffset == callerBcOffset && key.parentSiteId == parentSiteId) {
            return static_cast<uint32_t>(i);
        }
    }

    uint32_t siteId = positionTableBuilder_->RegisterInlineSite({
        unit->GetMethodOffset(),
        static_cast<uint64_t>(reinterpret_cast<uintptr_t>(unit->GetMethodPcStart())),
        parentSiteId,
        callerBcOffset,
        unit->GetInlineDepth(),
    });
    inlineSiteUnits_.push_back({unit, callerBcOffset, parentSiteId});
    ASSERT(siteId == inlineSiteUnits_.size() - 1);
    return siteId;
}

void ArkSteedCodeGenerator::RecordPositionBoundary(uint32_t pcBefore, uint32_t bcOffset)
{
    if (positionTableBuilder_ == nullptr) {
        return;
    }
    uint32_t inlineSiteId = TOP_LEVEL_INLINE_SITE_ID;
    if (currentPositionUnit_ != nullptr && !currentPositionUnit_->IsTopLevel()) {
        inlineSiteId = GetOrCreateInlineSite(currentPositionUnit_, currentPositionCallerFrame_);
    }
    // Only record when code was actually emitted at this pcBefore.
    // This avoids recording boundaries for vertices that produced no code.
    positionTableBuilder_->RecordBoundary(pcBefore, bcOffset, inlineSiteId);
}

#undef __
}  // namespace panda::ecmascript::arksteed

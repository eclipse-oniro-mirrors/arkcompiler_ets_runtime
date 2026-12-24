/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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

#include "ecmascript/compiler/post_schedule.h"


#include "ecmascript/compiler/circuit_builder-inl.h"
#include "ecmascript/js_tagged_value_internals.h"
#include "ecmascript/mem/region.h"

namespace panda::ecmascript::kungfu {
void PostSchedule::Run(ControlFlowGraph &cfg)
{
    GenerateExtraBB(cfg);

    if (IsLogEnabled()) {
        LOG_COMPILER(INFO) << "";
        LOG_COMPILER(INFO) << "\033[34m"
                           << "===================="
                           << " After post schedule "
                           << "[" << GetMethodName() << "]"
                           << "===================="
                           << "\033[0m";
        PrintGraph("Build extra basic block for scheduled gates", cfg);
        LOG_COMPILER(INFO) << "\033[34m" << "========================= End ==========================" << "\033[0m";
    }
}

void PostSchedule::GenerateExtraBB(ControlFlowGraph &cfg)
{
    size_t bbNum = cfg.size();
    size_t bbIdx = 0;
    while (bbIdx < bbNum) {
        const std::vector<GateRef>& bb = cfg.at(bbIdx);
        size_t instNum = bb.size();
        size_t instIdx = 0;
        while (instIdx < instNum) {
            const std::vector<GateRef>& currentBB = cfg.at(bbIdx);
            GateRef current = currentBB[instIdx];
            OpCode opcode = acc_.GetOpCode(current);
            bool needRetraverse = false;
            switch (opcode) {
                case OpCode::HEAP_ALLOC: {
                    if (isStwCopyStub_) {
                        needRetraverse = VisitHeapAlloc(current, cfg, bbIdx, instIdx);
                    } else {
                        needRetraverse = VisitHeapAllocForCMCGC(current, cfg, bbIdx, instIdx);
                    }

                    break;
                }
                case OpCode::STORE: {
                    needRetraverse = VisitStore(current, cfg, bbIdx, instIdx, false);
                    break;
                }
                case OpCode::STORE_TO_COMPRESSED: {
#ifdef USE_COMPRESSED_POINTER
                    needRetraverse = VisitStore(current, cfg, bbIdx, instIdx, true);
#else
                    needRetraverse = VisitStore(current, cfg, bbIdx, instIdx, false);
#endif
                    break;
                }
                case OpCode::LOAD: {
                    needRetraverse = VisitLoad(current, cfg, bbIdx, instIdx);
                    break;
                }
                case OpCode::LOAD_FROM_COMPRESSED: {
#ifdef USE_COMPRESSED_POINTER
                    needRetraverse = VisitLoadFromCompressed(current, cfg, bbIdx, instIdx,
                                                             CompressedLoadVariant::PLAIN);
#else
                    needRetraverse = VisitLoad(current, cfg, bbIdx, instIdx);
#endif
                    break;
                }
                case OpCode::LOAD_CANONICAL_FROM_COMPRESSED: {
#ifdef USE_COMPRESSED_POINTER
                    needRetraverse = VisitLoadFromCompressed(current, cfg, bbIdx, instIdx,
                                                             CompressedLoadVariant::CANONICAL);
#else
                    needRetraverse = VisitLoad(current, cfg, bbIdx, instIdx);
#endif
                    break;
                }
                case OpCode::LOAD_HCLASS_OPCODE: {
                    needRetraverse = VisitLoad(current, cfg, bbIdx, instIdx, true);
                    break;
                }
                default: {
                    break;
                }
            }
            const std::vector<GateRef>& refreshedBB = cfg.at(bbIdx);
            instNum = refreshedBB.size();
            instIdx = needRetraverse ? 0 : (instIdx + 1);
        }
        bbNum = cfg.size();
        bbIdx++;
    }
}

bool PostSchedule::VisitHeapAlloc(GateRef gate, ControlFlowGraph &cfg, size_t bbIdx, size_t instIdx)
{
    int64_t flag = static_cast<int64_t>(acc_.TryGetValue(gate));
    ASSERT(flag == RegionSpaceFlag::IN_YOUNG_SPACE ||
           flag == RegionSpaceFlag::IN_SHARED_OLD_SPACE ||
           flag == RegionSpaceFlag::IN_SHARED_NON_MOVABLE ||
           flag == RegionSpaceFlag::IN_OLD_SPACE);
    std::vector<GateRef> currentBBGates;
    std::vector<GateRef> successBBGates;
    std::vector<GateRef> failBBGates;
    std::vector<GateRef> endBBGates;
    if constexpr (G_USE_CMS_GC) {
        // fixme: refactor and support ir
        if (flag == RegionSpaceFlag::IN_YOUNG_SPACE) {
            LoweringHeapAllocate(gate, currentBBGates, successBBGates, failBBGates, endBBGates, flag);
            ReplaceGateDirectly(currentBBGates, cfg, bbIdx, instIdx);
            return false;
        }
    }
    if (flag == RegionSpaceFlag::IN_OLD_SPACE) {
        LoweringHeapAllocate(gate, currentBBGates, successBBGates, failBBGates, endBBGates, flag);
        ReplaceGateDirectly(currentBBGates, cfg, bbIdx, instIdx);
        return false;
    } else {
        LoweringHeapAllocAndPrepareScheduleGate(gate, currentBBGates, successBBGates, failBBGates, endBBGates, flag);
    }
#if defined(ARK_ASAN_ON)
    ReplaceGateDirectly(currentBBGates, cfg, bbIdx, instIdx);
    return false;
#else
    ReplaceBBState(cfg, bbIdx, currentBBGates, endBBGates);
    ScheduleEndBB(endBBGates, cfg, bbIdx, instIdx);
    ScheduleNewBB(successBBGates, cfg, bbIdx);
    ScheduleNewBB(failBBGates, cfg, bbIdx);
    ScheduleCurrentBB(currentBBGates, cfg, bbIdx, instIdx);
    return true;
#endif
}

bool PostSchedule::VisitHeapAllocForCMCGC(GateRef gate, ControlFlowGraph &cfg, size_t bbIdx, size_t instIdx)
{
    int64_t flag = static_cast<int64_t>(acc_.TryGetValue(gate));
    ASSERT(flag == RegionSpaceFlag::IN_YOUNG_SPACE ||
           flag == RegionSpaceFlag::IN_SHARED_OLD_SPACE ||
           flag == RegionSpaceFlag::IN_SHARED_NON_MOVABLE ||
           flag == RegionSpaceFlag::IN_OLD_SPACE);
    std::vector<GateRef> currentBBGates;
    std::vector<GateRef> successBBGates;
    std::vector<GateRef> failBBGates;
    std::vector<GateRef> endBBGates;
    if (flag == RegionSpaceFlag::IN_OLD_SPACE ||
        flag == RegionSpaceFlag::IN_SHARED_OLD_SPACE ||
        flag == RegionSpaceFlag::IN_SHARED_NON_MOVABLE) {
        LoweringHeapAllocate(gate, currentBBGates, successBBGates, failBBGates, endBBGates, flag);
        ReplaceGateDirectly(currentBBGates, cfg, bbIdx, instIdx);
        return false;
    } else {
        LoweringHeapAllocAndPrepareScheduleGateForCMCGC(
            gate, currentBBGates, successBBGates, failBBGates, endBBGates, flag);
    }
#if defined(ARK_ASAN_ON)
    ReplaceGateDirectly(currentBBGates, cfg, bbIdx, instIdx);
    return false;
#else
    ReplaceBBState(cfg, bbIdx, currentBBGates, endBBGates);
    ScheduleEndBB(endBBGates, cfg, bbIdx, instIdx);
    ScheduleNewBB(successBBGates, cfg, bbIdx);
    ScheduleNewBB(failBBGates, cfg, bbIdx);
    ScheduleCurrentBB(currentBBGates, cfg, bbIdx, instIdx);
    return true;
#endif
}

void PostSchedule::ReplaceGateDirectly(std::vector<GateRef> &gates, ControlFlowGraph &cfg, size_t bbIdx, size_t instIdx)
{
    std::vector<GateRef>& bb = cfg.at(bbIdx);
    bb.insert(bb.begin() + instIdx, gates.begin(), gates.end());
    bb.erase(bb.begin() + instIdx + gates.size());
}

void PostSchedule::ScheduleEndBB(std::vector<GateRef> &gates, ControlFlowGraph &cfg, size_t bbIdx, size_t instIdx)
{
    std::vector<GateRef>& bb = cfg.at(bbIdx);
    if (instIdx > 0) {
        gates.insert(gates.begin() + 1, bb.begin(), bb.begin() + instIdx);  // 1: after state gate
    }
    cfg.insert(cfg.begin() + bbIdx + 1, std::move(gates));  // 1: after current bb
}

void PostSchedule::ScheduleNewBB(std::vector<GateRef> &gates, ControlFlowGraph &cfg, size_t bbIdx)
{
    if (!gates.empty()) {
        cfg.insert(cfg.begin() + bbIdx + 1, std::move(gates));
    }
}

void PostSchedule::ScheduleCurrentBB(const std::vector<GateRef> &gates, ControlFlowGraph &cfg, size_t bbIdx,
                                     size_t instIdx)
{
    std::vector<GateRef>& bb = cfg.at(bbIdx);
    if (instIdx == 0) {
        bb.erase(bb.begin());
    } else {
        bb.erase(bb.begin(), bb.begin() + instIdx + 1);  // 1: include current gate
    }
    bb.insert(bb.begin(), gates.begin(), gates.end());
}

void PostSchedule::PrepareToScheduleNewGate(GateRef gate, std::vector<GateRef> &gates)
{
    gates.emplace_back(gate);
}

void PostSchedule::ReplaceBBState(ControlFlowGraph &cfg, size_t bbIdx, std::vector<GateRef> &currentBBGates,
                                  std::vector<GateRef> &endBBGates)
{
    GateRef floatBranch = currentBBGates[0];
    ASSERT(acc_.GetOpCode(floatBranch) == OpCode::IF_BRANCH);
    GateRef endBBState = endBBGates[0];
    ASSERT(acc_.GetOpCode(endBBState) == OpCode::MERGE);
    std::vector<GateRef>& bb = cfg.at(bbIdx);
    GateRef currentBBState = bb[0];
    ASSERT(acc_.IsState(currentBBState));

    OpCode opcode = acc_.GetOpCode(currentBBState);
    switch (opcode) {
        case OpCode::DEOPT_CHECK:
        case OpCode::RETURN:
        case OpCode::RETURN_VOID:
        case OpCode::IF_BRANCH:
        case OpCode::SWITCH_BRANCH: {
            GateRef stateIn = acc_.GetState(currentBBState, 0);
            acc_.ReplaceStateIn(floatBranch, stateIn);
            acc_.ReplaceStateIn(currentBBState, endBBState);
            break;
        }
        case OpCode::STATE_ENTRY:
        case OpCode::ORDINARY_BLOCK:
        case OpCode::IF_TRUE:
        case OpCode::IF_FALSE:
        case OpCode::SWITCH_CASE:
        case OpCode::DEFAULT_CASE:
        case OpCode::MERGE:
        case OpCode::LOOP_BEGIN:
        case OpCode::LOOP_BACK: {
            acc_.ReplaceControlGate(currentBBState, endBBState);
            acc_.ReplaceStateIn(floatBranch, currentBBState);
            currentBBGates.insert(currentBBGates.begin(), currentBBState);
            bb[0] = builder_.Nop();
            break;
        }
        default: {
            LOG_ECMA(FATAL) << "this branch is unreachable with opcode:" << opcode;
            UNREACHABLE();
        }
    }
}

void PostSchedule::LoweringHeapAllocAndPrepareScheduleGate(GateRef gate,
                                                           std::vector<GateRef> &currentBBGates,
                                                           std::vector<GateRef> &successBBGates,
                                                           std::vector<GateRef> &failBBGates,
                                                           std::vector<GateRef> &endBBGates,
                                                           [[maybe_unused]] int64_t flag)
{
#if defined(ARK_ASAN_ON)
    LoweringHeapAllocate(gate, currentBBGates, successBBGates, failBBGates, endBBGates, flag);
#else
    Environment env(gate, circuit_, &builder_);
    Label exit(&builder_);
    GateRef glue = acc_.GetValueIn(gate, 0);
    GateRef size = acc_.GetValueIn(gate, 1);
    GateRef hole = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSTaggedValue::VALUE_HOLE, GateType::TaggedValue());
    DEFVALUE(result, (&builder_), VariableType::JS_ANY(), hole);
    Label success(&builder_);
    Label callRuntime(&builder_);

    size_t topOffset;
    size_t endOffset;
    if (flag == RegionSpaceFlag::IN_SHARED_OLD_SPACE) {
        topOffset = JSThread::GlueData::GetSOldSpaceAllocationTopAddressOffset(false);
        endOffset = JSThread::GlueData::GetSOldSpaceAllocationEndAddressOffset(false);
    } else if (flag == RegionSpaceFlag::IN_SHARED_NON_MOVABLE) {
        topOffset = JSThread::GlueData::GetSNonMovableSpaceAllocationTopAddressOffset(false);
        endOffset = JSThread::GlueData::GetSNonMovableSpaceAllocationEndAddressOffset(false);
    } else {
        ASSERT(flag == RegionSpaceFlag::IN_YOUNG_SPACE);
        ASSERT(!G_USE_CMS_GC);
        topOffset = JSThread::GlueData::GetNewSpaceAllocationTopAddressOffset(false);
        endOffset = JSThread::GlueData::GetNewSpaceAllocationEndAddressOffset(false);
    }
    GateRef topAddrOffset = circuit_->GetConstantGateWithoutCache(MachineType::I64, topOffset, GateType::NJSValue());
    GateRef endAddrOffset = circuit_->GetConstantGateWithoutCache(MachineType::I64, endOffset, GateType::NJSValue());
    GateRef topAddrAddr = builder_.PtrAdd(glue, topAddrOffset);
    GateRef endAddrAddr = builder_.PtrAdd(glue, endAddrOffset);
    GateRef topAddress = builder_.LoadFromAddressWithoutBarrier(VariableType::NATIVE_POINTER(), topAddrAddr);
    GateRef endAddress = builder_.LoadFromAddressWithoutBarrier(VariableType::NATIVE_POINTER(), endAddrAddr);
    GateRef addrOffset = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
    GateRef rawTopAddr = builder_.PtrAdd(topAddress, addrOffset);
    GateRef rawEndAddr = builder_.PtrAdd(endAddress, addrOffset);
    GateRef top = builder_.LoadFromAddressWithoutBarrier(VariableType::JS_POINTER(), rawTopAddr);
    GateRef end = builder_.LoadFromAddressWithoutBarrier(VariableType::JS_POINTER(), rawEndAddr);

    GateRef newTop = builder_.PtrAdd(top, size);
    GateRef condition = builder_.Int64GreaterThan(newTop, end);
    auto currentLabel = env.GetCurrentLabel();
    BRANCH_CIR(condition, &callRuntime, &success);
    {
        GateRef ifBranch = currentLabel->GetControl();
        PrepareToScheduleNewGate(ifBranch, currentBBGates);
        PrepareToScheduleNewGate(condition, currentBBGates);
        PrepareToScheduleNewGate(newTop, currentBBGates);
        PrepareToScheduleNewGate(end, currentBBGates);
        PrepareToScheduleNewGate(top, currentBBGates);
        PrepareToScheduleNewGate(rawEndAddr, currentBBGates);
        PrepareToScheduleNewGate(rawTopAddr, currentBBGates);
        PrepareToScheduleNewGate(topAddress, currentBBGates);
        PrepareToScheduleNewGate(endAddress, currentBBGates);
        PrepareToScheduleNewGate(addrOffset, currentBBGates);
        PrepareToScheduleNewGate(topAddrAddr, currentBBGates);
        PrepareToScheduleNewGate(endAddrAddr, currentBBGates);
        PrepareToScheduleNewGate(topAddrOffset, currentBBGates);
        PrepareToScheduleNewGate(endAddrOffset, currentBBGates);
        PrepareToScheduleNewGate(hole, currentBBGates);
    }
    builder_.Bind(&success);
    {
        GateRef ifFalse = builder_.GetState();
        GateRef addr = builder_.PtrAdd(topAddress, addrOffset);
        builder_.StoreWithoutBarrier(VariableType::NATIVE_POINTER(), addr, newTop);
        GateRef store = builder_.GetDepend();
        result = top;
        builder_.Jump(&exit);
        {
            GateRef ordinaryBlock = success.GetControl();
            PrepareToScheduleNewGate(ordinaryBlock, successBBGates);
            PrepareToScheduleNewGate(store, successBBGates);
            PrepareToScheduleNewGate(addr, successBBGates);
            PrepareToScheduleNewGate(ifFalse, successBBGates);
        }
    }
    builder_.Bind(&callRuntime);
    {
        GateRef ifTrue = builder_.GetState();
        GateRef taggedIntMask = circuit_->GetConstantGateWithoutCache(
            MachineType::I64, JSTaggedValue::TAG_INT, GateType::NJSValue());
        GateRef taggedSize = builder_.Int64Or(size, taggedIntMask);
        GateRef target = Circuit::NullGate();
        if (flag == RegionSpaceFlag::IN_SHARED_OLD_SPACE) {
            target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, RTSTUB_ID(AllocateInSOld),
                                                           GateType::NJSValue());
        } else if (flag == RegionSpaceFlag::IN_SHARED_NON_MOVABLE) {
            target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, RTSTUB_ID(AllocateInSNonMovable),
                                                           GateType::NJSValue());
        } else {
            ASSERT(flag == RegionSpaceFlag::IN_YOUNG_SPACE);
            target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, RTSTUB_ID(AllocateInYoung),
                                                           GateType::NJSValue());
        }
        const CallSignature *cs = RuntimeStubCSigns::Get(RTSTUB_ID(CallRuntime));
        ASSERT(cs->IsRuntimeStub());
        GateRef reseverdFrameState = Circuit::NullGate();
        std::vector<GateRef> args { taggedSize };
        // keep same with CircuitBuilder::Call: only when condition is true, we pass FrameState.
        if (builder_.GetCircuit()->IsOptimizedOrFastJit()) {
            reseverdFrameState = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
            args.push_back(reseverdFrameState);
        }
        // here in order to schedule all the intermediate value,
        // framestate is solved out from CircuitBuilder::Call,
        // so hirGate must be NullGate to prevent duplicated operation.
        GateRef slowResult = builder_.Call(cs, glue, target, builder_.GetDepend(),
                                           args, Circuit::NullGate(), "Heap alloc");
        result = slowResult;
        builder_.Jump(&exit);
        {
            GateRef ordinaryBlock = callRuntime.GetControl();
            PrepareToScheduleNewGate(ordinaryBlock, failBBGates);
            PrepareToScheduleNewGate(slowResult, failBBGates);
            PrepareToScheduleNewGate(target, failBBGates);
            PrepareToScheduleNewGate(taggedSize, failBBGates);
            if (builder_.GetCircuit()->IsOptimizedOrFastJit()) {
                PrepareToScheduleNewGate(reseverdFrameState, failBBGates);
            }
            PrepareToScheduleNewGate(taggedIntMask, failBBGates);
            PrepareToScheduleNewGate(ifTrue, failBBGates);
        }
    }
    builder_.Bind(&exit);
    {
        GateRef merge = builder_.GetState();
        GateRef phi = *result;
        PrepareToScheduleNewGate(merge, endBBGates);
        PrepareToScheduleNewGate(phi, endBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), *result);
#endif
}

void PostSchedule::LoweringHeapAllocAndPrepareScheduleGateForCMCGC(GateRef gate,
                                                                   std::vector<GateRef> &currentBBGates,
                                                                   std::vector<GateRef> &successBBGates,
                                                                   std::vector<GateRef> &failBBGates,
                                                                   std::vector<GateRef> &endBBGates,
                                                                   [[maybe_unused]] int64_t flag)
{
#if defined(ARK_ASAN_ON)
    LoweringHeapAllocate(gate, currentBBGates, successBBGates, failBBGates, endBBGates, flag);
#else
    Environment env(gate, circuit_, &builder_);
    Label exit(&builder_);
    GateRef glue = acc_.GetValueIn(gate, 0);
    GateRef size = acc_.GetValueIn(gate, 1);
    GateRef hole = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSTaggedValue::VALUE_HOLE, GateType::TaggedValue());
    DEFVALUE(result, (&builder_), VariableType::JS_ANY(), hole);
    Label success(&builder_);
    Label callRuntime(&builder_);

    ASSERT(flag == RegionSpaceFlag::IN_YOUNG_SPACE);
    size_t allocBufferOffset = JSThread::GlueData::GetAllocBufferOffset(false);
    GateRef allocBufferAddrOffset = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, allocBufferOffset, GateType::NJSValue());
    GateRef allocBufferAddr = builder_.PtrAdd(glue, allocBufferAddrOffset);
    GateRef allocBufferAddress =
        builder_.LoadFromAddressWithoutBarrier(VariableType::NATIVE_POINTER(), allocBufferAddr);

    GateRef addrOffset = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
    GateRef tlRegionAddr = builder_.PtrAdd(allocBufferAddress, addrOffset);
    GateRef tlRegionAddress = builder_.LoadFromAddressWithoutBarrier(VariableType::NATIVE_POINTER(), tlRegionAddr);
    GateRef allocPtrAddr = builder_.PtrAdd(tlRegionAddress, addrOffset);
    GateRef allocPtr = builder_.LoadFromAddressWithoutBarrier(VariableType::JS_POINTER(), allocPtrAddr);
    GateRef regionEndOffset = circuit_->GetConstantGateWithoutCache(MachineType::I64, 8, GateType::NJSValue());
    GateRef regionEndAddr = builder_.PtrAdd(tlRegionAddress, regionEndOffset);
    GateRef regionEnd = builder_.LoadFromAddressWithoutBarrier(VariableType::JS_POINTER(), regionEndAddr);

    GateRef newAllocPtr = builder_.PtrAdd(allocPtr, size);
    GateRef condition = builder_.Int64GreaterThan(newAllocPtr, regionEnd);
    auto currentLabel = env.GetCurrentLabel();
    BRANCH_CIR(condition, &callRuntime, &success);
    {
        GateRef ifBranch = currentLabel->GetControl();
        PrepareToScheduleNewGate(ifBranch, currentBBGates);
        PrepareToScheduleNewGate(condition, currentBBGates);
        PrepareToScheduleNewGate(newAllocPtr, currentBBGates);
        PrepareToScheduleNewGate(regionEnd, currentBBGates);
        PrepareToScheduleNewGate(allocPtr, currentBBGates);
        PrepareToScheduleNewGate(regionEndAddr, currentBBGates);
        PrepareToScheduleNewGate(regionEndOffset, currentBBGates);
        PrepareToScheduleNewGate(allocPtrAddr, currentBBGates);
        PrepareToScheduleNewGate(tlRegionAddress, currentBBGates);
        PrepareToScheduleNewGate(tlRegionAddr, currentBBGates);
        PrepareToScheduleNewGate(addrOffset, currentBBGates);
        PrepareToScheduleNewGate(allocBufferAddress, currentBBGates);
        PrepareToScheduleNewGate(allocBufferAddr, currentBBGates);
        PrepareToScheduleNewGate(allocBufferAddrOffset, currentBBGates);
        PrepareToScheduleNewGate(hole, currentBBGates);
    }
    builder_.Bind(&success);
    {
        GateRef ifFalse = builder_.GetState();
        GateRef addr = builder_.PtrAdd(allocPtrAddr, addrOffset);
        builder_.StoreWithoutBarrier(VariableType::NATIVE_POINTER(), addr, newAllocPtr);
        GateRef store = builder_.GetDepend();
        result = allocPtr;
        builder_.Jump(&exit);
        {
            GateRef ordinaryBlock = success.GetControl();
            PrepareToScheduleNewGate(ordinaryBlock, successBBGates);
            PrepareToScheduleNewGate(store, successBBGates);
            PrepareToScheduleNewGate(addr, successBBGates);
            PrepareToScheduleNewGate(ifFalse, successBBGates);
        }
    }
    builder_.Bind(&callRuntime);
    {
        GateRef ifTrue = builder_.GetState();
        GateRef taggedIntMask = circuit_->GetConstantGateWithoutCache(
            MachineType::I64, JSTaggedValue::TAG_INT, GateType::NJSValue());
        GateRef taggedSize = builder_.Int64Or(size, taggedIntMask);
        GateRef target = Circuit::NullGate();
        if (flag == RegionSpaceFlag::IN_SHARED_OLD_SPACE) {
            target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, RTSTUB_ID(AllocateInSOld),
                                                           GateType::NJSValue());
        } else if (flag == RegionSpaceFlag::IN_SHARED_NON_MOVABLE) {
            target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, RTSTUB_ID(AllocateInSNonMovable),
                                                           GateType::NJSValue());
        } else {
            ASSERT(flag == RegionSpaceFlag::IN_YOUNG_SPACE);
            target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, RTSTUB_ID(AllocateInYoung),
                                                           GateType::NJSValue());
        }
        const CallSignature *cs = RuntimeStubCSigns::Get(RTSTUB_ID(CallRuntime));
        ASSERT(cs->IsRuntimeStub());
        GateRef reseverdFrameState = Circuit::NullGate();
        std::vector<GateRef> args { taggedSize };
        // keep same with CircuitBuilder::Call: only when condition is true, we pass FrameState.
        if (builder_.GetCircuit()->IsOptimizedOrFastJit()) {
            reseverdFrameState = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
            args.push_back(reseverdFrameState);
        }
        // here in order to schedule all the intermediate value,
        // framestate is solved out from CircuitBuilder::Call,
        // so hirGate must be NullGate to prevent duplicated operation.
        GateRef slowResult = builder_.Call(cs, glue, target, builder_.GetDepend(),
                                           args, Circuit::NullGate(), "Heap alloc");
        result = slowResult;
        builder_.Jump(&exit);
        {
            GateRef ordinaryBlock = callRuntime.GetControl();
            PrepareToScheduleNewGate(ordinaryBlock, failBBGates);
            PrepareToScheduleNewGate(slowResult, failBBGates);
            PrepareToScheduleNewGate(target, failBBGates);
            PrepareToScheduleNewGate(taggedSize, failBBGates);
            if (builder_.GetCircuit()->IsOptimizedOrFastJit()) {
                PrepareToScheduleNewGate(reseverdFrameState, failBBGates);
            }
            PrepareToScheduleNewGate(taggedIntMask, failBBGates);
            PrepareToScheduleNewGate(ifTrue, failBBGates);
        }
    }
    builder_.Bind(&exit);
    {
        GateRef merge = builder_.GetState();
        GateRef phi = *result;
        PrepareToScheduleNewGate(merge, endBBGates);
        PrepareToScheduleNewGate(phi, endBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), *result);
#endif
}

void PostSchedule::LoweringHeapAllocate(GateRef gate,
                                        std::vector<GateRef> &currentBBGates,
                                        std::vector<GateRef> &successBBGates,
                                        std::vector<GateRef> &failBBGates,
                                        std::vector<GateRef> &endBBGates,
                                        int64_t flag)
{
    Environment env(gate, circuit_, &builder_);
    (void)successBBGates;
    (void)failBBGates;
    (void)endBBGates;
    GateRef glue = acc_.GetValueIn(gate, 0);
    GateRef size = acc_.GetValueIn(gate, 1);
    GateRef taggedIntMask = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSTaggedValue::TAG_INT, GateType::NJSValue());
    GateRef taggedSize = builder_.Int64Or(size, taggedIntMask);
    auto id = RTSTUB_ID(AllocateInYoung);
    if (flag == RegionSpaceFlag::IN_SHARED_OLD_SPACE) {
        id = RTSTUB_ID(AllocateInSOld);
    } else if (flag == RegionSpaceFlag::IN_SHARED_NON_MOVABLE) {
        id = RTSTUB_ID(AllocateInSNonMovable);
    } else if (flag == RegionSpaceFlag::IN_OLD_SPACE) {
        id = RTSTUB_ID(AllocateInOld);
    } else {
        ASSERT(flag == RegionSpaceFlag::IN_YOUNG_SPACE);
    }
    GateRef target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, id, GateType::NJSValue());
    const CallSignature *cs = RuntimeStubCSigns::Get(RTSTUB_ID(CallRuntime));
    ASSERT(cs->IsRuntimeStub());
    GateRef reseverdFrameState = Circuit::NullGate();
    std::vector<GateRef> args { taggedSize };
    // keep same with CircuitBuilder::Call: only when condition is true, we pass the other two args.
    if (builder_.GetCircuit()->IsOptimizedOrFastJit()) {
        reseverdFrameState = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
        args.push_back(reseverdFrameState);
    }
    // here in order to schedule all the intermediate value,
    // framestate is solved out from CircuitBuilder::Call,
    // so hirGate must be NullGate to prevent duplicated operation.
    GateRef result = builder_.Call(cs, glue, target, builder_.GetDepend(), args, Circuit::NullGate(), "Heap alloc");
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), result);

    // Must keep the order of value-in/depend-in
    PrepareToScheduleNewGate(result, currentBBGates);
    PrepareToScheduleNewGate(target, currentBBGates);
    PrepareToScheduleNewGate(taggedSize, currentBBGates);
    if (builder_.GetCircuit()->IsOptimizedOrFastJit()) {
        PrepareToScheduleNewGate(reseverdFrameState, currentBBGates);
    }
    PrepareToScheduleNewGate(taggedIntMask, currentBBGates);
    return;
}

bool PostSchedule::VisitStore(GateRef gate, ControlFlowGraph &cfg, size_t bbIdx, size_t instIdx,
    bool isCompressed)
{
#ifndef USE_COMPRESSED_POINTER
    ASSERT(!isCompressed);
#endif
    std::vector<GateRef> currentBBGates;
    std::vector<GateRef> barrierBBGates;
    std::vector<GateRef> endBBGates;
#ifndef ARK_USE_SATB_BARRIER
    MemoryAttribute::Barrier kind = GetBarrierKind(gate);
#else
    GateRef value = acc_.GetValueIn(gate, 3);  // 3: value
    MemoryAttribute::Barrier kind = GetBarrierKind(gate);
    // Compressed stores keep the barrier kind recorded on the gate; the SATB widening only
    // reproduces the historical full-width store behavior.
    if (!isCompressed && (acc_.GetMachineType(value) == MachineType::ANYVALUE ||
        acc_.GetMachineType(value) == MachineType::ARCH ||
        acc_.GetMachineType(value) == MachineType::I64)) {
        kind = MemoryAttribute::Barrier::NEED_BARRIER;
    }
#endif
    switch (kind) {
        case MemoryAttribute::Barrier::UNKNOWN_BARRIER: {
            if (isCompressed) {
                LoweringStoreToCompressedUnknownBarrierAndPrepareScheduleGate(gate, currentBBGates,
                    barrierBBGates, endBBGates);
            } else {
                LoweringStoreUnknownBarrierAndPrepareScheduleGate(gate, currentBBGates, barrierBBGates,
                    endBBGates);
            }
            ReplaceBBState(cfg, bbIdx, currentBBGates, endBBGates);
            ScheduleEndBB(endBBGates, cfg, bbIdx, instIdx);
            ScheduleNewBB(barrierBBGates, cfg, bbIdx);
            ScheduleCurrentBB(currentBBGates, cfg, bbIdx, instIdx);
            return true;
        }
        case MemoryAttribute::Barrier::NEED_BARRIER: {
            if (isCompressed) {
                LoweringStoreToCompressedWithBarrierAndPrepareScheduleGate(gate, currentBBGates);
            } else {
                LoweringStoreWithBarrierAndPrepareScheduleGate(gate, currentBBGates);
            }
            ReplaceGateDirectly(currentBBGates, cfg, bbIdx, instIdx);
            return false;
        }
        case MemoryAttribute::Barrier::NO_BARRIER: {
            if (isCompressed) {
                LoweringStoreToCompressedNoBarrierAndPrepareScheduleGate(gate, currentBBGates);
            } else {
                LoweringStoreNoBarrierAndPrepareScheduleGate(gate, currentBBGates);
            }
            ReplaceGateDirectly(currentBBGates, cfg, bbIdx, instIdx);
            return false;
        }
        default: {
            UNREACHABLE();
            return false;
        }
    }
    return false;
}

MemoryAttribute::Barrier PostSchedule::GetBarrierKind(GateRef gate)
{
    MemoryAttribute mAttr = acc_.GetMemoryAttribute(gate);
    if (!acc_.IsGCRelated(gate)) {
        return MemoryAttribute::Barrier::NO_BARRIER;
    }
    return mAttr.GetBarrier();
}

int PostSchedule::SelectBarrier(MemoryAttribute::ShareFlag share, const CallSignature*& cs,
                                std::string_view& comment, bool isCompressed)
{
    int index = 0;
    if (!isStwCopyStub_) {
        index = isCompressed ? CommonStubCSigns::SetValueToCompressedWithBarrier
                             : CommonStubCSigns::SetValueWithBarrier;
        cs = CommonStubCSigns::Get(index);
        comment = isCompressed ? "compressed store barrier\0" : "cmcgc store barrier\0";
        return index;
    }
    switch (share) {
        case MemoryAttribute::UNKNOWN:
            if (fastBarrier_) {
                index = isCompressed ? RuntimeStubCSigns::ID_ASMFastWriteBarrierForCompressed
                                     : RuntimeStubCSigns::ID_ASMFastWriteBarrier;
                cs = RuntimeStubCSigns::Get(index);
                comment = isCompressed ? "asm compressed store barrier\0" : "asm store barrier\0";
            } else {
                index = isCompressed ? CommonStubCSigns::SetValueToCompressedWithBarrier
                                     : CommonStubCSigns::SetValueWithBarrier;
                cs = CommonStubCSigns::Get(index);
                comment = isCompressed ? "compressed store barrier\0" : "store barrier\0";
            }
            break;
        case MemoryAttribute::SHARED:
            index = isCompressed ? CommonStubCSigns::SetSValueToCompressedWithBarrier
                                 : CommonStubCSigns::SetSValueWithBarrier;
            cs = CommonStubCSigns::Get(index);
            comment = isCompressed ? "compressed store share barrier\0" : "store share barrier\0";
            break;
        case MemoryAttribute::NON_SHARE:
            index = isCompressed ? CommonStubCSigns::SetNonSValueToCompressedWithBarrier
                                 : CommonStubCSigns::SetNonSValueWithBarrier;
            cs = CommonStubCSigns::Get(index);
            comment = isCompressed ? "compressed store not share barrier\0" : "store not share barrier\0";
            break;
        default:
            UNREACHABLE();
    }
    return index;
}

void PostSchedule::LoweringStoreNoBarrierAndPrepareScheduleGate(GateRef gate, std::vector<GateRef> &currentBBGates)
{
    Environment env(gate, circuit_, &builder_);

    GateRef base = acc_.GetValueIn(gate, 1);   // 1: object
    GateRef offset = acc_.GetValueIn(gate, 2); // 2: offset
    GateRef addr = builder_.PtrAdd(base, offset);
    GateRef compValue = acc_.GetValueIn(gate, 4);  // 3: value
    VariableType type = VariableType(acc_.GetMachineType(compValue), acc_.GetGateType(compValue));
    builder_.StoreWithoutBarrier(type, addr, compValue, acc_.GetMemoryAttribute(gate));
    GateRef store = builder_.GetDepend();
    {
        PrepareToScheduleNewGate(store, currentBBGates);
        PrepareToScheduleNewGate(addr, currentBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), Circuit::NullGate());
}

MemoryAttribute::ShareFlag PostSchedule::GetShareKind(panda::ecmascript::kungfu::GateRef gate)
{
    MemoryAttribute mAttr = acc_.GetMemoryAttribute(gate);
    return mAttr.GetShare();
}
#ifndef ARK_USE_SATB_BARRIER
void PostSchedule::LoweringStoreWithBarrierAndPrepareScheduleGate(GateRef gate, std::vector<GateRef> &currentBBGates)
{
    Environment env(gate, circuit_, &builder_);

    GateRef glue = acc_.GetValueIn(gate, 0);
    GateRef base = acc_.GetValueIn(gate, 1);   // 1: object
    GateRef offset = acc_.GetValueIn(gate, 2); // 2: offset
    GateRef value = acc_.GetValueIn(gate, 3);  // 3: value
    GateRef compValue = acc_.GetValueIn(gate, 4);  // 3: value
    GateRef addr = builder_.PtrAdd(base, offset);
    // If value isn't equal to compValue, It uses to store compress pointer.
    VariableType type = VariableType(acc_.GetMachineType(compValue), acc_.GetGateType(compValue));
#if defined(USE_CMC_GC)
    builder_.StoreWithoutBarrier(type, addr, compValue, acc_.GetMemoryAttribute(gate));
    GateRef store = builder_.GetDepend();
#endif
    MemoryAttribute::ShareFlag share = GetShareKind(gate);
    std::string_view comment;
    int index;
    const CallSignature* cs = nullptr;
    index = SelectBarrier(share, cs, comment, false);
    ASSERT(cs && (cs->IsCommonStub() || cs->IsASMCallBarrierStub()) && "Invalid call signature for barrier");
    GateRef target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, index, GateType::NJSValue());
    GateRef reseverdFrameState = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
    GateRef storeBarrier = builder_.Call(cs, glue, target, builder_.GetDepend(),
                                         {glue, base, offset, value, reseverdFrameState},
                                         Circuit::NullGate(), comment.data());
#if !defined(USE_CMC_GC)
    builder_.StoreWithoutBarrier(type, addr, compValue, acc_.GetMemoryAttribute(gate));
    GateRef store = builder_.GetDepend();
#endif
#ifdef STORE_CHECK_FOR_COMPRESSED_POINTER
    GateRef verifyStoreTarget = circuit_->GetConstantGateWithoutCache(MachineType::ARCH,
        CommonStubCSigns::VerifyStoreJSValueForCompressedPointer, GateType::NJSValue());
    GateRef reservedFrameStateForVerify = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0,
        GateType::NJSValue());
    const CallSignature* verifyStoreCs =
        CommonStubCSigns::Get(CommonStubCSigns::VerifyStoreJSValueForCompressedPointer);
    GateRef verifyStore = builder_.Call(verifyStoreCs, glue, verifyStoreTarget, builder_.GetDepend(),
                                        {glue, base, offset, reservedFrameStateForVerify}, Circuit::NullGate(),
                                        "verify store");
#endif
    {
#if !defined(USE_CMC_GC)
        PrepareToScheduleNewGate(store, currentBBGates);
#endif
        PrepareToScheduleNewGate(storeBarrier, currentBBGates);
        PrepareToScheduleNewGate(reseverdFrameState, currentBBGates);
        PrepareToScheduleNewGate(target, currentBBGates);
#if defined(USE_CMC_GC)
        PrepareToScheduleNewGate(store, currentBBGates);
#endif
        PrepareToScheduleNewGate(addr, currentBBGates);
#ifdef STORE_CHECK_FOR_COMPRESSED_POINTER
        PrepareToScheduleNewGate(verifyStore, currentBBGates);
        PrepareToScheduleNewGate(reservedFrameStateForVerify, currentBBGates);
#endif
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), Circuit::NullGate());
}
#else
void PostSchedule::LoweringStoreWithBarrierAndPrepareScheduleGate(GateRef gate, std::vector<GateRef> &currentBBGates)
{
    Environment env(gate, circuit_, &builder_);

    GateRef glue = acc_.GetValueIn(gate, 0);
    GateRef base = acc_.GetValueIn(gate, 1);   // 1: object
    GateRef offset = acc_.GetValueIn(gate, 2); // 2: offset
    GateRef value = acc_.GetValueIn(gate, 3);  // 3: value
    GateRef hole = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSTaggedValue::VALUE_HOLE, GateType::TaggedValue());
    DEFVALUE(result, (&builder_), VariableType::JS_ANY(), hole);
    GateRef addr = builder_.PtrAdd(base, offset);
    VariableType type = VariableType(acc_.GetMachineType(gate), acc_.GetGateType(gate));
    MemoryAttribute::ShareFlag share = GetShareKind(gate);
    std::string_view comment;
    int index;
    const CallSignature* cs = nullptr;
    index = SelectBarrier(share, cs, comment, false);
    ASSERT(cs && (cs->IsCommonStub() || cs->IsASMCallBarrierStub()) && "Invalid call signature for barrier");
    GateRef target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, index, GateType::NJSValue());
    GateRef reseverdFrameArgs = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
    GateRef reseverdPc = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
    bool isfloat32 = acc_.GetMachineType(value) == F32;

    GateRef newvalue;
    if (isfloat32) {
        newvalue = builder_.ExtFloat32ToDouble(value);
        result = newvalue;
    } else {
        result = value;
    }
    GateRef storeBarrier = builder_.Call(cs, glue, target, builder_.GetDepend(),
                                         {glue, base, offset, *result, reseverdFrameArgs, reseverdPc},
                                         Circuit::NullGate(), comment.data());
    builder_.StoreWithoutBarrier(type, addr, value, acc_.GetMemoryAttribute(gate));
    GateRef store = builder_.GetDepend();
    {
        PrepareToScheduleNewGate(store, currentBBGates);
        PrepareToScheduleNewGate(storeBarrier, currentBBGates);
        if (isfloat32) {
            PrepareToScheduleNewGate(newvalue, currentBBGates);
        }
        PrepareToScheduleNewGate(reseverdPc, currentBBGates);
        PrepareToScheduleNewGate(reseverdFrameArgs, currentBBGates);
        PrepareToScheduleNewGate(target, currentBBGates);
        PrepareToScheduleNewGate(addr, currentBBGates);
        PrepareToScheduleNewGate(hole, currentBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), Circuit::NullGate());
}
#endif
void PostSchedule::LoweringStoreToCompressedNoBarrierAndPrepareScheduleGate(GateRef gate,
    std::vector<GateRef> &currentBBGates)
{
#ifdef USE_COMPRESSED_POINTER
    Environment env(gate, circuit_, &builder_);

    GateRef base = acc_.GetValueIn(gate, 1);   // 1: object
    GateRef offset = acc_.GetValueIn(gate, 2); // 2: offset
    GateRef value = acc_.GetValueIn(gate, 3);  // 3: value
    GateRef addr = builder_.PtrAdd(base, offset);
    GateRef intVal = builder_.ChangeTaggedPointerToInt64(value);
    GateRef compressedValue = builder_.TruncInt64ToInt32(intVal);
    builder_.StoreWithoutBarrier(VariableType::INT32(), addr, compressedValue,
                                 acc_.GetMemoryAttribute(gate));
    GateRef store = builder_.GetDepend();
    {
        PrepareToScheduleNewGate(store, currentBBGates);
        PrepareToScheduleNewGate(compressedValue, currentBBGates);
        PrepareToScheduleNewGate(intVal, currentBBGates);
        PrepareToScheduleNewGate(addr, currentBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), Circuit::NullGate());
#else
    LOG_ECMA(FATAL) << "this branch is only enable for compressed pointer";
    UNREACHABLE();
#endif
}

void PostSchedule::LoweringStoreToCompressedWithBarrierAndPrepareScheduleGate(GateRef gate,
    std::vector<GateRef> &currentBBGates)
{
#ifdef USE_COMPRESSED_POINTER
    Environment env(gate, circuit_, &builder_);

    GateRef glue = acc_.GetValueIn(gate, 0);
    GateRef base = acc_.GetValueIn(gate, 1);   // 1: object
    GateRef offset = acc_.GetValueIn(gate, 2); // 2: offset
    GateRef value = acc_.GetValueIn(gate, 3);  // 3: value
    GateRef addr = builder_.PtrAdd(base, offset);
    GateRef intVal = builder_.ChangeTaggedPointerToInt64(value);
    GateRef compressedValue = builder_.TruncInt64ToInt32(intVal);
    MemoryAttribute::ShareFlag share = GetShareKind(gate);
    std::string_view comment;
    const CallSignature* cs = nullptr;
    int index = SelectBarrier(share, cs, comment, true);
    ASSERT(cs && (cs->IsCommonStub() || cs->IsASMCallBarrierStub()) && "Invalid call signature for barrier");
    GateRef target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, index, GateType::NJSValue());
    GateRef reseverdFrameState = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
    GateRef storeBarrier = builder_.Call(cs, glue, target, builder_.GetDepend(),
                                         {glue, base, offset, value, reseverdFrameState},
                                         Circuit::NullGate(), comment.data());
    builder_.StoreWithoutBarrier(VariableType::INT32(), addr, compressedValue,
                                 acc_.GetMemoryAttribute(gate));
    GateRef store = builder_.GetDepend();
    {
        PrepareToScheduleNewGate(store, currentBBGates);
        PrepareToScheduleNewGate(storeBarrier, currentBBGates);
        PrepareToScheduleNewGate(reseverdFrameState, currentBBGates);
        PrepareToScheduleNewGate(target, currentBBGates);
        PrepareToScheduleNewGate(compressedValue, currentBBGates);
        PrepareToScheduleNewGate(intVal, currentBBGates);
        PrepareToScheduleNewGate(addr, currentBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), Circuit::NullGate());
#else
    LOG_ECMA(FATAL) << "this branch is only enable for compressed pointer";
    UNREACHABLE();
#endif
}

void PostSchedule::LoweringStoreToCompressedUnknownBarrierAndPrepareScheduleGate(GateRef gate,
    std::vector<GateRef> &currentBBGates, std::vector<GateRef> &barrierBBGates,
    std::vector<GateRef> &endBBGates)
{
#ifdef USE_COMPRESSED_POINTER
    Environment env(gate, circuit_, &builder_);

    GateRef glue = acc_.GetValueIn(gate, 0);
    GateRef base = acc_.GetValueIn(gate, 1);   // 1: object
    GateRef offset = acc_.GetValueIn(gate, 2); // 2: offset
    GateRef value = acc_.GetValueIn(gate, 3);  // 3: value
#ifdef STORE_CHECK_FOR_COMPRESSED_POINTER
    GateRef verifyStoreTarget = circuit_->GetConstantGateWithoutCache(MachineType::ARCH,
        CommonStubCSigns::VerifyStoreJSValueForCompressedPointer, GateType::NJSValue());
    GateRef reservedFrameStateForVerify = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0,
        GateType::NJSValue());
    const CallSignature* verifyStoreCs =
        CommonStubCSigns::Get(CommonStubCSigns::VerifyStoreJSValueForCompressedPointer);
    GateRef verifyStore = builder_.Call(verifyStoreCs, glue, verifyStoreTarget, builder_.GetDepend(),
                                        {glue, base, offset, reservedFrameStateForVerify}, Circuit::NullGate(),
                                        "verify store");
#endif
    GateRef addr = builder_.PtrAdd(base, offset);
    GateRef intVal = builder_.ChangeTaggedPointerToInt64(value);
    GateRef compressedValue = builder_.TruncInt64ToInt32(intVal);

    Label exit(&builder_);
    Label isHeapObject(&builder_);
    auto currentLabel = env.GetCurrentLabel();
    if (compilationEnv_ != nullptr && compilationEnv_->SupportIntrinsic() && !acc_.IsConstant(value)) {
        GateRef heapObjectCheck = builder_.TaggedIsHeapObject(value, compilationEnv_);
        BRANCH_CIR(heapObjectCheck, &isHeapObject, &exit);
        {
            GateRef ifBranch = currentLabel->GetControl();
            PrepareToScheduleNewGate(ifBranch, currentBBGates);
            PrepareToScheduleNewGate(heapObjectCheck, currentBBGates);
            PrepareToScheduleNewGate(compressedValue, currentBBGates);
            PrepareToScheduleNewGate(intVal, currentBBGates);
            PrepareToScheduleNewGate(addr, currentBBGates);
#ifdef STORE_CHECK_FOR_COMPRESSED_POINTER
            PrepareToScheduleNewGate(verifyStore, currentBBGates);
            PrepareToScheduleNewGate(reservedFrameStateForVerify, currentBBGates);
#endif
        }
    } else {
        GateRef objMask = circuit_->GetConstantGateWithoutCache(
            MachineType::I64, JSTaggedValue::TAG_HEAPOBJECT_MASK, GateType::NJSValue());
        GateRef masked = builder_.Int64And(intVal, objMask, GateType::Empty(), "checkHeapObject");
        GateRef falseVal = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
        GateRef condition = builder_.Equal(masked, falseVal, "checkHeapObject");
        BRANCH_CIR(condition, &isHeapObject, &exit);
        {
            GateRef ifBranch = currentLabel->GetControl();
            PrepareToScheduleNewGate(ifBranch, currentBBGates);
            PrepareToScheduleNewGate(condition, currentBBGates);
            PrepareToScheduleNewGate(falseVal, currentBBGates);
            PrepareToScheduleNewGate(masked, currentBBGates);
            PrepareToScheduleNewGate(compressedValue, currentBBGates);
            PrepareToScheduleNewGate(intVal, currentBBGates);
            PrepareToScheduleNewGate(objMask, currentBBGates);
            PrepareToScheduleNewGate(addr, currentBBGates);
#ifdef STORE_CHECK_FOR_COMPRESSED_POINTER
            PrepareToScheduleNewGate(verifyStore, currentBBGates);
            PrepareToScheduleNewGate(reservedFrameStateForVerify, currentBBGates);
#endif
        }
    }

    GateRef ifTrue = isHeapObject.GetControl();
    GateRef ifFalse = exit.GetControl();
    builder_.Bind(&isHeapObject);
    {
        MemoryAttribute::ShareFlag share = GetShareKind(gate);
        std::string_view comment;
        int index;
        const CallSignature* cs = nullptr;
        index = SelectBarrier(share, cs, comment, true);
        ASSERT(cs && (cs->IsCommonStub() || cs->IsASMCallBarrierStub()) && "Invalid call signature for barrier");
        GateRef target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, index, GateType::NJSValue());
        GateRef reseverdFrameState = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
#ifndef NDEBUG
        GateRef verifyTarget = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, CommonStubCSigns::VerifyBarrier,
                                                                     GateType::NJSValue());
        const CallSignature* verifyBarrierCs = CommonStubCSigns::Get(CommonStubCSigns::VerifyBarrier);
        GateRef verifyBarrier = builder_.Call(verifyBarrierCs, glue, verifyTarget, builder_.GetDepend(),
                                              {glue, base, offset, value, reseverdFrameState},
                                              Circuit::NullGate(), "verify barrier");
#endif
        GateRef storeBarrier = builder_.Call(cs, glue, target, builder_.GetDepend(),
                                             { glue, base, offset, value, reseverdFrameState},
                                             Circuit::NullGate(), comment.data());
        builder_.Jump(&exit);
        {
            GateRef ordinaryBlock = isHeapObject.GetControl();
            PrepareToScheduleNewGate(ordinaryBlock, barrierBBGates);
            PrepareToScheduleNewGate(storeBarrier, barrierBBGates);
#ifndef NDEBUG
            PrepareToScheduleNewGate(verifyBarrier, barrierBBGates);
#endif
            PrepareToScheduleNewGate(reseverdFrameState, barrierBBGates);
            PrepareToScheduleNewGate(ifTrue, barrierBBGates);
        }
    }
    builder_.Bind(&exit);
    {
        builder_.StoreWithoutBarrier(VariableType::INT32(), addr, compressedValue,
                                     acc_.GetMemoryAttribute(gate));
        GateRef store = builder_.GetDepend();
        GateRef merge = builder_.GetState();
        PrepareToScheduleNewGate(merge, endBBGates);
        PrepareToScheduleNewGate(store, endBBGates);
        PrepareToScheduleNewGate(ifFalse, endBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), Circuit::NullGate());
#else
    LOG_ECMA(FATAL) << "this branch is only enable for compressed pointer";
    UNREACHABLE();
#endif
}
void PostSchedule::LoweringStoreUnknownBarrierAndPrepareScheduleGate(GateRef gate,
                                                                     std::vector<GateRef> &currentBBGates,
                                                                     std::vector<GateRef> &barrierBBGates,
                                                                     std::vector<GateRef> &endBBGates)
{
    Environment env(gate, circuit_, &builder_);

    GateRef glue = acc_.GetValueIn(gate, 0);
    GateRef base = acc_.GetValueIn(gate, 1);   // 1: object
    GateRef offset = acc_.GetValueIn(gate, 2); // 2: offset
    GateRef value = acc_.GetValueIn(gate, 3);  // 3: value
    GateRef compValue = acc_.GetValueIn(gate, 4);  // 3: value
#ifdef STORE_CHECK_FOR_COMPRESSED_POINTER
    GateRef verifyStoreTarget = circuit_->GetConstantGateWithoutCache(MachineType::ARCH,
        CommonStubCSigns::VerifyStoreJSValueForCompressedPointer, GateType::NJSValue());
    GateRef reservedFrameStateForVerify = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0,
        GateType::NJSValue());
    const CallSignature* verifyStoreCs =
        CommonStubCSigns::Get(CommonStubCSigns::VerifyStoreJSValueForCompressedPointer);
    GateRef verifyStore = builder_.Call(verifyStoreCs, glue, verifyStoreTarget, builder_.GetDepend(),
                                        {glue, base, offset, reservedFrameStateForVerify}, Circuit::NullGate(),
                                        "verify store");
#endif
    GateRef addr = builder_.PtrAdd(base, offset);
    VariableType type = VariableType(acc_.GetMachineType(compValue), acc_.GetGateType(compValue));
#if defined(USE_CMC_GC)
    builder_.StoreWithoutBarrier(type, addr, compValue, acc_.GetMemoryAttribute(gate));
    GateRef store = builder_.GetDepend();
#endif

    Label exit(&builder_);
    Label isHeapObject(&builder_);
    auto currentLabel = env.GetCurrentLabel();
    if (compilationEnv_ != nullptr && compilationEnv_->SupportIntrinsic() && !acc_.IsConstant(value)) {
        GateRef heapObjectCheck = builder_.TaggedIsHeapObject(value, compilationEnv_);
        BRANCH_CIR(heapObjectCheck, &isHeapObject, &exit);
        {
            GateRef ifBranch = currentLabel->GetControl();
            PrepareToScheduleNewGate(ifBranch, currentBBGates);
            PrepareToScheduleNewGate(heapObjectCheck, currentBBGates);
#if defined(USE_CMC_GC)
            PrepareToScheduleNewGate(store, currentBBGates);
#endif
            PrepareToScheduleNewGate(addr, currentBBGates);
#ifdef STORE_CHECK_FOR_COMPRESSED_POINTER
            PrepareToScheduleNewGate(verifyStore, currentBBGates);
            PrepareToScheduleNewGate(reservedFrameStateForVerify, currentBBGates);
#endif
        }
    } else {
        GateRef intVal = builder_.ChangeTaggedPointerToInt64(value);
        GateRef objMask = circuit_->GetConstantGateWithoutCache(
            MachineType::I64, JSTaggedValue::TAG_HEAPOBJECT_MASK, GateType::NJSValue());
        GateRef masked = builder_.Int64And(intVal, objMask, GateType::Empty(), "checkHeapObject");
        GateRef falseVal = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
        GateRef condition = builder_.Equal(masked, falseVal, "checkHeapObject");
        BRANCH_CIR(condition, &isHeapObject, &exit);
        {
            GateRef ifBranch = currentLabel->GetControl();
            PrepareToScheduleNewGate(ifBranch, currentBBGates);
            PrepareToScheduleNewGate(condition, currentBBGates);
            PrepareToScheduleNewGate(falseVal, currentBBGates);
            PrepareToScheduleNewGate(masked, currentBBGates);
            PrepareToScheduleNewGate(intVal, currentBBGates);
            PrepareToScheduleNewGate(objMask, currentBBGates);
#if defined(USE_CMC_GC)
            PrepareToScheduleNewGate(store, currentBBGates);
#endif
            PrepareToScheduleNewGate(addr, currentBBGates);
#ifdef STORE_CHECK_FOR_COMPRESSED_POINTER
            PrepareToScheduleNewGate(verifyStore, currentBBGates);
            PrepareToScheduleNewGate(reservedFrameStateForVerify, currentBBGates);
#endif
        }
    }

    GateRef ifTrue = isHeapObject.GetControl();
    GateRef ifFalse = exit.GetControl();
    builder_.Bind(&isHeapObject);
    {
        MemoryAttribute::ShareFlag share = GetShareKind(gate);
        std::string_view comment;
        int index;
        const CallSignature* cs = nullptr;
        index = SelectBarrier(share, cs, comment, false);
        ASSERT(cs && (cs->IsCommonStub() || cs->IsASMCallBarrierStub()) && "Invalid call signature for barrier");
        GateRef target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, index, GateType::NJSValue());
        GateRef reseverdFrameState = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
#ifndef NDEBUG
        GateRef verifyTarget = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, CommonStubCSigns::VerifyBarrier,
                                                                     GateType::NJSValue());
        const CallSignature* verifyBarrierCs = CommonStubCSigns::Get(CommonStubCSigns::VerifyBarrier);
        GateRef verifyBarrier = builder_.Call(verifyBarrierCs, glue, verifyTarget, builder_.GetDepend(),
                                              {glue, base, offset, value, reseverdFrameState},
                                              Circuit::NullGate(), "verify barrier");
#endif
        GateRef storeBarrier = builder_.Call(cs, glue, target, builder_.GetDepend(),
                                             { glue, base, offset, value, reseverdFrameState},
                                             Circuit::NullGate(), comment.data());
        builder_.Jump(&exit);
        {
            GateRef ordinaryBlock = isHeapObject.GetControl();
            PrepareToScheduleNewGate(ordinaryBlock, barrierBBGates);
            PrepareToScheduleNewGate(storeBarrier, barrierBBGates);
#ifndef NDEBUG
            PrepareToScheduleNewGate(verifyBarrier, barrierBBGates);
#endif
            PrepareToScheduleNewGate(reseverdFrameState, barrierBBGates);
            PrepareToScheduleNewGate(ifTrue, barrierBBGates);
        }
    }
    builder_.Bind(&exit);
    {
#if !defined(USE_CMC_GC)
        builder_.StoreWithoutBarrier(type, addr, compValue, acc_.GetMemoryAttribute(gate));
        GateRef store = builder_.GetDepend();
#endif
        GateRef merge = builder_.GetState();
        PrepareToScheduleNewGate(merge, endBBGates);
#if !defined(USE_CMC_GC)
        PrepareToScheduleNewGate(store, endBBGates);
#endif
        PrepareToScheduleNewGate(ifFalse, endBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), Circuit::NullGate());
}

bool PostSchedule::VisitLoad(GateRef gate, ControlFlowGraph &cfg, size_t bbIdx, size_t instIdx, bool isLoadHClass)
{
    std::vector<GateRef> currentBBGates;
    std::vector<GateRef> successBBGates;
    std::vector<GateRef> failBBGates;
    std::vector<GateRef> endBBGates;
    MemoryAttribute::Barrier kind = GetBarrierKind(gate);
    if (isStwCopyStub_) {
        kind = MemoryAttribute::Barrier::NO_BARRIER;
    } else if (isLoadHClass) {
        LoweringLoadHClassAndPrepareScheduleGate(gate, currentBBGates);
        ReplaceGateDirectly(currentBBGates, cfg, bbIdx, instIdx);
        return false;
    }
    switch (kind) {
        case MemoryAttribute::Barrier::UNKNOWN_BARRIER:
        case MemoryAttribute::Barrier::NEED_BARRIER: {
#ifdef ENABLE_CMC_IR_FIX_REGISTER
            if (compilationEnv_ != nullptr && compilationEnv_->SupportIntrinsic() &&
                builder_.GetCompilationConfig()->IsAArch64()) {
                break;
            }
#endif
            LoweringLoadWithBarrierAndPrepareScheduleGate(gate, currentBBGates, successBBGates,
                                                          failBBGates, endBBGates);
            ReplaceBBState(cfg, bbIdx, currentBBGates, endBBGates);
            ScheduleEndBB(endBBGates, cfg, bbIdx, instIdx);
            ScheduleNewBB(successBBGates, cfg, bbIdx);
            ScheduleNewBB(failBBGates, cfg, bbIdx);
            ScheduleCurrentBB(currentBBGates, cfg, bbIdx, instIdx);
            return true;
        }
        case MemoryAttribute::Barrier::NO_BARRIER: {
            LoweringLoadNoBarrierAndPrepareScheduleGate(gate, currentBBGates);
            ReplaceGateDirectly(currentBBGates, cfg, bbIdx, instIdx);
            return false;
        }
        default:
            UNREACHABLE();
            break;
    }
    return false;
}

bool PostSchedule::VisitLoadFromCompressed(GateRef gate, ControlFlowGraph &cfg,
    size_t bbIdx, size_t instIdx, CompressedLoadVariant variant)
{
#ifdef USE_COMPRESSED_POINTER
    std::vector<GateRef> currentBBGates;
    std::vector<GateRef> successBBGates;
    std::vector<GateRef> failBBGates;
    std::vector<GateRef> endBBGates;
    MemoryAttribute::Barrier kind = GetBarrierKind(gate);
    ASSERT(kind == MemoryAttribute::Barrier::NEED_BARRIER);
    if (isStwCopyStub_) {
        kind = MemoryAttribute::Barrier::NO_BARRIER;
    }
    switch (kind) {
        case MemoryAttribute::Barrier::NEED_BARRIER: {
            if (variant == CompressedLoadVariant::CANONICAL) {
                LoweringLoadCanonicalFromCompressedWithBarrierAndPrepareScheduleGate(gate, currentBBGates,
                                                                                     successBBGates, failBBGates,
                                                                                     endBBGates);
            } else {
                LoweringLoadFromCompressedWithBarrierAndPrepareScheduleGate(gate, currentBBGates, successBBGates,
                                                                            failBBGates, endBBGates);
            }
            ReplaceBBState(cfg, bbIdx, currentBBGates, endBBGates);
            ScheduleEndBB(endBBGates, cfg, bbIdx, instIdx);
            ScheduleNewBB(successBBGates, cfg, bbIdx);
            ScheduleNewBB(failBBGates, cfg, bbIdx);
            ScheduleCurrentBB(currentBBGates, cfg, bbIdx, instIdx);
            return true;
        }
        case MemoryAttribute::Barrier::NO_BARRIER: {
            if (variant == CompressedLoadVariant::CANONICAL) {
                LoweringLoadCanonicalFromCompressedNoBarrierAndPrepareScheduleGate(gate, currentBBGates);
            } else {
                LoweringLoadFromCompressedNoBarrierAndPrepareScheduleGate(gate, currentBBGates);
            }
            ReplaceGateDirectly(currentBBGates, cfg, bbIdx, instIdx);
            return false;
        }
        default:
            UNREACHABLE();
            break;
    }
    return false;
#else
    LOG_ECMA(FATAL) << "this branch is only enable for compressed pointer";
    UNREACHABLE();
#endif
}

void PostSchedule::LoweringLoadWithBarrierAndPrepareScheduleGate(GateRef gate,
                                                                 std::vector<GateRef> &currentBBGates,
                                                                 std::vector<GateRef> &successBBGates,
                                                                 std::vector<GateRef> &failBBGates,
                                                                 std::vector<GateRef> &endBBGates)
{
    Environment env(gate, circuit_, &builder_);
    Label exit(&builder_);
    GateRef glue = acc_.GetValueIn(gate, 0);
    GateRef addr = acc_.GetValueIn(gate, 1);
    VariableType type = VariableType(acc_.GetMachineType(gate), acc_.GetGateType(gate));

    GateRef hole = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSTaggedValue::VALUE_HOLE, GateType::TaggedValue());
    DEFVALUE(result, (&builder_), type, hole);

    Label callRuntime(&builder_);
    Label noBarrier(&builder_);
#ifdef ENABLE_CMC_IR_FIX_REGISTER
    GateRef gcStateBitField = builder_.ReadReserveRegister();
#else
    GateRef bitOffset = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSThread::GlueData::GetSharedGCStateBitFieldOffset(false), GateType::NJSValue());
    GateRef bitAddr = builder_.PtrAdd(glue, bitOffset);
    GateRef gcStateBitField = builder_.LoadFromAddressWithoutBarrier(VariableType::INT64(), bitAddr);
#endif
    GateRef readBarrierStateMask = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSThread::READ_BARRIER_STATE_BITFIELD_MASK, GateType::NJSValue());
    GateRef readBarrierStateBit = builder_.Int64And(gcStateBitField, readBarrierStateMask);
    GateRef conditionValue = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
    GateRef condition = builder_.Equal(readBarrierStateBit, conditionValue);
    auto currentLabel = env.GetCurrentLabel();
    BRANCH_CIR_LIKELY(condition, &noBarrier, &callRuntime);
    {
        GateRef ifBranch = currentLabel->GetControl();
        PrepareToScheduleNewGate(ifBranch, currentBBGates);
        PrepareToScheduleNewGate(condition, currentBBGates);
        PrepareToScheduleNewGate(conditionValue, currentBBGates);
        PrepareToScheduleNewGate(readBarrierStateBit, currentBBGates);
        PrepareToScheduleNewGate(readBarrierStateMask, currentBBGates);
        PrepareToScheduleNewGate(gcStateBitField, currentBBGates);
#ifndef ENABLE_CMC_IR_FIX_REGISTER
        PrepareToScheduleNewGate(bitAddr, currentBBGates);
        PrepareToScheduleNewGate(bitOffset, currentBBGates);
#endif
        PrepareToScheduleNewGate(hole, currentBBGates);
    }
    builder_.Bind(&noBarrier);
    {
        GateRef ifTrue = builder_.GetState();
        GateRef loadWithoutBarrier = builder_.LoadFromAddressWithoutBarrier(type, addr, acc_.GetMemoryAttribute(gate));
        result = loadWithoutBarrier;
        builder_.Jump(&exit);
        {
            GateRef ordinaryBlock = noBarrier.GetControl();
            PrepareToScheduleNewGate(ordinaryBlock, successBBGates);
            PrepareToScheduleNewGate(loadWithoutBarrier, successBBGates);
            PrepareToScheduleNewGate(ifTrue, successBBGates);
        }
    }
    builder_.Bind(&callRuntime);
    {
        GateRef ifFalse = builder_.GetState();
        int index = CommonStubCSigns::GetValueWithBarrier;
        const CallSignature *cs = CommonStubCSigns::Get(index);
        ASSERT(cs->IsCommonStub());
        GateRef target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, index, GateType::NJSValue());
        GateRef reservedFrameArgs = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
        GateRef reservedPc = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
        GateRef loadBarrier = builder_.Call(cs, glue, target, builder_.GetDepend(),
                                            { glue, addr, reservedFrameArgs, reservedPc },
                                            Circuit::NullGate(), "load barrier");
        result = loadBarrier;
        builder_.Jump(&exit);
        {
            GateRef ordinaryBlock = callRuntime.GetControl();
            PrepareToScheduleNewGate(ordinaryBlock, failBBGates);
            PrepareToScheduleNewGate(loadBarrier, failBBGates);
            PrepareToScheduleNewGate(reservedPc, failBBGates);
            PrepareToScheduleNewGate(reservedFrameArgs, failBBGates);
            PrepareToScheduleNewGate(target, failBBGates);
            PrepareToScheduleNewGate(ifFalse, failBBGates);
        }
    }
    builder_.Bind(&exit);
    {
        GateRef merge = builder_.GetState();
        GateRef phi = *result;
        PrepareToScheduleNewGate(merge, endBBGates);
        PrepareToScheduleNewGate(phi, endBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), *result);
}

void PostSchedule::LoweringLoadFromCompressedWithBarrierAndPrepareScheduleGate(GateRef gate,
    [[maybe_unused]] std::vector<GateRef> &currentBBGates,
    [[maybe_unused]] std::vector<GateRef> &successBBGates,
    [[maybe_unused]] std::vector<GateRef> &failBBGates,
    [[maybe_unused]] std::vector<GateRef> &endBBGates)
{
#ifdef USE_COMPRESSED_POINTER
    Environment env(gate, circuit_, &builder_);
    Label exit(&builder_);
    GateRef glue = acc_.GetValueIn(gate, 0);
    GateRef addr = acc_.GetValueIn(gate, 1);
    VariableType type = VariableType(acc_.GetMachineType(gate), acc_.GetGateType(gate));

    GateRef hole = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSTaggedValue::VALUE_HOLE, GateType::TaggedValue());
    DEFVALUE(result, (&builder_), type, hole);

    Label callRuntime(&builder_);
    Label noBarrier(&builder_);
    GateRef bitOffset = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSThread::GlueData::GetSharedGCStateBitFieldOffset(false), GateType::NJSValue());
    GateRef bitAddr = builder_.PtrAdd(glue, bitOffset);
    GateRef gcStateBitField = builder_.LoadFromAddressWithoutBarrier(VariableType::INT64(), bitAddr);
    GateRef readBarrierStateMask = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSThread::READ_BARRIER_STATE_BITFIELD_MASK, GateType::NJSValue());
    GateRef readBarrierStateBit = builder_.Int64And(gcStateBitField, readBarrierStateMask);
    GateRef conditionValue = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
    GateRef condition = builder_.Equal(readBarrierStateBit, conditionValue);
    auto currentLabel = env.GetCurrentLabel();
    BRANCH_CIR_LIKELY(condition, &noBarrier, &callRuntime);
    {
        GateRef ifBranch = currentLabel->GetControl();
        PrepareToScheduleNewGate(ifBranch, currentBBGates);
        PrepareToScheduleNewGate(condition, currentBBGates);
        PrepareToScheduleNewGate(conditionValue, currentBBGates);
        PrepareToScheduleNewGate(readBarrierStateBit, currentBBGates);
        PrepareToScheduleNewGate(readBarrierStateMask, currentBBGates);
        PrepareToScheduleNewGate(gcStateBitField, currentBBGates);
        PrepareToScheduleNewGate(bitAddr, currentBBGates);
        PrepareToScheduleNewGate(bitOffset, currentBBGates);
        PrepareToScheduleNewGate(hole, currentBBGates);
    }
    builder_.Bind(&noBarrier);
    {
        GateRef ifTrue = builder_.GetState();
        GateRef loadWithoutBarrier = builder_.LoadFromAddressWithoutBarrier(
            VariableType::INT32(), addr, acc_.GetMemoryAttribute(gate));
        GateRef lowBit = builder_.ZExtInt32ToInt64(loadWithoutBarrier);
        GateRef rawHelperAddr = builder_.ChangeTaggedPointerToInt64(addr);
        GateRef highBitMask = circuit_->GetConstantGateWithoutCache(
            MachineType::I64, CompressedJSTaggedValue::COMPRESSED_HIGH_BIT_MASK, GateType::NJSValue());
        GateRef highBit = builder_.Int64And(rawHelperAddr, highBitMask);
        GateRef resultRaw = builder_.Int64Or(highBit, lowBit);
        GateRef resultTemporaryTaggedValue = builder_.Int64ToTaggedPtr(resultRaw);
        result = resultTemporaryTaggedValue;
        builder_.Jump(&exit);
        {
            GateRef ordinaryBlock = noBarrier.GetControl();
            PrepareToScheduleNewGate(ordinaryBlock, successBBGates);
            PrepareToScheduleNewGate(resultTemporaryTaggedValue, successBBGates);
            PrepareToScheduleNewGate(resultRaw, successBBGates);
            PrepareToScheduleNewGate(highBit, successBBGates);
            PrepareToScheduleNewGate(highBitMask, successBBGates);
            PrepareToScheduleNewGate(rawHelperAddr, successBBGates);
            PrepareToScheduleNewGate(lowBit, successBBGates);
            PrepareToScheduleNewGate(loadWithoutBarrier, successBBGates);
            PrepareToScheduleNewGate(ifTrue, successBBGates);
        }
    }
    builder_.Bind(&callRuntime);
    {
        GateRef ifFalse = builder_.GetState();
        int index = CommonStubCSigns::GetValueFromCompressedWithBarrier;
        const CallSignature *cs = CommonStubCSigns::Get(index);
        ASSERT(cs->IsCommonStub());
        GateRef target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, index, GateType::NJSValue());
        GateRef reservedFrameArgs = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
        GateRef reservedPc = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
        GateRef loadBarrier = builder_.Call(cs, glue, target, builder_.GetDepend(),
                                            { glue, addr, reservedFrameArgs, reservedPc },
                                            Circuit::NullGate(), "load barrier");
        result = loadBarrier;
        builder_.Jump(&exit);
        {
            GateRef ordinaryBlock = callRuntime.GetControl();
            PrepareToScheduleNewGate(ordinaryBlock, failBBGates);
            PrepareToScheduleNewGate(loadBarrier, failBBGates);
            PrepareToScheduleNewGate(reservedPc, failBBGates);
            PrepareToScheduleNewGate(reservedFrameArgs, failBBGates);
            PrepareToScheduleNewGate(target, failBBGates);
            PrepareToScheduleNewGate(ifFalse, failBBGates);
        }
    }
    builder_.Bind(&exit);
    {
        GateRef merge = builder_.GetState();
        GateRef phi = *result;
        PrepareToScheduleNewGate(merge, endBBGates);
        PrepareToScheduleNewGate(phi, endBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), *result);
#else
    LOG_ECMA(FATAL) << "this branch is only enable for compressed pointer";
    UNREACHABLE();
#endif
}

void PostSchedule::LoweringLoadNoBarrierAndPrepareScheduleGate(GateRef gate, std::vector<GateRef> &currentBBGates)
{
    Environment env(gate, circuit_, &builder_);

    GateRef addr = acc_.GetValueIn(gate, 1);
    VariableType type = VariableType(acc_.GetMachineType(gate), acc_.GetGateType(gate));
    GateRef loadWithoutBarrier = builder_.LoadFromAddressWithoutBarrier(type, addr, acc_.GetMemoryAttribute(gate));
    {
        PrepareToScheduleNewGate(loadWithoutBarrier, currentBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), loadWithoutBarrier);
}

void PostSchedule::LoweringLoadFromCompressedNoBarrierAndPrepareScheduleGate([[maybe_unused]] GateRef gate,
    [[maybe_unused]] std::vector<GateRef> &currentBBGates)
{
#ifdef USE_COMPRESSED_POINTER
    Environment env(gate, circuit_, &builder_);

    GateRef addr = acc_.GetValueIn(gate, 1);
    GateRef loadWithoutBarrier = builder_.LoadFromAddressWithoutBarrier(
        VariableType::INT32(), addr, acc_.GetMemoryAttribute(gate));
    GateRef lowBit = builder_.ZExtInt32ToInt64(loadWithoutBarrier);
    GateRef rawHelperAddr = builder_.ChangeTaggedPointerToInt64(addr);
    GateRef highBitMask = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, CompressedJSTaggedValue::COMPRESSED_HIGH_BIT_MASK, GateType::NJSValue());
    GateRef highBit = builder_.Int64And(rawHelperAddr, highBitMask);
    GateRef resultRaw = builder_.Int64Or(highBit, lowBit);
    GateRef resultTemporaryTaggedValue = builder_.Int64ToTaggedPtr(resultRaw);
    {
        PrepareToScheduleNewGate(resultTemporaryTaggedValue, currentBBGates);
        PrepareToScheduleNewGate(resultRaw, currentBBGates);
        PrepareToScheduleNewGate(highBit, currentBBGates);
        PrepareToScheduleNewGate(highBitMask, currentBBGates);
        PrepareToScheduleNewGate(rawHelperAddr, currentBBGates);
        PrepareToScheduleNewGate(lowBit, currentBBGates);
        PrepareToScheduleNewGate(loadWithoutBarrier, currentBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), resultTemporaryTaggedValue);
#else
    LOG_ECMA(FATAL) << "this branch is only enable for compressed pointer";
    UNREACHABLE();
#endif
}

// Shared bit-select normalization for the canonical compressed load. `fake` is the temporary
// form (high bits taken from the slot address, low 32 bits from the slot); `lowBit` is the
// zero-extended compressed value. A heap object keeps every bit (its temporary form already is
// the real pointer), a special value keeps only the low 32 bits (zero-extension is the canonical
// constant). The sub(0, zext(i1)) mask pair keeps the pattern foldable back into a select by
// the LLVM pipeline (matchSelectFromAndOr), which ISel then emits as cmov/csel.
// The gates created here are appended to `chainGates` in scheduling order (consumers first:
// the backends walk each scheduled BB vector back-to-front). The caller splices them between
// its own consumers of the returned gate and the producers of `fake`/`lowBit`, and schedules
// the returned gate itself.
GateRef PostSchedule::SelectCanonicalRawForCompressed(GateRef fake, GateRef lowBit, std::vector<GateRef> &chainGates)
{
#ifdef USE_COMPRESSED_POINTER
    GateRef tagMask = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, CompressedJSTaggedValueInternals::TAG_COMPRESSED_HEAPOBJECT_MASK, GateType::NJSValue());
    GateRef lowTag = builder_.Int64And(lowBit, tagMask);
    GateRef zeroConst = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
    // Same predicate as TemporaryJSTaggedValue::IsHeapObject(): the compressed tag of a heap
    // object is zero (holes, undefined and null all have nonzero tags).
    GateRef isHeapObject = builder_.Int64Equal(lowTag, zeroConst);
    GateRef isHeapObject32 = builder_.ZExtInt1ToInt32(isHeapObject);
    GateRef isHeapObject64 = builder_.ZExtInt32ToInt64(isHeapObject32);
    GateRef keepAllBits = builder_.Int64Sub(zeroConst, isHeapObject64);
    GateRef keepLowBits = builder_.Int64Not(keepAllBits);
    GateRef allBitsKept = builder_.Int64And(fake, keepAllBits);
    GateRef lowBitsKept = builder_.Int64And(lowBit, keepLowBits);
    GateRef merged = builder_.Int64Or(allBitsKept, lowBitsKept);
    chainGates = { lowBitsKept, allBitsKept, keepLowBits, keepAllBits, isHeapObject64, isHeapObject32,
                   isHeapObject, zeroConst, lowTag, tagMask };
    return merged;
#else
    LOG_ECMA(FATAL) << "this branch is only enable for compressed pointer";
    UNREACHABLE();
#endif
}

void PostSchedule::LoweringLoadCanonicalFromCompressedNoBarrierAndPrepareScheduleGate(
    [[maybe_unused]] GateRef gate, [[maybe_unused]] std::vector<GateRef> &currentBBGates)
{
#ifdef USE_COMPRESSED_POINTER
    Environment env(gate, circuit_, &builder_);

    GateRef addr = acc_.GetValueIn(gate, 1);
    GateRef loadWithoutBarrier = builder_.LoadFromAddressWithoutBarrier(
        VariableType::INT32(), addr, acc_.GetMemoryAttribute(gate));
    GateRef lowBit = builder_.ZExtInt32ToInt64(loadWithoutBarrier);
    GateRef rawHelperAddr = builder_.ChangeTaggedPointerToInt64(addr);
    GateRef highBitMask = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, CompressedJSTaggedValue::COMPRESSED_HIGH_BIT_MASK, GateType::NJSValue());
    GateRef highBit = builder_.Int64And(rawHelperAddr, highBitMask);
    GateRef fake = builder_.Int64Or(highBit, lowBit);
    std::vector<GateRef> chainGates;
    GateRef canonicalRaw = SelectCanonicalRawForCompressed(fake, lowBit, chainGates);
    GateRef result = builder_.Int64ToTaggedPtr(canonicalRaw);
    {
        PrepareToScheduleNewGate(result, currentBBGates);
        PrepareToScheduleNewGate(canonicalRaw, currentBBGates);
        for (GateRef chainGate : chainGates) {
            PrepareToScheduleNewGate(chainGate, currentBBGates);
        }
        PrepareToScheduleNewGate(fake, currentBBGates);
        PrepareToScheduleNewGate(highBit, currentBBGates);
        PrepareToScheduleNewGate(highBitMask, currentBBGates);
        PrepareToScheduleNewGate(rawHelperAddr, currentBBGates);
        PrepareToScheduleNewGate(lowBit, currentBBGates);
        PrepareToScheduleNewGate(loadWithoutBarrier, currentBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), result);
#else
    LOG_ECMA(FATAL) << "this branch is only enable for compressed pointer";
    UNREACHABLE();
#endif
}

void PostSchedule::LoweringLoadCanonicalFromCompressedWithBarrierAndPrepareScheduleGate(
    [[maybe_unused]] GateRef gate, [[maybe_unused]] std::vector<GateRef> &currentBBGates,
    [[maybe_unused]] std::vector<GateRef> &successBBGates, [[maybe_unused]] std::vector<GateRef> &failBBGates,
    [[maybe_unused]] std::vector<GateRef> &endBBGates)
{
#ifdef USE_COMPRESSED_POINTER
    Environment env(gate, circuit_, &builder_);
    Label exit(&builder_);
    GateRef glue = acc_.GetValueIn(gate, 0);
    GateRef addr = acc_.GetValueIn(gate, 1);
    VariableType type = VariableType(acc_.GetMachineType(gate), acc_.GetGateType(gate));

    GateRef hole = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSTaggedValue::VALUE_HOLE, GateType::TaggedValue());
    DEFVALUE(result, (&builder_), type, hole);

    Label callRuntime(&builder_);
    Label noBarrier(&builder_);
    GateRef bitOffset = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSThread::GlueData::GetSharedGCStateBitFieldOffset(false), GateType::NJSValue());
    GateRef bitAddr = builder_.PtrAdd(glue, bitOffset);
    GateRef gcStateBitField = builder_.LoadFromAddressWithoutBarrier(VariableType::INT64(), bitAddr);
    GateRef readBarrierStateMask = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, JSThread::READ_BARRIER_STATE_BITFIELD_MASK, GateType::NJSValue());
    GateRef readBarrierStateBit = builder_.Int64And(gcStateBitField, readBarrierStateMask);
    GateRef conditionValue = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
    GateRef condition = builder_.Equal(readBarrierStateBit, conditionValue);
    LabelImpl *currentLabel = env.GetCurrentLabel();
    BRANCH_CIR_LIKELY(condition, &noBarrier, &callRuntime);
    {
        GateRef ifBranch = currentLabel->GetControl();
        PrepareToScheduleNewGate(ifBranch, currentBBGates);
        PrepareToScheduleNewGate(condition, currentBBGates);
        PrepareToScheduleNewGate(conditionValue, currentBBGates);
        PrepareToScheduleNewGate(readBarrierStateBit, currentBBGates);
        PrepareToScheduleNewGate(readBarrierStateMask, currentBBGates);
        PrepareToScheduleNewGate(gcStateBitField, currentBBGates);
        PrepareToScheduleNewGate(bitAddr, currentBBGates);
        PrepareToScheduleNewGate(bitOffset, currentBBGates);
        PrepareToScheduleNewGate(hole, currentBBGates);
    }
    builder_.Bind(&noBarrier);
    {
        GateRef ifTrue = builder_.GetState();
        GateRef loadWithoutBarrier = builder_.LoadFromAddressWithoutBarrier(
            VariableType::INT32(), addr, acc_.GetMemoryAttribute(gate));
        GateRef lowBit = builder_.ZExtInt32ToInt64(loadWithoutBarrier);
        GateRef rawHelperAddr = builder_.ChangeTaggedPointerToInt64(addr);
        GateRef highBitMask = circuit_->GetConstantGateWithoutCache(
            MachineType::I64, CompressedJSTaggedValue::COMPRESSED_HIGH_BIT_MASK, GateType::NJSValue());
        GateRef highBit = builder_.Int64And(rawHelperAddr, highBitMask);
        GateRef fake = builder_.Int64Or(highBit, lowBit);
        std::vector<GateRef> chainGates;
        GateRef canonicalRaw = SelectCanonicalRawForCompressed(fake, lowBit, chainGates);
        GateRef resultValue = builder_.Int64ToTaggedPtr(canonicalRaw);
        result = resultValue;
        builder_.Jump(&exit);
        {
            GateRef ordinaryBlock = noBarrier.GetControl();
            PrepareToScheduleNewGate(ordinaryBlock, successBBGates);
            PrepareToScheduleNewGate(resultValue, successBBGates);
            PrepareToScheduleNewGate(canonicalRaw, successBBGates);
            for (GateRef chainGate : chainGates) {
                PrepareToScheduleNewGate(chainGate, successBBGates);
            }
            PrepareToScheduleNewGate(fake, successBBGates);
            PrepareToScheduleNewGate(highBit, successBBGates);
            PrepareToScheduleNewGate(highBitMask, successBBGates);
            PrepareToScheduleNewGate(rawHelperAddr, successBBGates);
            PrepareToScheduleNewGate(lowBit, successBBGates);
            PrepareToScheduleNewGate(loadWithoutBarrier, successBBGates);
            PrepareToScheduleNewGate(ifTrue, successBBGates);
        }
    }
    builder_.Bind(&callRuntime);
    {
        GateRef ifFalse = builder_.GetState();
        int index = CommonStubCSigns::GetValueFromCompressedWithBarrier;
        const CallSignature *cs = CommonStubCSigns::Get(index);
        ASSERT(cs->IsCommonStub());
        GateRef target = circuit_->GetConstantGateWithoutCache(MachineType::ARCH, index, GateType::NJSValue());
        GateRef reservedFrameArgs = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
        GateRef reservedPc = circuit_->GetConstantGateWithoutCache(MachineType::I64, 0, GateType::NJSValue());
        GateRef loadBarrier = builder_.Call(cs, glue, target, builder_.GetDepend(),
                                            { glue, addr, reservedFrameArgs, reservedPc },
                                            Circuit::NullGate(), "load barrier");
        // The barrier stub returns the temporary form; canonicalize it with the same bit-select.
        GateRef rawFake = builder_.ChangeTaggedPointerToInt64(loadBarrier);
        GateRef lowMask = circuit_->GetConstantGateWithoutCache(
            MachineType::I64, CompressedJSTaggedValue::RESERVED_LOW_BIT_MASK, GateType::NJSValue());
        GateRef lowBitFromStub = builder_.Int64And(rawFake, lowMask);
        std::vector<GateRef> chainGates;
        GateRef canonicalRawFromStub = SelectCanonicalRawForCompressed(rawFake, lowBitFromStub, chainGates);
        GateRef resultFromStub = builder_.Int64ToTaggedPtr(canonicalRawFromStub);
        result = resultFromStub;
        builder_.Jump(&exit);
        {
            GateRef ordinaryBlock = callRuntime.GetControl();
            PrepareToScheduleNewGate(ordinaryBlock, failBBGates);
            PrepareToScheduleNewGate(resultFromStub, failBBGates);
            PrepareToScheduleNewGate(canonicalRawFromStub, failBBGates);
            for (GateRef chainGate : chainGates) {
                PrepareToScheduleNewGate(chainGate, failBBGates);
            }
            PrepareToScheduleNewGate(lowBitFromStub, failBBGates);
            PrepareToScheduleNewGate(lowMask, failBBGates);
            PrepareToScheduleNewGate(rawFake, failBBGates);
            PrepareToScheduleNewGate(loadBarrier, failBBGates);
            PrepareToScheduleNewGate(reservedPc, failBBGates);
            PrepareToScheduleNewGate(reservedFrameArgs, failBBGates);
            PrepareToScheduleNewGate(target, failBBGates);
            PrepareToScheduleNewGate(ifFalse, failBBGates);
        }
    }
    builder_.Bind(&exit);
    {
        GateRef merge = builder_.GetState();
        GateRef phi = *result;
        PrepareToScheduleNewGate(merge, endBBGates);
        PrepareToScheduleNewGate(phi, endBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), *result);
#else
    LOG_ECMA(FATAL) << "this branch is only enable for compressed pointer";
    UNREACHABLE();
#endif
}

void PostSchedule::LoweringLoadHClassAndPrepareScheduleGate(GateRef gate, std::vector<GateRef> &currentBBGates)
{
    Environment env(gate, circuit_, &builder_);

    GateRef addr = acc_.GetValueIn(gate, 1);
    VariableType type = VariableType(acc_.GetMachineType(gate), acc_.GetGateType(gate));
    GateRef loadWithoutBarrier = builder_.LoadFromAddressWithoutBarrier(type, addr, acc_.GetMemoryAttribute(gate));
    GateRef valueWithTag = builder_.ChangeTaggedPointerToInt64(loadWithoutBarrier);
    GateRef mask = circuit_->GetConstantGateWithoutCache(
        MachineType::I64, TaggedObject::GC_STATE_MASK, GateType::NJSValue());
    GateRef value = builder_.Int64And(valueWithTag, mask);
    GateRef hclass = builder_.Int64ToTaggedPtr(value);
    {
        PrepareToScheduleNewGate(hclass, currentBBGates);
        PrepareToScheduleNewGate(value, currentBBGates);
        PrepareToScheduleNewGate(mask, currentBBGates);
        PrepareToScheduleNewGate(valueWithTag, currentBBGates);
        PrepareToScheduleNewGate(loadWithoutBarrier, currentBBGates);
    }
    acc_.ReplaceGate(gate, builder_.GetState(), builder_.GetDepend(), hclass);
}

void PostSchedule::PrintGraph(const char* title, ControlFlowGraph &cfg)
{
    LOG_COMPILER(INFO) << "======================== " << title << " ========================";
    for (size_t bbIdx = 0; bbIdx < cfg.size(); bbIdx++) {
        LOG_COMPILER(INFO) << "B" << bbIdx << ":";
        const std::vector<GateRef>& bb = cfg.at(bbIdx);
        for (size_t instIdx = 0; instIdx < bb.size(); instIdx++) {
            GateRef gate = bb[instIdx];
            acc_.Print(gate);
        }
        LOG_COMPILER(INFO) << "";
    }
}
}  // namespace panda::ecmascript::kungfu

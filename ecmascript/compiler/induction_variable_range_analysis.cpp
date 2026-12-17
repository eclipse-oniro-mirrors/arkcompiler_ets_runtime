/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#include "ecmascript/compiler/induction_variable_range_analysis.h"

namespace panda::ecmascript::kungfu {

bool InductionVariableRangeAnalysis::IsInt32Constant(GateRef gate) const
{
    if (acc_.GetOpCode(gate) != OpCode::CONSTANT) {
        return false;
    }
    auto id = acc_.GetId(gate);
    if (acc_.GetGateType(gate).IsNJSValueType()) {
        if (id >= typeInfos_.size()) {
            return acc_.GetMachineType(gate) == MachineType::I32;
        }
        return typeInfos_[id] == TypeInfo::INT32;
    }
    JSTaggedValue value(acc_.GetConstantValue(gate));
    return value.IsInt();
}

bool InductionVariableRangeAnalysis::TryGetInt32Range(GateRef gate, IntRange &range) const
{
    if (IsInt32Constant(gate)) {
        int64_t value = GetInt32FromConstant(gate);
        range = {value, value};
        return true;
    }

    GateId id = acc_.GetId(gate);
    if (id >= rangeInfos_.size()) {
        return false;
    }
    bool isInt32 = id < typeInfos_.size() ? typeInfos_[id] == TypeInfo::INT32
                                         : acc_.GetMachineType(gate) == MachineType::I32;
    if (!isInt32) {
        return false;
    }
    const RangeInfo &rangeInfo = rangeInfos_[id];
    if (rangeInfo.IsNone() ||
        (rangeInfo.GetMin() == INT32_MIN && rangeInfo.GetMax() == INT32_MAX)) {
        return false;
    }
    range = {rangeInfo.GetMin(), rangeInfo.GetMax()};
    return true;
}

bool InductionVariableRangeAnalysis::TryGetInductionInfo(GateRef gate, InductionInfo &info) const
{
    if (acc_.GetOpCode(gate) != OpCode::VALUE_SELECTOR) {
        return false;
    }
    size_t numValueIn = acc_.GetNumValueIn(gate);
    ASSERT(numValueIn >= 2); // 2: entry value and at least one backedge value
    GateRef startGate = acc_.GetValueIn(gate, 0);
    GateRef valueGate = acc_.GetValueIn(gate, 1);
    if (!TryGetInt32Range(startGate, info.start)) {
        return false;
    }
    // A ranged entry is only supported for the common single-backedge form.
    if (!info.start.IsSingleton() && numValueIn != 2) { // 2: entry value and one backedge value
        return false;
    }
    if (acc_.GetOpCode(valueGate) != OpCode::TYPED_BINARY_OP) {
        return false;
    }
    TypedBinOp binOp = acc_.GetTypedBinaryOp(valueGate);
    if (binOp != TypedBinOp::TYPED_ADD && binOp != TypedBinOp::TYPED_SUB) {
        return false;
    }
    TypedBinaryAccessor accessor(acc_.TryGetValue(valueGate));
    const ParamType paramType = accessor.GetParamType();
    if (!paramType.IsIntType()) {
        return false;
    }

    for (size_t i = 2; i < numValueIn; i++) { // 2: skip startGate and valueGate
        if (acc_.GetValueIn(gate, i) != valueGate) {
            return false;
        }
    }

    GateRef left = acc_.GetValueIn(valueGate, 0);
    GateRef right = acc_.GetValueIn(valueGate, 1);
    if (left != gate && right != gate) {
        return false;
    }
    // "constant - induction" alternates instead of advancing by a constant stride.
    if (binOp == TypedBinOp::TYPED_SUB && left != gate) {
        return false;
    }
    GateRef stride = left == gate ? right : left;
    if (!IsInt32Constant(stride)) {
        return false;
    }
    info.stride = GetInt32FromConstant(stride);
    if (binOp == TypedBinOp::TYPED_SUB) {
        info.stride = -info.stride;
    }
    return true;
}

bool InductionVariableRangeAnalysis::IsInductionVariable(GateRef gate) const
{
    InductionInfo info;
    return TryGetInductionInfo(gate, info);
}

int32_t InductionVariableRangeAnalysis::GetInt32FromConstant(GateRef gate) const
{
    ASSERT(acc_.GetOpCode(gate) == OpCode::CONSTANT);
    return acc_.GetInt32FromConstant(gate);
}

bool InductionVariableRangeAnalysis::IsLessOrGreaterCmp(GateRef gate) const
{
    return acc_.GetTypedBinaryOp(gate) == TypedBinOp::TYPED_GREATEREQ ||
        acc_.GetTypedBinaryOp(gate) == TypedBinOp::TYPED_GREATER ||
        acc_.GetTypedBinaryOp(gate) == TypedBinOp::TYPED_LESSEQ ||
        acc_.GetTypedBinaryOp(gate) == TypedBinOp::TYPED_LESS;
}

bool InductionVariableRangeAnalysis::TryGetLoopCondition(const GraphLinearizer::LoopInfo &loop, GateRef &loopExit,
                                                         GateRef &conditionJump, GateRef &cmp) const
{
    if (loop.loopExits == nullptr || loop.loopExits->size() != 1) {
        return false;
    }
    loopExit = loop.loopExits->at(0)->GetState();
    auto op = acc_.GetOpCode(loopExit);
    if (op != OpCode::IF_TRUE && op != OpCode::IF_FALSE) {
        return false;
    }
    conditionJump = acc_.GetState(loopExit);
    cmp = acc_.GetValueIn(conditionJump);
    return acc_.GetOpCode(cmp) == OpCode::TYPED_BINARY_OP && IsLessOrGreaterCmp(cmp);
}

bool InductionVariableRangeAnalysis::TryCalculateLoopTimes(int64_t start, int64_t limit, int64_t stride,
                                                           bool cmpFlag, bool equalFlag, int64_t &times)
{
    if (!cmpFlag) {
        std::swap(start, limit);
        stride = -stride;
    }
    if (!equalFlag) {
        limit--;
    }
    if (start > limit) {
        times = 0;
        return true;
    }
    if (stride == 0) {
        return false;
    }
    if (stride < 0) {
        return false;
    }
    times = (limit - start) / stride + 1;
    return true;
}

bool InductionVariableRangeAnalysis::TryGetLoopTimes(const GraphLinearizer::LoopInfo &loop, GateRef &control,
                                                     TripCountRange &loopTimes) const
{
    GateRef loopExit = Circuit::NullGate();
    GateRef conditionJump = Circuit::NullGate();
    GateRef cmp = Circuit::NullGate();
    if (!TryGetLoopCondition(loop, loopExit, conditionJump, cmp)) {
        return false;
    }
    GateRef limitGate = acc_.GetValueIn(cmp, 1);
    if (!IsInt32Constant(limitGate)) {
        return false;
    }
    int64_t limit = GetInt32FromConstant(limitGate);

    GateRef selector = acc_.GetValueIn(cmp, 0);
    InductionInfo info;
    if (!TryGetInductionInfo(selector, info)) {
        return false;
    }
    if (!info.start.IsSingleton() && info.stride != 1 && info.stride != -1) {
        return false;
    }
    control = selector;
    bool cmpFlag = (acc_.GetOpCode(loopExit) == OpCode::IF_TRUE) ^
        (acc_.GetTypedJumpAccessor(conditionJump).GetTypedJumpOp() == TypedJumpOp::TYPED_JEQZ) ^
        (acc_.GetTypedBinaryOp(cmp) == TypedBinOp::TYPED_LESSEQ ||
        acc_.GetTypedBinaryOp(cmp) == TypedBinOp::TYPED_LESS);
    bool equalFlag = (acc_.GetOpCode(loopExit) == OpCode::IF_TRUE) ^
        (acc_.GetTypedJumpAccessor(conditionJump).GetTypedJumpOp() == TypedJumpOp::TYPED_JEQZ) ^
        (acc_.GetTypedBinaryOp(cmp) == TypedBinOp::TYPED_GREATEREQ ||
        acc_.GetTypedBinaryOp(cmp) == TypedBinOp::TYPED_LESSEQ);

    int64_t timesAtMin = 0;
    int64_t timesAtMax = 0;
    if (!TryCalculateLoopTimes(info.start.min, limit, info.stride, cmpFlag, equalFlag, timesAtMin) ||
        !TryCalculateLoopTimes(info.start.max, limit, info.stride, cmpFlag, equalFlag, timesAtMax)) {
        return false;
    }
    loopTimes.min = std::min(timesAtMin, timesAtMax);
    loopTimes.max = std::max(timesAtMin, timesAtMax);
    loopTimes.atStartMin = timesAtMin;
    loopTimes.atStartMax = timesAtMax;
    return true;
}

void InductionVariableRangeAnalysis::CollectInductionSelector()
{
    for (const auto &loop : graphLinearizer_.loops_) {
        GateRef control = Circuit::NullGate();
        TripCountRange loopTimes;
        if (TryGetLoopTimes(loop, control, loopTimes)) {
            UpdateInductionVariableRange(loop, control, loopTimes);
        }
    }
}

bool InductionVariableRangeAnalysis::TryCalculateEnd(int64_t start, int64_t stride, int64_t times, int64_t &end)
{
    if ((stride > 0 && times > (static_cast<int64_t>(INT32_MAX) - start) / stride) ||
        (stride < 0 && times > (start - static_cast<int64_t>(INT32_MIN)) / -stride)) {
        return false;
    }
    end = start + stride * times;
    return true;
}

bool InductionVariableRangeAnalysis::TryGetControlRange(
    const InductionInfo &info, const TripCountRange &loopTimes, RangeInfo &range) const
{
    int64_t endAtMin = 0;
    int64_t endAtMax = 0;
    if (!TryCalculateEnd(info.start.min, info.stride, loopTimes.atStartMin, endAtMin) ||
        !TryCalculateEnd(info.start.max, info.stride, loopTimes.atStartMax, endAtMax)) {
        return false;
    }
    int64_t min = std::min({info.start.min, endAtMin, endAtMax});
    int64_t max = std::max({info.start.max, endAtMin, endAtMax});
    range = RangeInfo(static_cast<int32_t>(min), static_cast<int32_t>(max));
    return true;
}

bool InductionVariableRangeAnalysis::TryGetSecondaryRange(
    const InductionInfo &info, const TripCountRange &loopTimes, RangeInfo &range) const
{
    int64_t end = 0;
    int64_t start = info.stride > 0 ? info.start.max : info.start.min;
    if (!TryCalculateEnd(start, info.stride, loopTimes.max, end)) {
        return false;
    }
    int64_t min = info.stride > 0 ? info.start.min : end;
    int64_t max = info.stride > 0 ? end : info.start.max;
    range = RangeInfo(static_cast<int32_t>(min), static_cast<int32_t>(max));
    return true;
}

void InductionVariableRangeAnalysis::UpdateRangeInfo(GateRef gate, const RangeInfo &range)
{
    RangeInfo &current = rangeInfos_[acc_.GetId(gate)];
    if (current != range) {
        current = range;
    }
}

void InductionVariableRangeAnalysis::UpdateInductionVariableRange(const GraphLinearizer::LoopInfo &loop,
                                                                  GateRef control,
                                                                  const TripCountRange &loopTimes)
{
    GateRef loopBegin = loop.loopHead->GetState();
    auto uses = acc_.Uses(loopBegin);
    for (auto it = uses.begin(); it != uses.end(); it++) {
        if (acc_.GetOpCode(*it) != OpCode::VALUE_SELECTOR) {
            continue;
        }
        ASSERT(acc_.GetState(*it) == loopBegin);
        InductionInfo info;
        if (!TryGetInductionInfo(*it, info)) {
            continue;
        }
        RangeInfo range = RangeInfo::NONE();
        bool success = *it == control ? TryGetControlRange(info, loopTimes, range)
                                      : TryGetSecondaryRange(info, loopTimes, range);
        if (success) {
            UpdateRangeInfo(*it, range);
        }
    }
}

void InductionVariableRangeAnalysis::Run()
{
    graphLinearizer_.SetScheduleJSOpcode();
    graphLinearizer_.LinearizeGraph();
    CollectInductionSelector();
}

void InductionVariableRangeAnalysis::PrintRangeInfo() const
{
    auto makeLogInfo = [](GateId id, const RangeInfo &range) {
        return "id:" + std::to_string(id) + " induction variable range = [" +
               std::to_string(range.GetMin()) + "," + std::to_string(range.GetMax()) + "]";
    };

    std::vector<GateRef> gateList;
    acc_.GetAllGates(gateList);
    for (auto gate : gateList) {
        if (!IsInductionVariable(gate)) {
            continue;
        }
        auto id = acc_.GetId(gate);
        if (id >= rangeInfos_.size()) {
            continue;
        }
        const auto &range = rangeInfos_[id];
        if (range.IsNone()) {
            continue;
        }
        LOG_COMPILER(INFO) << makeLogInfo(id, range);
    }
}

}

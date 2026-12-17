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

#include "ecmascript/compiler/object_materialization_escape_analysis_editor.h"
#include "ecmascript/compiler/circuit.h"
#include "ecmascript/compiler/object_materialization_escape_analysis.h"
#include "ecmascript/compiler/gate.h"
#include "ecmascript/compiler/gate_accessor.h"
#include "ecmascript/compiler/lcr_gate_meta_data.h"
#include "ecmascript/compiler/share_opcodes.h"
#include "ecmascript/js_tagged_value.h"
#include "ecmascript/log_wrapper.h"

namespace panda::ecmascript::kungfu {

bool EscapeAnalysisEditor::ObjectIdCreator::IsCreated(size_t vid)
{
    if (vid >= vObjFlags_.size()) {
        vObjFlags_.resize(vid + 1, { false, Circuit::NullGate() });
    }
    return vObjFlags_[vid].first;
}

void EscapeAnalysisEditor::ObjectIdCreator::SetCreated(size_t vid)
{
    SetObjectId(vid, Circuit::NullGate());
}

void EscapeAnalysisEditor::ObjectIdCreator::SetObjectId(size_t vid, GateRef gate)
{
    if (vid >= vObjFlags_.size()) {
        vObjFlags_.resize(vid + 1, { false, Circuit::NullGate() });
    }
    vObjFlags_[vid] = { true, gate };
}

GateRef EscapeAnalysisEditor::ObjectIdCreator::GetObjectId(size_t vid)
{
    if (vid >= vObjFlags_.size()) {
        return Circuit::NullGate();
    }
    return vObjFlags_[vid].second;
}

GateRef EscapeAnalysisEditor::VisitFinishAllocate(GateRef gate)
{
    GateRef depend = acc_.GetDep(gate);
    if (acc_.GetOpCode(gate) == OpCode::START_ALLOCATE) {
        visitor_->RelaxStateAndDepend(gate);
        visitor_->RelaxStateAndDepend(depend);
    }
    return Circuit::NullGate();
}

bool EscapeAnalysisEditor::NeedUpdate(GateRef gate)
{
    auto opcode = acc_.GetOpCode(gate);
    switch (opcode) {
        case OpCode::STORE_PROPERTY:
        case OpCode::STORE_PROPERTY_NO_BARRIER:
        case OpCode::TYPED_CREATE_OBJ_WITH_BUFFER:
            return true;
        default:
            return false;
    }
}

GateRef EscapeAnalysisEditor::CreateDupObjValues(ObjectIdCreator &creator, size_t vid, GateRef vidGate)
{
    auto dupObj = creator.GetObjectId(vid);
    if (dupObj != Circuit::NullGate()) {
        return dupObj;
    }
    std::vector<GateRef> idInput;
    idInput.push_back(vidGate);
    dupObj = circuit_->NewGate(circuit_->DupObjectValues(idInput.size()), idInput);
    if (isTraced_) {
        dupObjValuesCount_ ++;
    }
    creator.SetObjectId(vid, dupObj);
    return dupObj;
}

size_t EscapeAnalysisEditor::HashCode(std::vector<GateRef> &inputs)
{
    uint64_t hash = static_cast<uint64_t>(OpCode::OBJECT_VALUES);
    for (size_t i = 0; i < inputs.size(); i++) {
        GateRef input = inputs[i];
        auto id = acc_.GetId(input);
        hash = base::HashCombiner::HashCombine(hash, id);
    }
    return hash;
}

GateRef EscapeAnalysisEditor::ReplaceInWithObjValues(GateRef gate, State &state, ObjectIdCreator &creator)
{
    // map TypedCreateObjWithBuffer to GetObjHClass
    // recursive invocation may transfer deleted TypedCreateObjWithBuffer through fieldGate
    if (acc_.IsNop(gate)) {
        gate = objCreateMap_.at(gate);
    }
    LOG_COMPILER(DEBUG) << "now replace gate " << acc_.GetId(gate) << " with obj values";
    auto vObj = result_->TryGetVirtualObject(gate);
    if (vObj == nullptr || vObj->IsEscaped()) {
        return gate;
    }
    auto vid = vObj->GetId();
    constexpr size_t fieldSize = 8;
    auto vidGate = circuit_->GetConstantGate(MachineType::I64, vid, GateType::AnyType());

    if (creator.IsCreated(vid)) {
        return CreateDupObjValues(creator, vid, vidGate);
    }
    creator.SetCreated(vid);

    std::vector<GateRef> input { vidGate, gate };
    for (size_t i = 0; i < vObj->Size(); ++ i) {
        auto field = vObj->GetField(i * fieldSize);
        auto fieldGate = state.GetFieldValue(field);
        if (fieldGate == Circuit::NullGate()) {
            input.push_back(circuit_->GetConstantGate(MachineType::I64,
                                                      JSTaggedValue::VALUE_OPTIMIZED_OUT,
                                                      GateType::TaggedValue()));
            continue;
        }
        fieldGate = ReplaceInWithObjValues(fieldGate, state, creator);
        input.push_back(fieldGate);
    }
    auto hash = HashCode(input);
    if (objValuesMap_.count(hash)) {
        return objValuesMap_[hash];
    }
    auto objValues = circuit_->NewGate(circuit_->ObjectValues(input.size()), input);
    if (isTraced_) {
        objValuesCount_ ++;
    }
    objValuesMap_[hash] = objValues;
    return objValues;
}

void EscapeAnalysisEditor::VisitFrameValues(GateRef gate, State &state)
{
    size_t inCount = acc_.GetNumIns(gate);
    for (size_t i = 0; i < inCount; ++ i) {
        auto gateIn = acc_.GetIn(gate, i);
        auto opcode = acc_.GetOpCode(gateIn);
        if (opcode != OpCode::GET_OBJ_HCLASS && opcode != OpCode::TYPED_CREATE_OBJ_WITH_BUFFER) {
            continue;
        }
        ObjectIdCreator creator;
        auto objValues = ReplaceInWithObjValues(gateIn, state, creator);
        acc_.ReplaceIn(gate, i, objValues);
    }
}

GateRef EscapeAnalysisEditor::VisitFrameStateOfGate(GateRef gate)
{
    if (!acc_.HasFrameState(gate)) {
        return Circuit::NullGate();
    }
    LOG_COMPILER(DEBUG) << "now visit frame state of gate " << acc_.GetId(gate);
    auto frameState = acc_.GetFrameState(gate);
    auto inCount = acc_.GetNumIns(frameState);
    auto &state = result_->GetOrCreateState(gate);
    for (size_t i = 0; i < inCount; ++ i) {
        auto gateIn = acc_.GetIn(frameState, i);
        if (acc_.GetOpCode(gateIn) != OpCode::FRAME_VALUES) {
            continue;
        }
        VisitFrameValues(gateIn, state);
    }
    return Circuit::NullGate();
}

GateRef EscapeAnalysisEditor::VisitTypedCreateObjWithBuffer(GateRef gate)
{
    auto vObj = result_->TryGetVirtualObject(gate);
    if (vObj == nullptr || vObj->IsEscaped()) {
        return Circuit::NullGate();
    }
    bool hasFrameValues = false;
    auto uses = acc_.Uses(gate);
    for (auto use: uses) {
        auto opcode = acc_.GetOpCode(use);
        if (opcode != OpCode::FRAME_VALUES && opcode != OpCode::OBJECT_VALUES) {
            continue;
        }
        hasFrameValues = true;
    }
    // avoid redundant getObjHClass gate
    if (!hasFrameValues) {
        visitor_->RelaxStateAndDepend(gate);
        return circuit_->DeadGate();
    }
    constexpr int32_t indexIn = 1; // 1: start of index in
    std::vector<GateRef> vec { acc_.GetState(gate), acc_.GetDep(gate) };
    vec.emplace_back(acc_.GetValueIn(gate, indexIn));
    vec.emplace_back(acc_.GetFrameState(gate));
    GateRef getObjHClass = circuit_->NewGate(circuit_->GetObjHClass(1), // 1: only obj index
        MachineType::I64, vec, GateType::AnyType());
    objCreateMap_[gate] = getObjHClass;
    // ReplaceInWithObjValues get ea state from typedCreateObjWithBuffer
    result_->SetVirtualObject(getObjHClass, vObj);
    result_->SetState(getObjHClass, result_->GetOrCreateState(gate));
    acc_.ReplaceGate(gate, StateDepend { getObjHClass, getObjHClass }, getObjHClass);
    return Circuit::NullGate();
}

VirtualObject *EscapeAnalysisEditor::TryGetVirtualObject(GateRef gate)
{
    auto vObj = result_->TryGetVirtualObject(gate);
    if (vObj != nullptr || vObjMap_.find(gate) == vObjMap_.end()) {
        return vObj;
    }
    return vObjMap_.at(gate);
}

GateRef EscapeAnalysisEditor::VisitGate(GateRef gate)
{
    auto vObj = TryGetVirtualObject(gate);
    // scalar replacement
    GateRef replacement = result_->TryGetReplacement(gate);
    if (replacement != Circuit::NullGate()) {
        if (replacement == circuit_->DeadGate()) {
            visitor_->RelaxStateAndDepend(gate);
            return replacement;
        }
        if (isTraced_) {
            LOG_COMPILER(INFO) << "[escape analysis editor] replace " << acc_.GetId(gate) <<
                                  " with " << acc_.GetId(replacement);
        }
        return replacement;
    }
    auto opcode = acc_.GetOpCode(gate);
    switch (opcode) {
        case OpCode::TYPED_CREATE_OBJ_WITH_BUFFER:
            for (auto user: vObj->GetUsers()) {
                vObjMap_[user] = vObj;
            }
            return VisitTypedCreateObjWithBuffer(gate);
        case OpCode::OBJECT_TYPE_CHECK:
        case OpCode::CHECK_AND_CONVERT:
            if (vObj == nullptr || vObj->IsEscaped()) {
                return VisitFrameStateOfGate(gate);
            }
            visitor_->RelaxStateAndDepend(gate);
            return circuit_->DeadGate();
        default:
            return VisitFrameStateOfGate(gate);
    }
    return Circuit::NullGate();
}

}

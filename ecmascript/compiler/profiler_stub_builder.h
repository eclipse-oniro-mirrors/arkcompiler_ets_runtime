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

#ifndef ECMASCRIPT_COMPILER_PROFILER_STUB_BUILDER_H
#define ECMASCRIPT_COMPILER_PROFILER_STUB_BUILDER_H

#include "ecmascript/compiler/profiler_operation.h"
#include "ecmascript/compiler/stub_builder.h"

namespace panda::ecmascript::kungfu {
class SlotIDInfo {
public:
    enum class SlotIDInfoType : uint8_t {
        PC,
        SLOT_ID,
        PC_FORMAT,
    };

    SlotIDInfo(GateRef info, SlotIDInfoType slotType) : slotType_(slotType)
    {
        ASSERT(slotType != SlotIDInfoType::PC_FORMAT);
        if (slotType == SlotIDInfoType::PC) {
            pc_ = info;
        } else {
            ASSERT(slotType == SlotIDInfoType::SLOT_ID);
            slotID_ = info;
        }
    }

    SlotIDInfo(GateRef pc, SlotIDFormat format)
        : slotType_(SlotIDInfoType::PC_FORMAT), pc_(pc), format_(format) {}

    ~SlotIDInfo() = default;

    GateRef GetSlotID() const
    {
        return slotID_;
    }

    SlotIDInfoType GetSlotType() const
    {
        return slotType_;
    }

    GateRef GetPC() const
    {
        return pc_;
    }

    SlotIDFormat GetFormat() const
    {
        return format_;
    }

private:
    SlotIDInfoType slotType_;
    GateRef slotID_ = 0;
    GateRef pc_ = 0;
    SlotIDFormat format_ = SlotIDFormat::IMM16;
};

class ProfilerStubBuilder : public StubBuilder {
public:
    explicit ProfilerStubBuilder(StubBuilder *parent) : StubBuilder(parent) {}
    ProfilerStubBuilder(StubBuilder *parent, GateRef globalEnv)
        : StubBuilder(parent, globalEnv) {}
    explicit ProfilerStubBuilder(Environment *env) : StubBuilder(env) {}
    ~ProfilerStubBuilder() override = default;
    NO_MOVE_SEMANTIC(ProfilerStubBuilder);
    NO_COPY_SEMANTIC(ProfilerStubBuilder);
    void GenerateCircuit() override {}

    // used for interpreter builtin
    void PGOProfiler(GateRef glue, GateRef pc, GateRef func, GateRef profileTypeInfo,
        const std::vector<GateRef> &values, SlotIDFormat format, OperationType type);
    // used for baseline builtin
    void PGOProfiler(GateRef glue, GateRef func, GateRef profileTypeInfo, GateRef slotIdOrOffset,
        const std::vector<GateRef> &values, OperationType type);

    void TryDump(GateRef glue, GateRef func, GateRef profileTypeInfo);
    void TryPreDump(GateRef glue, GateRef func, GateRef profileTypeInfo);

    void ProfileCall(
        GateRef glue, SlotIDInfo slotInfo, GateRef func, GateRef target, GateRef profileTypeInfo);
    void ProfileNativeCall(
        GateRef glue, SlotIDInfo slotInfo, GateRef func, GateRef target, GateRef profileTypeInfo);
    void ProfileGetterSetterCall(GateRef glue, GateRef target);
    void ProfileOpType(
        GateRef glue, SlotIDInfo slotInfo, GateRef func, GateRef profileTypeInfo, GateRef type);
    void ProfileDefineClass(
        GateRef glue, SlotIDInfo slotInfo, GateRef func, GateRef constructor, GateRef profileTypeInfo);
    void ProfileCreateObject(
        GateRef glue, SlotIDInfo slotInfo, GateRef func, GateRef newObj, GateRef profileTypeInfo);
    void ProfileInstanceof(GateRef glue, SlotIDInfo slotInfo, GateRef target, GateRef profileTypeInfo);
    void ProfileBranch(GateRef glue, SlotIDInfo slotInfo, GateRef func, GateRef profileTypeInfo, bool isTrue);
    void ProfileGetIterator(
        GateRef glue, SlotIDInfo slotInfo, GateRef func, GateRef iterator, GateRef profileTypeInfo);

    GateRef UpdateTrackTypeInPropAttr(GateRef attr, GateRef value, ProfileOperation callback);
    void UpdatePropAttrIC(GateRef glue, GateRef receiver, GateRef value, GateRef handler, ProfileOperation callback);
    void UpdatePropAttrWithValue(
        GateRef glue, GateRef receiver, GateRef attr, GateRef value, ProfileOperation callback);

    GateRef IsProfileTypeInfoDumped(GateRef profileTypeInfo, ProfileOperation callback);

    GateRef GetTieringDecisionFromFunction(GateRef glue, GateRef func);
    GateRef GetTieringDecisionFromMethod(GateRef method);
    void SetTieringDecisionFromFunction(GateRef glue, GateRef func, GateRef decision);
    void ResetTieringForRecompile(GateRef glue, GateRef func, GateRef profileTypeInfoCell);
    GateRef IsCompiledOrTryCompile(GateRef glue, GateRef func, GateRef profileTypeInfo, ProfileOperation callback,
        GateRef pc);
    GateRef IsCompiledOrTryCompile(GateRef glue, GateRef func, GateRef profileTypeInfo, GateRef pc);

private:
    static constexpr size_t MAX_PROFILE_CALL_COUNT = 10000;
    static constexpr size_t MIN_PROFILE_CALL_INTERVAL = 5;
    static constexpr size_t BITS_OF_WORD = 8;
    static constexpr size_t HIGH_WORD_OFFSET = 2;
    static constexpr size_t LOW_WORD_OFFSET = 1;

    void TryPreDumpInner(GateRef glue, GateRef func, GateRef profileTypeInfo);
    void RecordInstanceofInitialTarget(GateRef glue, GateRef target, Variable *feedback);

    GateRef GetSlotID(const SlotIDInfo &slotInfo);
    GateRef IsProfileTypeInfoDumped(GateRef profileTypeInfo);
    GateRef IsProfileTypeInfoPreDumped(GateRef profileTypeInfo);
    GateRef IsProfileTypeInfoWithBigMethod(GateRef profileTypeInfo);
    GateRef IsProfileTypeInfoHotAndValid(GateRef profileTypeInfo);
    void SetDumpPeriodIndex(GateRef glue, GateRef profileTypeInfo);
    void SetPreDumpPeriodIndex(GateRef glue, GateRef profileTypeInfo);
    GateRef TaggedToTrackType(GateRef value);
    GateRef GetIterationFunctionId(GateRef glue, GateRef iterator);
    GateRef TryGetBuiltinFunctionId(GateRef glue, GateRef target);
    void SetInvocationCnt(GateRef glue, GateRef profileTypeInfo, GateRef invocationCnt);
    GateRef GetInvocationCnt(GateRef profileTypeInfo);
    void PGOProfiler(GateRef glue, GateRef func, GateRef profileTypeInfo, SlotIDInfo slotIdInfo,
        const std::vector<GateRef> &values, OperationType type);
};
} // namespace panda::ecmascript::kungfu
#endif // ECMASCRIPT_COMPILER_PROFILER_STUB_BUILDER_H

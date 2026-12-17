/*
 * Copyright (c) 2022-2024 Huawei Device Co., Ltd.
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
#include "ecmascript/deoptimizer/deoptimizer.h"


#include "ecmascript/dfx/stackinfo/js_stackinfo.h"
#include "ecmascript/interpreter/interpreter_assembly.h"
#include "ecmascript/jit/jit.h"
#include "ecmascript/jit/tiering_manager.h"
#ifdef ENABLE_OBJECT_MATERIALIZATION
#include "ecmascript/ecma_macros.h"
#include "ecmascript/js_object.h"
#include "ecmascript/js_tagged_value.h"
#include "ecmascript/log_wrapper.h"
#include "ecmascript/tagged_array.h"
#endif
#include "ecmascript/js_tagged_value_internals.h"
#include "ecmascript/stackmap/ark_stackmap_parser.h"
#include "ecmascript/stubs/runtime_stubs-inl.h"
#include "ecmascript/base/gc_helper.h"
#include "ecmascript/base/number_helper.h"

#if ECMASCRIPT_ENABLE_ARK_STEED
#include "ecmascript/arksteed/arksteed_deopt_helper.h"
#include "ecmascript/arksteed/arksteed_safepoint_table.h"
#endif

namespace panda::ecmascript {

extern "C" uintptr_t GetDeoptHandlerAsmOffset(bool isArch32)
{
    return JSThread::GlueData::GetRTStubEntriesOffset(isArch32) +
        RTSTUB_ID(DeoptHandlerAsm) * RuntimeStubs::RT_STUB_FUNC_SIZE;
}

extern "C" uintptr_t GetFixedReturnAddr(uintptr_t argGlue, uintptr_t prevCallSiteSp)
{
    auto thread = JSThread::GlueToJSThread(argGlue);
    uintptr_t fixed = thread->GetAndClearCallSiteReturnAddr(prevCallSiteSp);
    LOG_ECMA(INFO) << "lazy deopt restore return addr: " << std::hex << fixed;
    if (fixed == 0) {
        LOG_ECMA(FATAL) << "ilegal return addr found";
    }
    return fixed;
}

// Not use lazy deopt on arkui_x.
#ifdef CROSS_PLATFORM
JSTaggedType LazyDeoptEntry()
{
    return 0;
}
#endif

class FrameWriter {
public:
    FrameWriter(Deoptimizier *deoptimizier, bool isArkSteedEagerDeopt)
        : thread_(deoptimizier->GetThread()), isArkSteedEagerDeopt_(isArkSteedEagerDeopt)
    {
        JSTaggedType *prevSp = const_cast<JSTaggedType *>(thread_->GetCurrentSPFrame());
        start_ = top_ = EcmaInterpreter::GetInterpreterFrameEnd(thread_, prevSp);
    }

    void PushValue(JSTaggedType value)
    {
        *(--top_) = value;
    }

    void PushRawValue(uintptr_t value)
    {
        *(--top_) = value;
    }

    bool Reserve(size_t size)
    {
        const JSTaggedType *candidateSp = top_ - size;
        if (isArkSteedEagerDeopt_) {
#if ECMASCRIPT_ENABLE_ARK_STEED
            return !arksteed::WouldStackOverflow(thread_, candidateSp);
#else
            UNREACHABLE();
#endif
        }
        return !thread_->DoStackOverflowCheck(candidateSp);
    }

    AsmInterpretedFrame *ReserveAsmInterpretedFrame()
    {
        auto frame = AsmInterpretedFrame::GetFrameFromSp(top_);
        top_ = reinterpret_cast<JSTaggedType *>(frame);
        return frame;
    }

    JSTaggedType *GetStart() const
    {
        return start_;
    }

    JSTaggedType *GetTop() const
    {
        return top_;
    }

    JSTaggedType *GetFirstFrame() const
    {
        return firstFrame_;
    }

    void RecordFirstFrame()
    {
        firstFrame_ = top_;
    }

    void ReviseValueByIndex(JSTaggedType value, size_t index)
    {
        ASSERT(index < static_cast<size_t>(start_ - top_));
        *(top_ + index) = value;
    }

private:
    JSThread *thread_ {nullptr};
    JSTaggedType *start_ {nullptr};
    JSTaggedType *top_ {nullptr};
    JSTaggedType *firstFrame_ {nullptr};
    bool isArkSteedEagerDeopt_ {false};
};

Deoptimizier::Deoptimizier(JSThread *thread, size_t depth, kungfu::DeoptType type)
    : thread_(thread), inlineDepth_(depth), type_(static_cast<uint32_t>(type))
{
    CalleeReg callreg;
    numCalleeRegs_ = static_cast<size_t>(callreg.GetCallRegNum());
    JSRuntimeOptions options = thread_->GetEcmaVM()->GetJSOptions();
    traceDeopt_ = options.GetTraceDeopt();
#ifdef ENABLE_OBJECT_MATERIALIZATION
    traceEscapeAnalysis_ = options.GetTraceEscapeAnalysis();
#endif
}

#ifdef ENABLE_OBJECT_MATERIALIZATION
void Deoptimizier::InitEmptyObject(int32_t curDepth, int32_t objStart, int32_t objCount)
{
    auto objVregId = objStart;
    // create empty object at first
    EcmaVM *ecmaVm = thread_->GetEcmaVM();
    ObjectFactory *factory = ecmaVm->GetFactory();
    for (int i = 0; i < objCount; ++ i) {
        auto storeVregId = GetDeoptValue(curDepth, objVregId).GetInt();
        objVregId ++;
        auto fieldSize = GetDeoptValue(curDepth, objVregId).GetInt();
        objVregId ++;
        auto hclassVal = GetDeoptValue(curDepth, objVregId);
        objVregId += fieldSize + 1;
        auto hclass = JSHandle<JSHClass>(thread_,
            JSHClass::Cast(hclassVal.GetTaggedObject()));
        auto obj = factory->NewJSObject(hclass);
        deoptVregs_.insert({{curDepth, static_cast<OffsetType>(storeVregId)}, JSHandle<JSTaggedValue>(obj)});
        materializeObjectCount_ ++;
    }
}

void Deoptimizier::FillDupObjects(int32_t curDepth, int32_t objStart, int32_t objCount)
{
    // fill dup objects, layout:
    // |---------------------------------------------------|
    // | storeVreg | fromVreg | storeVreg | fromVreg | ... |
    // |---------------------------------------------------|
    auto objDupStartIndex = static_cast<OffsetType>(SpecVregIndex::OBJ_DUP_START_INDEX);
    if (HasDeoptValue(curDepth, objDupStartIndex)) {
        auto objDupCountIndex = static_cast<OffsetType>(SpecVregIndex::OBJ_DUP_COUNT);
        auto objDupStart = GetDeoptValue(curDepth, objDupStartIndex).GetInt();
        auto objDupCount = GetDeoptValue(curDepth, objDupCountIndex).GetInt();
        auto objVregId = objDupStart;
        for (int i = 0; i < objDupCount; ++ i) {
            auto storeVregId = GetDeoptValue(curDepth, objVregId).GetInt();
            objVregId ++;
            auto fromVregId = GetDeoptValue(curDepth, objVregId).GetInt();
            objVregId ++;
            auto jsobj = GetDeoptValue(curDepth, fromVregId);
            deoptVregs_.insert({{curDepth, static_cast<OffsetType>(storeVregId)},
                            JSHandle<JSTaggedValue>(thread_, jsobj)});
        }
    }
}

void Deoptimizier::FillObjFields(int32_t curDepth, int32_t objStart, int32_t objCount)
{
    // fill fields of objects
    constexpr uint32_t fieldOffset = 8;
    auto objVregId = objStart;
    for (int i = 0; i < objCount; ++ i) {
        auto storeVregId = GetDeoptValue(curDepth, objVregId).GetInt();
        objVregId ++;
        auto fieldSize = GetDeoptValue(curDepth, objVregId).GetInt();
        objVregId += 2; // 2: fieldSize, hclass
        auto obj = JSObject::Cast(GetDeoptValue(curDepth, storeVregId).GetTaggedObject());
        for (int j = 0; j < fieldSize; ++ j, ++ objVregId) {
            if (!HasDeoptValue(curDepth, objVregId)) {
                continue;
            }
            auto deoptValue = GetDeoptValue(curDepth, objVregId);
            SET_VALUE_WITH_BARRIER(thread_, obj, j * fieldOffset, deoptValue);
        }
    }
}

void Deoptimizier::MaterilizeObject(int32_t maxDepth)
{
    for (int32_t curDepth = 0; curDepth <= maxDepth; ++ curDepth) {
        auto deoptIdVreg = static_cast<OffsetType>(SpecVregIndex::DEOPTID);
        auto deoptId = GetDeoptValue(curDepth, deoptIdVreg).GetInt();

        auto objStartIndex = static_cast<OffsetType>(SpecVregIndex::OBJ_START_INDEX);
        if (!HasDeoptValue(curDepth, objStartIndex)) {
            LOG_ECMA(DEBUG) << "no objStartIndex:" << objStartIndex;
            continue;
        }
        auto objCountIndex = static_cast<OffsetType>(SpecVregIndex::OBJ_COUNT);
        auto objStart = GetDeoptValue(curDepth, objStartIndex).GetInt();
        auto objCount = GetDeoptValue(curDepth, objCountIndex).GetInt();
        LOG_ECMA(DEBUG) << "curDepth:" << curDepth << " objCount:" << objCount;
        InitEmptyObject(curDepth, objStart, objCount);
        FillDupObjects(curDepth, objStart, objCount);
        FillObjFields(curDepth, objStart, objCount);
    }
}
#endif

void Deoptimizier::CollectVregs(const std::vector<kungfu::ARKDeopt>& deoptBundle, size_t shift)
{
    deoptVregs_.clear();
#ifdef ENABLE_OBJECT_MATERIALIZATION
    size_t maxDepth = 0;
#endif
    for (size_t i = 0; i < deoptBundle.size(); i++) {
        ARKDeopt deopt = deoptBundle.at(i);
        JSTaggedType v;
        VRegId id = deopt.id;
        if (static_cast<OffsetType>(id) == static_cast<OffsetType>(SpecVregIndex::INLINE_DEPTH)) {
            continue;
        }
        if (std::holds_alternative<DwarfRegAndOffsetType>(deopt.value)) {
            ASSERT(deopt.kind == LocationTy::Kind::INDIRECT);
            auto value = std::get<DwarfRegAndOffsetType>(deopt.value);
            DwarfRegType dwarfReg = value.first;
            OffsetType offset = value.second;
            ASSERT (dwarfReg == GCStackMapRegisters::FP || dwarfReg == GCStackMapRegisters::SP);
            int32_t realOffset = static_cast<int32_t>(offset);
#if ECMASCRIPT_ENABLE_ARK_STEED
            auto kind = arksteed::DeoptTranslationKind::TAGGED;
            if (isArkSteedFrame_) {
                kind = arksteed::DecodeLazyDeoptOffsetTag(realOffset);
                realOffset = arksteed::StripLazyDeoptOffsetTag(realOffset);
            }
#endif
            uintptr_t addr;
            if (dwarfReg == GCStackMapRegisters::SP) {
                addr = context_.callsiteSp + realOffset;
            } else {
                addr = context_.callsiteFp + realOffset;
            }
#if ECMASCRIPT_ENABLE_ARK_STEED
            // Apply type conversion based on the DeoptTranslationKind tag embedded in offset LSBs
            // by the ArkSteed lazy-deopt safepoint encoder. Only Steed metadata carries offset tags;
            // other frames retain the raw offset and tagged load.
            switch (kind) {
                case arksteed::DeoptTranslationKind::INT32_TO_TAGGED:
                    v = JSTaggedValue(static_cast<int32_t>(*reinterpret_cast<int32_t *>(addr))).GetRawData();
                    break;
                case arksteed::DeoptTranslationKind::FLOAT64_TO_TAGGED_DOUBLE: {
                    uint64_t raw = *reinterpret_cast<uint64_t *>(addr);
                    if (raw >= static_cast<uint64_t>(JSTaggedValue::TAG_INT - JSTaggedValue::DOUBLE_ENCODE_OFFSET)) {
                        v = JSTaggedValue(base::NAN_VALUE).GetRawData();
                    } else {
                        v = static_cast<JSTaggedType>(raw + JSTaggedValue::DOUBLE_ENCODE_OFFSET);
                    }
                    break;
                }
                case arksteed::DeoptTranslationKind::RAW_INT32:
                    v = static_cast<JSTaggedType>(static_cast<int64_t>(*reinterpret_cast<int32_t *>(addr)));
                    break;
                default:
                    v = *(reinterpret_cast<JSTaggedType *>(addr));
                    break;
            }
#else
            v = *(reinterpret_cast<JSTaggedType *>(addr));
#endif
        } else if (std::holds_alternative<LargeInt>(deopt.value)) {
            ASSERT(deopt.kind == LocationTy::Kind::CONSTANTNDEX);
            v = JSTaggedType(static_cast<int64_t>(std::get<LargeInt>(deopt.value)));
        } else {
            ASSERT(std::holds_alternative<IntType>(deopt.value));
            ASSERT(deopt.kind == LocationTy::Kind::CONSTANT);
            v = JSTaggedType(static_cast<int64_t>(std::get<IntType>(deopt.value)));
        }
        size_t curDepth = DecodeDeoptDepth(id, shift);
#ifdef ENABLE_OBJECT_MATERIALIZATION
        maxDepth = std::max(curDepth, maxDepth);
#endif
        OffsetType vregId = static_cast<OffsetType>(DecodeVregIndex(id, shift));
        if (vregId != static_cast<OffsetType>(SpecVregIndex::PC_OFFSET_INDEX)) {
            deoptVregs_.insert({{curDepth, vregId}, JSHandle<JSTaggedValue>(thread_, JSTaggedValue(v))});
        } else {
            pc_.insert({curDepth, static_cast<size_t>(v)});
        }
    }
#ifdef ENABLE_OBJECT_MATERIALIZATION
    MaterilizeObject(maxDepth);
#endif
}

void Deoptimizier::CollectMaterializedVregs(const std::vector<std::pair<VRegId, JSTaggedType>> &deoptValues,
                                            size_t shift)
{
    deoptVregs_.clear();
    for (const auto &[id, value] : deoptValues) {
        if (static_cast<OffsetType>(id) == static_cast<OffsetType>(SpecVregIndex::INLINE_DEPTH)) {
            continue;
        }
        size_t curDepth = DecodeDeoptDepth(id, shift);
        OffsetType vregId = static_cast<OffsetType>(DecodeVregIndex(id, shift));
        if (vregId != static_cast<OffsetType>(SpecVregIndex::PC_OFFSET_INDEX)) {
            deoptVregs_.insert({{curDepth, vregId}, JSHandle<JSTaggedValue>(thread_, JSTaggedValue(value))});
        } else {
            pc_.insert({curDepth, static_cast<size_t>(value)});
        }
    }
}

// when AOT trigger deopt, frame layout as the following
// * OptimizedJSFunctionFrame layout description as the following:
//               +--------------------------+ ---------------
//               |        ......            |               ^
//               |        ......            |       callerFunction
//               |        ......            |               |
//               |--------------------------|               |
//               |        args              |               v
//               +--------------------------+ ---------------
//               |       returnAddr         |               ^
//               |--------------------------|               |
//               |       callsiteFp         |               |
//               |--------------------------|   OptimizedJSFunction  FrameType:OPTIMIZED_JS_FUNCTION_FRAME
//               |       frameType          |               |
//               |--------------------------|               |
//               |       call-target        |               |
//               |--------------------------|               |
//               |       lexEnv             |               |
//               |--------------------------|               |
//               |       ...........        |               v
//               +--------------------------+ ---------------
//               |       returnAddr         |               ^
//               |--------------------------|               |
//               |       callsiteFp         |               |
//               |--------------------------|   __llvm_deoptimize  FrameType:OPTIMIZED_FRAME
//               |       frameType          |               |
//               |--------------------------|               |
//               |       No CalleeSave      |               |
//               |       Registers          |               v
//               +--------------------------+ ---------------
//               |       returnAddr         |               ^
//               |--------------------------|               |
//               |       callsiteFp         |               |
//               |--------------------------|   DeoptHandlerAsm  FrameType:ASM_BRIDGE_FRAME
//               |       frameType          |               |
//               |--------------------------|               |
//               |       glue               |               |
//               |--------------------------|               |
//               | CalleeSave Registers     |               v
//               +--------------------------+ ---------------
//               |       .........          |               ^
//               |       .........          |     CallRuntime   FrameType:LEAVE_FRAME
//               |       .........          |               |
//               |       .........          |               v
//               |--------------------------| ---------------

// After gathering the necessary information(After Call Runtime), frame layout after constructing
// asminterpreterframe is shown as the following:
//               +----------------------------------+---------+
//               |        ......                    |         ^
//               |        ......                    |   callerFunction
//               |        ......                    |         |
//               |----------------------------------|         |
//               |        args                      |         v
//               +----------------------------------+---------+
//               |       returnAddr                 |         ^
//               |----------------------------------|         |
//               |       frameType                  |         |
//               |----------------------------------|    ASM_INTERPRETER_BRIDGE_FRAME
//               |       callsiteFp                 |         |
//               |----------------------------------|         |
//               |       ...........                |         v
//               +----------------------------------+---------+
//               |       returnAddr                 |
//               |----------------------------------|
//               |    argv[n-1]                     |
//               |----------------------------------|
//               |    ......                        |
//               |----------------------------------|
//               |    thisArg [maybe not exist]     |
//               |----------------------------------|
//               |    newTarget [maybe not exist]   |
//               |----------------------------------|
//               |    ......                        |
//               |----------------------------------|
//               |    Vregs [not exist in native]   |
//               +----------------------------------+--------+
//               |        .  .  .   .               |        ^
//               |     InterpretedFrameBase         |        |
//               |        .  .  .   .               |        |
//               |----------------------------------|        |
//               |    pc(bytecode addr)             |        |
//               |----------------------------------|        |
//               |    sp(current stack pointer)     |        |
//               |----------------------------------|   AsmInterpretedFrame 0
//               |    callSize                      |        |
//               |----------------------------------|        |
//               |    env                           |        |
//               |----------------------------------|        |
//               |    acc                           |        |
//               |----------------------------------|        |
//               |    thisObj                       |        |
//               |----------------------------------|        |
//               |    call-target                   |        v
//               +----------------------------------+--------+
//               |    argv[n-1]                     |
//               |----------------------------------|
//               |    ......                        |
//               |----------------------------------|
//               |    thisArg [maybe not exist]     |
//               |----------------------------------|
//               |    newTarget [maybe not exist]   |
//               |----------------------------------|
//               |    ......                        |
//               |----------------------------------|
//               |    Vregs [not exist in native]   |
//               +----------------------------------+--------+
//               |        .  .  .   .               |        ^
//               |     InterpretedFrameBase         |        |
//               |        .  .  .   .               |        |
//               |----------------------------------|        |
//               |    pc(bytecode addr)             |        |
//               |----------------------------------|        |
//               |    sp(current stack pointer)     |        |
//               |----------------------------------|   AsmInterpretedFrame 1
//               |    callSize                      |        |
//               |----------------------------------|        |
//               |    env                           |        |
//               |----------------------------------|        |
//               |    acc                           |        |
//               |----------------------------------|        |
//               |    thisObj                       |        |
//               |----------------------------------|        |
//               |    call-target                   |        v
//               +----------------------------------+--------+
//               |        .  .  .   .               |        ^
//               |        .  .  .   .               |   AsmInterpretedFrame n
//               |        .  .  .   .               |        v
//               +----------------------------------+--------+

template<class T>
void Deoptimizier::AssistCollectDeoptBundleVec(FrameIterator &it, T &frame)
{
    CalleeRegAndOffsetVec calleeRegInfo;
    frame->GetFuncCalleeRegAndOffset(it, calleeRegInfo);
    context_.calleeRegAndOffset = calleeRegInfo;
    context_.callsiteSp = it.GetCallSiteSp();
    context_.callsiteFp = reinterpret_cast<uintptr_t>(it.GetSp());
    auto preFrameSp = frame->ComputePrevFrameSp(it);
    frameArgc_ = frame->GetArgc(preFrameSp);
    frameArgvs_ = frame->GetArgv(preFrameSp);
    stackContext_.callFrameTop_ = it.GetPrevFrameCallSiteSp();
    stackContext_.returnAddr_ = frame->GetReturnAddr();
    stackContext_.callerFp_ = reinterpret_cast<uintptr_t>(frame->GetPrevFrameFp());
    stackContext_.isFrameLazyDeopt_ = it.IsLazyDeoptFrameType();
}

#if ECMASCRIPT_ENABLE_ARK_STEED
bool Deoptimizier::CollectSteedDeoptContextFromRuntime(FrameIterator &it, SteedFunctionFrame *frame,
                                                       MachineCode *machineCode)
{
    if (frame == nullptr || machineCode == nullptr || machineCode->GetCalleeRegisterNum() != 0 ||
        machineCode->GetFpDeltaPrevFrameSp() == 0) {
        return false;
    }

    context_.calleeRegAndOffset.clear();
    context_.callsiteFp = reinterpret_cast<uintptr_t>(it.GetSp());
    context_.callsiteSp = context_.callsiteFp;
    uintptr_t *preFrameSp =
        reinterpret_cast<uintptr_t *>(context_.callsiteFp + machineCode->GetFpDeltaPrevFrameSp());
    frameArgc_ = frame->GetArgc(preFrameSp);
    frameArgvs_ = frame->GetArgv(preFrameSp);
    stackContext_.callFrameTop_ = reinterpret_cast<uintptr_t>(preFrameSp);
    stackContext_.returnAddr_ = frame->GetReturnAddr();
    stackContext_.callerFp_ = reinterpret_cast<uintptr_t>(frame->GetPrevFrameFp());
    // Preserve a patched caller return address when eager deopt rebuilds this frame.
    stackContext_.isFrameLazyDeopt_ = it.IsLazyDeoptFrameType();
    calleeRegAddr_ = nullptr;

    JSTaggedValue jsFunction = frame->GetFunction();
    isRecursiveCall_ =
        frame->GetPrevFrameFp() == nullptr ? false : IsRecursiveCall(it, jsFunction);
    return true;
}

#endif

void Deoptimizier::DumpMachineCode(JSTaggedValue jsFunction, uintptr_t *prevReturnAddrAddress)
{
    if (!jsFunction.IsJSFunction()) {
        LOG_FULL(INFO) << "not js function object. addr: "
                       << std::hex << reinterpret_cast<JSTaggedType>(jsFunction.GetRawData());
        return;
    }
    JSTaggedValue machineCodeObj = JSFunction::Cast(jsFunction.GetTaggedObject())->GetMachineCode(thread_);
    if (!machineCodeObj.IsMachineCodeObject()) {
        LOG_FULL(INFO) << "not machine code object. addr: "
                       << std::hex << reinterpret_cast<JSTaggedType>(machineCodeObj.GetRawData());
        return;
    }
    MachineCode* machineCode = MachineCode::Cast(machineCodeObj.GetTaggedObject());
    if (machineCode == nullptr) {
        LOG_FULL(INFO) << "machine code is nullptr.";
        return;
    }
    Method *method = Method::Cast(JSFunction::Cast(jsFunction.GetTaggedObject())->GetMethod(thread_).GetTaggedObject());
    if (method == nullptr) {
        LOG_FULL(INFO) << "method is nullptr.";
        return;
    }
    LOG_FULL(INFO) << "method name: " << CString(method->GetMethodName(thread_))
                   << "machine code addr: " << std::hex << machineCode
                   << "text addr: " << machineCode->GetInstructionsAddr()
                   << ", text size: " << machineCode->GetInstructionsSize();
    // print out the binary before and after the return addr, compare it with the binary in the machine code,
    // and confirm the relationship between the current JS function and the executing JIT text segment.
    if (prevReturnAddrAddress == nullptr) {
        return;
    }
    uintptr_t prevReturnAddr = *prevReturnAddrAddress;
    uint32_t *textBegin = reinterpret_cast<uint32_t *>(prevReturnAddr - machineCode->GetInstructionsSize());
    uint32_t textSize =
        machineCode->GetInstructionsSize() * FrameIterator::INSTRUCTION_CONTEXT / FrameIterator::INSTRUCTION_LENGTH;
    FrameIterator::PrintText(textBegin, textSize, "print text begin:");
    textBegin = reinterpret_cast<uint32_t *>(machineCode->GetInstructionsAddr());
    textSize = machineCode->GetInstructionsSize() / FrameIterator::INSTRUCTION_LENGTH;
    FrameIterator::PrintText(textBegin, textSize, "print machine code begin:");
}

size_t Deoptimizier::CollectDeoptBundleVec(std::vector<ARKDeopt>& deoptBundle)
{
    isArkSteedFrame_ = false;
    JSTaggedValue jsFunction = JSTaggedValue::Undefined();
    uintptr_t *prevReturnAddrAddress = nullptr;
    JSTaggedType *lastLeave = const_cast<JSTaggedType *>(thread_->GetLastLeaveFrame());
    FrameIterator it(lastLeave, thread_);
    it.SetDeoptType(type_);
    // note: last deopt bridge frame is generated by DeoptHandlerAsm, callee Regs is grow from this frame
    for (; !it.Done() && deoptBundle.empty(); it.Advance<GCVisitedFlag::DEOPT>()) {
        FrameType type = it.GetFrameType();
        switch (type) {
            case FrameType::OPTIMIZED_JS_FAST_CALL_FUNCTION_FRAME:
            case FrameType::OPTIMIZED_JS_FUNCTION_FRAME: {
                isArkSteedFrame_ = false;
                auto frame = it.GetFrame<OptimizedJSFunctionFrame>();
                frame->GetDeoptBundleInfo(it, deoptBundle);
                AssistCollectDeoptBundleVec(it, frame);
                jsFunction = it.GetFunction();
                break;
            }
            case FrameType::FASTJIT_FUNCTION_FRAME:
            case FrameType::FASTJIT_FAST_CALL_FUNCTION_FRAME: {
                isArkSteedFrame_ = false;
                auto frame = it.GetFrame<FASTJITFunctionFrame>();
                frame->GetDeoptBundleInfo(it, deoptBundle);
                AssistCollectDeoptBundleVec(it, frame);
                jsFunction = it.GetFunction();
                break;
            }
#if ECMASCRIPT_ENABLE_ARK_STEED
            case FrameType::STEED_FUNCTION_FRAME: {
                isArkSteedFrame_ = true;
                auto frame = it.GetFrame<SteedFunctionFrame>();
                frame->GetDeoptBundleInfo(it, deoptBundle);
                AssistCollectDeoptBundleVec(it, frame);
                jsFunction = it.GetFunction();
                break;
            }
#endif
            case FrameType::ASM_BRIDGE_FRAME: {
                auto sp = reinterpret_cast<uintptr_t*>(it.GetSp());
                static constexpr size_t TYPE_GLUE_SLOT = 2; // 2: skip type & glue
                sp -= TYPE_GLUE_SLOT;
                calleeRegAddr_ = sp - numCalleeRegs_;
                break;
            }
            case FrameType::OPTIMIZED_FRAME:
            case FrameType::LEAVE_FRAME:
                break;
            default: {
                DumpMachineCode(jsFunction, prevReturnAddrAddress);
                LOG_FULL(FATAL) << "frame type error, type: " << std::hex << static_cast<long>(type)
                                << ", sp: " << lastLeave << ", deopt type: " << type_;
                UNREACHABLE();
            }
        }
        prevReturnAddrAddress = it.GetReturnAddrAddress();
    }
    ASSERT(!it.Done());
    // Decode the inline depth from the exact bundle selected by this frame walk.
    // A separate walk can observe a different optimized frame during lazy deopt,
    // which makes the shift inconsistent with the encoded vreg ids in this bundle.
    kungfu::ArkStackMapParser stackMapParser;
    inlineDepth_ = stackMapParser.GetInlineDepth(deoptBundle);
    isRecursiveCall_ = IsRecursiveCall(it, jsFunction);
    return inlineDepth_;
}

bool Deoptimizier::IsRecursiveCall(FrameIterator& it, JSTaggedValue& jsFunction)
{
    if (jsFunction.IsUndefined()) {
        return false;
    }
    for (; !it.Done(); it.Advance<GCVisitedFlag::IGNORED>()) {
        switch (it.GetFrameType()) {
            case FrameType::OPTIMIZED_JS_FAST_CALL_FUNCTION_FRAME:
            case FrameType::OPTIMIZED_JS_FUNCTION_FRAME:
            case FrameType::FASTJIT_FUNCTION_FRAME:
            case FrameType::FASTJIT_FAST_CALL_FUNCTION_FRAME: {
                if (it.GetFunction() == jsFunction) {
                    DumpMachineCode(jsFunction, nullptr);
                    return true;
                }
                break;
            }
            default: {
                break;
            }
        }
    }
    return false;
}

Method* Deoptimizier::GetMethod(JSTaggedValue &target)
{
    ECMAObject *callTarget = reinterpret_cast<ECMAObject*>(target.GetTaggedObject());
    ASSERT(callTarget != nullptr);
    Method *method = callTarget->GetCallTarget(thread_);
    return method;
}

void Deoptimizier::RelocateCalleeSave()
{
    CalleeReg callreg;
    for (auto &it: context_.calleeRegAndOffset) {
        auto reg = it.first;
        auto offset = it.second;
        uintptr_t value = *(reinterpret_cast<uintptr_t *>(context_.callsiteFp + offset));
        int order = callreg.FindCallRegOrder(reg);
        calleeRegAddr_[order] = value;
    }
}

bool Deoptimizier::CollectVirtualRegisters(JSTaggedValue callTarget, Method *method, FrameWriter *frameWriter,
    size_t curDepth)
{
    int32_t declaredNumArgs = static_cast<int32_t>(method->GetNumArgsWithCallField());
    int32_t actualNumArgs = declaredNumArgs;
    bool hasActualArgc = HasDeoptValue(curDepth, static_cast<int32_t>(SpecVregIndex::ACTUAL_ARGC_INDEX));
    if (hasActualArgc) {
        int32_t actualFrameArgc = static_cast<int32_t>(GetDeoptValue(curDepth,
            static_cast<int32_t>(SpecVregIndex::ACTUAL_ARGC_INDEX)).GetInt());
        actualNumArgs = std::max(0, actualFrameArgc - static_cast<int32_t>(NUM_MANDATORY_JSFUNC_ARGS));
    }

    int32_t callFieldNumVregs = static_cast<int32_t>(method->GetNumVregsWithCallField());

    // layout of frame:
    // [maybe argc] [actual args] [reserved args] [call field virtual regs]

    // [maybe argc]
    bool isFastCall = JSFunctionBase::IsFastCallFromCallTarget(thread_, callTarget);
    if (!isFastCall && declaredNumArgs != actualNumArgs) {
        // ACTUAL_ARGC_INDEX uses the compiled-call convention and includes the
        // three mandatory JS-function arguments. The interpreter's dynamic
        // argc slot stores user arguments only.
        auto value = JSTaggedValue(actualNumArgs);
        frameWriter->PushValue(value.GetRawData());
    }
    int32_t reservedArgumentCount = std::max(actualNumArgs, declaredNumArgs);
    int32_t virtualIndex = reservedArgumentCount + callFieldNumVregs +
        static_cast<int32_t>(method->GetNumRevervedArgs()) - 1;
    if (!frameWriter->Reserve(static_cast<size_t>(virtualIndex))) {
        return false;
    }
    int32_t firstArgumentVreg = callFieldNumVregs + static_cast<int32_t>(method->GetNumRevervedArgs());
    for (int32_t i = reservedArgumentCount - 1; i >= 0; i--) {
        JSTaggedValue value = JSTaggedValue::Undefined();
        if (i < actualNumArgs) {
            int32_t formalVreg = firstArgumentVreg + i;
            if (i < declaredNumArgs && HasDeoptValue(curDepth, formalVreg)) {
                value = GetDeoptValue(curDepth, formalVreg);
            } else if (HasDeoptValue(curDepth, GetInlinedArgumentVregIndex(static_cast<uint32_t>(i)))) {
                value = GetDeoptValue(curDepth, GetInlinedArgumentVregIndex(static_cast<uint32_t>(i)));
            } else if (curDepth == 0) {
                value = GetActualFrameArgs(i);
            }
        }
        frameWriter->PushValue(value.GetRawData());
        virtualIndex--;
    }

    // [reserved args]
    if (method->HaveThisWithCallField()) {
        JSTaggedValue value = deoptVregs_.at(
            {curDepth, static_cast<OffsetType>(SpecVregIndex::THIS_OBJECT_INDEX)}).GetTaggedValue();
        frameWriter->PushValue(value.GetRawData());
        virtualIndex--;
    }
    if (method->HaveNewTargetWithCallField()) {
        JSTaggedValue value = deoptVregs_.at(
            {curDepth, static_cast<OffsetType>(SpecVregIndex::NEWTARGET_INDEX)}).GetTaggedValue();
        frameWriter->PushValue(value.GetRawData());
        virtualIndex--;
    }
    if (method->HaveFuncWithCallField()) {
        JSTaggedValue value = deoptVregs_.at(
            {curDepth, static_cast<OffsetType>(SpecVregIndex::FUNC_INDEX)}).GetTaggedValue();
        frameWriter->PushValue(value.GetRawData());
        virtualIndex--;
    }

    // [call field virtual regs]
    for (int32_t i = virtualIndex; i >= 0; i--) {
        JSTaggedValue value = GetDeoptValue(curDepth, virtualIndex);
        frameWriter->PushValue(value.GetRawData());
        virtualIndex--;
    }
    // revise correct a0 - aN virtual regs , for example: ldobjbyname key; sta a2; update value to a2
    //         +--------------------------+            ^
    //         |       aN                 |            |
    //         +--------------------------+            |
    //         |       ...                |            |
    //         +--------------------------+            |
    //         |       a2(this)           |            |
    //         +--------------------------+   revise correct vreg
    //         |       a1(newtarget)      |            |
    //         +--------------------------+            |
    //         |       a0(func)           |            |
    //         |--------------------------|            v
    //         |       v0 - vN            |
    //  sp --> |--------------------------|
    int32_t vregsAndArgsNum = reservedArgumentCount + callFieldNumVregs +
        static_cast<int32_t>(method->GetNumRevervedArgs());
    for (int32_t i = callFieldNumVregs; i < vregsAndArgsNum; i++) {
        JSTaggedValue value = JSTaggedValue::Undefined();
        if (HasDeoptValue(curDepth, i)) {
            value = GetDeoptValue(curDepth, i);
            frameWriter->ReviseValueByIndex(value.GetRawData(), i);
        }
    }
    return true;
}

void Deoptimizier::Dump(JSTaggedValue callTarget, kungfu::DeoptType type, size_t depth, bool dumpJsStackTrace)
{
    if (traceDeopt_) {
        std::string checkType = DisplayItems(type);
        LOG_TRACE(INFO) << "Check Type: " << checkType;
        if (dumpJsStackTrace) {
            std::string data = JsStackInfo::BuildJsStackTrace(thread_, true);
            LOG_COMPILER(INFO) << "Deoptimize" << data;
        } else {
            LOG_COMPILER(INFO) << "Eager deopt disables GC; skip GC-capable JS stack trace construction.";
        }
        const uint8_t *pc = GetMethod(callTarget)->GetBytecodeArray() + pc_.at(depth);
        BytecodeInstruction inst(pc);
        LOG_COMPILER(INFO) << inst;
#ifdef ENABLE_OBJECT_MATERIALIZATION
        if (traceEscapeAnalysis_) {
            LOG_TRACE(INFO) << "Materialize object count: " << materializeObjectCount_;
        }
#endif
    }
}

std::string Deoptimizier::DisplayItems(DeoptType type)
{
    const std::map<DeoptType, const char *> strMap = {
#define DEOPT_NAME_MAP(NAME, TYPE) {DeoptType::TYPE, #NAME},
        GATE_META_DATA_DEOPT_REASON(DEOPT_NAME_MAP)
#undef DEOPT_NAME_MAP
    };
    if (strMap.count(type) > 0) {
        return strMap.at(type);
    }
    return "DeoptType-" + std::to_string(static_cast<uint8_t>(type));
}

// layout of frameWriter
//   |--------------------------| --------------> start(n)
//   |          args            |
//   |          this            |
//   |        newTarget         |
//   |       callTarget         |
//   |          vregs           |
//   |---------------------------
//   |       ASM Interpreter    |
//   +--------------------------+ --------------> end(n)
//   |        outputcounts      |          outputcounts = end(n) - start(n)
//   |--------------------------| --------------> start(n-1)
//   |          args            |
//   |          this            |
//   |        newTarget         |
//   |       callTarget         |
//   |          vregs           |
//   |-------------------------------------------
//   |       ASM Interpreter    |
//   +--------------------------+ --------------> end(n-1)
//   |        outputcounts      |           outputcounts = end(n-1) - start(n-1)
//   |--------------------------| --------------> start(n-1)
//   |       ......             |
//   +--------------------------+ ---------------
//   |      baseCtorThis_       |               ^
//   |   continuationResumePc_  |               |
//   |    continuationKind_     |               |
//   |      isFrameLazyDeopt_   |          stackContext
//   |      hasException_       |               |
//   |       callerFp_          |               |
//   |       returnAddr_        |               |
//   |      callFrameTop_       |               |
//   |       inlineDepth_       |               v
//   |--------------------------| ---------------

JSTaggedType Deoptimizier::ConstructAsmInterpretFrame(JSHandle<JSTaggedValue> maybeAcc, bool isArkSteedEagerDeopt)
{
    continuationKind_ = static_cast<uintptr_t>(DeoptContinuationKind::DEFAULT);
    continuationResumePc_ = 0;
    baseCtorThis_ = 0;
    FrameWriter frameWriter(this, isArkSteedEagerDeopt);
    // Push asm interpreter frame
    for (int32_t curDepth = static_cast<int32_t>(inlineDepth_); curDepth >= 0; curDepth--) {
        auto start = frameWriter.GetTop();
        JSTaggedValue callTarget = GetDeoptValue(curDepth, static_cast<int32_t>(SpecVregIndex::FUNC_INDEX));
        auto method = GetMethod(callTarget);
        if (!CollectVirtualRegisters(callTarget, method, &frameWriter, curDepth)) {
            return JSTaggedValue::Exception().GetRawData();
        }
        AsmInterpretedFrame *statePtr = frameWriter.ReserveAsmInterpretedFrame();
        const uint8_t *resumePc = method->GetBytecodeArray() + pc_.at(curDepth);
        JSTaggedValue thisObj = GetDeoptValue(curDepth, static_cast<int32_t>(SpecVregIndex::THIS_OBJECT_INDEX));
        JSTaggedValue acc = GetDeoptValue(curDepth, static_cast<int32_t>(SpecVregIndex::ACC_INDEX));
        if (thread_->NeedReadBarrier()) {
            base::GCHelper::CopyCallTarget(thread_, callTarget.GetTaggedObject());
        }
        statePtr->function = callTarget;
        statePtr->acc = acc;

        if (UNLIKELY(curDepth == static_cast<int32_t>(inlineDepth_) &&
            type_ == static_cast<uint32_t>(kungfu::DeoptType::LAZYDEOPT))) {
            ProcessLazyDeopt(maybeAcc, resumePc, statePtr);
        }

        JSTaggedValue env = GetDeoptValue(curDepth, static_cast<int32_t>(SpecVregIndex::ENV_INDEX));
        if (env.IsUndefined()) {
            statePtr->env = JSFunction::Cast(callTarget.GetTaggedObject())->GetLexicalEnv(thread_);
        } else {
            statePtr->env = env;
        }
        statePtr->callSize = static_cast<uintptr_t>(GetCallSize(curDepth, resumePc));
        statePtr->fp = 0;  // need update
        statePtr->thisObj = thisObj;
        statePtr->pc = resumePc;
        // -uintptr_t skip lr
        if (curDepth == 0) {
            statePtr->base.prev = reinterpret_cast<JSTaggedType *>(stackContext_.callFrameTop_ - sizeof(uintptr_t));
        } else {
            statePtr->base.prev = 0; // need update
        }

        statePtr->base.type = FrameType::ASM_INTERPRETER_FRAME;

        // construct stack context
        auto end = frameWriter.GetTop();
        auto outputCount = start - end;
        frameWriter.PushRawValue(outputCount);
    }

    RelocateCalleeSave();

    frameWriter.PushRawValue(baseCtorThis_);
    frameWriter.PushRawValue(continuationResumePc_);
    frameWriter.PushRawValue(continuationKind_);
    frameWriter.PushRawValue(stackContext_.isFrameLazyDeopt_);
    frameWriter.PushRawValue(thread_->HasPendingException());
    frameWriter.PushRawValue(stackContext_.callerFp_);
    frameWriter.PushRawValue(stackContext_.returnAddr_);
    frameWriter.PushRawValue(stackContext_.callFrameTop_);
    frameWriter.PushRawValue(inlineDepth_);
    return reinterpret_cast<JSTaggedType>(frameWriter.GetTop());
}

// static
void Deoptimizier::ResetJitHotness(JSThread *thread, JSFunction *jsFunc)
{
    if (jsFunc->GetMachineCode(thread).IsMachineCodeObject()) {
        JSTaggedValue profileTypeInfoVal = jsFunc->GetProfileTypeInfo(thread);
        if (!profileTypeInfoVal.IsUndefined()) {
            JSHandle<Method> method(thread, jsFunc->GetMethod(thread));
            if (method->GetTieringDecision() != TieringDecision::DISABLED) {
                method->SetTieringDecision(TieringDecision::PREHEATED);
            }
            method->SetHotnessCounter(TieringManager::HotnessBudgetFor(thread, method));
            ProfileTypeInfoCell::Cast(jsFunc->GetRawProfileTypeInfo(thread))
                ->SetMachineCode(thread, JSTaggedValue::Hole());
            LOG_JIT(DEBUG) << "reset jit hotness for func: " << method->GetMethodName(thread);
        }
    }
}

// static
void Deoptimizier::ClearCompiledCodeStatusWhenDeopt(JSThread *thread, JSFunction *func,
                                                    Method *method, kungfu::DeoptType type, bool resetJitHotness)
{
    method->SetDeoptType(type);
    if (func->GetMachineCode(thread).IsMachineCodeObject()) {
#ifndef EXCLUDE_JIT
        Jit::GetInstance()->GetJitDfx()->SetJitDeoptCount();
#endif
    }
    if (func->IsCompiledCode()) {
        method->SetDeoptCount(std::min<uint8_t>(method->GetDeoptCount() + 1, Method::MAX_DEOPT_COUNT));
        if (method->GetDeoptCount() >= thread->GetEcmaVM()->GetJSOptions().GetDeoptThreshold()) {
            method->SetTieringDecision(TieringDecision::DISABLED);
            method->SetHotnessCounter(TieringManager::MAX_BUDGET);
        }
        bool isFastCall = func->IsCompiledFastCall();  // get this flag before clear it
        uintptr_t entry =
            isFastCall ? thread->GetRTInterface(kungfu::RuntimeStubCSigns::ID_FastCallToAsmInterBridge)
                       : thread->GetRTInterface(kungfu::RuntimeStubCSigns::ID_AOTCallToAsmInterBridge);
        func->SetCodeEntry(entry);
        method->ClearAOTStatusWhenDeopt(entry);
        func->ClearCompiledCodeFlags();
        if (resetJitHotness) {
            ResetJitHotness(thread, func);
            func->ClearMachineCode(thread);
        }
    }  // Do not change the func code entry if the method is not aot or deopt has happened already
}

void Deoptimizier::UpdateAndDumpDeoptInfo(kungfu::DeoptType type, bool dumpJsStackTrace)
{
    // depth records the number of layers of nested calls when deopt occurs
    for (size_t i = 0; i <= inlineDepth_; i++) {
        JSTaggedValue callTarget = GetDeoptValue(i, static_cast<int32_t>(SpecVregIndex::FUNC_INDEX));
        auto func = JSFunction::Cast(callTarget.GetTaggedObject());
        if (func->GetMachineCode(thread_).IsMachineCodeObject()) {
            MachineCode *machineCode = MachineCode::Cast(func->GetMachineCode(thread_).GetTaggedObject());
            if (type != kungfu::DeoptType::OSRLOOPEXIT &&
                machineCode->GetOSROffset() != MachineCode::INVALID_OSR_OFFSET) {
                machineCode->SetOsrDeoptFlag(true);
            }
        }
        auto method = GetMethod(callTarget);
        if (i == inlineDepth_) {
            Dump(callTarget, type, i, dumpJsStackTrace);
        }
        ASSERT(thread_ != nullptr);
        ClearCompiledCodeStatusWhenDeopt(thread_, func, method, type, !isRecursiveCall_);
    }
}

// call instructions need compute jumpSize
int64_t Deoptimizier::GetCallSize(size_t curDepth, const uint8_t *resumePc)
{
    if (inlineDepth_ > 0 && curDepth != inlineDepth_) {
        auto op = BytecodeInstruction(resumePc).GetOpcode();
        return InterpreterAssembly::GetCallSize(op);
    }
    return 0;
}

int32_t Deoptimizier::EncodeDeoptVregIndex(int32_t index, size_t depth, size_t shift)
{
    if (index >= 0) {
        return (index << shift) | depth;
    }
    return -((-index << shift) | depth);
}

size_t Deoptimizier::ComputeShift(size_t depth)
{
    size_t shift = 0;
    if (depth != 0) {
        shift = std::floor(std::log2(depth)) + 1;
    }
    return shift;
}

int32_t Deoptimizier::DecodeVregIndex(OffsetType id, size_t shift)
{
    if (id >= 0) {
        return id >> shift;
    }
    return -((-id) >> shift);
}

size_t Deoptimizier::DecodeDeoptDepth(OffsetType id, size_t shift)
{
    size_t mask = (1 << shift) - 1;
    if (id >= 0) {
        return id & mask;
    }
    return (-id) & mask;
}

// static
void Deoptimizier::ReplaceReturnAddrWithLazyDeoptTrampline(JSThread *thread,
                                                           uintptr_t *returnAddraddress,
                                                           FrameType *prevFrameTypeAddress,
                                                           uintptr_t prevFrameCallSiteSp)
{
    ASSERT(returnAddraddress != nullptr);
    uintptr_t lazyDeoptTrampoline = thread->GetRTInterface(kungfu::RuntimeStubCSigns::ID_LazyDeoptEntry);
    uintptr_t oldPc = *returnAddraddress;
    *returnAddraddress = lazyDeoptTrampoline;
    ASSERT(oldPc != 0);
    ASSERT(oldPc != lazyDeoptTrampoline);
    thread->AddToCallsiteSpToReturnAddrTable(prevFrameCallSiteSp, oldPc);

    FrameIterator::DecodeAsLazyDeoptFrameType(prevFrameTypeAddress);
}

// static
bool Deoptimizier::PrepareForExceptionLazyDeopt(JSThread *thread, JSTaggedType *startFrame)
{
#if ECMASCRIPT_ENABLE_ARK_STEED && !defined(EXCLUDE_JIT)
    auto *jit = Jit::GetInstance();
    if (!jit->IsEnableFastJit() || jit->GetJitBackend() != JitBackend::ARKSTEED) {
        return false;
    }
    JSTaggedType *current = startFrame;
    if (current == nullptr) {
        current = const_cast<JSTaggedType *>(thread->GetCurrentFrame());
    }

    FrameIterator it(current, thread);
    uintptr_t *prevReturnAddrAddress = nullptr;
    FrameType *prevFrameTypeAddress = nullptr;
    uintptr_t prevFrameCallSiteSp = 0;

    auto doAdvance = [&] {
        prevReturnAddrAddress = it.GetReturnAddrAddress();
        prevFrameTypeAddress = it.GetFrameTypeAddress();
        prevFrameCallSiteSp = it.GetPrevFrameCallSiteSp();
        it.Advance<GCVisitedFlag::VISITED>();
    };

    for (; !it.Done(); doAdvance()) {
        if (!it.IsSteedFunctionFrame()) {
            continue;
        }
        auto machineCodeSlot = ObjectSlot(ToUintPtr(it.GetMachineCodeSlot()));
        JSTaggedValue codeValue(machineCodeSlot.GetTaggedType());
        if (!codeValue.IsMachineCodeObject()) {
            continue;
        }
        MachineCode *machineCode = MachineCode::Cast(codeValue.GetTaggedObject());
        size_t safepointTableSize = 0;
        const uint8_t *safepointTableData = arksteed::GetArkSteedSafepointTable(
            machineCode->GetStackMapOrOffsetTableAddress(),
            machineCode->GetStackMapOrOffsetTableSize(),
            &safepointTableSize);
        arksteed::ArkSteedSafepointTable table(safepointTableData, safepointTableSize);
        uint32_t returnPcOffset = static_cast<uint32_t>(it.GetOptimizedReturnAddr());

        constexpr auto LAZY_DEOPT = arksteed::ExceptionHandlerKind::LAZY_DEOPT;
        if (!table.IsValid() || table.GetExceptionHandlerKind(returnPcOffset) != LAZY_DEOPT) {
            continue;
        }
        ASSERT(prevReturnAddrAddress != nullptr);
        uintptr_t lazyDeoptTrampoline = thread->GetRTInterface(kungfu::RuntimeStubCSigns::ID_LazyDeoptEntry);
        if (*prevReturnAddrAddress != lazyDeoptTrampoline) {
            ReplaceReturnAddrWithLazyDeoptTrampline(
                thread, prevReturnAddrAddress, prevFrameTypeAddress, prevFrameCallSiteSp);
            return true;
        }
    }
#else
    (void)thread;
    (void)startFrame;
#endif
    return false;
}

// static
bool Deoptimizier::IsNeedLazyDeopt(const FrameIterator &it)
{
    if (!it.IsOptimizedJSFunctionFrame() && !it.IsSteedFunctionFrame()) {
        return false;
    }
    auto function = it.GetFunction();
    return function.CheckIsJSFunctionBase() && !JSFunction::Cast(function)->IsCompiledCode();
}

// static
void Deoptimizier::PrepareForLazyDeopt(JSThread *thread)
{
    JSTaggedType *current = const_cast<JSTaggedType *>(thread->GetCurrentFrame());
    FrameIterator it(current, thread);
    uintptr_t *prevReturnAddrAddress = nullptr;
    FrameType *prevFrameTypeAddress = nullptr;
    uintptr_t prevFrameCallSiteSp = 0;
    uintptr_t lazyDeoptTrampoline = thread->GetRTInterface(kungfu::RuntimeStubCSigns::ID_LazyDeoptEntry);
    for (; !it.Done(); it.Advance<GCVisitedFlag::VISITED>()) {
        // Skips if the ReturnAddr is already patched as lazyDeoptTrampoline before
        if (IsNeedLazyDeopt(it) && prevReturnAddrAddress != nullptr && *prevReturnAddrAddress != lazyDeoptTrampoline) {
            ReplaceReturnAddrWithLazyDeoptTrampline(
                thread, prevReturnAddrAddress, prevFrameTypeAddress, prevFrameCallSiteSp);
        }
        prevReturnAddrAddress = it.GetReturnAddrAddress();
        prevFrameTypeAddress = it.GetFrameTypeAddress();
        prevFrameCallSiteSp = it.GetPrevFrameCallSiteSp();
    }
}

/**
 * [Lazy Deoptimization Handling]
 * This scenario specifically occurs during lazy deoptimization.
 *
 * Typical Trigger:
 * When bytecode operations (LDOBJBYNAME) invoke accessors that induce
 * lazy deoptimization of the current function's caller.
 *
 * Key Differences from Eager Deoptimization:
 * Lazy deoptimization happens *after* bytecode execution completes.
 * When return to DeoptHandlerAsm:
 * 1. Bytecode processing remains incomplete
 * 2. Post-processing must handle:
 *    a. Program Counter (PC) adjustment
 *    b. Virtual register state overwrite: Accumulator (ACC) and lexical environment (ENV)
 *    c. Handling pending exceptions
 *
 * Critical Constraint:
 * Any JIT-compiled call that may trigger lazy deoptimization MUST be the final
 * call in this bytecode.
 * This ensures no intermediate state remains after lazy deoptimization.
 */
void Deoptimizier::ProcessLazyDeopt(JSHandle<JSTaggedValue> maybeAcc, const uint8_t* &resumePc,
                                    AsmInterpretedFrame *statePtr)
{
    bool hasPendingException = thread_->HasPendingException();
    if (!hasPendingException) {
        if (NeedOverwriteAcc(resumePc)) {
            statePtr->acc = maybeAcc.GetTaggedValue();
        }
        // A CallConstructor lazy-deopt safepoint is glued to the raw call, before the compiled
        // inline [[Construct]] result normalization; its bundle carries a constant kind marker
        // (which split-variant the site is) plus, for the base variant, the bound-this spill
        // slot as a pseudo vreg. Leave pc at the supercall bytecode and publish kind/this/
        // resume pc in the stack context: the deopt trampoline applies the variant's result
        // check on the raw acc after the frames are linked (base: object? result : this;
        // derived: object? result : throw), instead of normalizing here where allocation
        // is forbidden.
        constexpr int32_t kindIndex = static_cast<int32_t>(SpecVregIndex::DEOPT_CONTINUATION_KIND_INDEX);
        if (HasDeoptValue(inlineDepth_, kindIndex)) {
            continuationKind_ = static_cast<uintptr_t>(GetDeoptValue(inlineDepth_, kindIndex).GetInt());
            if (continuationKind_ == static_cast<uintptr_t>(DeoptContinuationKind::BASE_CTOR)) {
                ASSERT(HasDeoptValue(inlineDepth_, static_cast<int32_t>(SpecVregIndex::BASE_CONSTRUCTOR_THIS_INDEX)));
                baseCtorThis_ = GetDeoptValue(
                    inlineDepth_, static_cast<int32_t>(SpecVregIndex::BASE_CONSTRUCTOR_THIS_INDEX)).GetRawData();
            }
            continuationResumePc_ = reinterpret_cast<uintptr_t>(
                resumePc + BytecodeInstruction::Size(kungfu::Bytecodes::GetOpcode(resumePc)));
            return;
        }
        EcmaOpcode curOpcode = kungfu::Bytecodes::GetOpcode(resumePc);
        resumePc += (BytecodeInstruction::Size(curOpcode));
    }
}

bool Deoptimizier::NeedOverwriteAcc(const uint8_t *pc) const
{
    BytecodeInstruction inst(pc);
    return inst.HasFlag(BytecodeInstruction::Flags::ACC_WRITE);
}
}  // namespace panda::ecmascript

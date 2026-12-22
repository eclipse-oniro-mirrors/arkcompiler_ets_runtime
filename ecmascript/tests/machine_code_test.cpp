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

#include <thread>
#include <limits>
#include <vector>

#include "ecmascript/mem/concurrent_marker.h"
#include "ecmascript/mem/jit_fort.h"
#include "ecmascript/mem/machine_code.h"
#include "ecmascript/arksteed/arksteed_safepoint_table.h"
#include "ecmascript/jit/jit.h"
#include "ecmascript/log_wrapper.h"
#include "ecmascript/deoptimizer/deoptimizer.h"

#include "ecmascript/global_env.h"
#include "ecmascript/js_tagged_value_wrapper.h"
#include "ecmascript/js_array.h"
#include "ecmascript/ecma_vm.h"
#include "ecmascript/object_factory-inl.h"
#include "ecmascript/compiler/aot_file/aot_file_info.h"
#include "ecmascript/tests/test_helper.h"

using namespace panda;
using namespace panda::ecmascript;

namespace panda::test {

class MachineCodeTest : public BaseTestWithScope<false> {
public:
    void SetUp() override
    {
        JSRuntimeOptions options;
        instance = JSNApi::CreateEcmaVM(options);
        ASSERT_TRUE(instance != nullptr) << "Cannot create EcmaVM";
        thread = instance->GetJSThread();
        thread->ManagedCodeBegin();
        scope = new EcmaHandleScope(thread);
        auto heap = const_cast<Heap *>(thread->GetEcmaVM()->GetHeap());
        heap->GetConcurrentMarker()->EnableConcurrentMarking(EnableConcurrentMarkType::ENABLE);
        heap->GetSweeper()->EnableConcurrentSweep(EnableConcurrentSweepType::ENABLE);
    }
};

// Keeps the tests below independent of the JitFort state other tests leave behind.
class JitFortStateGuard {
public:
    explicit JitFortStateGuard(bool enable)
    {
        saved_ = Jit::GetInstance()->IsEnableJitFort();
        Jit::GetInstance()->SetEnableJitFort(enable);
    }
    ~JitFortStateGuard()
    {
        Jit::GetInstance()->SetEnableJitFort(saved_);
    }
private:
    bool saved_ = false;
};

// Enables one log component at a level for a test's duration and restores warn level afterwards.
class LogLevelGuard {
public:
    LogLevelGuard(Level level, Component component)
    {
        common::Log::Initialize({level, static_cast<ComponentMark>(component)});
    }
    ~LogLevelGuard()
    {
        common::Log::Initialize({Level::WARN, static_cast<ComponentMark>(Component::JIT)});
    }
};

/**
 * @tc.name: AllocateRejectsInvalidPayloadSize
 * @tc.desc: A payload larger than the size fields of a machine code object can describe is
 *   rejected before any allocation happens.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(MachineCodeTest, AllocateRejectsInvalidPayloadSize)
{
    JitFortStateGuard jitFort(false);
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    MachineCodeDesc desc;
    desc.codeType = MachineCodeType::ARKSTEED_CODE;
    // Larger than the 32-bit size fields of a machine code object can describe.
    EXPECT_EQ(factory->NewMachineCodeObject(std::numeric_limits<uint32_t>::max(), desc), nullptr);
}

/**
 * @tc.name: AllocateHugePayload
 * @tc.desc: A payload above the regular object size is allocated as a huge machine code object and
 *   keeps its size. The instruction area is reserved in JitFort, outside the object.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(MachineCodeTest, AllocateHugePayload)
{
    // The JitFort reservation needs the code signing resource where code is signed.
    if (!Jit::GetInstance()->IsDisableCodeSign() && !JitFort::IsResourceAvailable()) {
        GTEST_SKIP() << "JitFort resource is not available";
    }
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    MachineCodeDesc desc;
    desc.codeType = MachineCodeType::ARKSTEED_CODE;
    const size_t payloadSize = g_maxRegularHeapObjectSize + 4096;  // 4096: one page above the regular limit
    std::vector<uint8_t> text(payloadSize);

    desc.isHugeObj = true;
    desc.instructionsSize = payloadSize;
    desc.codeSizeAlign = payloadSize;
    desc.instructionsAddr = reinterpret_cast<uintptr_t>(text.data());

    TaggedObject *object = factory->NewMachineCodeObject(MachineCode::CALLEE_REG_TABLE_SIZE + payloadSize, desc);
    ASSERT_NE(object, nullptr);
    MachineCode *code = MachineCode::Cast(object);
    EXPECT_EQ(code->GetPayLoadSizeInBytes(), MachineCode::CALLEE_REG_TABLE_SIZE + payloadSize);
    // The allocation hands the reserved instruction area back through the descriptor.
    const uintptr_t objectBegin = reinterpret_cast<uintptr_t>(object);
    const uintptr_t textAddr = desc.instructionsAddr;
    EXPECT_NE(textAddr, 0U);
    EXPECT_NE(textAddr, reinterpret_cast<uintptr_t>(text.data()));
    EXPECT_TRUE(textAddr < objectBegin || textAddr >= objectBegin + MachineCode::SIZE + payloadSize);
}

/**
 * @tc.name: DumpMachineCodeDiagnostics
 * @tc.desc: The machine code dump used when deoptimization meets an unexpected frame reports what it
 *   can and returns early for values without usable machine code.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(MachineCodeTest, DumpMachineCodeDiagnostics)
{
    JitFortStateGuard jitFort(false);
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSFunction> func(thread->GetEcmaVM()->GetGlobalEnv()->GetArrayFunction());
    Deoptimizier deoptimizer(thread, 0, kungfu::DeoptType::NONE);
    // The dump is diagnostics: enable its log component so the output code itself runs.
    LogLevelGuard logGuard(Level::INFO, Component::JIT);

    // Not a function, and a function that has no machine code yet.
    deoptimizer.DumpMachineCode(JSTaggedValue(0), nullptr);
    deoptimizer.DumpMachineCode(func.GetTaggedValue(), nullptr);

    // Machine code whose text ends right before the return address.
    constexpr uint32_t instructionSize = 16;  // words; the dump reads twice as many bytes as text bytes
    std::vector<uint32_t> text(instructionSize * 4, 0xD503201F);  // arm64 NOP filler, sized for the dump
    MachineCodeDesc desc;
    desc.codeType = MachineCodeType::ARKSTEED_CODE;
    TaggedObject *object = factory->NewMachineCodeObject(MachineCode::CALLEE_REG_TABLE_SIZE + 256, desc);
    ASSERT_NE(object, nullptr);
    MachineCode *code = MachineCode::Cast(object);
    code->SetInstructionsSize(instructionSize);
    code->SetFuncAddr(reinterpret_cast<uintptr_t>(text.data()));
    code->SetInstructionsAddr(reinterpret_cast<uintptr_t>(text.data()));
    func->SetMachineCode(thread, JSTaggedValue(object));
    uintptr_t returnAddress = reinterpret_cast<uintptr_t>(text.data()) + instructionSize;
    deoptimizer.DumpMachineCode(func.GetTaggedValue(), &returnAddress);
    deoptimizer.DumpMachineCode(func.GetTaggedValue(), nullptr);
    func->ClearMachineCode(thread);
}

/**
 * @tc.name: BcOffsetAtFunctionEntry
 * @tc.desc: Looking up the bytecode offset for pc offset 0 (the function entry) must not match
 *   the last entry of the position table, which pcOffset - 1 wrapping around used to do.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(MachineCodeTest, BcOffsetAtFunctionEntry)
{
    // With JitFort disabled the table follows the instructions inside the machine code object.
    const bool jitFortSaved = Jit::GetInstance()->IsEnableJitFort();
    Jit::GetInstance()->SetEnableJitFort(false);
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    MachineCodeDesc desc;
    desc.codeType = MachineCodeType::ARKSTEED_CODE;
    constexpr uint32_t instructionSize = 16;
    constexpr size_t payloadSize = 256;
    TaggedObject *object = factory->NewMachineCodeObject(MachineCode::CALLEE_REG_TABLE_SIZE + payloadSize, desc);
    ASSERT_NE(object, nullptr);
    MachineCode *code = MachineCode::Cast(object);
    code->SetInstructionsSize(instructionSize);

    // A table container holding a position table with entries for the instructions at 8 and 16.
    using Header = arksteed::ArkSteedTableContainerHeader;
    const std::vector<std::pair<uint32_t, uint32_t>> positions = {{8, 100}, {16, 200}};
    std::vector<uint8_t> container(Header::SIZE + sizeof(uint32_t) + positions.size() * 2 * sizeof(uint32_t), 0);
    auto *header = reinterpret_cast<Header *>(container.data());
    header->magic = Header::MAGIC;
    header->version = Header::VERSION;
    header->safepointOffset = static_cast<uint32_t>(Header::SIZE);  // an empty safepoint table
    header->safepointSize = 0;
    header->positionOffset = static_cast<uint32_t>(Header::SIZE);
    header->positionSize = static_cast<uint32_t>(container.size() - Header::SIZE);
    *reinterpret_cast<uint32_t *>(&container[Header::SIZE]) = static_cast<uint32_t>(positions.size());
    size_t cursor = Header::SIZE + sizeof(uint32_t);  // the entry count is followed by the entries
    for (const auto &[pc, bc] : positions) {
        *reinterpret_cast<uint32_t *>(&container[cursor]) = pc;
        *reinterpret_cast<uint32_t *>(&container[cursor + sizeof(uint32_t)]) = bc;
        cursor += 2 * sizeof(uint32_t);
    }
    ASSERT_LE(container.size(), payloadSize);
    memcpy_s(code->GetStackMapOrOffsetTableAddress(), payloadSize, container.data(), container.size());
    code->SetStackMapOrOffsetTableSize(static_cast<uint32_t>(container.size()));

    // Nothing is recorded at or before the first instruction, so the offset stays unknown.
    EXPECT_EQ(arksteed::FindBcOffsetByPCOffset(code, 0), 0U);
    // A return address belongs to the call site right before it.
    EXPECT_EQ(arksteed::FindBcOffsetByPCOffset(code, 9), 100U);
    EXPECT_EQ(arksteed::FindBcOffsetByPCOffset(code, 17), 200U);
    Jit::GetInstance()->SetEnableJitFort(jitFortSaved);
}

HWTEST_F_L0(MachineCodeTest, SetText001)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSFunction> func(thread->GetEcmaVM()->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(thread, func->GetMethod(thread));
    MachineCodeDesc desc;
    desc.codeType = MachineCodeType::ARKSTEED_CODE;
    desc.instructionsSize = 100;
    uint8_t textBuf[100] = {0};  // 100: byte count advertised by desc.instructionsSize.
    desc.instructionsAddr = reinterpret_cast<uintptr_t>(textBuf);
    desc.stackMapSizeAlign = 100;
    desc.rodataSizeAfterTextAlign = 0;
    desc.rodataSizeBeforeTextAlign = 0;
    desc.codeSizeAlign = 0;
    desc.isAsyncCompileMode = true;
    desc.funcEntryDesSizeAlign = 0;
    desc.stackMapOrOffsetTableSize = 100;
    Jit::GetInstance()->SetEnableJitFort(true);
    Jit::GetInstance()->SetEnableAsyncCopyToFort(true);
    const size_t length = MachineCode::CALLEE_REG_TABLE_SIZE + 100;
    TaggedObject *machineCode = factory->NewMachineCodeObject(length, desc);
    MachineCode *code = MachineCode::Cast(machineCode);
    code->SetInstructionsAddr(desc.instructionsAddr);
    desc.rodataSizeAfterTextAlign = 0;
    desc.rodataSizeBeforeTextAlign = 1;
    desc.rodataAddrBeforeText = 0;
    ASSERT_EQ(code->SetText(desc), false);
}

HWTEST_F_L0(MachineCodeTest, SetText002)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSFunction> func(thread->GetEcmaVM()->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(thread, func->GetMethod(thread));
    MachineCodeDesc desc;
    desc.codeType = MachineCodeType::ARKSTEED_CODE;
    desc.instructionsSize = 100;
    uint8_t textBuf[100] = {0};  // 100: byte count advertised by desc.instructionsSize.
    desc.instructionsAddr = reinterpret_cast<uintptr_t>(textBuf);
    desc.stackMapSizeAlign = 100;
    desc.rodataSizeAfterTextAlign = 0;
    desc.rodataSizeBeforeTextAlign = 0;
    desc.codeSizeAlign = 0;
    desc.isAsyncCompileMode = true;
    desc.funcEntryDesSizeAlign = 0;
    desc.stackMapOrOffsetTableSize = 100;
    Jit::GetInstance()->SetEnableJitFort(true);
    Jit::GetInstance()->SetEnableAsyncCopyToFort(true);
    const size_t length = MachineCode::CALLEE_REG_TABLE_SIZE + 100;
    TaggedObject *machineCode = factory->NewMachineCodeObject(length, desc);
    MachineCode *code = MachineCode::Cast(machineCode);
    code->SetInstructionsAddr(desc.instructionsAddr);
    desc.rodataSizeAfterTextAlign = 1;
    desc.rodataAddrAfterText = 0;
    desc.rodataSizeBeforeTextAlign = 0;
    ASSERT_EQ(code->SetText(desc), false);
}

HWTEST_F_L0(MachineCodeTest, SetText003)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSFunction> func(thread->GetEcmaVM()->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(thread, func->GetMethod(thread));
    MachineCodeDesc desc;
    desc.codeType = MachineCodeType::ARKSTEED_CODE;
    desc.instructionsSize = 100;
    uint8_t textBuf[100] = {0};  // 100: byte count advertised by desc.instructionsSize.
    desc.instructionsAddr = reinterpret_cast<uintptr_t>(textBuf);
    desc.stackMapSizeAlign = 100;
    desc.rodataSizeAfterTextAlign = 0;
    desc.rodataSizeBeforeTextAlign = 0;
    desc.codeSizeAlign = 0;
    desc.isAsyncCompileMode = true;
    desc.funcEntryDesSizeAlign = 0;
    desc.stackMapOrOffsetTableSize = 100;
    Jit::GetInstance()->SetEnableJitFort(true);
    Jit::GetInstance()->SetEnableAsyncCopyToFort(true);
    const size_t length = MachineCode::CALLEE_REG_TABLE_SIZE + 100;
    TaggedObject *machineCode = factory->NewMachineCodeObject(length, desc);
    MachineCode *code = MachineCode::Cast(machineCode);
    code->SetInstructionsAddr(desc.instructionsAddr);
    desc.rodataSizeAfterTextAlign = 1;
    desc.rodataAddrAfterText = 0;
    desc.rodataSizeBeforeTextAlign = 0;
    desc.isAsyncCompileMode = false;
    desc.codeAddr = 0;
    ASSERT_EQ(code->SetText(desc), false);

    Jit::GetInstance()->SetEnableJitFort(false);
    desc.isAsyncCompileMode = true;
    ASSERT_EQ(code->SetText(desc), false);

    Jit::GetInstance()->SetEnableAsyncCopyToFort(false);
    Jit::GetInstance()->SetEnableJitFort(true);
    ASSERT_EQ(code->SetText(desc), false);

    Jit::GetInstance()->SetEnableJitFort(true);
    Jit::GetInstance()->SetEnableAsyncCopyToFort(true);
}

HWTEST_F_L0(MachineCodeTest, ConcurrentTest001)
{
    std::vector<std::thread> threads;
    for (size_t i = 1; i < 10; ++i) {
        threads.emplace_back([] {
            ConcurrentMonitor::Scope concurrentScope;
            sleep(1);
            ConcurrentMonitor::monitor_.ArriveAndWait();
            sleep(1);
        });
    }
    {
        ConcurrentMonitor::Scope concurrentScope;
        sleep(1);
        ConcurrentMonitor::monitor_.ArriveAndWait();
        sleep(1);
    }
    for (auto &t: threads) {
        if (t.joinable()) {
            t.join();
        }
    }
}

// A discarded awaiting-install range must be reusable without any sweep.
static void ExpectFortRecoveryAfterDiscard(JitFort *fort, size_t instructionsSize, bool inHuge)
{
    MachineCodeDesc desc {};
    desc.isHugeObj = inHuge;
    desc.instructionsSize = instructionsSize;
    const size_t fortSize = fort->FortAllocSize(instructionsSize);
    std::vector<uintptr_t> held;
    uintptr_t addr = fort->Allocate(&desc);
    while (addr != 0) {
        held.push_back(addr);
        addr = fort->Allocate(&desc);
    }
    ASSERT_NE(held.size(), 0U);
    const size_t capacity = held.size();
    for (uintptr_t heldAddr : held) {
        fort->ClearJitFortMemAwaitInstall(heldAddr, fortSize);
    }
    std::vector<uintptr_t> recovered;
    addr = fort->Allocate(&desc);
    while (addr != 0) {
        recovered.push_back(addr);
        addr = fort->Allocate(&desc);
    }
    for (uintptr_t heldAddr : recovered) {
        fort->ClearJitFortMemAwaitInstall(heldAddr, fortSize);
    }
    EXPECT_EQ(recovered.size(), capacity);
}

HWTEST_F_L0(MachineCodeTest, ClearAwaitInstallReturnsFortRangeToAllocator)
{
    auto *fort = thread->GetEcmaVM()->GetHeap()->GetOrCreateJitFort();
    ASSERT_NE(fort, nullptr);
    ExpectFortRecoveryAfterDiscard(fort, 4096, false);
    ExpectFortRecoveryAfterDiscard(fort, 128 * 1024, true);
}

}  // namespace panda::test

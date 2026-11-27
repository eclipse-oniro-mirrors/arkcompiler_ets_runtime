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
#include <vector>

#include "ecmascript/mem/concurrent_marker.h"
#include "ecmascript/mem/jit_fort.h"
#include "ecmascript/mem/machine_code.h"
#include "ecmascript/jit/jit.h"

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

HWTEST_F_L0(MachineCodeTest, SetMachineCodeObjectDataTest001)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSFunction> func(thread->GetEcmaVM()->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(thread, func->GetMethod(thread));
    MachineCodeDesc desc;
    desc.codeType = MachineCodeType::BASELINE_CODE;
    desc.instructionsSize = 100;
    desc.instructionsAddr = 1000;
    desc.stackMapSizeAlign = 100;
    const size_t length = MachineCode::CALLEE_REG_TABLE_SIZE + 100;
    TaggedObject *machineCode = factory->NewMachineCodeObject(length, desc);
    auto *code = MachineCode::Cast(machineCode);
    code->SetHeapConstantTableSize(sizeof(JSTaggedType));
    code->SetHeapConstantTableAddr(reinterpret_cast<uintptr_t>(code));
    factory->SetMachineCodeObjectData(machineCode, length, desc, method);
    EXPECT_EQ(code->GetHeapConstantTableSize(), 0U);
    EXPECT_EQ(code->GetHeapConstantTableAddr(), 0U);
}

HWTEST_F_L0(MachineCodeTest, SetMachineCodeObjectDataTest004)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSFunction> func(thread->GetEcmaVM()->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(thread, func->GetMethod(thread));
    MachineCodeDesc desc;
    desc.codeType = MachineCodeType::FAST_JIT_CODE;
    desc.instructionsSize = 100;
    desc.instructionsAddr = 1000;
    desc.stackMapSizeAlign = 100;
    desc.rodataSizeAfterTextAlign = 0;
    desc.rodataSizeBeforeTextAlign = 0;
    desc.isAsyncCompileMode = true;
    Jit::GetInstance()->SetEnableAsyncCopyToFort(true);
    Jit::GetInstance()->SetEnableJitFort(true);
    ASSERT_EQ(Jit::GetInstance()->IsEnableAsyncCopyToFort(), true);
    const size_t length = MachineCode::CALLEE_REG_TABLE_SIZE + 100;
    TaggedObject *machineCode = factory->NewMachineCodeObject(length, desc);
    factory->SetMachineCodeObjectData(machineCode, length, desc, method);
}

HWTEST_F_L0(MachineCodeTest, SetMachineCodeObjectDataTest006)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSFunction> func(thread->GetEcmaVM()->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(thread, func->GetMethod(thread));
    MachineCodeDesc desc;
    desc.codeType = MachineCodeType::FAST_JIT_CODE;
    desc.instructionsSize = 100;
    desc.instructionsAddr = 1000;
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
    const char src[] = "hello";
    const char src2[] = "world";
    desc.stackMapOrOffsetTableAddr = reinterpret_cast<uintptr_t>(src);
    desc.funcEntryDesAddr = reinterpret_cast<uintptr_t>(src2);
    desc.funcEntryDesSize = 100;
    ASSERT_EQ(code->SetData(thread, desc, method, length), true);
}

HWTEST_F_L0(MachineCodeTest, SetMachineCodeObjectDataTest007)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSFunction> func(thread->GetEcmaVM()->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(thread, func->GetMethod(thread));
    MachineCodeDesc desc;
    desc.codeType = MachineCodeType::FAST_JIT_CODE;
    desc.instructionsSize = 100;
    desc.instructionsAddr = 1000;
    desc.stackMapSizeAlign = -100;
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
    const char src[] = "hello";
    const char src2[] = "world";
    desc.stackMapOrOffsetTableAddr = reinterpret_cast<uintptr_t>(src);
    desc.funcEntryDesAddr = reinterpret_cast<uintptr_t>(src2);
    desc.funcEntryDesSize = 100;
    ASSERT_EQ(code->SetData(thread, desc, method, -100), false);
}

HWTEST_F_L0(MachineCodeTest, SetText001)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSFunction> func(thread->GetEcmaVM()->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(thread, func->GetMethod(thread));
    MachineCodeDesc desc;
    desc.codeType = MachineCodeType::FAST_JIT_CODE;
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
    desc.codeType = MachineCodeType::FAST_JIT_CODE;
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
    desc.codeType = MachineCodeType::FAST_JIT_CODE;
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
}

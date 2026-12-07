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

#include <chrono>
#include <condition_variable>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "ecmascript/arksteed/arksteed_heap_broker.h"
#include "ecmascript/arksteed/arksteed_compile_info_facts.h"
#include "ecmascript/arksteed/arksteed_loop_effects.h"
#include "ecmascript/arksteed/arksteed_opcode.h"
#include "ecmascript/ic/ic_handler.h"
#include "ecmascript/jit/jit_task.h"
#include "ecmascript/jspandafile/js_pandafile.h"
#include "ecmascript/jspandafile/program_object.h"
#include "ecmascript/mem/chunk.h"
#include "ecmascript/mem/native_area_allocator.h"
#include "ecmascript/tests/test_helper.h"
#include "libpandafile/file.h"
#include "libpandafile/file_item_container.h"

namespace panda::ecmascript::arksteed
{

static_assert(sizeof(NodeInfo::PossibleHClassInfo) == 2 * sizeof(void *),
              "Candidate facts must retain only a ref pointer and stability metadata");

// Use a real compiler thread and sustaining handles. The host can collect between
// requests while the compiler is native; no test-only ref constructors bypass the broker.
class ArkSteedHeapRefTest : public testing::Test
{
  public:
    void SetUp() override
    {
        testing::GTEST_FLAG(death_test_style) = "threadsafe";
        panda::test::TestHelper::CreateEcmaVMWithScope(vm_, thread_, scope_);
        vm_->SetEnableForceGC(false);
        vm_->GetJSOptions().SetCompilerEnableLiteCG(true);
        Jit::GetInstance()->PreFork();
        auto *factory = vm_->GetFactory();
        function_ = factory->NewJSFunction(vm_->GetGlobalEnv());
        auto lexicalEnv = factory->NewLexicalEnv(0);
        lexicalEnv->SetGlobalEnv(thread_, vm_->GetGlobalEnv().GetTaggedValue());
        function_->SetLexicalEnv(thread_, lexicalEnv.GetTaggedValue());
        std::promise<void> ready;
        auto initialized = ready.get_future();
        worker_ = std::thread([this, &ready] {
            auto *jitVM = JitVM::Create();
            jitVM->SetHostVM(thread_);
            auto *jitThread = static_cast<JitThread *>(jitVM->GetJSThreadNoCheck());
            CString name("heap-ref-test");
            {
                JitTask task(thread_, jitThread, Jit::GetInstance(), function_, CompilerTier(CompilerTier::Tier::FAST),
                             name, 0, JitCompileMode(JitCompileMode::Mode::SYNC));
                jitThread->SetCurrentTask(&task);
                Chunk constantChunk(jitVM->GetNativeAreaAllocator());
                std::unique_ptr<JitCompilationEnv> env;
                {
                    Jit::JitLockHolder lock(jitThread);
                    env = std::make_unique<JitCompilationEnv>(jitVM, vm_, function_, task.GetDependencies());
                }
                env->SetHeapConstantChunk(&constantChunk);
                ArkSteedHeapBroker broker(jitThread, env.get());
                broker_ = &broker;
                env_ = env.get();
                ready.set_value();
                for (;;) {
                    std::function<void()> request;
                    {
                        std::unique_lock<std::mutex> lock(mutex_);
                        pending_.wait(lock, [this] { return stop_ || request_ != nullptr; });
                        if (stop_) {
                            break;
                        }
                        request = std::move(request_);
                        request_ = nullptr;
                    }
                    JitHeapAccessScope heapAccess(jitThread);
                    request();
                }
                jitThread->SetCurrentTask(nullptr);
            }
            jitVM->ReSetHostVM();
            JitVM::Destroy(jitVM);
        });
        ThreadNativeScope native(thread_);
        initialized.get();
    }

    void TearDown() override
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        pending_.notify_one();
        {
            ThreadNativeScope native(thread_);
            worker_.join();
        }
        panda::test::TestHelper::DestroyEcmaVMWithScope(vm_, scope_);
    }

  protected:
    std::future<void> ScheduleCompiler(std::function<void()> request)
    {
        auto task = std::make_shared<std::packaged_task<void()>>(std::move(request));
        auto complete = task->get_future();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            request_ = [task] { (*task)(); };
        }
        pending_.notify_one();
        return complete;
    }

    void OnCompiler(std::function<void()> request)
    {
        auto complete = ScheduleCompiler(std::move(request));
        ThreadNativeScope native(thread_);
        complete.get();
    }

    template <class Callback>
    void OnDefineFuncCompiler(JSHandle<ProfileTypeInfo> profile, Callback callback)
    {
        OnCompiler([&] {
            JitCompilationEnv env(env_->GetEcmaVM(), vm_, function_, env_->GetDependencies());
            ArkSteedHeapBroker broker(env.GetJSThread(), &env, env.GetMethodLiteral()->GetMethodId().GetOffset(),
                                      profile);
            callback(broker);
        });
    }

    EcmaVM *vm_{nullptr};
    JSThread *thread_{nullptr};
    EcmaHandleScope *scope_{nullptr};
    JSHandle<JSFunction> function_;
    ArkSteedHeapBroker *broker_{nullptr};
    JitCompilationEnv *env_{nullptr};

  private:
    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable pending_;
    std::function<void()> request_;
    bool stop_{false};
};

TEST(ArkSteedHeapRefImmediateTest, NoHeapAccess)
{
    ArkSteedHeapBroker broker(nullptr, nullptr);
    DISALLOW_DEREF_HANDLE;
    for (auto value : {JSTaggedValue(42), JSTaggedValue(1.5), JSTaggedValue::True(), JSTaggedValue::False(),
                       JSTaggedValue::Null(), JSTaggedValue::Undefined(), JSTaggedValue::Hole()}) {
        auto ref = broker.MakeImmediateRef(value);
        EXPECT_TRUE(ref.IsImmediate());
        EXPECT_FALSE(ref.HasHandle());
        EXPECT_TRUE(ref.Equals(broker.MakeImmediateRef(value)));
        JSTaggedValue resolved;
        EXPECT_TRUE(broker.TryResolveRef(ref, &resolved));
        EXPECT_EQ(resolved, value);
        EXPECT_TRUE(broker.TryReadRef(ref, [value](JSTaggedValue read) { return value == read; }));
    }
    EXPECT_FALSE(ArkSteedHeapRef().Equals(ArkSteedHeapRef()));
    EXPECT_FALSE(broker.MakeImmediateRef(JSTaggedValue(1)).Equals(broker.MakeImmediateRef(JSTaggedValue(2))));
    JSTaggedValue output = JSTaggedValue::Hole();
    EXPECT_FALSE(broker.TryResolveRef({}, &output));
    EXPECT_TRUE(output.IsHole());
    EXPECT_FALSE(broker.TryResolveRef(broker.MakeImmediateRef(JSTaggedValue(1)), nullptr));
    EXPECT_FALSE(broker.TryReadRef({}, [](JSTaggedValue) {
        ADD_FAILURE();
        return true;
    }));
    ArkSteedHeapBroker::StoreHandlerData store;
    ArkSteedHeapBroker::LoadHandlerData load;
    auto handler = broker.MakeImmediateRef(JSTaggedValue(42));
    EXPECT_TRUE(broker.TryReadStoreHandler(handler, &store));
    EXPECT_TRUE(broker.TryReadLoadHandler(handler, &load));
    EXPECT_EQ(store.handlerInfo, 42U);
    EXPECT_EQ(load.handlerInfo, 42U);
    EXPECT_FALSE(broker.TryReadStoreHandler({}, &store));
    EXPECT_FALSE(broker.TryReadLoadHandler(broker.MakeImmediateRef(JSTaggedValue::Null()), &load));
    EXPECT_EQ(broker.Mode(), ArkSteedBrokerMode::SERIALIZED);
}

TEST(ArkSteedHeapRefImmediateTest, SharedRecordsSurviveGrowthAndCompareByValue) {
    ArkSteedHeapBroker broker(nullptr, nullptr);
    ArkSteedHeapBroker otherBroker(nullptr, nullptr);
    DISALLOW_DEREF_HANDLE;
    auto original = broker.MakeImmediateRef(JSTaggedValue(42));
    for (int32_t i = 0; i < 1024; ++i) {
        EXPECT_TRUE(broker.MakeImmediateRef(JSTaggedValue(i)).IsInt());
    }
    EXPECT_EQ(original.Value(), JSTaggedValue(42));
    EXPECT_TRUE(original.Equals(broker.MakeImmediateRef(JSTaggedValue(42))));
    EXPECT_TRUE(original.Equals(otherBroker.MakeImmediateRef(JSTaggedValue(42))));
    EXPECT_FALSE(original.Equals(otherBroker.MakeImmediateRef(JSTaggedValue(43))));
}

namespace {

struct TestJSPandaFile {
    std::vector<uint8_t> data;
    std::unique_ptr<JSPandaFile> file;
    std::unique_ptr<MethodLiteral> literal;
};

TestJSPandaFile MakeTestJSPandaFile()
{
    panda::panda_file::ItemContainer container;
    auto *classItem = container.GetOrCreateClassItem("A");
    classItem->SetAccessFlags(panda::ACC_PUBLIC);
    auto *methodName = container.GetOrCreateStringItem("foo");
    auto *retType = container.GetOrCreatePrimitiveTypeItem(panda::panda_file::Type::TypeId::VOID);
    std::vector<panda::panda_file::MethodParamItem> params;
    auto *protoItem = container.GetOrCreateProtoItem(retType, params);
    auto *methodItem =
        classItem->AddMethod(methodName, protoItem, panda::ACC_PUBLIC | panda::ACC_STATIC, params);
    std::vector<uint8_t> instructions {static_cast<uint8_t>(EcmaOpcode::RETURNUNDEFINED)};
    auto *codeItem = container.CreateItem<panda::panda_file::CodeItem>(0, 3, instructions);
    methodItem->SetCode(codeItem);

    panda::panda_file::MemoryWriter writer;
    container.Write(&writer);

    TestJSPandaFile result;
    result.data = writer.GetData();
    os::mem::ConstBytePtr ptr(reinterpret_cast<std::byte *>(result.data.data()), result.data.size(),
                              [](std::byte *, size_t) noexcept {});
    auto pf = panda::panda_file::File::OpenFromMemory(std::move(ptr));
    if (!pf) {
        return result;
    }
    result.file = std::make_unique<JSPandaFile>(pf.release(), CString("definefunc-test.abc"));
    result.literal = std::make_unique<MethodLiteral>(EntityId(methodItem->GetOffset()));
    result.literal->Initialize(result.file.get());
    return result;
}

JSHandle<Method> MakeTestDefineFuncMethod(ObjectFactory *factory, FunctionKind kind)
{
    auto method = factory->NewSMethod(nullptr);
    method->SetFunctionKind(kind);
    return method;
}

}  // namespace

TEST(ArkSteedHeapRefImmediateTest, DefineFuncInfoRequiresCompilationEnvironment)
{
    ArkSteedHeapBroker broker(nullptr, nullptr);
    ArkSteedHeapBroker::DefineFuncInfo info;
    EXPECT_FALSE(broker.TryGetDefineFuncInfo(0, 0, &info));
    EXPECT_FALSE(info.method.IsSafeForCompile());
    EXPECT_FALSE(info.hclass.IsSafeForCompile());
}

HWTEST_F_L0(ArkSteedHeapRefTest, DefineFuncInfoSnapshotsSupportedKinds)
{
    auto *factory = vm_->GetFactory();
    auto testPf = MakeTestJSPandaFile();
    ASSERT_NE(testPf.file, nullptr);

    auto constpool = factory->NewSConstantPool(4);
    constpool->SetJSPandaFile(testPf.file.get());
    auto arrowMethod = MakeTestDefineFuncMethod(factory, FunctionKind::ARROW_FUNCTION);
    auto ctorMethod = MakeTestDefineFuncMethod(factory, FunctionKind::BASE_CONSTRUCTOR);
    auto normalMethod = MakeTestDefineFuncMethod(factory, FunctionKind::NORMAL_FUNCTION);
    constpool->SetObjectToCache(thread_, 0, arrowMethod.GetTaggedValue());
    constpool->SetObjectToCache(thread_, 1, ctorMethod.GetTaggedValue());
    constpool->SetObjectToCache(thread_, 2, normalMethod.GetTaggedValue());

    JSHandle<Method> originalMethod(thread_, function_->GetMethod(thread_));
    auto ownerMethod = factory->NewSMethod(testPf.literal.get());
    ownerMethod->SetConstantPool(thread_, constpool.GetTaggedValue());
    function_->SetMethod(thread_, ownerMethod.GetTaggedValue());

    auto profileTypeInfo = factory->NewProfileTypeInfo(4);
    auto undefined = JSHandle<JSTaggedValue>(thread_, JSTaggedValue::Undefined());
    auto ctorCell = factory->NewProfileTypeInfoCell(undefined);
    auto normalCell = factory->NewProfileTypeInfoCell(undefined);
    // Uninitialized Undefined live slots are supported directly by NewJSFunctionForJit.
    profileTypeInfo->SetICSlot(thread_, 0, JSTaggedValue::Undefined());
    profileTypeInfo->SetICSlot(thread_, 1, ctorCell.GetTaggedValue());
    profileTypeInfo->SetICSlot(thread_, 2, normalCell.GetTaggedValue());
    auto compileProfile = factory->NewProfileTypeInfo(4);
    compileProfile->SetICSlot(thread_, 0, JSTaggedValue::Undefined());
    compileProfile->SetICSlot(thread_, 1, ctorCell.GetTaggedValue());
    compileProfile->SetICSlot(thread_, 2, normalCell.GetTaggedValue());

    compileProfile->SetICSlot(thread_, 3, normalCell.GetTaggedValue().CreateAndGetWeakRef());
    profileTypeInfo->SetICSlot(thread_, 3, normalCell.GetTaggedValue());
    JSFunction::SetProfileTypeInfo(thread_, function_, JSHandle<JSTaggedValue>::Cast(profileTypeInfo));
    auto arrowHClass = vm_->GetGlobalEnv()->GetFunctionClassWithoutProtoWithBarrier();
    auto ctorHClass = vm_->GetGlobalEnv()->GetFunctionClassWithProtoWithBarrier();

    OnDefineFuncCompiler(compileProfile, [&](ArkSteedHeapBroker &defineFuncBroker) {

        auto expectSameObject = [&defineFuncBroker](const ArkSteedHeapRef &ref, const auto &object) {
            bool same = false;
            EXPECT_TRUE(defineFuncBroker.TryIsSameObject(ref, object, &same));
            EXPECT_TRUE(same);
        };

        ArkSteedHeapBroker::DefineFuncInfo weakSnapshot;
        EXPECT_FALSE(defineFuncBroker.TryGetDefineFuncInfo(0, 3, &weakSnapshot));

        ArkSteedHeapBroker::DefineFuncInfo arrowInfo;
        ASSERT_TRUE(defineFuncBroker.TryGetDefineFuncInfo(0, 0, &arrowInfo));
        EXPECT_EQ(arrowInfo.kind, FunctionKind::ARROW_FUNCTION);
        EXPECT_TRUE(arrowInfo.method.IsSafeForCompile());
        EXPECT_TRUE(arrowInfo.hclass.IsSafeForCompile());
        expectSameObject(arrowInfo.method, arrowMethod);
        expectSameObject(arrowInfo.hclass, arrowHClass);

        ArkSteedHeapBroker::DefineFuncInfo arrowCellInfo;
        ASSERT_TRUE(defineFuncBroker.TryGetDefineFuncInfo(0, 1, &arrowCellInfo));
        EXPECT_EQ(arrowCellInfo.kind, FunctionKind::ARROW_FUNCTION);
        EXPECT_TRUE(arrowCellInfo.method.Equals(arrowInfo.method));
        EXPECT_TRUE(arrowCellInfo.hclass.Equals(arrowInfo.hclass));

        ArkSteedHeapBroker::DefineFuncInfo ctorInfo;
        ASSERT_TRUE(defineFuncBroker.TryGetDefineFuncInfo(1, 1, &ctorInfo));
        EXPECT_EQ(ctorInfo.kind, FunctionKind::BASE_CONSTRUCTOR);
        expectSameObject(ctorInfo.method, ctorMethod);
        expectSameObject(ctorInfo.hclass, ctorHClass);

        ArkSteedHeapBroker::DefineFuncInfo normalInfo;
        ASSERT_TRUE(defineFuncBroker.TryGetDefineFuncInfo(2, 2, &normalInfo));
        EXPECT_EQ(normalInfo.kind, FunctionKind::NORMAL_FUNCTION);
        expectSameObject(normalInfo.method, normalMethod);
        expectSameObject(normalInfo.hclass, ctorHClass);
    });

    constpool->SetJSPandaFile(nullptr);
    function_->SetMethod(thread_, originalMethod.GetTaggedValue());
}

HWTEST_F_L0(ArkSteedHeapRefTest, DefineFuncInfoRejectsUnsupportedStates)
{
    auto *factory = vm_->GetFactory();
    auto testPf = MakeTestJSPandaFile();
    ASSERT_NE(testPf.file, nullptr);

    auto constpool = factory->NewSConstantPool(10);
    constpool->SetJSPandaFile(testPf.file.get());
    auto validArrow = MakeTestDefineFuncMethod(factory, FunctionKind::ARROW_FUNCTION);
    auto sendableArrow = MakeTestDefineFuncMethod(factory, FunctionKind::ARROW_FUNCTION);
    sendableArrow->SetIsSendable(true);
    auto nativeArrow = MakeTestDefineFuncMethod(factory, FunctionKind::ARROW_FUNCTION);
    nativeArrow->SetNativeBit(true);
    auto aotArrow = MakeTestDefineFuncMethod(factory, FunctionKind::ARROW_FUNCTION);
    aotArrow->SetAotCodeBit(true);
    auto getterFunc = MakeTestDefineFuncMethod(factory, FunctionKind::GETTER_FUNCTION);
    auto asyncFunc = MakeTestDefineFuncMethod(factory, FunctionKind::ASYNC_FUNCTION);
    auto generatorFunc = MakeTestDefineFuncMethod(factory, FunctionKind::GENERATOR_FUNCTION);

    constpool->SetObjectToCache(thread_, 0, validArrow.GetTaggedValue());
    constpool->SetObjectToCache(thread_, 1, sendableArrow.GetTaggedValue());
    constpool->SetObjectToCache(thread_, 2, nativeArrow.GetTaggedValue());
    constpool->SetObjectToCache(thread_, 3, aotArrow.GetTaggedValue());
    constpool->SetObjectToCache(thread_, 4, getterFunc.GetTaggedValue());
    constpool->SetObjectToCache(thread_, 5, asyncFunc.GetTaggedValue());
    constpool->SetObjectToCache(thread_, 6, generatorFunc.GetTaggedValue());
    constpool->SetObjectToCache(thread_, 7, thread_->GlobalConstants()->GetEmptyArray());
    // Index 8 stays Hole (uncached).

    JSHandle<Method> originalMethod(thread_, function_->GetMethod(thread_));
    auto ownerMethod = factory->NewSMethod(testPf.literal.get());
    ownerMethod->SetConstantPool(thread_, constpool.GetTaggedValue());
    function_->SetMethod(thread_, ownerMethod.GetTaggedValue());

    auto profileTypeInfo = factory->NewProfileTypeInfo(4);
    auto cell = factory->NewProfileTypeInfoCell(JSHandle<JSTaggedValue>(thread_, JSTaggedValue::Undefined()));
    profileTypeInfo->SetICSlot(thread_, 0, cell.GetTaggedValue());
    profileTypeInfo->SetICSlot(thread_, 1, JSTaggedValue(1));  // Non-cell, non-undefined feedback.

    uint32_t outOfBoundsSlot = profileTypeInfo->GetICSlotLength();
    uint16_t outOfBoundsCpIdx = static_cast<uint16_t>(constpool->GetNumOfCacheElement());

    // A valid compilation snapshot is insufficient when the living function
    // has not yet allocated its own ProfileTypeInfo.
    ASSERT_TRUE(function_->GetProfileTypeInfo(thread_).IsUndefined());
    OnDefineFuncCompiler(profileTypeInfo, [&](ArkSteedHeapBroker &defineFuncBroker) {
        ArkSteedHeapBroker::DefineFuncInfo info;
        EXPECT_FALSE(defineFuncBroker.TryGetDefineFuncInfo(0, 0, &info));
        EXPECT_FALSE(info.method.IsSafeForCompile());
        EXPECT_FALSE(info.hclass.IsSafeForCompile());
    });
    JSFunction::SetProfileTypeInfo(thread_, function_, JSHandle<JSTaggedValue>::Cast(profileTypeInfo));

    OnDefineFuncCompiler(profileTypeInfo, [&](ArkSteedHeapBroker &defineFuncBroker) {

        // Confirm the baseline slot/entry succeeds so every rejection below isolates one guard.
        ArkSteedHeapBroker::DefineFuncInfo baseline;
        ASSERT_TRUE(defineFuncBroker.TryGetDefineFuncInfo(0, 0, &baseline));

        auto expectRejectedPreservingInfo = [&defineFuncBroker, &baseline](uint16_t cpIdx, uint32_t slotId) {
            ArkSteedHeapBroker::DefineFuncInfo preserved = baseline;
            EXPECT_FALSE(defineFuncBroker.TryGetDefineFuncInfo(cpIdx, slotId, &preserved));
            EXPECT_EQ(preserved.kind, baseline.kind);
            EXPECT_TRUE(preserved.method.Equals(baseline.method));
            EXPECT_TRUE(preserved.hclass.Equals(baseline.hclass));
        };

        expectRejectedPreservingInfo(0, ProfileTypeInfo::INVALID_SLOT_INDEX);
        expectRejectedPreservingInfo(0, outOfBoundsSlot);
        expectRejectedPreservingInfo(0, 1);  // Unexpected slot payload.
        expectRejectedPreservingInfo(outOfBoundsCpIdx, 0);
        expectRejectedPreservingInfo(1, 0);  // Sendable method.
        expectRejectedPreservingInfo(2, 0);  // Native method.
        expectRejectedPreservingInfo(3, 0);  // AOT-compiled method.
        expectRejectedPreservingInfo(4, 0);  // GETTER_FUNCTION.
        expectRejectedPreservingInfo(5, 0);  // ASYNC_FUNCTION.
        expectRejectedPreservingInfo(6, 0);  // GENERATOR_FUNCTION.
        expectRejectedPreservingInfo(7, 0);  // Non-Method cache entry.
        expectRejectedPreservingInfo(8, 0);  // Uncached Hole entry.
    });

    // Null JSPandaFile on the constant pool must be rejected.
    constpool->SetJSPandaFile(nullptr);
    OnDefineFuncCompiler(profileTypeInfo, [&](ArkSteedHeapBroker &defineFuncBroker) {
        ArkSteedHeapBroker::DefineFuncInfo info;
        EXPECT_FALSE(defineFuncBroker.TryGetDefineFuncInfo(0, 0, &info));
        EXPECT_FALSE(info.method.IsSafeForCompile());
        EXPECT_FALSE(info.hclass.IsSafeForCompile());
    });

    // AOT-loaded JSPandaFile must be rejected.
    testPf.file->SetAOTFileInfoIndex(0);
    constpool->SetJSPandaFile(testPf.file.get());
    OnDefineFuncCompiler(profileTypeInfo, [&](ArkSteedHeapBroker &defineFuncBroker) {
        ArkSteedHeapBroker::DefineFuncInfo info;
        EXPECT_FALSE(defineFuncBroker.TryGetDefineFuncInfo(0, 0, &info));
        EXPECT_FALSE(info.method.IsSafeForCompile());
        EXPECT_FALSE(info.hclass.IsSafeForCompile());
    });

    constpool->SetJSPandaFile(nullptr);
    function_->SetMethod(thread_, originalMethod.GetTaggedValue());
}

HWTEST_F_L0(ArkSteedHeapRefTest, CanonicalIdentityAndAutomaticScope)
{
    auto object = vm_->GetFactory()->NewEmptyJSObject(vm_->GetGlobalEnv());
    JSHandle<JSTaggedValue> anotherHandle(thread_, object.GetTaggedValue());
    auto different = vm_->GetFactory()->NewEmptyJSObject(vm_->GetGlobalEnv());
    OnCompiler([&] {
        DISALLOW_DEREF_HANDLE;
        auto ref = broker_->MakeObjectRef(object);
        auto duplicate = broker_->MakeObjectRef(anotherHandle);
        ASSERT_TRUE(ref.IsHeapObject());
        EXPECT_TRUE(ref.Equals(duplicate));
        EXPECT_EQ(env_->GetHeapConstantTable().size(), 1U);
        uint32_t index = JitCompilationEnv::INVALID_HEAP_CONSTANT_INDEX;
        ASSERT_TRUE(broker_->TryGetHeapConstantIndex(ref, &index));
        EXPECT_EQ(index, 0U);
        EXPECT_EQ(broker_->Mode(), ArkSteedBrokerMode::SERIALIZED);
        bool same = false;
        EXPECT_TRUE(broker_->TryIsSameObject(ref, anotherHandle, &same));
        EXPECT_TRUE(same);
        EXPECT_TRUE(broker_->TryIsSameObject(ref, different, &same));
        EXPECT_FALSE(same);
        EXPECT_FALSE(broker_->TryIsSameObject(ref, object, nullptr));
        EXPECT_FALSE(broker_->TryIsSameObject(ref, JSHandle<JSTaggedValue>(), &same));
        EXPECT_TRUE(broker_->TryReadRef(ref, [&](JSTaggedValue value) {
            EXPECT_TRUE(broker_->SerializingAllowed());
            // Assert scopes enforce these restrictions only in Debug builds.
            EXPECT_EQ(AllowHeapAlloc::IsAllowed(), !IS_ALLOW_CHECK);
            EXPECT_EQ(AllowGarbageCollection::IsAllowed(), !IS_ALLOW_CHECK);
            EXPECT_EQ(value, object.GetTaggedValue());
            auto nested = broker_->MakeObjectRef(anotherHandle);
            EXPECT_TRUE(nested.Equals(ref));
            EXPECT_TRUE(broker_->SerializingAllowed());
            return true;
        }));
        EXPECT_EQ(broker_->Mode(), ArkSteedBrokerMode::SERIALIZED);
        EXPECT_FALSE(broker_->TryReadRef(ref, [](JSTaggedValue) { return false; }));
        EXPECT_EQ(broker_->Mode(), ArkSteedBrokerMode::SERIALIZED);
        // Reading the index/type did not secretly allow handle dereference outside the callback.
        EXPECT_EQ(AllowDeRefHandle::IsAllowed(), !IS_ALLOW_CHECK);
        EXPECT_TRUE(broker_->TryReadRef(ref, [&](JSTaggedValue) {
            EXPECT_EQ(env_->RecordHeapConstant(anotherHandle), index);
            JitCompilationEnv::ConstantPoolHeapConstant key{0, 1, JitCompilationEnv::IN_SHARED_CONSTANTPOOL};
            EXPECT_EQ(env_->RecordHeapConstant(key, anotherHandle), index);
            EXPECT_EQ(env_->GetHeapConstantTable().size(), 1U);
            return true;
        }));
    });
}

HWTEST_F_L0(ArkSteedHeapRefTest, MovingGCAndTableGrowthPreserveIdentity)
{
    ArkSteedHeapRef original;
    uint32_t originalIndex;
    const HeapConstantEntry *originalEntry = nullptr;
    JSTaggedType oldAddress;
    // After this scope closes the broker's sustaining slot is the ONLY root of this array.
    {
        EcmaHandleScope temporary(thread_);
        auto array = vm_->GetFactory()->NewTaggedArray(8);
        oldAddress = array.GetTaggedType();
        OnCompiler([&] {
            original = broker_->MakeObjectRef(array);
            ASSERT_TRUE(broker_->TryGetHeapConstantIndex(original, &originalIndex));
            originalEntry = env_->GetHeapConstantEntry(originalIndex);
            // Entries remain fixed while both the index array and chunk grow.
            ASSERT_EQ(env_->GetHeapConstantTable().size(), 1U);
        });
    }
    vm_->GetHeap()->CollectGarbage(TriggerGCType::YOUNG_GC);
    std::vector<JSHandle<TaggedArray>> arrays;
    constexpr size_t additionalEntries = 1024;
    for (size_t i = 0; i < additionalEntries; ++i) {
        arrays.push_back(vm_->GetFactory()->NewTaggedArray(1));
    }
    OnCompiler([&] {
        for (const auto &array : arrays) {
            ASSERT_TRUE(broker_->MakeObjectRef(array).IsHeapObject());
        }
        EXPECT_TRUE(broker_->TryReadRef(original, [&](JSTaggedValue value) {
            EXPECT_NE(value.GetRawData(), oldAddress);
            EXPECT_EQ(TaggedArray::Cast(value.GetTaggedObject())->GetLength(), 8U);
            EXPECT_TRUE(broker_->MakeObjectRef(value).Equals(original));
            EXPECT_EQ(env_->GetHeapConstantCount(), additionalEntries + 1);
            return true;
        }));
        DISALLOW_DEREF_HANDLE;
        uint32_t index;
        EXPECT_TRUE(broker_->TryGetHeapConstantIndex(original, &index));
        EXPECT_EQ(index, originalIndex);
        EXPECT_EQ(env_->GetHeapConstantEntry(index), originalEntry);
        const auto &entries = env_->GetHeapConstantTable();
        ASSERT_EQ(entries.size(), env_->GetHeapConstantCount());
        for (size_t i = 0; i < entries.size(); ++i) {
            EXPECT_EQ(entries[i], env_->GetHeapConstantEntry(static_cast<uint32_t>(i)));
            EXPECT_EQ(entries[i]->GetHandle().GetAddress(),
                      env_->GetHeapConstantHandle(static_cast<uint32_t>(i)).GetAddress());
        }
        bool same = false;
        EXPECT_TRUE(broker_->TryIsSameObject(original, env_->GetHeapConstantHandle(index), &same));
        EXPECT_TRUE(same);
        EXPECT_TRUE(broker_->TryIsSameObject(original, arrays.front(), &same));
        EXPECT_FALSE(same);
        JSType type;
        EXPECT_TRUE(broker_->TryGetObjectType(original, &type));
        EXPECT_EQ(type, JSType::TAGGED_ARRAY);
        EXPECT_NE(broker_->TryGetObjectHClass(original), nullptr);
        EXPECT_FALSE(broker_->SerializingAllowed());
        EXPECT_EQ(AllowDeRefHandle::IsAllowed(), !IS_ALLOW_CHECK);
    });
}

HWTEST_F_L0(ArkSteedHeapRefTest, FactsMergeAndTransitionUseCanonicalHClassIdentity)
{
    auto object = vm_->GetFactory()->NewEmptyJSObject(vm_->GetGlobalEnv());
    OnCompiler([&] {
        auto objectRef = broker_->MakeObjectRef(object);
        auto objectHClass = broker_->MakeHClassRef(broker_->TryGetObjectHClass(objectRef));
        auto duplicate = broker_->MakeHClassRef(broker_->TryGetObjectHClass(objectRef));
        auto functionHClass = broker_->MakeHClassRef(broker_->TryGetObjectHClass(broker_->MakeObjectRef(function_)));
        ASSERT_TRUE(objectHClass.IsJSHClass());
        ASSERT_TRUE(functionHClass.IsJSHClass());
        DISALLOW_DEREF_HANDLE;
        NativeAreaAllocator native;
        Chunk chunk(&native);
        NodeInfo first(&chunk);
        first.RecordHClass(objectHClass, false);
        NodeInfo other(&chunk);
        other.RecordHClass(duplicate, false);
        first.MergeWith(other);
        EXPECT_EQ(first.PossibleHClassCount(), 1U);
        EXPECT_TRUE(first.GetFreshKnownHClass().Equals(objectHClass));
        EXPECT_EQ(first.GetType(), NodeInfo::NodeType::OTHER_JS_RECEIVER);
        other.RecordHClass(functionHClass, false);
        first.MergeWith(other);
        EXPECT_EQ(first.PossibleHClassCount(), 2U);
        EXPECT_TRUE(first.ContainsPossibleHClass(functionHClass));
        ASSERT_TRUE(first.NarrowPossibleHClasses({duplicate}));
        EXPECT_TRUE(first.GetFreshKnownHClass().Equals(objectHClass));

        CompileInfoFacts facts(&chunk);
        LoopEffects effects(&chunk);
        auto *receiver = Vertex::New<InitialValueVertex>(&chunk, size_t(0), 0);
        auto *alias = Vertex::New<InitialValueVertex>(&chunk, size_t(0), 1);
        auto *unrelated = Vertex::New<InitialValueVertex>(&chunk, size_t(0), 2);
        facts.RecordHClass(receiver, objectHClass, false);
        facts.RecordHClass(alias, duplicate, false);
        facts.RecordHClass(unrelated, functionHClass, false);
        auto *copy = facts.Clone();
        SideEffectDescriptor transition {SideEffectKind::MAP_TRANSITION};
        transition.receiver = receiver;
        copy->MarkPossibleSideEffect(transition);
        EXPECT_TRUE(copy->PossibleHClassesAreStale(receiver));
        EXPECT_TRUE(copy->PossibleHClassesAreStale(alias));
        EXPECT_TRUE(copy->TryGetHClass(unrelated).Equals(functionHClass));
        EXPECT_TRUE(facts.TryGetHClass(receiver).Equals(objectHClass));

        NodeInfo::PossibleHClasses sources {duplicate, objectHClass};
        transition = {SideEffectKind::ELEMENTS_KIND_TRANSITION};
        transition.transitionSources = &sources;
        facts.MarkPossibleSideEffect(transition, &effects);
        EXPECT_EQ(effects.GetElementsKindTransitionSources().size(), 1U);
        EXPECT_TRUE(facts.PossibleHClassesAreStale(alias));
        EXPECT_TRUE(facts.TryGetHClass(unrelated).Equals(functionHClass));
    });
}

HWTEST_F_L0(ArkSteedHeapRefTest, FactsKeepHClassAliveAcrossFullGC)
{
    NativeAreaAllocator native;
    Chunk chunk(&native);
    NodeInfo facts(&chunk);
    ArkSteedHClassRef original;
    {
        EcmaHandleScope temporary(thread_);
        auto hclass = vm_->GetFactory()->NewEcmaHClass(JSObject::SIZE, JSType::JS_OBJECT,
            JSHandle<JSTaggedValue>(thread_, JSTaggedValue::Null()));
        OnCompiler([&] {
            original = broker_->MakeObjectRef(hclass);
            facts.RecordHClass(original, false);
        });
    }
    vm_->GetHeap()->CollectGarbage(TriggerGCType::FULL_GC);
    OnCompiler([&] {
        DISALLOW_DEREF_HANDLE;
        EXPECT_TRUE(facts.GetFreshKnownHClass().Equals(original));
        EXPECT_EQ(facts.GetType(), NodeInfo::NodeType::OTHER_JS_RECEIVER);
        EXPECT_TRUE(broker_->TryReadRef(original, [&](JSTaggedValue value) {
            EXPECT_TRUE(value.IsJSHClass());
            EXPECT_TRUE(broker_->MakeHClassRef(value).Equals(original));
            return true;
        }));
    });
}

HWTEST_F_L0(ArkSteedHeapRefTest, DependenciesOwnRootsUntilInstallAndRevalidateAfterGC)
{
    class Roots final : public RootVisitor {
    public:
        void VisitRoot(Root, ObjectSlot slot) override
        {
            slots.push_back(slot.SlotAddress());
        }
        void VisitRangeRoot(Root type, ObjectSlot start, ObjectSlot end) override
        {
            for (auto slot = start; slot < end; slot++) {
                VisitRoot(type, slot);
            }
        }
        void VisitBaseAndDerivedRoot(Root, ObjectSlot, ObjectSlot, uintptr_t) override {}
        std::vector<uintptr_t> slots;
    } roots;
    SustainingJSHandle handles(vm_);
    kungfu::LazyDeoptAllDependencies dependencies(&handles);
    {
        EcmaHandleScope temporary(thread_);
        auto hclass = vm_->GetFactory()->NewEcmaHClass(JSObject::SIZE, JSType::JS_OBJECT,
            JSHandle<JSTaggedValue>(thread_, JSTaggedValue::Null()));
        ASSERT_TRUE(dependencies.DependOnStableHClass(*hclass));
        ASSERT_TRUE(dependencies.DependOnNotPrototype(*hclass));
        ASSERT_TRUE(dependencies.DependOnStableHClass(*hclass));
    }
    handles.Iterate(roots);
    ASSERT_EQ(roots.slots.size(), 1U);
    JSHandle<JSHClass> rooted(roots.slots.front());
    vm_->GetHeap()->CollectGarbage(TriggerGCType::FULL_GC);
    EXPECT_TRUE(dependencies.PreInstall(thread_));
    rooted->SetIsPrototype(true);
    EXPECT_FALSE(dependencies.PreInstall(thread_));
    rooted->SetIsPrototype(false);
    EXPECT_TRUE(dependencies.PreInstall(thread_));
    rooted->SetIsStable(false);
    EXPECT_FALSE(dependencies.PreInstall(thread_));
}

HWTEST_F_L0(ArkSteedHeapRefTest, InstanceofCtorProtoDoesNotCreateInitialHClass)
{
    auto prototype = JSFunction::NewJSFunctionPrototype(thread_, function_);
    ASSERT_TRUE(function_->GetProtoOrHClass(thread_).IsECMAObject());
    JSTaggedType before = function_->GetProtoOrHClass(thread_).GetRawData();
    OnCompiler([&] {
        ArkSteedHeapBroker::NoGCScope scope(broker_);
        auto target = broker_->MakeObjectRef(function_);
        ArkSteedObjectRef ctorProto;
        EXPECT_TRUE(broker_->TryGetInstanceofCtorProto(target, &ctorProto));
        EXPECT_TRUE(broker_->SameHeapObject(ctorProto, broker_->MakeObjectRef(prototype)));
        EXPECT_EQ(function_->GetProtoOrHClass(thread_).GetRawData(), before);
        EXPECT_TRUE(function_->GetProtoOrHClass(thread_).IsECMAObject());
    });
}

HWTEST_F_L0(ArkSteedHeapRefTest, TypesAndCompilationOwnership)
{
    auto string = vm_->GetFactory()->NewFromASCII("heap-ref");
    auto symbol = vm_->GetFactory()->NewEmptySymbol();
    auto cell = vm_->GetFactory()->NewProtoChangeMarker();
    OnCompiler([&] {
        auto stringRef = broker_->MakeObjectRef(string);
        auto symbolRef = broker_->MakeObjectRef(symbol);
        auto cellRef = broker_->MakeObjectRef(cell);
        auto functionRef = broker_->MakeObjectRef(function_);
        DISALLOW_DEREF_HANDLE;
        EXPECT_TRUE(stringRef.IsString());
        EXPECT_TRUE(symbolRef.IsSymbol());
        EXPECT_TRUE(cellRef.IsProtoCell());
        EXPECT_TRUE(functionRef.IsJSFunction());
        EXPECT_TRUE(broker_->IsSameFunction(functionRef));
        EXPECT_FALSE(stringRef.Equals(symbolRef));
        EXPECT_TRUE(broker_->TryReadRef(functionRef, [&](JSTaggedValue) {
            EXPECT_FALSE(broker_->MakeHClassRef(string.GetTaggedValue()).IsSafeForCompile());
            EXPECT_FALSE(broker_->MakeNameRef(function_.GetTaggedValue()).IsSafeForCompile());
            EXPECT_FALSE(broker_->MakeProtoCellRef(symbol.GetTaggedValue()).IsSafeForCompile());
            EXPECT_FALSE(broker_->MakeImmediateRef(string.GetTaggedValue()).IsSafeForCompile());
            auto hclassRef = broker_->MakeHClassRef(JSTaggedValue(function_->GetClass()));
            EXPECT_TRUE(hclassRef.IsJSHClass());
            JitCompilationEnv otherEnv(env_->GetEcmaVM(), vm_, function_, nullptr);
            ArkSteedHeapBroker otherBroker(env_->GetJSThread(), &otherEnv);
            // Both tables give their first object index zero; they are still different identities.
            auto otherRef = otherBroker.MakeObjectRef(string);
            EXPECT_FALSE(otherRef.Equals(stringRef));
            uint32_t index;
            JSTaggedValue value;
            bool same;
            EXPECT_FALSE(broker_->TryGetHeapConstantIndex(otherRef, &index));
            EXPECT_FALSE(broker_->TryResolveRef(otherRef, &value));
            EXPECT_FALSE(broker_->TryIsSameObject(otherRef, string, &same));
            EXPECT_FALSE(broker_->TryReadRef(otherRef, [](JSTaggedValue) {
                ADD_FAILURE();
                return true;
            }));
            return true;
        }));
    });
}

HWTEST_F_L0(ArkSteedHeapRefTest, ConcreteReadsDoNotParkOrLock)
{
    auto string = vm_->GetFactory()->NewFromASCII("heap-ref");
    auto object = vm_->GetFactory()->NewEmptyJSObject(vm_->GetGlobalEnv());
    // A broker read must not acquire the old JIT mutex. This deliberately does
    // not request a cooperative stop: the compiler is allowed to keep reading.
    LockHolder legacyLock(*thread_->GetJitLock());
    OnCompiler([&] {
        DISALLOW_DEREF_HANDLE;
        auto ref = broker_->MakeObjectRef(string);
        uint32_t length = 0;
        uint16_t character = 0;
        JSType type;
        bool callable = true;
        ASSERT_TRUE(broker_->TryGetStringLength(ref, &length));
        EXPECT_EQ(length, 8U);
        ASSERT_TRUE(broker_->TryGetStringChar(ref, 5, &character));
        EXPECT_EQ(character, 'r');
        EXPECT_FALSE(broker_->TryGetStringChar(ref, length, &character));
        EXPECT_FALSE(broker_->TryGetStringLength(ref, nullptr));
        EXPECT_TRUE(broker_->TryGetObjectType(ref, &type, &callable));
        EXPECT_FALSE(callable);
        EXPECT_GE(type, JSType::STRING_FIRST);
        EXPECT_LE(type, JSType::STRING_LAST);

        auto objectRef = broker_->MakeObjectRef(object);
        EXPECT_FALSE(broker_->TryGetStringLength(objectRef, &length));
        auto *hclass = broker_->TryGetObjectHClass(objectRef);
        ASSERT_NE(hclass, nullptr);
        auto hclassRef = broker_->MakeHClassRef(hclass);
        EXPECT_TRUE(hclassRef.IsJSHClass());
        EXPECT_EQ(broker_->TryGetHClass(hclassRef), hclass);
        EXPECT_EQ(broker_->TryGetHClass(objectRef), nullptr);
        EXPECT_EQ(broker_->TryGetObjectHClass({}), nullptr);
        EXPECT_FALSE(broker_->TryGetObjectType({}, &type));
        EXPECT_FALSE(broker_->TryGetStringLength({}, &length));

        uint32_t objectSize = 0;
        auto initial = broker_->GetEmptyObjectHClass(&objectSize);
        EXPECT_TRUE(initial.IsJSHClass());
        EXPECT_GT(objectSize, 0U);
        ArkSteedNameRef name;
        EXPECT_TRUE(broker_->TryGetGlobalConstantRef(ConstantIndex::UNDEFINED_STRING_INDEX, &name));
        EXPECT_TRUE(name.IsString());
        EXPECT_EQ(broker_->Mode(), ArkSteedBrokerMode::SERIALIZED);
        EXPECT_EQ(AllowDeRefHandle::IsAllowed(), !IS_ALLOW_CHECK);
    });
}

HWTEST_F_L0(ArkSteedHeapRefTest, HandlerReadsOwnScopesAcrossGC)
{
    auto *factory = vm_->GetFactory();
    auto holder = factory->NewEmptyJSObject(vm_->GetGlobalEnv());
    auto cell = factory->NewProtoChangeMarker();
    auto prototype = factory->NewPrototypeHandler();
    prototype->SetHandlerInfo(thread_, JSTaggedValue(42));
    prototype->SetHolder(thread_, holder.GetTaggedValue());
    prototype->SetProtoCell(thread_, cell.GetTaggedValue());
    auto transition = factory->NewTransitionHandler();
    transition->SetHandlerInfo(thread_, JSTaggedValue(43));
    transition->SetTransitionHClass(thread_, JSTaggedValue(holder->GetClass()));
    auto transWithProto = factory->NewTransWithProtoHandler();
    transWithProto->SetHandlerInfo(thread_, JSTaggedValue(44));
    transWithProto->SetTransitionHClass(thread_, JSTaggedValue(holder->GetClass()));
    transWithProto->SetProtoCell(thread_, cell.GetTaggedValue());
    ArkSteedHeapRef prototypeRef;
    ArkSteedHeapRef transitionRef;
    ArkSteedHeapRef transWithProtoRef;
    OnCompiler([&] {
        prototypeRef = broker_->MakeObjectRef(prototype);
        transitionRef = broker_->MakeObjectRef(transition);
        transWithProtoRef = broker_->MakeObjectRef(transWithProto);
    });
    vm_->GetHeap()->CollectGarbage(TriggerGCType::YOUNG_GC);
    OnCompiler([&] {
        DISALLOW_DEREF_HANDLE;
        ArkSteedHeapBroker::LoadHandlerData load;
        ArkSteedHeapBroker::StoreHandlerData store;
        ASSERT_TRUE(broker_->TryReadLoadHandler(prototypeRef, &load));
        EXPECT_FALSE(broker_->SerializingAllowed());
        EXPECT_EQ(load.handlerInfo, 42U);
        EXPECT_FALSE(load.holderIsReceiver);
        EXPECT_TRUE(load.holder.Equals(broker_->MakeObjectRef(holder)));
        EXPECT_TRUE(load.protoCell.Equals(broker_->MakeObjectRef(cell)));
        ASSERT_TRUE(broker_->TryReadStoreHandler(prototypeRef, &store));
        EXPECT_TRUE(store.holder.Equals(load.holder));
        EXPECT_TRUE(store.holderHClass.Equals(load.holderHClass));
        ASSERT_TRUE(broker_->TryReadStoreHandler(transitionRef, &store));
        EXPECT_EQ(store.handlerInfo, 43U);
        EXPECT_TRUE(store.hasTransitionHClass);
        EXPECT_FALSE(store.hasProtoCell);
        EXPECT_TRUE(store.transitionHClass.Equals(load.holderHClass));
        ASSERT_TRUE(broker_->TryReadStoreHandler(transWithProtoRef, &store));
        EXPECT_EQ(store.handlerInfo, 44U);
        EXPECT_TRUE(store.hasProtoCell);
        EXPECT_TRUE(store.protoCell.Equals(load.protoCell));
        EXPECT_FALSE(broker_->TryReadLoadHandler(transitionRef, &load));
        EXPECT_FALSE(broker_->TryReadStoreHandler(prototypeRef, nullptr));
        EXPECT_FALSE(broker_->SerializingAllowed());
        EXPECT_EQ(AllowDeRefHandle::IsAllowed(), !IS_ALLOW_CHECK);
    });
}

HWTEST_F_L0(ArkSteedHeapRefTest, LocalGCWaitsForSafepointThenUpdatesRef)
{
    auto array = vm_->GetFactory()->NewTaggedArray(8);
    ArkSteedHeapRef ref;
    OnCompiler([&] { ref = broker_->MakeObjectRef(array); });
    std::promise<void> rawAddressCopied;
    auto ready = rawAddressCopied.get_future();
    JSTaggedType before = 0;
    auto complete = ScheduleCompiler([&] {
        auto *jitThread = static_cast<JitThread *>(env_->GetJSThread());
        EXPECT_TRUE(broker_->TryReadRef(ref, [&](JSTaggedValue value) {
            before = value.GetRawData();
            rawAddressCopied.set_value();
            // GC requests a stop, but may not move this temporary until this
            // read returns and the compiler explicitly reaches its safepoint.
            while (!jitThread->HasSuspendRequest()) {
                std::this_thread::yield();
            }
            EXPECT_EQ(TaggedArray::Cast(value.GetTaggedObject())->GetLength(), 8U);
            EXPECT_EQ(array.GetTaggedValue(), value);
            return true;
        }));
        jitThread->HeapSafepoint();
        EXPECT_TRUE(broker_->TryReadRef(ref, [&](JSTaggedValue value) {
            EXPECT_NE(value.GetRawData(), before);
            EXPECT_EQ(value, array.GetTaggedValue());
            EXPECT_EQ(TaggedArray::Cast(value.GetTaggedObject())->GetLength(), 8U);
            EXPECT_TRUE(broker_->MakeObjectRef(value).Equals(ref));
            return true;
        }));
    });
    {
        ThreadNativeScope native(thread_);
        ready.get();
    }
    vm_->GetHeap()->CollectGarbage(TriggerGCType::YOUNG_GC);
    {
        ThreadNativeScope native(thread_);
        complete.get();
    }
}

HWTEST_F_L0(ArkSteedHeapRefTest, SharedGCWaitsForSafepoint)
{
    auto array = vm_->GetFactory()->NewSTaggedArray(8);
    ArkSteedHeapRef ref;
    OnCompiler([&] { ref = broker_->MakeObjectRef(array); });
    std::promise<void> rawAddressCopied;
    auto ready = rawAddressCopied.get_future();
    auto complete = ScheduleCompiler([&] {
        auto *jitThread = static_cast<JitThread *>(env_->GetJSThread());
        EXPECT_TRUE(broker_->TryReadRef(ref, [&](JSTaggedValue value) {
            rawAddressCopied.set_value();
            // Shared and local GC use the same thread-state request. Both
            // must wait until this raw read ends and the compiler parks.
            while (!jitThread->HasSuspendRequest()) {
                std::this_thread::yield();
            }
            EXPECT_EQ(TaggedArray::Cast(value.GetTaggedObject())->GetLength(), 8U);
            EXPECT_EQ(array.GetTaggedValue(), value);
            return true;
        }));
        jitThread->HeapSafepoint();
        EXPECT_TRUE(broker_->TryReadRef(ref, [&](JSTaggedValue value) {
            EXPECT_EQ(value, array.GetTaggedValue());
            EXPECT_EQ(TaggedArray::Cast(value.GetTaggedObject())->GetLength(), 8U);
            EXPECT_TRUE(broker_->MakeObjectRef(value).Equals(ref));
            return true;
        }));
    });
    {
        ThreadNativeScope native(thread_);
        ready.get();
    }
    SharedHeap::GetInstance()->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread_);
    {
        ThreadNativeScope native(thread_);
        complete.get();
    }
}

HWTEST_F_L0(ArkSteedHeapRefTest, ParkedCompilerWaitsForBothCollectors)
{
    std::atomic<bool> ran{false};
    std::future<void> complete;
    auto *compiler = env_->GetJSThread();
    {
        // The compiler is idle/native. Requesting a local safepoint must also
        // prevent a NEW heap-access phase, not merely stop existing readers.
        Jit::JitGCLockHolder localStop(thread_);
        EXPECT_TRUE(compiler->HasSuspendRequest());
        EXPECT_FALSE(compiler->IsInRunningState());
        complete = ScheduleCompiler([&] {
            EXPECT_TRUE(broker_->MakeObjectRef(function_).IsJSFunction());
            ran.store(true);
        });
        {
            Jit::JitGCLockHolder nestedStop(thread_);
            SharedHeap::GetInstance()->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread_);
        }
        // Neither shared GC's resume nor the inner local scope may erase the
        // outstanding outer local request on the same thread-state word.
        EXPECT_TRUE(compiler->HasSuspendRequest());
        EXPECT_FALSE(compiler->IsInRunningState());
        EXPECT_FALSE(ran.load());
    }
    {
        ThreadNativeScope native(thread_);
        complete.get();
    }
    EXPECT_TRUE(ran.load());
}

HWTEST_F_L0(ArkSteedHeapRefTest, RunningCompilerAcknowledgesBothCollectors)
{
    std::promise<JSThread *> helperReady;
    auto helperInitialized = helperReady.get_future();
    std::promise<void> startSharedGC;
    auto startShared = startSharedGC.get_future();
    // Register after the compiler: Runtime visits this thread after sending
    // the compiler its shared-GC request (the main host is handled last).
    std::thread helper([&] {
        EcmaVM *helperVM = nullptr;
        JSThread *helperThread = nullptr;
        EcmaHandleScope *helperScope = nullptr;
        panda::test::TestHelper::CreateEcmaVMWithScope(helperVM, helperThread, helperScope);
        helperVM->SetEnableForceGC(false);
        helperReady.set_value(helperThread);
        {
            ThreadNativeScope native(helperThread);
            startShared.get();
        }
        SharedHeap::GetInstance()->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(helperThread);
        panda::test::TestHelper::DestroyEcmaVMWithScope(helperVM, helperScope);
    });
    JSThread *helperThread = nullptr;
    {
        ThreadNativeScope native(thread_);
        helperThread = helperInitialized.get();
    }
    auto array = vm_->GetFactory()->NewTaggedArray(8);
    ArkSteedHeapRef ref;
    OnCompiler([&] { ref = broker_->MakeObjectRef(array); });
    std::promise<void> rawAddressCopied;
    auto ready = rawAddressCopied.get_future();
    auto complete = ScheduleCompiler([&] {
        auto *compiler = static_cast<JitThread *>(env_->GetJSThread());
        JSTaggedType before = 0;
        EXPECT_TRUE(broker_->TryReadRef(ref, [&](JSTaggedValue value) {
            before = value.GetRawData();
            rawAddressCopied.set_value();
            while (!compiler->HasSuspendRequest()) {
                std::this_thread::yield();
            }
            startSharedGC.set_value();
            while (!helperThread->HasSuspendRequest()) {
                std::this_thread::yield();
            }
            EXPECT_EQ(TaggedArray::Cast(value.GetTaggedObject())->GetLength(), 8U);
            EXPECT_EQ(value, array.GetTaggedValue());
            return true;
        }));
        compiler->HeapSafepoint();
        EXPECT_TRUE(broker_->TryReadRef(ref, [&](JSTaggedValue value) {
            EXPECT_NE(value.GetRawData(), before);
            EXPECT_EQ(value, array.GetTaggedValue());
            EXPECT_TRUE(broker_->MakeObjectRef(value).Equals(ref));
            return true;
        }));
    });
    {
        ThreadNativeScope native(thread_);
        ready.get();
    }
    vm_->GetHeap()->CollectGarbage(TriggerGCType::YOUNG_GC);
    {
        ThreadNativeScope native(thread_);
        complete.get();
        helper.join();
    }
}

HWTEST_F_L0(ArkSteedHeapRefTest, LegacyMutexWaiterParksForSharedGC)
{
    std::promise<void> aboutToLock;
    auto ready = aboutToLock.get_future();
    std::atomic<bool> finished{false};
    std::future<void> complete;
    auto *compiler = env_->GetJSThread();
    {
        LockHolder lock(*thread_->GetJitLock());
        complete = ScheduleCompiler([&] {
            aboutToLock.set_value();
            Jit::JitLockHolder legacy(compiler);
            EXPECT_TRUE(broker_->MakeObjectRef(function_).IsJSFunction());
            finished.store(true);
        });
        {
            ThreadNativeScope native(thread_);
            ready.get();
            while (compiler->IsInRunningState()) {
                std::this_thread::yield();
            }
        }
        SharedHeap::GetInstance()->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread_);
        EXPECT_FALSE(compiler->IsInRunningState());
        EXPECT_FALSE(finished.load());
    }
    {
        ThreadNativeScope native(thread_);
        complete.get();
    }
    EXPECT_TRUE(finished.load());
}

HWTEST_F_L0(ArkSteedHeapRefTest, NestedRunningScopeDoesNotPark)
{
    OnCompiler([&] {
        auto ref = broker_->MakeObjectRef(function_);
        EXPECT_TRUE(broker_->TryReadRef(ref, [&](JSTaggedValue value) {
            {
                JitHeapAccessScope nested(env_->GetJSThread());
                EXPECT_EQ(value, function_.GetTaggedValue());
                EXPECT_EQ(AllowGarbageCollection::IsAllowed(), !IS_ALLOW_CHECK);
                EXPECT_EQ(AllowHeapAlloc::IsAllowed(), !IS_ALLOW_CHECK);
            }
            EXPECT_TRUE(env_->GetJSThread()->IsInRunningState());
            return true;
        }));
    });
}

HWTEST_F_L0(ArkSteedHeapRefTest, SyncWaitParksHostForSharedGC)
{
    auto *task = static_cast<JitThread *>(env_->GetJSThread())->GetCurrentTask();
    ASSERT_NE(task, nullptr);
    std::promise<void> helperReady;
    auto initialized = helperReady.get_future();
    std::promise<void> startGC;
    auto start = startGC.get_future();
    std::thread helper([&] {
        EcmaVM *helperVM = nullptr;
        JSThread *helperThread = nullptr;
        EcmaHandleScope *helperScope = nullptr;
        panda::test::TestHelper::CreateEcmaVMWithScope(helperVM, helperThread, helperScope);
        helperVM->SetEnableForceGC(false);
        helperReady.set_value();
        {
            ThreadNativeScope native(helperThread);
            start.get();
        }
        // Bound the failure path so a missing native transition reports a
        // failure instead of deadlocking the test itself.
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (thread_->IsInRunningState() && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::yield();
        }
        bool parked = !thread_->IsInRunningState();
        EXPECT_TRUE(parked);
        if (parked) {
            SharedHeap::GetInstance()->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(helperThread);
        }
        task->SetRunStateFinish();
        panda::test::TestHelper::DestroyEcmaVMWithScope(helperVM, helperScope);
    });
    {
        ThreadNativeScope native(thread_);
        initialized.get();
    }
    startGC.set_value();
    task->WaitFinish();
    EXPECT_TRUE(thread_->IsInRunningState());
    {
        ThreadNativeScope native(thread_);
        helper.join();
    }
}

#ifndef NDEBUG
TEST(ArkSteedHeapRefImmediateTest, RawCreationRequiresCallerScope)
{
    ArkSteedHeapBroker broker(nullptr, nullptr);
    EXPECT_DEATH(broker.MakeHandlerRef(JSTaggedValue(42)), "SerializingAllowed");
    EXPECT_DEATH(broker.MakeHClassRef(JSTaggedValue::Undefined()), "SerializingAllowed");
}

HWTEST_F_L0(ArkSteedHeapRefTest, HeapReadCannotBypassSafepointCheck)
{
    auto object = vm_->GetFactory()->NewEmptyJSObject(vm_->GetGlobalEnv());
    EXPECT_DEATH(
        {
            OnCompiler([&] {
                auto ref = broker_->MakeObjectRef(object);
                broker_->TryReadRef(ref, [&](JSTaggedValue) {
                    env_->GetJSThread()->ManagedCodeEnd();
                    return true;
                });
            });
        },
        "disallow execute garbage collection");
}

HWTEST_F_L0(ArkSteedHeapRefTest, GenericNoGCScopeForbidsSafepoint)
{
    EXPECT_DEATH(
        {
            OnCompiler([&] {
                DISALLOW_GARBAGE_COLLECTION;
                static_cast<JitThread *>(env_->GetJSThread())->HeapSafepoint();
            });
        },
        "disallow execute garbage collection");
}

HWTEST_F_L0(ArkSteedHeapRefTest, HeapReadCannotCrossSafepoint)
{
    auto object = vm_->GetFactory()->NewEmptyJSObject(vm_->GetGlobalEnv());
    EXPECT_DEATH(
        {
            OnCompiler([&] {
                auto ref = broker_->MakeObjectRef(object);
                broker_->TryReadRef(ref, [&](JSTaggedValue) {
                    static_cast<JitThread *>(env_->GetJSThread())->HeapSafepoint();
                    return true;
                });
            });
        },
        "disallow execute garbage collection");
}

HWTEST_F_L0(ArkSteedHeapRefTest, RawHeapReadRequiresCallerScope)
{
    auto object = vm_->GetFactory()->NewEmptyJSObject(vm_->GetGlobalEnv());
    ArkSteedHeapRef ref;
    OnCompiler([&] { ref = broker_->MakeObjectRef(object); });
    EXPECT_DEATH(
        {
            DISALLOW_DEREF_HANDLE;
            JSTaggedValue value;
            broker_->TryResolveRef(ref, &value);
        },
        "Resolving a heap object requires an active NoGCScope");
}
#endif

} // namespace panda::ecmascript::arksteed

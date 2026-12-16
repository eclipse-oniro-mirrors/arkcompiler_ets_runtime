/*
 * Copyright (c) 2022 Huawei Device Co., Ltd.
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

#include <new>
#include "assembler/assembly-emitter.h"
#include "assembler/assembly-parser.h"
#include "class_data_accessor-inl.h"

#include "ecmascript/compiler/bytecodes.h"
#include "ecmascript/global_env.h"
#include "ecmascript/js_function_kind.h"
#include "ecmascript/jspandafile/js_pandafile.h"
#include "ecmascript/jspandafile/method_literal.h"
#define private public
#define protected public
#include "ecmascript/jspandafile/panda_file_translator.h"
#include "ecmascript/jspandafile/js_pandafile_manager.h"
#include "ecmascript/jspandafile/program_object.h"
#undef protected
#undef private
#include "ecmascript/tests/test_helper.h"
#include "gtest/gtest.h"
#include "libpandabase/utils/utf.h"

using namespace panda::ecmascript;
using namespace panda::panda_file;
using namespace panda::pandasm;

namespace panda::test {
class PandaFileTranslatorTest : public testing::Test {
public:
    static void SetUpTestCase()
    {
        GTEST_LOG_(INFO) << "SetUpTestCase";
    }

    static void TearDownTestCase()
    {
        GTEST_LOG_(INFO) << "TearDownCase";
    }

    void SetUp() override
    {
        TestHelper::CreateEcmaVMWithScope(instance, thread, scope);
    }

    void TearDown() override
    {
        TestHelper::DestroyEcmaVMWithScope(instance, scope);
    }

    EcmaVM *instance {nullptr};
    EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
protected:
    std::shared_ptr<JSPandaFile> CreateJSPandaFile(const char *source, const CString filename)
    {
        Parser parser;
        const std::string fn = "SRC.pa";
        auto res = parser.Parse(source, fn);
        EXPECT_EQ(parser.ShowError().err, Error::ErrorType::ERR_NONE);

        std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
        JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
        std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), filename);
        return pf;
    }
};

HWTEST_F_L0(PandaFileTranslatorTest, GenerateProgram)
{
    Parser parser;
    auto vm = thread->GetEcmaVM();
    const char *filename = "__PandaFileTranslatorTest1.pa";
    const uint8_t *typeDesc = utf::CStringAsMutf8("L_GLOBAL;");
    const char *data = R"(
        .function any func_main_0(any a0, any a1, any a2) {}
        .function void func() {}
    )";
    auto res = parser.Parse(data);
    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), CString(filename));
    const File *file = pf->GetPandaFile();
    File::EntityId classId = file->GetClassId(typeDesc);
    ClassDataAccessor cda(*file, classId);
    std::vector<File::EntityId> methodId {};
    cda.EnumerateMethods([&](panda_file::MethodDataAccessor &mda) {
        methodId.push_back(mda.GetMethodId());
    });
    pf->UpdateMainMethodIndex(methodId[0].GetOffset());
    // Construct in array slots (mirrors production InitializeMemory) so the pointers live
    // inside methodLiterals_ and SetMethodLiteralToMap computes valid indices.
    MethodLiteral *method1 = new (pf->GetMethodLiterals() + 0) MethodLiteral(methodId[0]);
    MethodLiteral *method2 = new (pf->GetMethodLiterals() + 1) MethodLiteral(methodId[1]);
    pf->SetMethodLiteralToMap(method1);
    pf->SetMethodLiteralToMap(method2);
    pfManager->AddJSPandaFile(pf);

    JSHandle<ecmascript::Program> program1 = pfManager->GenerateProgram(vm, pf.get(), "func");
    JSHandle<JSFunction> mainFunc1(thread, program1->GetMainFunction(thread));
    JSHandle<JSTaggedValue> funcName1 = JSFunction::GetFunctionName(thread, JSHandle<JSFunctionBase>(mainFunc1));
    EXPECT_STREQ(EcmaStringAccessor(JSHandle<EcmaString>::Cast(funcName1)).ToCString(thread).c_str(), "func");

    pf->UpdateMainMethodIndex(methodId[1].GetOffset());
    JSHandle<ecmascript::Program> program2 = pfManager->GenerateProgram(vm, pf.get(), JSPandaFile::ENTRY_FUNCTION_NAME);
    JSHandle<JSFunction> mainFunc2(thread, program2->GetMainFunction(thread));
    JSHandle<JSTaggedValue> funcName2 = JSFunction::GetFunctionName(thread, JSHandle<JSFunctionBase>(mainFunc2));
    EXPECT_STREQ(EcmaStringAccessor(JSHandle<EcmaString>::Cast(funcName2)).ToCString(thread).c_str(), "func_main_0");
}

HWTEST_F_L0(PandaFileTranslatorTest, TranslateClasses)
{
    Parser parser;
    const char *filename = "__PandaFileTranslatorTest2.pa";
    const uint8_t *typeDesc = utf::CStringAsMutf8("L_GLOBAL;");
    const char *data = R"(
        .function any func_main_0(any a0, any a1, any a2) {
            ldai 1
            return
        }
    )";
    auto res = parser.Parse(data);
    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), CString(filename));
    const File *file = pf->GetPandaFile();
    File::EntityId classId = file->GetClassId(typeDesc);
    ClassDataAccessor cda(*file, classId);
    std::vector<File::EntityId> methodId {};
    cda.EnumerateMethods([&](panda_file::MethodDataAccessor &mda) {
        methodId.push_back(mda.GetMethodId());
    });
    pf->UpdateMainMethodIndex(methodId[0].GetOffset());
    pfManager->AddJSPandaFile(pf);
    EXPECT_TRUE(pf->FindMethodLiteral(methodId[0].GetOffset()) == nullptr);

    const char *methodName = MethodLiteral::GetMethodName(pf.get(), methodId[0]);
    PandaFileTranslator::TranslateClasses(thread, pf.get(), CString(methodName));
    EXPECT_TRUE(pf->FindMethodLiteral(methodId[0].GetOffset()) != nullptr);
    EXPECT_EQ(pf->FindMethodLiteral(methodId[0].GetOffset())->GetFunctionKind(),
                                    ecmascript::FunctionKind::NONE_FUNCTION);
}

HWTEST_F_L0(PandaFileTranslatorTest, AllocateConstPool)
{
    Parser parser;
    const char *filename = "__PandaFileTranslatorTest2.pa";
    const char *data = R"(
        .function any func_main_0(any a0, any a1, any a2) {
            ldai 1
            return
        }
    )";
    auto res = parser.Parse(data);
    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), CString(filename));
    JSHandle<ConstantPool> constpool = PandaFileTranslator::AllocateConstPoolForTest(thread->GetEcmaVM(), pf.get());
    EXPECT_EQ(constpool->GetSharedConstpoolId(), JSTaggedValue(ConstantPool::CONSTPOOL_TYPE_FLAG));
}

HWTEST_F_L0(PandaFileTranslatorTest, MergeObjectLiteralHClassCache_AotHCInfoNotTaggedArray)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> pool = factory->NewConstantPool(10);
    pool->SetAotHClassInfo(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> constpool(pool);

    JSTaggedValue aotHCInfoBefore = pool->GetAotHClassInfo(thread);
    EXPECT_EQ(aotHCInfoBefore, JSTaggedValue::Undefined());

    ConstantPool::MergeObjectLiteralHClassCache(thread->GetEcmaVM(), constpool);

    JSTaggedValue aotHCInfoAfter = pool->GetAotHClassInfo(thread);
    EXPECT_EQ(aotHCInfoAfter, JSTaggedValue::Undefined());
}

HWTEST_F_L0(PandaFileTranslatorTest, MergeObjectLiteralHClassCache_AotHCInfoArrayLengthZero)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> pool = factory->NewConstantPool(10);
    JSHandle<TaggedArray> emptyArray = factory->NewTaggedArray(0);
    pool->SetAotHClassInfo(thread, emptyArray.GetTaggedValue());
    JSHandle<JSTaggedValue> constpool(pool);

    JSTaggedValue aotHCInfoBefore = pool->GetAotHClassInfo(thread);
    EXPECT_TRUE(aotHCInfoBefore.IsTaggedArray());
    EXPECT_EQ(TaggedArray::Cast(aotHCInfoBefore.GetTaggedObject())->GetLength(), 0U);

    ConstantPool::MergeObjectLiteralHClassCache(thread->GetEcmaVM(), constpool);

    JSTaggedValue aotHCInfoAfter = pool->GetAotHClassInfo(thread);
    EXPECT_TRUE(aotHCInfoAfter.IsTaggedArray());
    EXPECT_EQ(TaggedArray::Cast(aotHCInfoAfter.GetTaggedObject())->GetLength(), 0U);
}

HWTEST_F_L0(PandaFileTranslatorTest, MergeObjectLiteralHClassCache_LastNotTaggedArray)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> pool = factory->NewConstantPool(10);
    JSHandle<TaggedArray> aotHCInfoArray = factory->NewTaggedArray(2);
    aotHCInfoArray->Set(thread, 0, JSTaggedValue::Undefined());
    aotHCInfoArray->Set(thread, 1, JSTaggedValue::Undefined());
    pool->SetAotHClassInfo(thread, aotHCInfoArray.GetTaggedValue());
    JSHandle<JSTaggedValue> constpool(pool);

    JSTaggedValue lastBefore = aotHCInfoArray->Get(thread, 1);
    EXPECT_FALSE(lastBefore.IsTaggedArray());

    ConstantPool::MergeObjectLiteralHClassCache(thread->GetEcmaVM(), constpool);

    JSTaggedValue lastAfter = aotHCInfoArray->Get(thread, 1);
    EXPECT_FALSE(lastAfter.IsTaggedArray());
}

HWTEST_F_L0(PandaFileTranslatorTest, MergeObjectLiteralHClassCache_CurCachedIsHole)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> pool = factory->NewConstantPool(10);

    JSHandle<TaggedArray> snapshotCachedArray = factory->NewTaggedArray(2);
    snapshotCachedArray->Set(thread, 0, JSTaggedValue::Undefined());
    snapshotCachedArray->Set(thread, 1, JSTaggedValue::Undefined());

    JSHandle<TaggedArray> aotHCInfoArray = factory->NewTaggedArray(1);
    aotHCInfoArray->Set(thread, 0, snapshotCachedArray.GetTaggedValue());

    pool->SetAotHClassInfo(thread, aotHCInfoArray.GetTaggedValue());

    JSHandle<JSTaggedValue> constpool(pool);

    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    EXPECT_TRUE(env->GetObjectLiteralHClassCache().GetTaggedValue().IsHole());

    ConstantPool::MergeObjectLiteralHClassCache(thread->GetEcmaVM(), constpool);

    JSTaggedValue newCache = env->GetObjectLiteralHClassCache().GetTaggedValue();
    EXPECT_FALSE(newCache.IsHole());
    EXPECT_EQ(newCache, snapshotCachedArray.GetTaggedValue());
}

HWTEST_F_L0(PandaFileTranslatorTest, MergeObjectLiteralHClassCache_CurValueIsJSHClassAndAOT)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> pool = factory->NewConstantPool(10);

    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSHClass> hclass1 = factory->NewEcmaHClass(JSObject::SIZE, JSType::JS_OBJECT,
        env->GetFunctionPrototype());
    hclass1->SetAOT(true);

    JSHandle<JSHClass> hclass2 = factory->NewEcmaHClass(JSObject::SIZE, JSType::JS_OBJECT,
        env->GetFunctionPrototype());

    JSHandle<JSHClass> hclass3 = factory->NewEcmaHClass(JSObject::SIZE, JSType::JS_OBJECT,
        env->GetFunctionPrototype());

    JSHandle<TaggedArray> curCachedArray = factory->NewTaggedArray(3);
    curCachedArray->Set(thread, 0, JSTaggedValue::Undefined());
    curCachedArray->Set(thread, 1, hclass1.GetTaggedValue());
    curCachedArray->Set(thread, 2, JSTaggedValue::Undefined());

    env->SetObjectLiteralHClassCache(thread, curCachedArray.GetTaggedValue());

    JSHandle<TaggedArray> snapshotCachedArray = factory->NewTaggedArray(3);
    snapshotCachedArray->Set(thread, 0, hclass2.GetTaggedValue());
    snapshotCachedArray->Set(thread, 1, hclass3.GetTaggedValue());
    snapshotCachedArray->Set(thread, 2, JSTaggedValue::Undefined());

    JSHandle<TaggedArray> aotHCInfoArray = factory->NewTaggedArray(1);
    aotHCInfoArray->Set(thread, 0, snapshotCachedArray.GetTaggedValue());

    pool->SetAotHClassInfo(thread, aotHCInfoArray.GetTaggedValue());

    JSHandle<JSTaggedValue> constpool(pool);

    ConstantPool::MergeObjectLiteralHClassCache(thread->GetEcmaVM(), constpool);

    JSTaggedValue curCachedAfter0 = curCachedArray->Get(thread, 0);
    EXPECT_EQ(curCachedAfter0, hclass2.GetTaggedValue());

    JSTaggedValue curCachedAfter1 = curCachedArray->Get(thread, 1);
    EXPECT_EQ(curCachedAfter1, hclass1.GetTaggedValue());

    JSTaggedValue curCachedAfter2 = curCachedArray->Get(thread, 2);
    EXPECT_EQ(curCachedAfter2, JSTaggedValue::Undefined());
}

HWTEST_F_L0(PandaFileTranslatorTest, GetMethodFromCache_IsLoadingAOTMethodInfo)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> pool = factory->NewConstantPool(10);

    const char *source = R"(
        .function void foo() {}
    )";
    const CString fileName = "test.pa";
    std::shared_ptr<JSPandaFile> pf = CreateJSPandaFile(source, fileName);
    pool->SetJSPandaFile(pf.get());

    JSHandle<AOTLiteralInfo> aotLiteralInfo = factory->NewAOTLiteralInfo(2);
    aotLiteralInfo->Set(thread, 0, JSTaggedValue(1));
    aotLiteralInfo->Set(thread, 1, JSTaggedValue(2));

    pool->SetObjectToCache(thread, 0, aotLiteralInfo.GetTaggedValue());

    pf->SetAOTFileInfoIndex(0);

    JSHandle<JSTaggedValue> constpool(pool);
    JSTaggedValue result = ConstantPool::GetMethodFromCache(constpool.GetTaggedValue(), 0, thread);

    EXPECT_TRUE(result.IsUndefined());
}

HWTEST_F_L0(PandaFileTranslatorTest, GetMethodFromCache_NotLoadingAOTMethodInfo)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> pool = factory->NewConstantPool(10);

    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    const char *source = R"(
        .function void foo() {}
    )";
    const CString fileName = "test.pa";
    std::shared_ptr<JSPandaFile> pf = CreateJSPandaFile(source, fileName);
    pool->SetJSPandaFile(pf.get());

    JSHandle<JSFunction> function = factory->NewJSFunction(env);

    pool->SetObjectToCache(thread, 0, function.GetTaggedValue());

    JSHandle<JSTaggedValue> constpool(pool);
    JSTaggedValue result = ConstantPool::GetMethodFromCache(constpool.GetTaggedValue(), 0, thread);

    EXPECT_EQ(result, function.GetTaggedValue());
}

HWTEST_F_L0(PandaFileTranslatorTest, GetIhcFromAOTLiteralInfo_IsAOTLiteralInfo)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> pool = factory->NewConstantPool(10);

    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> function = factory->NewJSFunction(env);

    JSHandle<AOTLiteralInfo> aotLiteralInfo = factory->NewAOTLiteralInfo(2);
    aotLiteralInfo->SetIhc(thread, function.GetTaggedValue());

    pool->Set(thread, 0, aotLiteralInfo.GetTaggedValue());

    JSHandle<JSTaggedValue> constpool(pool);
    JSTaggedValue result = ConstantPool::GetIhcFromAOTLiteralInfo(thread, constpool.GetTaggedValue(), 0);

    EXPECT_EQ(result, function.GetTaggedValue());
}

HWTEST_F_L0(PandaFileTranslatorTest, GetIhcFromAOTLiteralInfo_NotAOTLiteralInfo)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> pool = {factory->NewConstantPool(10)};

    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> function = factory->NewJSFunction(env);

    pool->Set(thread, 0, function.GetTaggedValue());

    JSHandle<JSTaggedValue> constpool(pool);
    JSTaggedValue result = ConstantPool::GetIhcFromAOTLiteralInfo(thread, constpool.GetTaggedValue(), 0);

    EXPECT_TRUE(result.IsUndefined());
}

HWTEST_F_L0(PandaFileTranslatorTest, GetIhcFromAOTLiteralInfo_NotHeapObject)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> pool = factory->NewConstantPool(10);

    pool->Set(thread, 0, JSTaggedValue::Undefined());

    JSHandle<JSTaggedValue> constpool(pool);
    JSTaggedValue result = ConstantPool::GetIhcFromAOTLiteralInfo(thread, constpool.GetTaggedValue(), 0);

    EXPECT_TRUE(result.IsUndefined());
}
HWTEST_F_L0(PandaFileTranslatorTest, UpdateConstpoolWhenDeserialAI_SkipSpecialIndices)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> aiCP = factory->NewConstantPool(10);
    JSHandle<ConstantPool> sharedCP = factory->NewConstantPool(10);
    JSHandle<ConstantPool> unsharedCP = factory->NewConstantPool(10);

    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> function = factory->NewJSFunction(env);

    for (uint32_t i = 0; i < 10; i++) {
        aiCP->SetObjectToCache(thread, i, function.GetTaggedValue());
    }

    ConstantPool::UpdateConstpoolWhenDeserialAI(thread->GetEcmaVM(), aiCP, sharedCP, unsharedCP);
}

HWTEST_F_L0(PandaFileTranslatorTest, UpdateConstpoolWhenDeserialAI_ProcessNormalIndex)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> aiCP = factory->NewConstantPool(10);
    JSHandle<ConstantPool> sharedCP = factory->NewConstantPool(10);
    JSHandle<ConstantPool> unsharedCP = factory->NewConstantPool(10);

    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> function = factory->NewJSFunction(env);

    JSHandle<AOTLiteralInfo> aotLiteralInfo = factory->NewAOTLiteralInfo(2);
    aotLiteralInfo->SetIhc(thread, function.GetTaggedValue());

    aiCP->SetObjectToCache(thread, 0, aotLiteralInfo.GetTaggedValue());

    ConstantPool::UpdateConstpoolWhenDeserialAI(thread->GetEcmaVM(), aiCP, sharedCP, unsharedCP);

    JSTaggedValue unsharedVal = unsharedCP->GetObjectFromCache(thread, 0);
    EXPECT_EQ(unsharedVal, aotLiteralInfo.GetTaggedValue());
}

HWTEST_F_L0(PandaFileTranslatorTest, UpdateConstpoolWhenDeserialAI_IsAOTLiteralInfo)
{
    ObjectFactory* factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ConstantPool> aiCP = factory->NewConstantPool(10);
    JSHandle<ConstantPool> sharedCP = factory->NewConstantPool(10);
    JSHandle<ConstantPool> unsharedCP = factory->NewConstantPool(10);

    JSHandle<AOTLiteralInfo> aotLiteralInfo = factory->NewAOTLiteralInfo(2);
    aotLiteralInfo->Set(thread, 0, JSTaggedValue(1));
    aotLiteralInfo->Set(thread, 1, JSTaggedValue(2));

    aiCP->SetObjectToCache(thread, 0, aotLiteralInfo.GetTaggedValue());

    ConstantPool::UpdateConstpoolWhenDeserialAI(thread->GetEcmaVM(), aiCP, sharedCP, unsharedCP);

    JSTaggedValue unsharedVal = unsharedCP->GetObjectFromCache(thread, 0);
    EXPECT_EQ(unsharedVal, aotLiteralInfo.GetTaggedValue());
}

// Test TranslateClass with new version
HWTEST_F_L0(PandaFileTranslatorTest, TranslateClass_NewVersion)
{
    Parser parser;
    const char *filename = "test_translate_class.pa";
    const uint8_t *typeDesc = utf::CStringAsMutf8("L_GLOBAL;");
    const char *data = R"(
        .function any func_main_0(any a0, any a1, any a2) {
            ldai 1
            return
        }
    )";
    auto res = parser.Parse(data);
    EXPECT_EQ(parser.ShowError().err, Error::ErrorType::ERR_NONE);

    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), CString(filename));
    const File *file = pf->GetPandaFile();
    File::EntityId classId = file->GetClassId(typeDesc);
    ClassDataAccessor cda(*file, classId);
    std::vector<File::EntityId> methodId {};
    cda.EnumerateMethods([&](panda_file::MethodDataAccessor &mda) {
        methodId.push_back(mda.GetMethodId());
    });
    pf->UpdateMainMethodIndex(methodId[0].GetOffset());
    MethodLiteral *method1 = new (pf->GetMethodLiterals() + 0) MethodLiteral(methodId[0]);
    pf->SetMethodLiteralToMap(method1);
    pfManager->AddJSPandaFile(pf);

    // Test that translation works without errors
    PandaFileTranslator::TranslateClasses(thread, pf.get(), CString("func_main_0"));

    EXPECT_TRUE(pf->GetMethodLiterals() != nullptr);
}

// Test ParseConstPool through GenerateProgram
HWTEST_F_L0(PandaFileTranslatorTest, ParseConstPool_ViaGenerateProgram)
{
    Parser parser;
    auto vm = thread->GetEcmaVM();
    const char *filename = "test_parse_via_gen.pa";
    const uint8_t *typeDesc = utf::CStringAsMutf8("L_GLOBAL;");
    const char *data = R"(
        .function any func_main_0(any a0, any a1, any a2) {}
        .function void foo() {}
    )";
    auto res = parser.Parse(data);
    EXPECT_EQ(parser.ShowError().err, Error::ErrorType::ERR_NONE);

    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), CString(filename));
    const File *file = pf->GetPandaFile();
    File::EntityId classId = file->GetClassId(typeDesc);
    ClassDataAccessor cda(*file, classId);
    std::vector<File::EntityId> methodId {};
    cda.EnumerateMethods([&](panda_file::MethodDataAccessor &mda) {
        methodId.push_back(mda.GetMethodId());
    });
    pf->UpdateMainMethodIndex(methodId[0].GetOffset());
    MethodLiteral *method1 = new (pf->GetMethodLiterals() + 0) MethodLiteral(methodId[0]);
    MethodLiteral *method2 = new (pf->GetMethodLiterals() + 1) MethodLiteral(methodId[1]);
    pf->SetMethodLiteralToMap(method1);
    pf->SetMethodLiteralToMap(method2);
    pfManager->AddJSPandaFile(pf);

    // GenerateProgram internally calls ParseConstPool
    JSHandle<ecmascript::Program> program = pfManager->GenerateProgram(vm, pf.get(), "foo");

    EXPECT_FALSE(program.GetTaggedValue().IsUndefined());
}

// Test ParseConstPool with multiple types via GenerateProgram
HWTEST_F_L0(PandaFileTranslatorTest, ParseConstPool_MultipleTypes)
{
    Parser parser;
    auto vm = thread->GetEcmaVM();
    const char *filename = "test_parse_multiple.pa";
    const uint8_t *typeDesc = utf::CStringAsMutf8("L_GLOBAL;");
    const char *data = R"(
        .function any func_main_0(any a0, any a1, any a2) {}
        .function void foo(any a0, any a1) {
            ldai 1
            return
        }
    )";
    auto res = parser.Parse(data);
    EXPECT_EQ(parser.ShowError().err, Error::ErrorType::ERR_NONE);

    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), CString(filename));
    const File *file = pf->GetPandaFile();
    File::EntityId classId = file->GetClassId(typeDesc);
    ClassDataAccessor cda(*file, classId);
    std::vector<File::EntityId> methodId {};
    cda.EnumerateMethods([&](panda_file::MethodDataAccessor &mda) {
        methodId.push_back(mda.GetMethodId());
    });
    pf->UpdateMainMethodIndex(methodId[0].GetOffset());
    MethodLiteral *method1 = new (pf->GetMethodLiterals() + 0) MethodLiteral(methodId[0]);
    MethodLiteral *method2 = new (pf->GetMethodLiterals() + 1) MethodLiteral(methodId[1]);
    pf->SetMethodLiteralToMap(method1);
    pf->SetMethodLiteralToMap(method2);
    pfManager->AddJSPandaFile(pf);

    // GenerateProgram internally calls ParseConstPool
    JSHandle<ecmascript::Program> program = pfManager->GenerateProgram(vm, pf.get(), "foo");

    EXPECT_FALSE(program.GetTaggedValue().IsUndefined());
}

// Test UpdateICOffset - tested through bytecode translation
HWTEST_F_L0(PandaFileTranslatorTest, UpdateICOffset_BytecodeTranslation)
{
    Parser parser;
    const char *filename = "test_ic_offset.pa";
    const uint8_t *typeDesc = utf::CStringAsMutf8("L_GLOBAL;");
    const char *data = R"(
        .function any func_main_0(any a0, any a1, any a2) {
            ldai 1
            return
        }
    )";
    auto res = parser.Parse(data);
    EXPECT_EQ(parser.ShowError().err, Error::ErrorType::ERR_NONE);

    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), CString(filename));
    const File *file = pf->GetPandaFile();
    File::EntityId classId = file->GetClassId(typeDesc);
    ClassDataAccessor cda(*file, classId);
    std::vector<File::EntityId> methodId {};
    cda.EnumerateMethods([&](panda_file::MethodDataAccessor &mda) {
        methodId.push_back(mda.GetMethodId());
    });
    pf->UpdateMainMethodIndex(methodId[0].GetOffset());
    MethodLiteral *method1 = new (pf->GetMethodLiterals() + 0) MethodLiteral(methodId[0]);
    pf->SetMethodLiteralToMap(method1);
    pfManager->AddJSPandaFile(pf);

    // TranslateClasses will call UpdateICOffset internally when fixing opcodes
    PandaFileTranslator::TranslateClasses(thread, pf.get(), CString("func_main_0"));

    MethodLiteral *methodLiterals = pf->GetMethodLiterals();
    EXPECT_TRUE(methodLiterals != nullptr);
}

// Test GenerateProgram with valid method through public API
HWTEST_F_L0(PandaFileTranslatorTest, GenerateProgram_ValidMethod)
{
    Parser parser;
    auto vm = thread->GetEcmaVM();
    const char *filename = "test_valid_method.pa";
    const uint8_t *typeDesc = utf::CStringAsMutf8("L_GLOBAL;");
    const char *data = R"(
        .function any func_main_0(any a0, any a1, any a2) {}
        .function void foo() {}
    )";
    auto res = parser.Parse(data);
    EXPECT_EQ(parser.ShowError().err, Error::ErrorType::ERR_NONE);

    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), CString(filename));
    const File *file = pf->GetPandaFile();
    File::EntityId classId = file->GetClassId(typeDesc);
    ClassDataAccessor cda(*file, classId);
    std::vector<File::EntityId> methodId {};
    cda.EnumerateMethods([&](panda_file::MethodDataAccessor &mda) {
        methodId.push_back(mda.GetMethodId());
    });
    pf->UpdateMainMethodIndex(methodId[1].GetOffset());
    MethodLiteral *method1 = new (pf->GetMethodLiterals() + 0) MethodLiteral(methodId[0]);
    MethodLiteral *method2 = new (pf->GetMethodLiterals() + 1) MethodLiteral(methodId[1]);
    pf->SetMethodLiteralToMap(method1);
    pf->SetMethodLiteralToMap(method2);
    pfManager->AddJSPandaFile(pf);

    // GenerateProgram is tested through public API
    JSHandle<ecmascript::Program> program = pfManager->GenerateProgram(
        vm, pf.get(), JSPandaFile::ENTRY_FUNCTION_NAME);

    JSTaggedValue mainFunc = program->GetMainFunction(thread);
    EXPECT_FALSE(mainFunc.IsUndefined());
}

// Test ParseConstPool empty constpool via GenerateProgram
HWTEST_F_L0(PandaFileTranslatorTest, ParseConstPool_Empty)
{
    Parser parser;
    auto vm = thread->GetEcmaVM();
    const char *filename = "test_empty_parse.pa";
    const uint8_t *typeDesc = utf::CStringAsMutf8("L_GLOBAL;");
    const char *data = R"(
        .function any func_main_0(any a0, any a1, any a2) {}
        .function void foo() {
            return
        }
    )";
    auto res = parser.Parse(data);
    EXPECT_EQ(parser.ShowError().err, Error::ErrorType::ERR_NONE);

    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), CString(filename));
    const File *file = pf->GetPandaFile();
    File::EntityId classId = file->GetClassId(typeDesc);
    ClassDataAccessor cda(*file, classId);
    std::vector<File::EntityId> methodId {};
    cda.EnumerateMethods([&](panda_file::MethodDataAccessor &mda) {
        methodId.push_back(mda.GetMethodId());
    });
    pf->UpdateMainMethodIndex(methodId[1].GetOffset());
    MethodLiteral *method1 = new (pf->GetMethodLiterals() + 0) MethodLiteral(methodId[0]);
    MethodLiteral *method2 = new (pf->GetMethodLiterals() + 1) MethodLiteral(methodId[1]);
    pf->SetMethodLiteralToMap(method1);
    pf->SetMethodLiteralToMap(method2);
    pfManager->AddJSPandaFile(pf);

    JSHandle<ecmascript::Program> program = pfManager->GenerateProgram(
        vm, pf.get(), JSPandaFile::ENTRY_FUNCTION_NAME);

    EXPECT_FALSE(program.GetTaggedValue().IsUndefined());
}


namespace {
// Old bytecode instruction layout helpers for FixOpcode/FixInstructionId32 tests.
// OldBytecodeInst::GetOpcode decodes: primary < 236 -> first level opcode;
// otherwise [primary, secondary] encode (secondary << 8) | primary.
constexpr size_t MAX_OLD_INST_LEN = 12;  // max old format size: PREF_ID16_IMM16_IMM16_V8_V8 = 10

enum FixKind : uint8_t { K_DIRECT, K_THROW, K_WIDE, K_DEPRECATED };

struct FixOpcodeCase {
    OldBytecodeInst::Opcode oldOp;
    EcmaOpcode newOp;
    FixKind kind;
};

// Encodes an old opcode at buf: first level opcodes are one byte, second level
// opcodes are [primary, secondary]. Operands are zeroed. Returns instruction length.
size_t EncodeOldInst(uint8_t *buf, OldBytecodeInst::Opcode op)
{
    // 236: first primary opcode byte of second level (prefixed) instructions
    constexpr uint32_t secondLevelOpcodeBase = 236;
    uint32_t v = static_cast<uint32_t>(op);
    for (size_t i = 0; i < MAX_OLD_INST_LEN; i++) {
        buf[i] = 0;
    }
    if (v < secondLevelOpcodeBase) {
        buf[0] = static_cast<uint8_t>(v);
    } else {
        buf[0] = static_cast<uint8_t>(v & 0xFFU);
        buf[1] = static_cast<uint8_t>((v >> 8U) & 0xFFU);
    }
    return OldBytecodeInst::Size(OldBytecodeInst::GetFormat(op));
}

inline uint16_t ReadLE16(const uint8_t *p)
{
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8U);
}

inline uint32_t ReadLE32(const uint8_t *p)
{
    constexpr size_t halfWordBytes = sizeof(uint16_t);  // low half + high half
    return static_cast<uint32_t>(ReadLE16(p)) |
           (static_cast<uint32_t>(ReadLE16(p + halfWordBytes)) << (halfWordBytes * 8U));
}

// Generated from PandaFileTranslator::FixOpcode switch. Do not edit manually.
static const FixOpcodeCase FIX_OPCODE_CASES[] = {
    { OldBytecodeInst::Opcode::MOV_V4_V4, EcmaOpcode::MOV_V4_V4, K_DIRECT },
    { OldBytecodeInst::Opcode::MOV_DYN_V8_V8, EcmaOpcode::MOV_V8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::MOV_DYN_V16_V16, EcmaOpcode::MOV_V16_V16, K_DIRECT },
    { OldBytecodeInst::Opcode::LDA_STR_ID32, EcmaOpcode::LDA_STR_ID16, K_DIRECT },
    { OldBytecodeInst::Opcode::JMP_IMM8, EcmaOpcode::JMP_IMM8, K_DIRECT },
    { OldBytecodeInst::Opcode::JMP_IMM16, EcmaOpcode::JMP_IMM16, K_DIRECT },
    { OldBytecodeInst::Opcode::JMP_IMM32, EcmaOpcode::JMP_IMM32, K_DIRECT },
    { OldBytecodeInst::Opcode::JEQZ_IMM8, EcmaOpcode::JEQZ_IMM8, K_DIRECT },
    { OldBytecodeInst::Opcode::JEQZ_IMM16, EcmaOpcode::JEQZ_IMM16, K_DIRECT },
    { OldBytecodeInst::Opcode::JNEZ_IMM8, EcmaOpcode::JNEZ_IMM8, K_DIRECT },
    { OldBytecodeInst::Opcode::JNEZ_IMM16, EcmaOpcode::JNEZ_IMM16, K_DIRECT },
    { OldBytecodeInst::Opcode::LDA_DYN_V8, EcmaOpcode::LDA_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::STA_DYN_V8, EcmaOpcode::STA_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::LDAI_DYN_IMM32, EcmaOpcode::LDAI_IMM32, K_DIRECT },
    { OldBytecodeInst::Opcode::FLDAI_DYN_IMM64, EcmaOpcode::FLDAI_IMM64, K_DIRECT },
    { OldBytecodeInst::Opcode::RETURN_DYN, EcmaOpcode::RETURN, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_THROWIFSUPERNOTCORRECTCALL_PREF_IMM16,
      EcmaOpcode::THROW_IFSUPERNOTCORRECTCALL_PREF_IMM16, K_THROW },
    { OldBytecodeInst::Opcode::ECMA_THROWUNDEFINEDIFHOLE_PREF_V8_V8,
      EcmaOpcode::THROW_UNDEFINEDIFHOLE_PREF_V8_V8, K_THROW },
    { OldBytecodeInst::Opcode::ECMA_THROWIFNOTOBJECT_PREF_V8, EcmaOpcode::THROW_IFNOTOBJECT_PREF_V8, K_THROW },
    { OldBytecodeInst::Opcode::ECMA_THROWCONSTASSIGNMENT_PREF_V8, EcmaOpcode::THROW_CONSTASSIGNMENT_PREF_V8, K_THROW },
    { OldBytecodeInst::Opcode::ECMA_THROWDELETESUPERPROPERTY_PREF_NONE,
      EcmaOpcode::THROW_DELETESUPERPROPERTY_PREF_NONE, K_THROW },
    { OldBytecodeInst::Opcode::ECMA_THROWPATTERNNONCOERCIBLE_PREF_NONE,
      EcmaOpcode::THROW_PATTERNNONCOERCIBLE_PREF_NONE, K_THROW },
    { OldBytecodeInst::Opcode::ECMA_THROWTHROWNOTEXISTS_PREF_NONE, EcmaOpcode::THROW_NOTEXISTS_PREF_NONE, K_THROW },
    { OldBytecodeInst::Opcode::ECMA_THROWDYN_PREF_NONE, EcmaOpcode::THROW_PREF_NONE, K_THROW },
    { OldBytecodeInst::Opcode::ECMA_LDLEXVARDYN_PREF_IMM16_IMM16, EcmaOpcode::WIDE_LDLEXVAR_PREF_IMM16_IMM16, K_WIDE },
    { OldBytecodeInst::Opcode::ECMA_COPYRESTARGS_PREF_IMM16, EcmaOpcode::WIDE_COPYRESTARGS_PREF_IMM16, K_WIDE },
    { OldBytecodeInst::Opcode::ECMA_STOWNBYINDEX_PREF_V8_IMM32, EcmaOpcode::WIDE_STOWNBYINDEX_PREF_V8_IMM32, K_WIDE },
    { OldBytecodeInst::Opcode::ECMA_STOBJBYINDEX_PREF_V8_IMM32, EcmaOpcode::WIDE_STOBJBYINDEX_PREF_V8_IMM32, K_WIDE },
    { OldBytecodeInst::Opcode::ECMA_NEWLEXENVWITHNAMEDYN_PREF_IMM16_IMM16,
      EcmaOpcode::WIDE_NEWLEXENVWITHNAME_PREF_IMM16_ID16, K_WIDE },
    { OldBytecodeInst::Opcode::ECMA_NEWLEXENVDYN_PREF_IMM16, EcmaOpcode::WIDE_NEWLEXENV_PREF_IMM16, K_WIDE },
    { OldBytecodeInst::Opcode::ECMA_CREATEOBJECTWITHEXCLUDEDKEYS_PREF_IMM16_V8_V8,
      EcmaOpcode::WIDE_CREATEOBJECTWITHEXCLUDEDKEYS_PREF_IMM16_V8_V8, K_WIDE },
    { OldBytecodeInst::Opcode::ECMA_SUPERCALL_PREF_IMM16_V8,
      EcmaOpcode::WIDE_SUPERCALLARROWRANGE_PREF_IMM16_V8, K_WIDE },
    { OldBytecodeInst::Opcode::ECMA_LDPATCHVAR_PREF_IMM16, EcmaOpcode::WIDE_LDPATCHVAR_PREF_IMM16, K_WIDE },
    { OldBytecodeInst::Opcode::ECMA_STPATCHVAR_PREF_IMM16, EcmaOpcode::WIDE_STPATCHVAR_PREF_IMM16, K_WIDE },
    { OldBytecodeInst::Opcode::ECMA_STCLASSTOGLOBALRECORD_PREF_ID32,
      EcmaOpcode::DEPRECATED_STCLASSTOGLOBALRECORD_PREF_ID32, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_STLETTOGLOBALRECORD_PREF_ID32,
      EcmaOpcode::DEPRECATED_STLETTOGLOBALRECORD_PREF_ID32, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_STCONSTTOGLOBALRECORD_PREF_ID32,
      EcmaOpcode::DEPRECATED_STCONSTTOGLOBALRECORD_PREF_ID32, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_LDMODULEVAR_PREF_ID32_IMM8,
      EcmaOpcode::DEPRECATED_LDMODULEVAR_PREF_ID32_IMM8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_LDSUPERBYNAME_PREF_ID32_V8,
      EcmaOpcode::DEPRECATED_LDSUPERBYNAME_PREF_ID32_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_LDOBJBYNAME_PREF_ID32_V8,
      EcmaOpcode::DEPRECATED_LDOBJBYNAME_PREF_ID32_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_STMODULEVAR_PREF_ID32, EcmaOpcode::DEPRECATED_STMODULEVAR_PREF_ID32, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_GETMODULENAMESPACE_PREF_ID32,
      EcmaOpcode::DEPRECATED_GETMODULENAMESPACE_PREF_ID32, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_STLEXVARDYN_PREF_IMM16_IMM16_V8,
      EcmaOpcode::DEPRECATED_STLEXVAR_PREF_IMM16_IMM16_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_STLEXVARDYN_PREF_IMM8_IMM8_V8,
      EcmaOpcode::DEPRECATED_STLEXVAR_PREF_IMM8_IMM8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_STLEXVARDYN_PREF_IMM4_IMM4_V8,
      EcmaOpcode::DEPRECATED_STLEXVAR_PREF_IMM4_IMM4_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_ASYNCFUNCTIONREJECT_PREF_V8_V8_V8,
      EcmaOpcode::DEPRECATED_ASYNCFUNCTIONREJECT_PREF_V8_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_ASYNCFUNCTIONRESOLVE_PREF_V8_V8_V8,
      EcmaOpcode::DEPRECATED_ASYNCFUNCTIONRESOLVE_PREF_V8_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_LDOBJBYINDEX_PREF_V8_IMM32,
      EcmaOpcode::DEPRECATED_LDOBJBYINDEX_PREF_V8_IMM32, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_LDSUPERBYVALUE_PREF_V8_V8,
      EcmaOpcode::DEPRECATED_LDSUPERBYVALUE_PREF_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_LDOBJBYVALUE_PREF_V8_V8,
      EcmaOpcode::DEPRECATED_LDOBJBYVALUE_PREF_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_SETOBJECTWITHPROTO_PREF_V8_V8,
      EcmaOpcode::DEPRECATED_SETOBJECTWITHPROTO_PREF_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_COPYDATAPROPERTIES_PREF_V8_V8,
      EcmaOpcode::DEPRECATED_COPYDATAPROPERTIES_PREF_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_ASYNCFUNCTIONAWAITUNCAUGHT_PREF_V8_V8,
      EcmaOpcode::DEPRECATED_ASYNCFUNCTIONAWAITUNCAUGHT_PREF_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_SUSPENDGENERATOR_PREF_V8_V8,
      EcmaOpcode::DEPRECATED_SUSPENDGENERATOR_PREF_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_DELOBJPROP_PREF_V8_V8, EcmaOpcode::DEPRECATED_DELOBJPROP_PREF_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_GETTEMPLATEOBJECT_PREF_V8,
      EcmaOpcode::DEPRECATED_GETTEMPLATEOBJECT_PREF_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_GETRESUMEMODE_PREF_V8, EcmaOpcode::DEPRECATED_GETRESUMEMODE_PREF_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_RESUMEGENERATOR_PREF_V8,
      EcmaOpcode::DEPRECATED_RESUMEGENERATOR_PREF_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_DEFINECLASSWITHBUFFER_PREF_ID16_IMM16_IMM16_V8_V8,
      EcmaOpcode::DEPRECATED_DEFINECLASSWITHBUFFER_PREF_ID16_IMM16_IMM16_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_CALLTHISRANGEDYN_PREF_IMM16_V8,
      EcmaOpcode::DEPRECATED_CALLTHISRANGE_PREF_IMM16_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_CALLSPREADDYN_PREF_V8_V8_V8,
      EcmaOpcode::DEPRECATED_CALLSPREAD_PREF_V8_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_CALLRANGEDYN_PREF_IMM16_V8,
      EcmaOpcode::DEPRECATED_CALLRANGE_PREF_IMM16_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_CALLARGS3DYN_PREF_V8_V8_V8_V8,
      EcmaOpcode::DEPRECATED_CALLARGS3_PREF_V8_V8_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_CALLARGS2DYN_PREF_V8_V8_V8,
      EcmaOpcode::DEPRECATED_CALLARGS2_PREF_V8_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_CALLARG1DYN_PREF_V8_V8, EcmaOpcode::DEPRECATED_CALLARG1_PREF_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_CALLARG0DYN_PREF_V8, EcmaOpcode::DEPRECATED_CALLARG0_PREF_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_DECDYN_PREF_V8, EcmaOpcode::DEPRECATED_DEC_PREF_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_INCDYN_PREF_V8, EcmaOpcode::DEPRECATED_INC_PREF_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_NOTDYN_PREF_V8, EcmaOpcode::DEPRECATED_NOT_PREF_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_NEGDYN_PREF_V8, EcmaOpcode::DEPRECATED_NEG_PREF_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_TONUMERIC_PREF_V8, EcmaOpcode::DEPRECATED_TONUMERIC_PREF_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_TONUMBER_PREF_V8, EcmaOpcode::DEPRECATED_TONUMBER_PREF_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_CREATEOBJECTWITHBUFFER_PREF_IMM16,
      EcmaOpcode::DEPRECATED_CREATEOBJECTWITHBUFFER_PREF_IMM16, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_CREATEARRAYWITHBUFFER_PREF_IMM16,
      EcmaOpcode::DEPRECATED_CREATEARRAYWITHBUFFER_PREF_IMM16, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_GETITERATORNEXT_PREF_V8_V8,
      EcmaOpcode::DEPRECATED_GETITERATORNEXT_PREF_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_POPLEXENVDYN_PREF_NONE, EcmaOpcode::DEPRECATED_POPLEXENV_PREF_NONE, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_LDLEXENVDYN_PREF_NONE, EcmaOpcode::DEPRECATED_LDLEXENV_PREF_NONE, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_LDHOMEOBJECT_PREF_NONE,
      EcmaOpcode::DEPRECATED_LDHOMEOBJECT_PREF_NONE, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_CREATEOBJECTHAVINGMETHOD_PREF_IMM16,
      EcmaOpcode::DEPRECATED_CREATEOBJECTHAVINGMETHOD_PREF_IMM16, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_DYNAMICIMPORT_PREF_V8, EcmaOpcode::DEPRECATED_DYNAMICIMPORT_PREF_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_ASYNCGENERATORREJECT_PREF_V8_V8,
      EcmaOpcode::DEPRECATED_ASYNCGENERATORREJECT_PREF_V8_V8, K_DEPRECATED },
    { OldBytecodeInst::Opcode::ECMA_TYPEOFDYN_PREF_NONE, EcmaOpcode::TYPEOF_IMM8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_INSTANCEOFDYN_PREF_V8, EcmaOpcode::INSTANCEOF_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_CREATEEMPTYARRAY_PREF_NONE, EcmaOpcode::CREATEEMPTYARRAY_IMM8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_GETITERATOR_PREF_NONE, EcmaOpcode::GETITERATOR_IMM8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_ADD2DYN_PREF_V8, EcmaOpcode::ADD2_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_SUB2DYN_PREF_V8, EcmaOpcode::SUB2_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_MUL2DYN_PREF_V8, EcmaOpcode::MUL2_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_DIV2DYN_PREF_V8, EcmaOpcode::DIV2_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_MOD2DYN_PREF_V8, EcmaOpcode::MOD2_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_EQDYN_PREF_V8, EcmaOpcode::EQ_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_NOTEQDYN_PREF_V8, EcmaOpcode::NOTEQ_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LESSDYN_PREF_V8, EcmaOpcode::LESS_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LESSEQDYN_PREF_V8, EcmaOpcode::LESSEQ_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_GREATERDYN_PREF_V8, EcmaOpcode::GREATER_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_GREATEREQDYN_PREF_V8, EcmaOpcode::GREATEREQ_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_SHL2DYN_PREF_V8, EcmaOpcode::SHL2_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_ASHR2DYN_PREF_V8, EcmaOpcode::SHR2_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_SHR2DYN_PREF_V8, EcmaOpcode::ASHR2_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_AND2DYN_PREF_V8, EcmaOpcode::AND2_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_OR2DYN_PREF_V8, EcmaOpcode::OR2_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_XOR2DYN_PREF_V8, EcmaOpcode::XOR2_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_EXPDYN_PREF_V8, EcmaOpcode::EXP_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_ISINDYN_PREF_V8, EcmaOpcode::ISIN_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_STRICTNOTEQDYN_PREF_V8, EcmaOpcode::STRICTNOTEQ_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_STRICTEQDYN_PREF_V8, EcmaOpcode::STRICTEQ_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_CLOSEITERATOR_PREF_V8, EcmaOpcode::CLOSEITERATOR_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_SUPERCALLSPREAD_PREF_V8, EcmaOpcode::SUPERCALLSPREAD_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_STOBJBYVALUE_PREF_V8_V8, EcmaOpcode::STOBJBYVALUE_IMM8_V8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_STOWNBYVALUE_PREF_V8_V8, EcmaOpcode::STOWNBYVALUE_IMM8_V8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_STSUPERBYVALUE_PREF_V8_V8, EcmaOpcode::STSUPERBYVALUE_IMM8_V8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_STOWNBYVALUEWITHNAMESET_PREF_V8_V8,
      EcmaOpcode::STOWNBYVALUEWITHNAMESET_IMM8_V8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_ASYNCFUNCTIONENTER_PREF_NONE, EcmaOpcode::ASYNCFUNCTIONENTER, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_ASYNCGENERATORRESOLVE_PREF_V8_V8_V8,
      EcmaOpcode::ASYNCGENERATORRESOLVE_V8_V8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_CREATEASYNCGENERATOROBJ_PREF_V8, EcmaOpcode::CREATEASYNCGENERATOROBJ_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_CREATEEMPTYOBJECT_PREF_NONE, EcmaOpcode::CREATEEMPTYOBJECT, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_CREATEGENERATOROBJ_PREF_V8, EcmaOpcode::CREATEGENERATOROBJ_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_CREATEITERRESULTOBJ_PREF_V8_V8, EcmaOpcode::CREATEITERRESULTOBJ_V8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_DEBUGGER_PREF_NONE, EcmaOpcode::DEBUGGER, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_DEFINEGETTERSETTERBYVALUE_PREF_V8_V8_V8_V8,
      EcmaOpcode::DEFINEGETTERSETTERBYVALUE_V8_V8_V8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_GETNEXTPROPNAME_PREF_V8, EcmaOpcode::GETNEXTPROPNAME_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_GETPROPITERATOR_PREF_NONE, EcmaOpcode::GETPROPITERATOR, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_GETUNMAPPEDARGS_PREF_NONE, EcmaOpcode::GETUNMAPPEDARGS, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_ISFALSE_PREF_NONE, EcmaOpcode::ISFALSE, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_ISTRUE_PREF_NONE, EcmaOpcode::ISTRUE, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDFALSE_PREF_NONE, EcmaOpcode::LDFALSE, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDTRUE_PREF_NONE, EcmaOpcode::LDTRUE, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDFUNCTION_PREF_NONE, EcmaOpcode::LDFUNCTION, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDGLOBALTHIS_PREF_NONE, EcmaOpcode::LDGLOBAL, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDGLOBAL_PREF_NONE, EcmaOpcode::LDGLOBAL, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDHOLE_PREF_NONE, EcmaOpcode::LDHOLE, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDNULL_PREF_NONE, EcmaOpcode::LDNULL, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDSYMBOL_PREF_NONE, EcmaOpcode::LDSYMBOL, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDUNDEFINED_PREF_NONE, EcmaOpcode::LDUNDEFINED, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDNAN_PREF_NONE, EcmaOpcode::LDNAN, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDINFINITY_PREF_NONE, EcmaOpcode::LDINFINITY, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_RETURNUNDEFINED_PREF_NONE, EcmaOpcode::RETURNUNDEFINED, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_NEWOBJDYNRANGE_PREF_IMM16_V8, EcmaOpcode::WIDE_NEWOBJRANGE_PREF_IMM16_V8, K_WIDE },
    { OldBytecodeInst::Opcode::ECMA_LDLEXVARDYN_PREF_IMM4_IMM4, EcmaOpcode::LDLEXVAR_IMM4_IMM4, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDLEXVARDYN_PREF_IMM8_IMM8, EcmaOpcode::LDLEXVAR_IMM8_IMM8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_STARRAYSPREAD_PREF_V8_V8, EcmaOpcode::STARRAYSPREAD_V8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_TRYLDGLOBALBYNAME_PREF_ID32, EcmaOpcode::TRYLDGLOBALBYNAME_IMM8_ID16, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_TRYSTGLOBALBYNAME_PREF_ID32, EcmaOpcode::TRYSTGLOBALBYNAME_IMM8_ID16, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_STOBJBYNAME_PREF_ID32_V8, EcmaOpcode::STOBJBYNAME_IMM8_ID16_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_STOWNBYNAME_PREF_ID32_V8, EcmaOpcode::STOWNBYNAME_IMM8_ID16_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_STSUPERBYNAME_PREF_ID32_V8, EcmaOpcode::STSUPERBYNAME_IMM8_ID16_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_STOWNBYNAMEWITHNAMESET_PREF_ID32_V8,
      EcmaOpcode::STOWNBYNAMEWITHNAMESET_IMM8_ID16_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_CREATEREGEXPWITHLITERAL_PREF_ID32_IMM8,
      EcmaOpcode::CREATEREGEXPWITHLITERAL_IMM8_ID16_IMM8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDBIGINT_PREF_ID32, EcmaOpcode::LDBIGINT_ID16, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_NEWOBJSPREADDYN_PREF_V8_V8, EcmaOpcode::NEWOBJAPPLY_IMM8_V8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_LDGLOBALVAR_PREF_ID32, EcmaOpcode::LDGLOBALVAR_IMM16_ID16, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_STGLOBALVAR_PREF_ID32, EcmaOpcode::STGLOBALVAR_IMM16_ID16, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_DEFINEMETHOD_PREF_ID16_IMM16_V8,
      EcmaOpcode::DEFINEMETHOD_IMM8_ID16_IMM8, K_DIRECT },
    { OldBytecodeInst::Opcode::ECMA_DEFINEASYNCGENERATORFUNC_PREF_ID16_IMM16_V8,
      EcmaOpcode::DEFINEFUNC_IMM8_ID16_IMM8, K_DIRECT },
};

// Data-driven test covering every translated old opcode in FixOpcode: both the
// first level switch and the second level prefix/IC/deprecated switches.
HWTEST_F_L0(PandaFileTranslatorTest, FixOpcode_TranslateAllOldOpcodes)
{
    MethodLiteral methodLiteral(panda_file::File::EntityId(0x100));
    for (size_t i = 0; i < sizeof(FIX_OPCODE_CASES) / sizeof(FIX_OPCODE_CASES[0]); i++) {
        const FixOpcodeCase &tc = FIX_OPCODE_CASES[i];
        uint8_t buf[MAX_OLD_INST_LEN] = {0};
        size_t len = EncodeOldInst(buf, tc.oldOp);
        EXPECT_LE(len, MAX_OLD_INST_LEN);
        OldBytecodeInst inst(buf);
        EXPECT_EQ(inst.GetOpcode(), tc.oldOp);

        PandaFileTranslator::FixOpcode(&methodLiteral, inst);

        uint8_t prefixOp = 0;
        switch (tc.kind) {
            case K_THROW:
                prefixOp = static_cast<uint8_t>(EcmaOpcode::THROW_PREF_NONE);
                break;
            case K_WIDE:
                prefixOp = static_cast<uint8_t>(EcmaOpcode::WIDE_CREATEOBJECTWITHEXCLUDEDKEYS_PREF_IMM16_V8_V8);
                break;
            case K_DEPRECATED:
                prefixOp = static_cast<uint8_t>(EcmaOpcode::DEPRECATED_LDLEXENV_PREF_NONE);
                break;
            default:
                break;
        }
        if (tc.kind == K_DIRECT) {
            EXPECT_EQ(buf[0], static_cast<uint8_t>(tc.newOp))
                << "old opcode index " << i;
        } else {
            EXPECT_EQ(buf[0], prefixOp) << "old opcode index " << i;
            EXPECT_EQ(buf[1], static_cast<uint8_t>(static_cast<uint16_t>(tc.newOp) >> 8U))
                << "old opcode index " << i;
        }
    }
}

// LDA_STR_ID32 shrinks from 5 bytes (opcode + id32) to 3 bytes (opcode + id16)
// and pads the tail with NOP.
HWTEST_F_L0(PandaFileTranslatorTest, FixOpcode_LDA_STR_ID32_PaddingAndTruncation)
{
    MethodLiteral methodLiteral(panda_file::File::EntityId(0x100));
    uint8_t buf[MAX_OLD_INST_LEN] = {0};
    buf[0] = static_cast<uint8_t>(OldBytecodeInst::Opcode::LDA_STR_ID32);
    buf[1] = 0x34;  // id = 0x1234 (little endian id32)
    buf[2] = 0x12;

    PandaFileTranslator::FixOpcode(&methodLiteral, OldBytecodeInst(buf));

    EXPECT_EQ(buf[0], static_cast<uint8_t>(EcmaOpcode::LDA_STR_ID16));
    EXPECT_EQ(ReadLE16(buf + 1), 0x1234U);  // id truncated to 16 bits
    EXPECT_EQ(buf[3], static_cast<uint8_t>(EcmaOpcode::NOP));  // padded with NOP
    EXPECT_EQ(buf[4], static_cast<uint8_t>(EcmaOpcode::NOP));
}

// ECMA_NEWOBJSPREADDYN_PREF_V8_V8: drop newtarget, move vreg1 to vreg0.
static void CheckNewObjSpreadRewrite()
{
    MethodLiteral methodLiteral(panda_file::File::EntityId(0x100));
    uint8_t buf[MAX_OLD_INST_LEN] = {0};
    constexpr size_t newTargetOffset = 2;  // v8 slot 0 of the PREF_V8_V8 format
    constexpr size_t vregOffset = 3;      // v8 slot 1 of the PREF_V8_V8 format
    constexpr uint8_t newTargetReg = 5;
    constexpr uint8_t sourceVreg = 9;
    EncodeOldInst(buf, OldBytecodeInst::Opcode::ECMA_NEWOBJSPREADDYN_PREF_V8_V8);
    buf[newTargetOffset] = newTargetReg;
    buf[vregOffset] = sourceVreg;
    PandaFileTranslator::FixOpcode(&methodLiteral, OldBytecodeInst(buf));
    EXPECT_EQ(buf[0], static_cast<uint8_t>(EcmaOpcode::NEWOBJAPPLY_IMM8_V8));
    EXPECT_EQ(buf[1], 0x00);  // ic slot placeholder
    EXPECT_EQ(buf[newTargetOffset], sourceVreg);  // vreg1 moved to vreg0
    EXPECT_EQ(buf[vregOffset], static_cast<uint8_t>(EcmaOpcode::NOP));  // padding
}

// ECMA_NEWOBJDYNRANGE_PREF_IMM16_V8: imm is decreased by 1 and vreg increased by 1.
static void CheckNewObjDynRangeRewrite()
{
    MethodLiteral methodLiteral(panda_file::File::EntityId(0x100));
    uint8_t buf[MAX_OLD_INST_LEN] = {0};
    constexpr size_t immLoOffset = 2;  // imm16 low byte of the PREF_IMM16_V8 format
    constexpr size_t immHiOffset = 3;  // imm16 high byte of the PREF_IMM16_V8 format
    constexpr size_t vregOffset = 4;   // v8 slot of the PREF_IMM16_V8 format
    constexpr uint16_t rangeImm = 5;
    constexpr uint8_t rangeVreg = 7;
    EncodeOldInst(buf, OldBytecodeInst::Opcode::ECMA_NEWOBJDYNRANGE_PREF_IMM16_V8);
    buf[immLoOffset] = static_cast<uint8_t>(rangeImm);
    buf[immHiOffset] = 0;
    buf[vregOffset] = rangeVreg;
    PandaFileTranslator::FixOpcode(&methodLiteral, OldBytecodeInst(buf));
    EXPECT_EQ(buf[0], static_cast<uint8_t>(EcmaOpcode::WIDE_CREATEOBJECTWITHEXCLUDEDKEYS_PREF_IMM16_V8_V8));
    EXPECT_EQ(buf[1],
        static_cast<uint8_t>(static_cast<uint16_t>(EcmaOpcode::WIDE_NEWOBJRANGE_PREF_IMM16_V8) >> 8U));
    EXPECT_EQ(ReadLE16(buf + immLoOffset), rangeImm - 1U);  // imm - 1
    EXPECT_EQ(buf[vregOffset], rangeVreg + 1U);            // vreg + 1
}

// ECMA_STOBJBYNAME_PREF_ID32_V8: id32 -> id16 + ic slot, vreg moves from pc+6 to pc+4.
static void CheckStObjByNameRewrite()
{
    MethodLiteral methodLiteral(panda_file::File::EntityId(0x100));
    uint8_t buf[MAX_OLD_INST_LEN] = {0};
    constexpr size_t idLoOffset = 2;   // id32 low byte of the PREF_ID32_V8 format
    constexpr size_t idHiOffset = 3;  // id32 second byte of the PREF_ID32_V8 format
    constexpr size_t vregSrcOffset = 6;  // v8 slot of the PREF_ID32_V8 format
    constexpr size_t vregDstOffset = 4;  // v8 slot of the rewritten IMM8_ID16_V8 format
    constexpr uint8_t storeVreg = 9;
    EncodeOldInst(buf, OldBytecodeInst::Opcode::ECMA_STOBJBYNAME_PREF_ID32_V8);
    buf[idLoOffset] = 0x34;  // id = 0x1234
    buf[idHiOffset] = 0x12;
    buf[vregSrcOffset] = storeVreg;
    PandaFileTranslator::FixOpcode(&methodLiteral, OldBytecodeInst(buf));
    EXPECT_EQ(buf[0], static_cast<uint8_t>(EcmaOpcode::STOBJBYNAME_IMM8_ID16_V8));
    EXPECT_EQ(buf[1], 0x00);  // first ic slot
    EXPECT_EQ(ReadLE16(buf + idLoOffset), 0x1234U);
    EXPECT_EQ(buf[vregDstOffset], storeVreg);  // vreg moved from pc+6 to pc+4
}

// ECMA_TRYLDGLOBALBYNAME_PREF_ID32: id32 -> id16, ic slot recorded in imm8.
static void CheckTryLdGlobalByNameRewrite()
{
    MethodLiteral methodLiteral(panda_file::File::EntityId(0x100));
    uint8_t buf[MAX_OLD_INST_LEN] = {0};
    constexpr size_t idLoOffset = 2;  // id32 low byte of the PREF_ID32 format
    constexpr size_t idHiOffset = 3;  // id32 second byte of the PREF_ID32 format
    EncodeOldInst(buf, OldBytecodeInst::Opcode::ECMA_TRYLDGLOBALBYNAME_PREF_ID32);
    buf[idLoOffset] = 0x34;  // id = 0x1234
    buf[idHiOffset] = 0x12;
    PandaFileTranslator::FixOpcode(&methodLiteral, OldBytecodeInst(buf));
    EXPECT_EQ(buf[0], static_cast<uint8_t>(EcmaOpcode::TRYLDGLOBALBYNAME_IMM8_ID16));
    EXPECT_EQ(buf[1], 0x00);  // first ic slot
    EXPECT_EQ(ReadLE16(buf + idLoOffset), 0x1234U);
}

// ECMA_DEFINEFUNCDYN_PREF_ID16_IMM16_V8: imm16 is truncated to imm8 at pc+4.
static void CheckDefineFuncImmRewrite()
{
    MethodLiteral methodLiteral(panda_file::File::EntityId(0x100));
    uint8_t buf[MAX_OLD_INST_LEN] = {0};
    constexpr size_t immLoOffset = 4;  // imm16 low byte of the PREF_ID16_IMM16_V8 format
    constexpr size_t immHiOffset = 5;  // imm16 high byte of the PREF_ID16_IMM16_V8 format
    EncodeOldInst(buf, OldBytecodeInst::Opcode::ECMA_DEFINEFUNCDYN_PREF_ID16_IMM16_V8);
    buf[immLoOffset] = 0x34;  // imm = 0x1234
    buf[immHiOffset] = 0x12;
    PandaFileTranslator::FixOpcode(&methodLiteral, OldBytecodeInst(buf));
    EXPECT_EQ(buf[0], static_cast<uint8_t>(EcmaOpcode::DEFINEFUNC_IMM8_ID16_IMM8));
    EXPECT_EQ(buf[immLoOffset], 0x34);  // truncated imm8
}

// Operand rewriting of representative special cases: vreg moving, imm adjusting,
// id32 -> id16 + ic slot and imm16 -> imm8 truncation.
HWTEST_F_L0(PandaFileTranslatorTest, FixOpcode_SpecialOperandRewrites)
{
    CheckNewObjSpreadRewrite();
    CheckNewObjDynRangeRewrite();
    CheckStObjByNameRewrite();
    CheckTryLdGlobalByNameRewrite();
    CheckDefineFuncImmRewrite();
}

// UpdateICOffset allocates ic slots: 1 slot for global by name, 2 slots for
// instanceof/store by value and name, 16 bit slots for global var, none for
// non-ic opcodes.
HWTEST_F_L0(PandaFileTranslatorTest, UpdateICOffset_SlotAllocation)
{
    MethodLiteral methodLiteral(panda_file::File::EntityId(0x100));

    // 1 slot opcodes: 0 then 1.
    {
        uint8_t buf[MAX_OLD_INST_LEN] = {0};
        buf[0] = static_cast<uint8_t>(EcmaOpcode::TRYLDGLOBALBYNAME_IMM8_ID16);
        PandaFileTranslator::UpdateICOffset(&methodLiteral, buf);
        EXPECT_EQ(buf[1], 0);
        buf[0] = static_cast<uint8_t>(EcmaOpcode::TRYSTGLOBALBYNAME_IMM8_ID16);
        PandaFileTranslator::UpdateICOffset(&methodLiteral, buf);
        EXPECT_EQ(buf[1], 1);
    }

    // 2 slot opcodes: 2 then 4.
    {
        MethodLiteral methodLiteral2(panda_file::File::EntityId(0x100));
        uint8_t buf[MAX_OLD_INST_LEN] = {0};
        buf[0] = static_cast<uint8_t>(EcmaOpcode::INSTANCEOF_IMM8_V8);
        PandaFileTranslator::UpdateICOffset(&methodLiteral2, buf);
        EXPECT_EQ(buf[1], 0);
        buf[0] = static_cast<uint8_t>(EcmaOpcode::STOBJBYVALUE_IMM8_V8_V8);
        PandaFileTranslator::UpdateICOffset(&methodLiteral2, buf);
        EXPECT_EQ(buf[1], 2);
        buf[0] = static_cast<uint8_t>(EcmaOpcode::STOWNBYNAME_IMM8_ID16_V8);
        PandaFileTranslator::UpdateICOffset(&methodLiteral2, buf);
        EXPECT_EQ(buf[1], 4);
    }

    // 16 bit ic slot written via memcpy: LDGLOBALVAR/STGLOBALVAR.
    {
        MethodLiteral methodLiteral3(panda_file::File::EntityId(0x100));
        uint8_t buf[MAX_OLD_INST_LEN] = {0};
        buf[0] = static_cast<uint8_t>(EcmaOpcode::LDGLOBALVAR_IMM16_ID16);
        PandaFileTranslator::UpdateICOffset(&methodLiteral3, buf);
        EXPECT_EQ(ReadLE16(buf + 1), 0U);
        buf[0] = static_cast<uint8_t>(EcmaOpcode::STGLOBALVAR_IMM16_ID16);
        PandaFileTranslator::UpdateICOffset(&methodLiteral3, buf);
        EXPECT_EQ(ReadLE16(buf + 1), 1U);
    }

    // Non-ic opcode keeps its operand untouched.
    {
        MethodLiteral methodLiteral4(panda_file::File::EntityId(0x100));
        uint8_t buf[MAX_OLD_INST_LEN] = {0};
        buf[0] = static_cast<uint8_t>(EcmaOpcode::ADD2_IMM8_V8);
        buf[1] = 0xAA;
        PandaFileTranslator::UpdateICOffset(&methodLiteral4, buf);
        EXPECT_EQ(buf[1], 0xAA);
    }
}

// Slot allocation saturates at INVALID_IC_SLOT when the method runs out of slots.
HWTEST_F_L0(PandaFileTranslatorTest, UpdateICOffset_IcSlotOverflow)
{
    MethodLiteral methodLiteral(panda_file::File::EntityId(0x100));
    uint8_t slot = 0;
    for (int i = 0; i < 130; i++) {  // 2 slots per iteration
        uint8_t buf[MAX_OLD_INST_LEN] = {0};
        buf[0] = static_cast<uint8_t>(EcmaOpcode::INSTANCEOF_IMM8_V8);
        PandaFileTranslator::UpdateICOffset(&methodLiteral, buf);
        slot = buf[1];
        if (slot == MethodLiteral::INVALID_IC_SLOT) {
            break;
        }
    }
    EXPECT_EQ(slot, MethodLiteral::INVALID_IC_SLOT);
}

// FixInstructionId32 patches the constpool index into the immediate field of
// each old instruction format.
HWTEST_F_L0(PandaFileTranslatorTest, FixInstructionId32_AllFormats)
{
    struct IdCase {
        OldBytecodeInst::Opcode op;
        OldBytecodeInst::Format fmt;
        uint32_t index;
        uint32_t fixOrder;
        size_t offset;
        size_t width;  // 2 or 4 bytes
    };
    const IdCase cases[] = {
        { OldBytecodeInst::Opcode::LDA_STR_ID32, OldBytecodeInst::Format::ID32, 0x12345678, 0, 1, 4 },
        { OldBytecodeInst::Opcode::ECMA_DEFINEFUNCDYN_PREF_ID16_IMM16_V8,
          OldBytecodeInst::Format::PREF_ID16_IMM16_V8, 0xBEEF, 0, 2, 2 },
        { OldBytecodeInst::Opcode::ECMA_LDBIGINT_PREF_ID32, OldBytecodeInst::Format::PREF_ID32, 0x12345678, 0, 2, 4 },
        { OldBytecodeInst::Opcode::ECMA_LDSUPERBYNAME_PREF_ID32_V8,
          OldBytecodeInst::Format::PREF_ID32_V8, 0x12345678, 0, 2, 4 },
        { OldBytecodeInst::Opcode::ECMA_CREATEREGEXPWITHLITERAL_PREF_ID32_IMM8,
          OldBytecodeInst::Format::PREF_ID32_IMM8, 0x12345678, 0, 2, 4 },
        { OldBytecodeInst::Opcode::ECMA_CREATEOBJECTWITHBUFFER_PREF_IMM16,
          OldBytecodeInst::Format::PREF_IMM16, 0xBEEF, 0, 2, 2 },
        { OldBytecodeInst::Opcode::ECMA_DEFINECLASSWITHBUFFER_PREF_ID16_IMM16_IMM16_V8_V8,
          OldBytecodeInst::Format::PREF_ID16_IMM16_IMM16_V8_V8, 0xBEEF, 0, 2, 2 },
        { OldBytecodeInst::Opcode::ECMA_DEFINECLASSWITHBUFFER_PREF_ID16_IMM16_IMM16_V8_V8,
          OldBytecodeInst::Format::PREF_ID16_IMM16_IMM16_V8_V8, 0xBEEF, 1, 4, 2 },
    };
    for (const auto &tc : cases) {
        uint8_t buf[MAX_OLD_INST_LEN] = {0};
        size_t len = EncodeOldInst(buf, tc.op);
        EXPECT_LE(len, MAX_OLD_INST_LEN);
        EXPECT_EQ(OldBytecodeInst::GetFormat(tc.op), tc.fmt);

        PandaFileTranslator::FixInstructionId32(OldBytecodeInst(buf), tc.index, tc.fixOrder);

        if (tc.width == 2) {
            EXPECT_EQ(ReadLE16(buf + tc.offset), static_cast<uint16_t>(tc.index));
        } else {
            EXPECT_EQ(ReadLE32(buf + tc.offset), tc.index);
        }
    }
}

// TranslateBytecode walks an old instruction stream: string id and literal
// buffer instructions insert constpool entries and rewrite their ids, other
// opcodes fall through to FixOpcode only.
// Builds an old instruction stream: LDA_STR_ID32(id32) + CREATEOBJECTWITHBUFFER
// (imm16) + CREATEARRAYWITHBUFFER(imm16) + the six function definition opcodes +
// RETURN_DYN. Distinct non zero operands make distinct constpool keys.
static size_t BuildOldInstructionStream(uint8_t *ins)
{
    constexpr size_t oldStreamSize = 66;        // 5 + 4 + 4 + 7 + 10 + 7 * 5 + 1
    constexpr size_t strIdOffset = 1;          // id byte of the LDA_STR_ID32 format
    constexpr size_t immLoOffset = 2;           // imm16 low byte of the PREF_IMM16 format
    constexpr size_t classImmLoOffset = 4;      // literal imm16 low byte of the class format
    size_t len1 = EncodeOldInst(ins, OldBytecodeInst::Opcode::LDA_STR_ID32);  // 5 bytes
    size_t len2 = EncodeOldInst(ins + len1,
        OldBytecodeInst::Opcode::ECMA_CREATEOBJECTWITHBUFFER_PREF_IMM16);  // 4 bytes
    size_t len3 = EncodeOldInst(ins + len1 + len2,
        OldBytecodeInst::Opcode::ECMA_CREATEARRAYWITHBUFFER_PREF_IMM16);  // 4 bytes
    size_t len4 = EncodeOldInst(ins + len1 + len2 + len3,
        OldBytecodeInst::Opcode::ECMA_DEFINEMETHOD_PREF_ID16_IMM16_V8);  // 7 bytes
    size_t len5 = EncodeOldInst(ins + len1 + len2 + len3 + len4,
        OldBytecodeInst::Opcode::ECMA_DEFINECLASSWITHBUFFER_PREF_ID16_IMM16_IMM16_V8_V8);  // 10 bytes
    size_t off = len1 + len2 + len3 + len4 + len5;
    off += EncodeOldInst(ins + off, OldBytecodeInst::Opcode::ECMA_DEFINEFUNCDYN_PREF_ID16_IMM16_V8);  // 7 bytes
    off += EncodeOldInst(ins + off, OldBytecodeInst::Opcode::ECMA_DEFINENCFUNCDYN_PREF_ID16_IMM16_V8);  // 7 bytes
    off += EncodeOldInst(ins + off, OldBytecodeInst::Opcode::ECMA_DEFINEGENERATORFUNC_PREF_ID16_IMM16_V8);  // 7 bytes
    off += EncodeOldInst(ins + off, OldBytecodeInst::Opcode::ECMA_DEFINEASYNCFUNC_PREF_ID16_IMM16_V8);  // 7 bytes
    off += EncodeOldInst(ins + off,
        OldBytecodeInst::Opcode::ECMA_DEFINEASYNCGENERATORFUNC_PREF_ID16_IMM16_V8);  // 7 bytes
    off += EncodeOldInst(ins + off, OldBytecodeInst::Opcode::RETURN_DYN);  // 1 byte
    EXPECT_EQ(off, oldStreamSize);
    ins[strIdOffset] = 0x11;  // string id
    ins[len1 + immLoOffset] = 0x22;  // object literal buffer index
    ins[len1 + len2 + immLoOffset] = 0x33;  // array literal buffer index
    ins[len1 + len2 + len3 + len4 + classImmLoOffset] = 0x66;  // class literal buffer index
    return off;
}

// Checks the translated instruction stream: rewritten opcodes, patched constpool
// indexes, NOP padding and the number of inserted constpool entries. Method ids
// of the define instructions resolve out of range on the test file, so they all
// fall back to offset 0 and share one constpool entry.
static void CheckTranslatedOldInstructionStream(const uint8_t *ins, size_t total, const JSPandaFile *pf)
{
    constexpr size_t ldaStrTail0 = 3;    // first NOP padding byte of the rewritten LDA_STR_ID32
    constexpr size_t ldaStrTail1 = 4;   // second NOP padding byte
    constexpr size_t objectHead = 5;    // object literal instruction offset (5 = LDA_STR_ID32 size)
    constexpr size_t objectImmLo = 7;   // object literal imm16 low byte
    constexpr size_t arrayHead = 9;     // array literal instruction offset (9 = 5 + 4)
    constexpr size_t arrayImmLo = 11;  // array literal imm16 low byte
    constexpr uint16_t arrayConstpoolIdx = 2;  // constpool index assigned to the array literal
    // String instruction: rewritten to LDA_STR_ID16 with constpool index 0.
    EXPECT_EQ(ins[0], static_cast<uint8_t>(EcmaOpcode::LDA_STR_ID16));
    EXPECT_EQ(ReadLE16(ins + 1), 0U);
    EXPECT_EQ(ins[ldaStrTail0], static_cast<uint8_t>(EcmaOpcode::NOP));
    EXPECT_EQ(ins[ldaStrTail1], static_cast<uint8_t>(EcmaOpcode::NOP));
    // Object literal: deprecated prefix rewrite, constpool index 1 preserved in imm16.
    EXPECT_EQ(ins[objectHead], static_cast<uint8_t>(EcmaOpcode::DEPRECATED_LDLEXENV_PREF_NONE));
    EXPECT_EQ(ins[objectHead + 1],
        static_cast<uint8_t>(static_cast<uint16_t>(EcmaOpcode::DEPRECATED_CREATEOBJECTWITHBUFFER_PREF_IMM16) >> 8U));
    EXPECT_EQ(ReadLE16(ins + objectImmLo), 1U);
    // Array literal: constpool index equals the array literal entry.
    EXPECT_EQ(ins[arrayHead], static_cast<uint8_t>(EcmaOpcode::DEPRECATED_LDLEXENV_PREF_NONE));
    EXPECT_EQ(ins[arrayHead + 1],
        static_cast<uint8_t>(static_cast<uint16_t>(EcmaOpcode::DEPRECATED_CREATEARRAYWITHBUFFER_PREF_IMM16) >> 8U));
    EXPECT_EQ(ReadLE16(ins + arrayImmLo), arrayConstpoolIdx);
    // Plain return.
    EXPECT_EQ(ins[total - 1], static_cast<uint8_t>(EcmaOpcode::RETURN));
    // Five constpool entries were inserted into the file level map:
    // string(0x11) + object(0x22) + array(0x33) + method/classFunction(0, shared)
    // + classLiteral(0x66).
    EXPECT_EQ(pf->GetConstpoolMap().size(), 5U);
}

// TranslateBytecode walks an old instruction stream: string id and literal
// buffer instructions insert constpool entries and rewrite their ids, other
// opcodes fall through to FixOpcode only.
HWTEST_F_L0(PandaFileTranslatorTest, TranslateBytecode_OldInstructionStream)
{
    Parser parser;
    const char *filename = "__PandaFileTranslatorTranslateBytecode.pa";
    const uint8_t *typeDesc = utf::CStringAsMutf8("L_GLOBAL;");
    const char *data = R"(
        .function any func_main_0(any a0, any a1, any a2) {
            ldai 1
            return
        }
    )";
    auto res = parser.Parse(data);
    EXPECT_EQ(parser.ShowError().err, Error::ErrorType::ERR_NONE);
    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), CString(filename));
    const File *file = pf->GetPandaFile();
    File::EntityId classId = file->GetClassId(typeDesc);
    ClassDataAccessor cda(*file, classId);
    std::vector<File::EntityId> methodId {};
    cda.EnumerateMethods([&](panda_file::MethodDataAccessor &mda) {
        methodId.push_back(mda.GetMethodId());
    });
    ASSERT_TRUE(!methodId.empty());
    MethodLiteral *methodLiteral = new (pf->GetMethodLiterals() + 0) MethodLiteral(methodId[0]);

    uint8_t ins[MAX_OLD_INST_LEN * 10] = {0};
    size_t total = BuildOldInstructionStream(ins);

    PandaFileTranslator::TranslateBytecode(pf.get(), total, ins, methodLiteral,
                                           JSPandaFile::ENTRY_FUNCTION_NAME);

    CheckTranslatedOldInstructionStream(ins, total, pf.get());
}

// ParseConstPool materializes the prebuilt constpool map: strings are looked up
// in the string table and function entries become shared Method objects.
HWTEST_F_L0(PandaFileTranslatorTest, ParseConstPool_StringAndFunctionEntries)
{
    Parser parser;
    auto vm = thread->GetEcmaVM();
    const char *filename = "__PandaFileTranslatorParseConstPool.pa";
    const uint8_t *typeDesc = utf::CStringAsMutf8("L_GLOBAL;");
    const char *data = R"(
        .function any func_main_0(any a0, any a1, any a2) {}
        .function void foo() {}
    )";
    auto res = parser.Parse(data);
    EXPECT_EQ(parser.ShowError().err, Error::ErrorType::ERR_NONE);
    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), CString(filename));
    const File *file = pf->GetPandaFile();
    File::EntityId classId = file->GetClassId(typeDesc);
    ClassDataAccessor cda(*file, classId);
    std::vector<File::EntityId> methodId {};
    File::EntityId nameId(0);
    cda.EnumerateMethods([&](panda_file::MethodDataAccessor &mda) {
        if (methodId.empty()) {
            nameId = mda.GetNameId();
        }
        methodId.push_back(mda.GetMethodId());
    });
    ASSERT_EQ(methodId.size(), 2U);

    // Seed the file level constpool map: a real string and a method entry.
    uint32_t strIdx = pf->GetOrInsertConstantPool(ConstPoolType::STRING, nameId.GetOffset());
    uint32_t funcIdx = pf->GetOrInsertConstantPool(ConstPoolType::BASE_FUNCTION, methodId[1].GetOffset());
    EXPECT_EQ(strIdx, 0U);
    EXPECT_EQ(funcIdx, 1U);
    MethodLiteral *methodLiteral = new (pf->GetMethodLiterals() + 1) MethodLiteral(methodId[1]);
    pf->SetMethodLiteralToMap(methodLiteral);

    auto pools = PandaFileTranslator::ParseConstPool(vm, pf.get());

    JSTaggedValue strVal = pools.second->GetObjectFromCache(thread, strIdx);
    EXPECT_TRUE(strVal.IsString());
    JSTaggedValue funcVal = pools.second->GetObjectFromCache(thread, funcIdx);
    EXPECT_TRUE(funcVal.IsMethod());
}

// ParseConstPool with an empty constpool map still allocates both pools.
HWTEST_F_L0(PandaFileTranslatorTest, ParseConstPool_EmptyMap)
{
    Parser parser;
    auto vm = thread->GetEcmaVM();
    const char *filename = "__PandaFileTranslatorParseConstPoolEmpty.pa";
    const char *data = R"(
        .function any func_main_0(any a0, any a1, any a2) {}
    )";
    auto res = parser.Parse(data);
    EXPECT_EQ(parser.ShowError().err, Error::ErrorType::ERR_NONE);
    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::unique_ptr<const File> pfPtr = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), CString(filename));

    auto pools = PandaFileTranslator::ParseConstPool(vm, pf.get());

    EXPECT_TRUE(pools.first->GetJSPandaFile() == pf.get());
    EXPECT_TRUE(pools.second->GetJSPandaFile() == pf.get());
}
}  // anonymous namespace

}  // namespace panda::test

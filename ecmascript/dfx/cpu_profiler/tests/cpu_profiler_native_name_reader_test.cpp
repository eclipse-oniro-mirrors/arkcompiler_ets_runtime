/**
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

#include <cstdint>
#include <string>

#include "ecmascript/dfx/cpu_profiler/profiler_native_name_reader.h"
#include "ecmascript/dfx/cpu_profiler/raw_sample.h"
#include "ecmascript/ecma_vm.h"
#include "ecmascript/global_env.h"
#include "ecmascript/js_function.h"
#include "ecmascript/js_object.h"
#include "ecmascript/js_proxy.h"
#include "ecmascript/js_symbol.h"
#include "ecmascript/object_factory.h"
#include "ecmascript/tests/test_helper.h"

using namespace panda::ecmascript;

namespace panda::test {
class CpuProfilerNativeNameReaderTest : public testing::Test {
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

    EcmaVM* instance {nullptr};
    EcmaHandleScope* scope {nullptr};
    JSThread* thread {nullptr};
};

// Registered functions carry their name as an own flat data property; the
// reader must resolve it through the raw fast-layout scan.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, ReadsOwnNameOfRegisteredFunction)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> name = factory->NewFromASCII("napi_alpha");
    JSFunction::SetFunctionNameNoPrefix(thread, *func, name.GetTaggedValue());

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    uint32_t length = TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out));
    EXPECT_EQ(length, 10U); // 10:strlen("napi_alpha")
    EXPECT_STREQ(out, "napi_alpha");
}

// Parity with the legacy CheckAndCopy cap at FrameInfoTemp::functionName[100]:
// a name of 100 bytes or more degrades to empty, 99 bytes is kept.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, NameLengthParityWithLegacyCap)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> shortName = factory->NewFromASCII(std::string(99, 'x')); // 99:fits the legacy cap
    JSFunction::SetFunctionNameNoPrefix(thread, *func, shortName.GetTaggedValue());
    char out[RAW_NATIVE_NAME_BYTES] = {0};
    uint32_t length = TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out));
    EXPECT_EQ(length, 99U);
    EXPECT_EQ(out[98], 'x');

    JSHandle<JSFunction> longFunc = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> longName = factory->NewFromASCII(std::string(100, 'y')); // 100:legacy drop size
    JSFunction::SetFunctionNameNoPrefix(thread, *longFunc, longName.GetTaggedValue());
    length = TryReadFunctionNameSignalSafe(longFunc.GetTaggedValue(), out, sizeof(out));
    EXPECT_EQ(length, 0U);
    EXPECT_STREQ(out, "");
}

// UTF-16 names (e.g. localized napi registrations) convert to the same UTF-8
// bytes the legacy ToStdString conversion produced.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, ConvertsUtf16Name)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    const uint16_t utf16Name[] = {0x56DE, 0x8C03, 0x51FD, 0x6570}; // 4 CJK chars, not compressible
    JSHandle<EcmaString> name = factory->NewFromUtf16(utf16Name, 4); // 4:code units, not compressible to ASCII
    JSFunction::SetFunctionNameNoPrefix(thread, *func, name.GetTaggedValue());

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    uint32_t length = TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out));
    // 4 CJK code points, 3 UTF-8 bytes each.
    EXPECT_EQ(length, 12U);
    EXPECT_STREQ(out, "\xE5\x9B\x9E\xE8\xB0\x83\xE5\x87\xBD\xE6\x95\xB0");
}

// Property churn migrating the function to NameDictionary mode must not lose
// the own "name": the raw dictionary scan has to find it.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, FindsNameInDictionaryMode)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> name = factory->NewFromASCII("dict_native");
    JSFunction::SetFunctionNameNoPrefix(thread, *func, name.GetTaggedValue());
    JSHandle<JSObject> objHandle(func);
    JSObject::TransitionToDictionary(thread, objHandle);
    ASSERT_TRUE(func->GetJSHClass()->IsDictionaryMode());

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    uint32_t length = TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out));
    EXPECT_EQ(length, 11U); // 11:strlen("dict_native")
    EXPECT_STREQ(out, "dict_native");
}

// Proxy functions would need their get-trap executed (legacy did that inside
// the handler, which is unsafe by design): the reader must decline.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, RejectsProxyFunction)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> target = factory->NewJSFunction(globalEnv);
    JSHandle<JSTaggedValue> targetValue(target);
    JSHandle<JSProxy> proxy = factory->NewJSProxy(targetValue, targetValue);

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    uint32_t length = TryReadFunctionNameSignalSafe(proxy.GetTaggedValue(), out, sizeof(out));
    EXPECT_EQ(length, 0U);
}

// A dictionary-mode function without a "name" entry scans the whole table
// and yields the empty shape.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, DictionaryWithoutNameYieldsEmpty)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    JSHandle<JSObject> objHandle(func);
    JSObject::TransitionToDictionary(thread, objHandle);
    ASSERT_TRUE(func->GetJSHClass()->IsDictionaryMode());

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    uint32_t length = TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out));
    EXPECT_EQ(length, 0U);
}

// An accessor "name" migrated into dictionary mode still declines: the
// dictionary branch rejects accessors without invoking the getter.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, RejectsDictionaryAccessorName)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    JSHandle<JSFunction> getter = factory->NewJSFunction(globalEnv);
    PropertyDescriptor desc(thread, false, false, true);
    desc.SetGetter(JSHandle<JSTaggedValue>(getter));
    JSHandle<JSTaggedValue> funcValue(func);
    JSHandle<JSTaggedValue> nameKey = thread->GlobalConstants()->GetHandledNameString();
    ASSERT_TRUE(JSTaggedValue::DefinePropertyOrThrow(thread, funcValue, nameKey, desc));
    JSHandle<JSObject> objHandle(func);
    JSObject::TransitionToDictionary(thread, objHandle);
    ASSERT_TRUE(func->GetJSHClass()->IsDictionaryMode());

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    uint32_t length = TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out));
    EXPECT_EQ(length, 0U);
}

// Non-function receivers and primitives carry no capturable name.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, RejectsNonFunctionsAndPrimitives)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    char out[RAW_NATIVE_NAME_BYTES] = {0};
    EXPECT_EQ(TryReadFunctionNameSignalSafe(JSTaggedValue::Undefined(), out, sizeof(out)), 0U);
    EXPECT_EQ(TryReadFunctionNameSignalSafe(JSTaggedValue(1.5), out, sizeof(out)), 0U); // 1.5:double primitive
    JSHandle<EcmaString> str = factory->NewFromASCII("plain_string");
    EXPECT_EQ(TryReadFunctionNameSignalSafe(str.GetTaggedValue(), out, sizeof(out)), 0U);
}

// A function whose "name" own property is absent yields the empty shape.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, AbsentNameYieldsEmpty)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    uint32_t length = TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out));
    EXPECT_EQ(length, 0U);
}

// Forced-UTF16 names exercise every width of the conversion: 2-byte Latin-1
// and mixed 1+3-byte content produce the same UTF-8 bytes the legacy
// ToStdString conversion did. (Pure-ASCII UTF-16 storage is impossible: the
// factory always compresses all-ASCII input, so the 1-byte path is only
// reachable inside a mixed string.)
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, ConvertsForcedUtf16AllWidths)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    char out[RAW_NATIVE_NAME_BYTES] = {0};

    const uint16_t latin1[] = {0x00E9}; // 0x00E9:'e' with acute accent
    JSHandle<JSFunction> latinFunc = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> latinName = factory->NewFromUtf16NotCompress(latin1, 1);
    JSFunction::SetFunctionNameNoPrefix(thread, *latinFunc, latinName.GetTaggedValue());
    EXPECT_EQ(TryReadFunctionNameSignalSafe(latinFunc.GetTaggedValue(), out, sizeof(out)), 2U);
    EXPECT_STREQ(out, "\xC3\xA9");

    const uint16_t mixed[] = {'A', 0x56DE}; // 0x56DE:CJK code point
    JSHandle<JSFunction> mixedFunc = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> mixedName = factory->NewFromUtf16NotCompress(mixed, 2); // 2:code units
    JSFunction::SetFunctionNameNoPrefix(thread, *mixedFunc, mixedName.GetTaggedValue());
    EXPECT_EQ(TryReadFunctionNameSignalSafe(mixedFunc.GetTaggedValue(), out, sizeof(out)), 4U); // 1+3 bytes
    EXPECT_STREQ(out, "A\xE5\x9B\x9E");
}

// A surrogate-pair name (U+1F600) decodes to its 4-byte UTF-8 form.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, ConvertsUtf16SurrogatePair)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    const uint16_t utf16Name[] = {0xD83D, 0xDE00}; // 0xD83D 0xDE00:U+1F600 surrogate pair
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> name = factory->NewFromUtf16NotCompress(utf16Name, 2);
    JSFunction::SetFunctionNameNoPrefix(thread, *func, name.GetTaggedValue());

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    EXPECT_EQ(TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out)), 4U);
    EXPECT_STREQ(out, "\xF0\x9F\x98\x80");
}

// Unpaired surrogates (lone high, lone low, high followed by a plain unit)
// now produce the Unicode replacement character (U+FFFD, EF BF BD) via the
// debugger-safe converter — matching legacy ToStdString behavior.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, HandlesUnpairedSurrogatesWithReplacement)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    char out[RAW_NATIVE_NAME_BYTES] = {0};
    const uint16_t loneHigh[] = {0xD800};
    const uint16_t loneLow[] = {0xDC00};
    const uint16_t highPlusAscii[] = {0xD800, 'x'};

    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> loneHighName = factory->NewFromUtf16NotCompress(loneHigh, 1);
    JSFunction::SetFunctionNameNoPrefix(thread, *func, loneHighName.GetTaggedValue());
    EXPECT_EQ(TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out)), 3U);
    EXPECT_STREQ(out, "\xEF\xBF\xBD"); // U+FFBD replacement char

    JSHandle<JSFunction> lowFunc = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> loneLowName = factory->NewFromUtf16NotCompress(loneLow, 1);
    JSFunction::SetFunctionNameNoPrefix(thread, *lowFunc, loneLowName.GetTaggedValue());
    EXPECT_EQ(TryReadFunctionNameSignalSafe(lowFunc.GetTaggedValue(), out, sizeof(out)), 3U);
    EXPECT_STREQ(out, "\xEF\xBF\xBD");

    JSHandle<JSFunction> highFunc = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> highPlusAsciiName = factory->NewFromUtf16NotCompress(highPlusAscii, 2);
    JSFunction::SetFunctionNameNoPrefix(thread, *highFunc, highPlusAsciiName.GetTaggedValue());
    // U+FFFD (3 bytes) + 'x' (1 byte) = 4 bytes
    EXPECT_EQ(TryReadFunctionNameSignalSafe(highFunc.GetTaggedValue(), out, sizeof(out)), 4U);
    EXPECT_STREQ(out, "\xEF\xBF\xBDx");
}

// The conversion budget mirrors the legacy cap on the UTF-8 result: 33 CJK
// code units (99 UTF-8 bytes) are kept, 34 (102 bytes) decline, and 60 code
// units whose UTF-16 length passes the pre-check decline mid-conversion.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, Utf16NameUtf8BudgetBoundary)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    char out[RAW_NATIVE_NAME_BYTES] = {0};

    uint16_t fits[33]; // 33 code units * 3 bytes = 99 UTF-8 bytes: fits
    uint16_t overflows[34]; // 34 code units * 3 bytes = 102 UTF-8 bytes: declines
    uint16_t preCheck[60]; // 60 units pass the length pre-check but expand to 180 bytes
    for (uint32_t i = 0; i < 60; i++) { // 60:longest case
        if (i < 33) {
            fits[i] = 0x56DE; // 0x56DE:CJK code point
        }
        if (i < 34) {
            overflows[i] = 0x56DE;
        }
        preCheck[i] = 0x56DE;
    }
    JSHandle<JSFunction> fitsFunc = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> fitsName = factory->NewFromUtf16NotCompress(fits, 33);
    JSFunction::SetFunctionNameNoPrefix(thread, *fitsFunc, fitsName.GetTaggedValue());
    EXPECT_EQ(TryReadFunctionNameSignalSafe(fitsFunc.GetTaggedValue(), out, sizeof(out)), 99U);
    EXPECT_EQ(out[98], static_cast<char>(0x9E)); // last byte of the 33rd CJK char

    JSHandle<JSFunction> overFunc = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> overName = factory->NewFromUtf16NotCompress(overflows, 34);
    JSFunction::SetFunctionNameNoPrefix(thread, *overFunc, overName.GetTaggedValue());
    EXPECT_EQ(TryReadFunctionNameSignalSafe(overFunc.GetTaggedValue(), out, sizeof(out)), 0U);

    JSHandle<JSFunction> preFunc = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> preName = factory->NewFromUtf16NotCompress(preCheck, 60);
    JSFunction::SetFunctionNameNoPrefix(thread, *preFunc, preName.GetTaggedValue());
    EXPECT_EQ(TryReadFunctionNameSignalSafe(preFunc.GetTaggedValue(), out, sizeof(out)), 0U);
}

// Property pads fill the in-object slots first, so "name" lands in the
// properties array while the layout stays in fast mode: the out-of-object
// value load must still resolve it.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, ReadsNameFromPropertiesArray)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    JSHandle<JSTaggedValue> funcValue(func);
    for (int i = 0; i < 12; i++) { // 12:pads exhaust the in-object slots
        // 4:even pads are 4 chars (byte mismatch), odd pads differ in length
        std::string padKey = (i % 2 == 0) ? ("p" + std::to_string(100 + i)) : ("pad_" + std::to_string(i));
        JSHandle<EcmaString> keyStr = factory->NewFromASCII(padKey);
        JSHandle<JSTaggedValue> key(keyStr);
        JSHandle<JSTaggedValue> value(thread, JSTaggedValue(i));
        ASSERT_TRUE(JSTaggedValue::SetProperty(thread, funcValue, key, value));
    }
    JSHandle<EcmaString> name = factory->NewFromASCII("array_native");
    JSFunction::SetFunctionNameNoPrefix(thread, *func, name.GetTaggedValue());
    ASSERT_FALSE(func->GetJSHClass()->IsDictionaryMode());

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    uint32_t length = TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out));
    EXPECT_EQ(length, 12U); // 12:strlen("array_native")
    EXPECT_STREQ(out, "array_native");
}

// A symbol-keyed own property is skipped by the scan (non-string key): the
// string name defined after it is still found.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, ScansPastNonStringKeys)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    JSHandle<JSSymbol> symbol = factory->NewJSSymbol();
    JSHandle<JSTaggedValue> symbolKey(symbol);
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> funcValue(func);
    ASSERT_TRUE(JSTaggedValue::SetProperty(thread, funcValue, symbolKey, value));
    JSHandle<EcmaString> name = factory->NewFromASCII("sym_native");
    JSFunction::SetFunctionNameNoPrefix(thread, *func, name.GetTaggedValue());

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    uint32_t length = TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out));
    EXPECT_EQ(length, 10U); // 10:strlen("sym_native")
    EXPECT_STREQ(out, "sym_native");
}

// A user-installed accessor on "name" would require the getter executed
// inside the signal handler (the legacy hazard): the reader must decline.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, RejectsAccessorName)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    JSHandle<JSFunction> getter = factory->NewJSFunction(globalEnv);
    PropertyDescriptor desc(thread, false, false, true);
    desc.SetGetter(JSHandle<JSTaggedValue>(getter));
    JSHandle<JSTaggedValue> funcValue(func);
    JSHandle<JSTaggedValue> nameKey = thread->GlobalConstants()->GetHandledNameString();
    ASSERT_TRUE(JSTaggedValue::DefinePropertyOrThrow(thread, funcValue, nameKey, desc));

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    uint32_t length = TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out));
    EXPECT_EQ(length, 0U);
    EXPECT_STREQ(out, "");
}

// An output buffer without room for a character plus the terminator
// declines immediately.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, DeclinesOnTinyOutputBuffer)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    JSHandle<EcmaString> name = factory->NewFromASCII("tiny");
    JSFunction::SetFunctionNameNoPrefix(thread, *func, name.GetTaggedValue());

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    EXPECT_EQ(TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, 0U), 0U);
    EXPECT_EQ(TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, 1U), 0U);
    EXPECT_STREQ(out, "");
}

// A dictionary grown past the bounded scan limit (maxDictScan) declines
// instead of scanning an unbounded table from the signal handler.
HWTEST_F_L0(CpuProfilerNativeNameReaderTest, DeclinesOversizedDictionary)
{
    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<JSFunction> func = factory->NewJSFunction(globalEnv);
    JSHandle<JSTaggedValue> funcValue(func);
    for (int i = 0; i < 800; i++) { // 800:pads push the dict capacity past the scan bound
        JSHandle<EcmaString> keyStr = factory->NewFromASCII("pad_" + std::to_string(i));
        JSHandle<JSTaggedValue> key(keyStr);
        JSHandle<JSTaggedValue> value(thread, JSTaggedValue(i));
        ASSERT_TRUE(JSTaggedValue::SetProperty(thread, funcValue, key, value));
    }
    JSHandle<EcmaString> name = factory->NewFromASCII("huge_dict");
    JSFunction::SetFunctionNameNoPrefix(thread, *func, name.GetTaggedValue());
    JSHandle<JSObject> objHandle(func);
    JSObject::TransitionToDictionary(thread, objHandle);
    ASSERT_TRUE(func->GetJSHClass()->IsDictionaryMode());

    char out[RAW_NATIVE_NAME_BYTES] = {0};
    uint32_t length = TryReadFunctionNameSignalSafe(func.GetTaggedValue(), out, sizeof(out));
    EXPECT_EQ(length, 0U);
}
} // namespace panda::test

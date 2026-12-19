/*
* Copyright (c) 2025 Huawei Device Co., Ltd.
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

#include "ecmascript/base/json_helper.h"
#include "ecmascript/base/json_stringifier.h"
#include "ecmascript/tests/test_helper.h"

#include <string>

using namespace panda::ecmascript;
using namespace panda::ecmascript::base;

namespace panda::test {
class JsonHelperTest : public BaseTestWithScope<false> {
};

#if ENABLE_LATEST_OPTIMIZATION
/**
 * @tc.name: IsFastValueToQuotedString
 * @tc.desc: Check basic Ascii characters
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JsonHelperTest, IsFastValueToQuotedString_001)
{
    common::Span<const uint8_t> sp1(reinterpret_cast<const uint8_t*>("Hello World"), 11);
    common::Span<const uint8_t> sp2(reinterpret_cast<const uint8_t*>("0123456789"), 10);
    common::Span<const uint8_t> sp3(reinterpret_cast<const uint8_t*>("!#$%&'()*+,-./:;=?@[]^_`{|}~"), 28);
    EXPECT_TRUE(JsonHelper::IsFastValueToQuotedString(sp1));
    EXPECT_TRUE(JsonHelper::IsFastValueToQuotedString(sp2));
    EXPECT_TRUE(JsonHelper::IsFastValueToQuotedString(sp3));
}

/**
 * @tc.name: IsFastValueToQuotedString
 * @tc.desc: Check Ascii characters need to escape, including Control characters
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JsonHelperTest, IsFastValueToQuotedString_002)
{
    common::Span<const uint8_t> sp1(reinterpret_cast<const uint8_t*>("\""), 1);
    common::Span<const uint8_t> sp2(reinterpret_cast<const uint8_t*>("\\"), 1);
    common::Span<const uint8_t> sp3(reinterpret_cast<const uint8_t*>("\b"), 1);
    common::Span<const uint8_t> sp4(reinterpret_cast<const uint8_t*>("\f"), 1);
    common::Span<const uint8_t> sp5(reinterpret_cast<const uint8_t*>("\n"), 1);
    common::Span<const uint8_t> sp6(reinterpret_cast<const uint8_t*>("\r"), 1);
    common::Span<const uint8_t> sp7(reinterpret_cast<const uint8_t*>("\t"), 1);
    EXPECT_FALSE(JsonHelper::IsFastValueToQuotedString(sp1));
    EXPECT_FALSE(JsonHelper::IsFastValueToQuotedString(sp2));
    EXPECT_FALSE(JsonHelper::IsFastValueToQuotedString(sp3));
    EXPECT_FALSE(JsonHelper::IsFastValueToQuotedString(sp4));
    EXPECT_FALSE(JsonHelper::IsFastValueToQuotedString(sp5));
    EXPECT_FALSE(JsonHelper::IsFastValueToQuotedString(sp6));
    EXPECT_FALSE(JsonHelper::IsFastValueToQuotedString(sp7));


    for (uint8_t c = 0; c < 32; c++) {
        EXPECT_FALSE(JsonHelper::IsFastValueToQuotedString(
          common::Span<const uint8_t>(reinterpret_cast<const uint8_t*>(&c), 1)));
    }
}

/**
 * @tc.name: IsFastValueToQuotedString
 * @tc.desc: Check mixed content
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JsonHelperTest, IsFastValueToQuotedString_003)
{
    common::Span<const uint8_t> sp1(reinterpret_cast<const uint8_t*>("Hello\nWorld"), 11);
    common::Span<const uint8_t> sp2(reinterpret_cast<const uint8_t*>("Test\"Quote"), 10);
    common::Span<const uint8_t> sp3(reinterpret_cast<const uint8_t*>("Test\\BackSlash"), 14);

    EXPECT_FALSE(JsonHelper::IsFastValueToQuotedString(sp1));
    EXPECT_FALSE(JsonHelper::IsFastValueToQuotedString(sp2));
    EXPECT_FALSE(JsonHelper::IsFastValueToQuotedString(sp3));
}

/**
 * @tc.name: AnonymizeJsonString_Utf8_001
 * @tc.desc: Test anonymizing UTF8 string content with position and width boundaries
 * @tc.type: FUNC
 */
HWTEST_F_L0(JsonHelperTest, AnonymizeJsonString_Utf8_001)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> str1(factory->NewFromASCII("a1b2c3"));
    auto res1 = JsonHelper::AnonymizeJsonString(thread, str1, 2, 2);
    EXPECT_EQ(res1.first, "a*b*");
    EXPECT_EQ(res1.second, 2U);

    JSHandle<JSTaggedValue> str2(factory->NewFromASCII("ab{cd}"));
    auto res2 = JsonHelper::AnonymizeJsonString(thread, str2, 3, 6);
    EXPECT_EQ(res2.first, "a*{c*}");
    EXPECT_EQ(res2.second, 3U);

    JSHandle<JSTaggedValue> str3(factory->NewFromASCII("abcdef"));
    auto res3 = JsonHelper::AnonymizeJsonString(thread, str3, 5, 10);
    EXPECT_EQ(res3.first, "a*c*e*");
    EXPECT_EQ(res3.second, 5U);

    JSHandle<JSTaggedValue> emptyStr = thread->GlobalConstants()->GetHandledEmptyString();
    auto res4 = JsonHelper::AnonymizeJsonString(thread, emptyStr, 0, 4);
    EXPECT_EQ(res4.first, "");
    EXPECT_EQ(res4.second, 0U);
}

/**
 * @tc.name: AnonymizeJsonString_Utf16_001
 * @tc.desc: Test anonymizing UTF16 strings and surrogate pair handling
 * @tc.type: FUNC
 */
HWTEST_F_L0(JsonHelperTest, AnonymizeJsonString_Utf16_001)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();

    const uint16_t data1[] = {u'a', 0x4E2D, u'b', u'c'};
    auto res1 = JsonHelper::AnonymizeJsonStringUtf16(data1, 4, 2, 2);
    EXPECT_EQ(res1.first, "a*b*");
    EXPECT_EQ(res1.second, 2U);

    // Surrogate pair in prefix should be consumed together.
    const uint16_t data2[] = {0xD83D, 0xDE00, u'a', u'b'};
    auto res2 = JsonHelper::AnonymizeJsonStringUtf16(data2, 4, 2, 2);
    EXPECT_EQ(res2.first, "\xF0\x9F\x98\x80*b");
    EXPECT_EQ(res2.second, 1U);

    // Position on low surrogate should move back to the high surrogate.
    const uint16_t data3[] = {0xD83D, 0xDE00, u'x', u'y'};
    auto res3 = JsonHelper::AnonymizeJsonStringUtf16(data3, 4, 1, 1);
    EXPECT_EQ(res3.first, "\xF0\x9F\x98\x80");
    EXPECT_EQ(res3.second, 0U);

    // UTF16 JS string path through AnonymizeJsonString.
    const uint16_t utf16Data[] = {u'a', u'b', 0x4E2D, u'c', u'd'};
    JSHandle<JSTaggedValue> utf16Str(factory->NewFromUtf16(utf16Data, 5));
    auto res4 = JsonHelper::AnonymizeJsonString(thread, utf16Str, 2, 2);
    EXPECT_EQ(res4.first, "a*中*");
    EXPECT_EQ(res4.second, 2U);
}

/**
 * @tc.name: AppendValueToQuotedString_Utf8_001
 * @tc.desc: Test escaping of all special UTF8 characters and empty span fast path
 * @tc.type: FUNC
 */
HWTEST_F_L0(JsonHelperTest, AppendValueToQuotedString_Utf8_001)
{
    std::string raw;
    raw.push_back('\0');
    raw.push_back('\x01');
    raw.push_back('\b');
    raw.push_back('\t');
    raw.push_back('\n');
    raw.push_back('\f');
    raw.push_back('\r');
    raw += "\"\\<>&A";
    std::string expected = "\"\\u0000\\u0001\\b\\t\\n\\f\\r\\\"\\\\<>&A\"";

    JsonStringifier::FastStringBuilder<uint8_t> builder;
    bool isFast = JsonHelper::AppendValueToQuotedString(
        common::Span<const uint8_t>(reinterpret_cast<const uint8_t *>(raw.data()), raw.size()), builder);
    EXPECT_FALSE(isFast);
    std::string result(reinterpret_cast<const char *>(builder.GetBuffer()), builder.GetLength());
    EXPECT_EQ(result, expected);

    JsonStringifier::FastStringBuilder<uint8_t> emptyBuilder;
    bool emptyFast = JsonHelper::AppendValueToQuotedString(
        common::Span<const uint8_t>(reinterpret_cast<const uint8_t *>(""), static_cast<size_t>(0)), emptyBuilder);
    EXPECT_TRUE(emptyFast);
    std::string emptyResult(reinterpret_cast<const char *>(emptyBuilder.GetBuffer()), emptyBuilder.GetLength());
    EXPECT_EQ(emptyResult, "\"\"");
}

/**
 * @tc.name: AppendValueToQuotedString_Utf16_001
 * @tc.desc: Test escaping of UTF16 control chars, surrogate pairs and lone surrogates
 * @tc.type: FUNC
 */
HWTEST_F_L0(JsonHelperTest, AppendValueToQuotedString_Utf16_001)
{
    const uint16_t data[] = {u'A', 0x0001, 0x0008, 0x001F, u'"', u'\\',
                             0xD83D, 0xDE00, 0xD800, 0x4E2D};
    std::u16string expected;
    expected.push_back(u'"');
    expected.push_back(u'A');
    expected += u"\\u0001";
    expected += u"\\b";
    expected += u"\\u001f";
    expected += u"\\\"";
    expected += u"\\\\";
    expected.push_back(0xD83D);
    expected.push_back(0xDE00);
    expected += u"\\ud800";
    expected.push_back(0x4E2D);
    expected.push_back(u'"');

    JsonStringifier::FastStringBuilder<uint16_t> builder;
    bool isFast = JsonHelper::AppendValueToQuotedString(
        common::Span<const uint16_t>(data, sizeof(data) / sizeof(data[0])), builder);
    EXPECT_FALSE(isFast);
    EXPECT_EQ(builder.GetLength(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(builder.GetBuffer()[i], expected[i]);
    }
}

/**
 * @tc.name: IsFastValueToQuotedString_004
 * @tc.desc: Test empty span and boundary characters around control/quote range
 * @tc.type: FUNC
 */
HWTEST_F_L0(JsonHelperTest, IsFastValueToQuotedString_004)
{
    common::Span<const uint8_t> emptySpan(reinterpret_cast<const uint8_t *>(""), static_cast<size_t>(0));
    const uint8_t boundary[] = {0x20, 0x21, 0x23, 0x7F, 0x80, 0xFF};
    const uint8_t control[] = {0x1F};
    EXPECT_TRUE(JsonHelper::IsFastValueToQuotedString(emptySpan));
    EXPECT_TRUE(JsonHelper::IsFastValueToQuotedString(
        common::Span<const uint8_t>(boundary, sizeof(boundary))));
    EXPECT_FALSE(JsonHelper::IsFastValueToQuotedString(
        common::Span<const uint8_t>(control, sizeof(control))));
}

HWTEST_F_L0(JsonHelperTest, AppendValueToQuotedString_LongSimd_001)
{
    std::string longSafe(40, 'a');
    JsonStringifier::FastStringBuilder<uint8_t> builder1;
    EXPECT_TRUE(JsonHelper::AppendValueToQuotedString(
        common::Span<const uint8_t>(reinterpret_cast<const uint8_t *>(longSafe.data()), longSafe.size()), builder1));
    std::string expected1 = "\"" + longSafe + "\"";
    EXPECT_EQ(std::string(reinterpret_cast<const char *>(builder1.GetBuffer()), builder1.GetLength()), expected1);

    std::string longWithEscape = std::string(24, 'b') + "\"" + std::string(20, 'c');
    JsonStringifier::FastStringBuilder<uint8_t> builder2;
    EXPECT_FALSE(JsonHelper::AppendValueToQuotedString(
        common::Span<const uint8_t>(reinterpret_cast<const uint8_t *>(longWithEscape.data()), longWithEscape.size()),
        builder2));
    std::string result2(reinterpret_cast<const char *>(builder2.GetBuffer()), builder2.GetLength());
    EXPECT_EQ(result2, "\"" + std::string(24, 'b') + "\\\"" + std::string(20, 'c') + "\"");

    const uint16_t longUtf16[] = {
        u'a', u'b', u'c', u'd', u'e', u'f', u'g', u'h',
        u'i', u'j', u'k', u'l', u'm', u'n', u'o', u'p',
        0x4E2D, u'q', u'r', u's'
    };
    JsonStringifier::FastStringBuilder<uint16_t> builder3;
    EXPECT_FALSE(JsonHelper::AppendValueToQuotedString(
        common::Span<const uint16_t>(longUtf16, sizeof(longUtf16) / sizeof(longUtf16[0])), builder3));
    std::u16string expected3 = u"\"abcdefghijklmnop中qrs\"";
    std::u16string result3(reinterpret_cast<const char16_t *>(builder3.GetBuffer()), builder3.GetLength());
    EXPECT_EQ(result3, expected3);
}

HWTEST_F_L0(JsonHelperTest, AnonymizeJsonString_Utf16Long_001)
{
    std::u16string longText;
    for (uint32_t i = 0; i < 20; i++) {
        longText.push_back(static_cast<char16_t>(u'a' + (i % 26)));
    }
    longText.push_back(0xD83D);
    longText.push_back(0xDE00);
    longText.push_back(u'z');
    auto res = JsonHelper::AnonymizeJsonStringUtf16(
        reinterpret_cast<const uint16_t *>(longText.data()), longText.size(), 5, 10);
    EXPECT_FALSE(res.first.empty());
    EXPECT_GT(res.second, 0U);

    auto resStart = JsonHelper::AnonymizeJsonStringUtf16(
        reinterpret_cast<const uint16_t *>(longText.data()), longText.size(), 0, 4);
    EXPECT_FALSE(resStart.first.empty());
}
#endif
}

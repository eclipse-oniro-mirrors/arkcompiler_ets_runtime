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

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "accesstoken_kit.h"
#include "ecmascript/jit/jit.h"
#include "ecmascript/tests/test_helper.h"
#include "jit_buffer_integrity.h"
#include "token_setproc.h"

namespace {
namespace AccessToken = OHOS::Security::AccessToken;

constexpr AccessToken::AccessTokenID APP_TOKEN_ID = 0x20123456;
constexpr uint64_t FULL_APP_TOKEN_ID = 0x100000000ULL | APP_TOKEN_ID;
const std::vector<std::string> JIT_PERMISSIONS = {
    "ohos.permission.kernel.ALLOW_EXECUTABLE_FORT_MEMORY",
    "ohos.permission.kernel.ALLOW_EXECUTABLE_FORT_MEMORY_FOR_ARKTS",
};

struct PermissionQuery {
    uint64_t selfToken = FULL_APP_TOKEN_ID;
    int result = AccessToken::RET_SUCCESS;
    std::vector<int32_t> states;
    int calls = 0;
};

PermissionQuery g_query;
}  // namespace

extern "C" uint64_t GetSelfTokenID(void)
{
    return g_query.selfToken;
}

int AccessToken::AccessTokenKit::VerifyAccessToken(AccessToken::AccessTokenID tokenId,
    const std::vector<std::string> &permissions, std::vector<int32_t> &states, bool crossIpc)
{
    ++g_query.calls;
    EXPECT_EQ(tokenId, APP_TOKEN_ID);
    EXPECT_EQ(permissions, JIT_PERMISSIONS);
    EXPECT_FALSE(crossIpc);
    states = g_query.states;
    return g_query.result;
}

// Map the test function to the symbol expected by the linker's --wrap option.
extern "C" bool HasJitFortAclForTest() asm(JIT_FORT_ACL_TEST_WRAPPER);

extern "C" bool HasJitFortAclForTest()
{
    return true;
}

namespace panda::test {
using ecmascript::Jit;

class JitAccessTokenTest : public testing::Test {};

HWTEST_F_L0(JitAccessTokenTest, PostForkRequiresBothFortPermissions)
{
    if (!OHOS::Security::CodeSign::IsSupportJitCodeSigner()) {
        GTEST_SKIP() << "The application JIT path requires PAC support";
    }

    JSRuntimeOptions options;
    // Test the application gate without starting a compiler or allocating executable memory.
    options.SetEnableAsmInterpreter(false);
    options.SetEnableJIT(false);
    options.SetEnableBaselineJIT(false);
    std::unique_ptr<EcmaVM, decltype(&JSNApi::DestroyJSVM)> vm(JSNApi::CreateEcmaVM(options), JSNApi::DestroyJSVM);
    ASSERT_NE(vm, nullptr);

    constexpr auto validToken = FULL_APP_TOKEN_ID;
    constexpr auto success = AccessToken::RET_SUCCESS;
    constexpr auto granted = AccessToken::PERMISSION_GRANTED;
    constexpr auto denied = AccessToken::PERMISSION_DENIED;
    const struct {
        const char *name;
        PermissionQuery query;
        bool expected;
    } cases[] = {
        {"both granted", {validToken, success, {granted, granted}}, true},
        {"generic FORT denied", {validToken, success, {denied, granted}}, false},
        {"ArkTS FORT denied", {validToken, success, {granted, denied}}, false},
        {"both denied", {validToken, success, {denied, denied}}, false},
        {"invalid token", {AccessToken::INVALID_TOKENID, success, {granted, granted}}, false},
        {"query failed", {validToken, AccessToken::RET_FAILED, {granted, granted}}, false},
        {"empty result", {validToken, success, {}}, false},
        {"one result", {validToken, success, {granted}}, false},
        {"extra result", {validToken, success, {granted, granted, granted}}, false},
    };

    for (const auto &test : cases) {
        SCOPED_TRACE(test.name);
        g_query = test.query;
        vm->GetJSOptions().SetEnableAPPJIT(false);
        Jit jit;
        jit.SetJitEnablePostFork(vm.get(), "com.example.arktsjitpermissiontest");
        EXPECT_EQ(vm->GetJSOptions().IsEnableAPPJIT(), test.expected);
        EXPECT_EQ(g_query.calls, test.query.selfToken == AccessToken::INVALID_TOKENID ? 0 : 1);
    }
}
}  // namespace panda::test

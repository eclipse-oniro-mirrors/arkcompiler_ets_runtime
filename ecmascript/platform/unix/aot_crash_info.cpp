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

#include "ecmascript/ohos/ohos_constants.h"
#include "ecmascript/ohos/aot_runtime_info.h"
#include "ecmascript/pgo_profiler/pgo_profiler_manager.h"
#include "ecmascript/platform/aot_crash_info.h"
#include "ecmascript/platform/file.h"
#if defined(PANDA_TARGET_OHOS) && !defined(STANDALONE_MODE)
#include <atomic>
#include <mutex>
#include <string_view>
#include <vector>
#include "ecmascript/platform/signal_manager.h"
#ifndef EXCLUDE_JIT
#include "ecmascript/jit/jit.h"
#endif
#endif
#if (defined(PANDA_TARGET_OHOS) && !defined(STANDALONE_MODE)) || defined(ENABLE_OHOS_PARAMETER)
#include "parameters.h"
#endif

namespace panda::ecmascript {
namespace {
constexpr const char *const AOT_BUILD_COUNT_DISABLE = "ark.aot.build.count.disable";

bool GetAotBuildCountDisable()
{
#ifdef ENABLE_OHOS_PARAMETER
    return OHOS::system::GetBoolParameter(AOT_BUILD_COUNT_DISABLE, false);
#endif
    return false;
}

bool IsAotCompileSuccessOnce(const std::string &pgoRealPath)
{
    if (GetAotBuildCountDisable()) {
        return false;
    }
    int count = ohos::AotRuntimeInfo::GetInstance().GetCompileCountByType(
        ohos::RuntimeInfoType::AOT_BUILD, pgoRealPath);
    return count > 0;
}
}  // namespace

#if defined(PANDA_TARGET_OHOS) && !defined(STANDALONE_MODE)
namespace {
constexpr std::string_view COMPILER_ESCAPE_WORD = "escape\n";

std::atomic<bool> g_escapeHandlerArmed {false};
std::atomic<bool> g_escapeWriteAttempted {false};

bool IsAnyCompilerEnabled()
{
    bool enabled = false;
#ifndef EXCLUDE_JIT
    enabled = enabled || Jit::GetInstance()->IsEnableFastJit() || Jit::GetInstance()->IsEnableBaselineJit();
#endif
#ifndef EXCLUDE_PGO
    enabled = enabled || pgo::PGOProfilerManager::GetInstance()->IsEnable();
#endif
    return enabled;
}

// async-signal-safe: no malloc/locks/stdio/logging, never claims the signal
bool CppCrashEscapeSigchainHandler([[maybe_unused]] int signo, [[maybe_unused]] void *info,
    [[maybe_unused]] void *ucontext)
{
    if (!g_escapeHandlerArmed.load(std::memory_order_acquire)) {
        return false;
    }
    bool expected = false;
    if (!g_escapeWriteAttempted.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        return false;
    }
    PosixFile<true> escapeFile(ohos::OhosConstants::COMPILER_ESCAPE_FILE_PATH, "w");
    if (escapeFile.IsValid()) {
        (void)escapeFile.Write(COMPILER_ESCAPE_WORD.data(), COMPILER_ESCAPE_WORD.size());
    }
    return false;
}
}  // namespace
#endif

void RegisterCppCrashEscapeHandler()
{
#if defined(PANDA_TARGET_OHOS) && !defined(STANDALONE_MODE)
    static std::once_flag flag;
    std::call_once(flag, []() {
        if (!IsAnyCompilerEnabled()) {
            return;
        }
        // escape marker already exists: escape was triggered before, no need to register
        if (AotCrashInfo::IsJitEscape()) {
            return;
        }
        std::vector<int> crashSignals {
#ifdef SIGSEGV
            SIGSEGV,
#endif
#ifdef SIGBUS
            SIGBUS,
#endif
#ifdef SIGILL
            SIGILL,
#endif
#ifdef SIGABRT
            SIGABRT,
#endif
#ifdef SIGFPE
            SIGFPE,
#endif
#ifdef SIGTRAP
            SIGTRAP,
#endif
#ifdef SIGSTKFLT
            SIGSTKFLT,
#endif
        };
        if (crashSignals.empty()) {
            return;
        }
        DECL_SIGCHAIN_ACTION(action);
        if (!SignalManager::InitSigchainAction(action, crashSignals, CppCrashEscapeSigchainHandler)) {
            return;
        }
        for (auto signo : crashSignals) {
            SignalManager::GetSignalManager(signo).AddSpecialHandler(action);
        }
        g_escapeHandlerArmed.store(true, std::memory_order_release);
    });
#endif
}

bool AotCrashInfo::IsAotEscapedOrNotInEnableList(EcmaVM *vm, const std::string &bundleName) const
{
    if (!vm->GetJSOptions().WasAOTOutputFileSet() &&
        !ohos::EnableAotJitListHelper::GetInstance()->IsEnableAot(bundleName)) {
        LOG_ECMA(INFO) << "Stop load AOT because it's not in enable list";
        return true;
    }
    if (IsAotEscaped()) {
        LOG_ECMA(INFO) << "Stop load AOT because there are more crashes";
        return true;
    }
    return false;
}

bool AotCrashInfo::IsAotEscapedOrCompiledOnce(AotCompilerPreprocessor &cPreprocessor, int32_t &ret) const
{
    if (!cPreprocessor.GetMainPkgArgs()) {
        return false;
    }
    std::string pgoRealPath = cPreprocessor.GetMainPkgArgs()->GetPgoDir();
    pgoRealPath.append(ohos::OhosConstants::PATH_SEPARATOR);
    pgoRealPath.append(ohos::OhosConstants::COMPILER_ESCAPE_FILE_NAME);
    if (IsAotCompileSuccessOnce(pgoRealPath)) {
        ret = 0;
        LOG_ECMA(INFO) << "Aot has compile success once or escaped.";
        return true;
    }
    if (IsAotEscaped(pgoRealPath)) {
        ret = -1;
        LOG_ECMA(INFO) << "Aot has escaped";
        return true;
    }
    return false;
}

void AotCrashInfo::SetOptionPGOProfiler(JSRuntimeOptions *options, const std::string &bundleName) const
{
#ifdef ENABLE_OHOS_PARAMETER
    if (ohos::EnableAotJitListHelper::GetInstance()->IsEnableAot(bundleName)) {
        options->SetEnablePGOProfiler(true);
        if (options->GetAOTHasException() || ecmascript::AnFileDataManager::GetInstance()->IsEnable()
            || IsAotEscaped()) {
            options->SetEnablePGOProfiler(false);
#ifndef EXCLUDE_PGO
            pgo::PGOProfilerManager::GetInstance()->SetDisablePGO(true);
#endif
            LOG_ECMA(INFO) << "Aot has compile success once or escaped.";
        }
    }
#endif
    (void)options;
    (void)bundleName;
}

bool AotCrashInfo::IsAotEscaped(const std::string &pgoRealPath)
{
    if (AotCrashInfo::GetAotEscapeDisable()) {
        return false;
    }
    std::string filePath = std::string(ohos::OhosConstants::SANDBOX_ARK_PROFILE_PATH)
        + std::string(ohos::OhosConstants::PATH_SEPARATOR)
        + std::string(ohos::OhosConstants::COMPILER_ESCAPE_FILE_NAME);
    return FileExist(filePath.c_str());
}

bool AotCrashInfo::IsJitEscape()
{
    return FileExist(ohos::OhosConstants::COMPILER_ESCAPE_FILE_PATH);
}

bool AotCrashInfo::GetAotEscapeDisable()
{
#if defined(PANDA_TARGET_OHOS) && !defined(STANDALONE_MODE)
        return OHOS::system::GetBoolParameter(AOT_ESCAPE_DISABLE, false);
#endif
        return false;
}

std::string AotCrashInfo::GetSandBoxPath()
{
    return ohos::OhosConstants::SANDBOX_ARK_PROFILE_PATH;
}

int AotCrashInfo::GetAotCrashCount()
{
    return AOT_CRASH_COUNT;
}

int AotCrashInfo::GetJitCrashCount()
{
    return JIT_CRASH_COUNT;
}

int AotCrashInfo::GetJsCrashCount()
{
    return JS_CRASH_COUNT;
}

int AotCrashInfo::GetOthersCrashCount()
{
    return OTHERS_CRASH_COUNT;
}

}  // namespace panda::ecmascript

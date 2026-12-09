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

#include "ecmascript/arksteed/arksteed_compiler.h"
#include "ecmascript/compiler/jit_compiler.h"

namespace panda::ecmascript::kungfu {
namespace {
bool IsArkSteedTask(JitTask* jitTask)
{
    if (jitTask == nullptr) {
        return false;
    }
    if (!jitTask->GetCompilerTier().IsArkSteed()) {
        LOG_JIT(ERROR) << "This optimizer supports only ArkSteed JIT tasks";
        return false;
    }
    return true;
}
} // namespace

// Keep the generic JIT ABI used by JitResources, without rooting the legacy compiler.
void InitJitCompiler(JSRuntimeOptions options)
{
    if (options.IsEnableBaselineJIT()
        || (options.IsEnableJIT() && options.GetCompilerJitBackend() != JitBackend::ARKSTEED)) {
        LOG_JIT(ERROR) << "This optimizer supports only ArkSteed JIT; legacy and baseline JIT are unavailable";
        return;
    }
    if (options.IsEnableJIT()) {
        arksteed::InitArkSteedCompiler(options);
    }
}

void* CreateJitCompilerTask(JitTask* jitTask)
{
    if (!IsArkSteedTask(jitTask)) {
        return nullptr;
    }
    return arksteed::CreateArkSteedCompilerTask(static_cast<arksteed::ArkSteedTask*>(jitTask));
}

bool JitCompile(void* compilerTask, JitTask* jitTask)
{
    if (compilerTask == nullptr || !IsArkSteedTask(jitTask)) {
        return false;
    }
    return arksteed::ArkSteedCompile(compilerTask, static_cast<arksteed::ArkSteedTask*>(jitTask));
}

bool JitFinalize(void* compilerTask, JitTask* jitTask)
{
    if (compilerTask == nullptr || !IsArkSteedTask(jitTask)) {
        return false;
    }
    return arksteed::ArkSteedFinalize(compilerTask, static_cast<arksteed::ArkSteedTask*>(jitTask));
}

void DeleteJitCompilerTask(void* compilerTask, bool isArkSteed)
{
    if (compilerTask == nullptr) {
        return;
    }
    if (!isArkSteed) {
        LOG_JIT(ERROR) << "This optimizer supports only ArkSteed JIT tasks";
        return;
    }
    arksteed::DeleteArkSteedCompilerTask(compilerTask);
}
} // namespace panda::ecmascript::kungfu

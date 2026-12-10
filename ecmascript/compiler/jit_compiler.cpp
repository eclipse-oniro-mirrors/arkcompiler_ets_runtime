/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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


#include "ecmascript/compiler/jit_compiler.h"
#include "ecmascript/jit/jit.h"
#if ECMASCRIPT_ENABLE_ARK_STEED && defined(COMPILE_MAPLE)
#include "ecmascript/arksteed/arksteed_compiler.h"
#endif

namespace panda::ecmascript::kungfu {

void InitJitCompiler(JSRuntimeOptions options)
{
#if ECMASCRIPT_ENABLE_ARK_STEED && defined(COMPILE_MAPLE)
    if (options.IsEnableJIT() && options.GetCompilerJitBackend() == JitBackend::ARKSTEED) {
        arksteed::InitArkSteedCompiler(options);
    }
#endif
}

void *CreateJitCompilerTask(JitTask *jitTask)
{
    if (jitTask == nullptr) {
        return nullptr;
    }
#if ECMASCRIPT_ENABLE_ARK_STEED && defined(COMPILE_MAPLE)
    if (jitTask->GetCompilerTier().IsArkSteed()) {
        return arksteed::CreateArkSteedCompilerTask(static_cast<arksteed::ArkSteedTask *>(jitTask));
    }
#endif
    return nullptr;
}

bool JitCompile(void *compilerTask, JitTask *jitTask)
{
    if (jitTask == nullptr || compilerTask == nullptr) {
        return false;
    }
#if ECMASCRIPT_ENABLE_ARK_STEED && defined(COMPILE_MAPLE)
    if (jitTask->GetCompilerTier().IsArkSteed()) {
        return arksteed::ArkSteedCompile(compilerTask, static_cast<arksteed::ArkSteedTask *>(jitTask));
    }
#endif
    return false;
}

bool JitFinalize(void *compilerTask, JitTask *jitTask)
{
    if (jitTask == nullptr || compilerTask == nullptr) {
        return false;
    }
#if ECMASCRIPT_ENABLE_ARK_STEED && defined(COMPILE_MAPLE)
    if (jitTask->GetCompilerTier().IsArkSteed()) {
        return arksteed::ArkSteedFinalize(compilerTask, static_cast<arksteed::ArkSteedTask *>(jitTask));
    }
#endif
    return false;
}

void DeleteJitCompilerTask(void *compilerTask, [[maybe_unused]] bool isArkSteed)
{
    if (compilerTask == nullptr) {
        return;
    }
#if ECMASCRIPT_ENABLE_ARK_STEED && defined(COMPILE_MAPLE)
    if (isArkSteed) {
        arksteed::DeleteArkSteedCompilerTask(compilerTask);
        return;
    }
#endif
}
}  // namespace panda::ecmascript::kungfu

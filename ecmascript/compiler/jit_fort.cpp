/*
 * Copyright (c) 2023-2026 Huawei Device Co., Ltd.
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

namespace panda::ecmascript::kungfu {
static ARK_INLINE bool CopyCodeToFort(MachineCodeDesc& desc)
{
    uint8_t* pText = reinterpret_cast<uint8_t*>(desc.instructionsAddr);
    if (desc.rodataSizeBeforeTextAlign != 0) {
        pText += desc.rodataSizeBeforeTextAlign;
    }
#ifdef JIT_ENABLE_CODE_SIGN
    if ((uintptr_t)desc.codeSigner == 0) {
        if (memcpy_s(pText, desc.codeSizeAlign, reinterpret_cast<uint8_t*>(desc.codeAddr), desc.codeSize) != EOK) {
            LOG_JIT(ERROR) << "memcpy failed in CopyToCache";
            return false;
        }
    } else {
        LOG_JIT(DEBUG) << "Copy: " << std::hex << (uintptr_t)pText << " <- " << std::hex << (uintptr_t)desc.codeAddr
                       << " size: " << desc.codeSize;
        LOG_JIT(DEBUG) << "     codeSigner = " << std::hex << (uintptr_t)desc.codeSigner;
        OHOS::Security::CodeSign::JitCodeSigner* signer
            = reinterpret_cast<OHOS::Security::CodeSign::JitCodeSigner*>(desc.codeSigner);
        int err = OHOS::Security::CodeSign::CopyToJitCode(
            signer, pText, reinterpret_cast<void*>(desc.codeAddr), desc.codeSize);
        if (err != EOK) {
            LOG_JIT(ERROR) << "     CopyToJitCode failed, err: " << err;
            return false;
        } else {
            LOG_JIT(DEBUG) << "     CopyToJitCode success!!";
        }
        if (desc.codeType != MachineCodeType::ARKSTEED_CODE) {
            delete reinterpret_cast<OHOS::Security::CodeSign::JitCodeSigner*>(desc.codeSigner);
        }
    }
#else
    if (memcpy_s(pText, desc.codeSizeAlign, reinterpret_cast<uint8_t*>(desc.codeAddr), desc.codeSize) != EOK) {
        LOG_JIT(ERROR) << "memcpy failed in CopyToCache";
        return false;
    }
#endif
    return true;
}

ARK_INLINE bool JitCompiler::AllocFromFortAndCopy(CompilationEnv& compilationEnv, MachineCodeDesc& desc)
{
    ASSERT(compilationEnv.IsJitCompiler());
    JSThread* hostThread = static_cast<JitCompilationEnv&>(compilationEnv).GetHostThread();
    // For CMCGC, we require that the actual execution thread to be switched to managed state before doing the
    // following steps. The actual execution thread here must be a jit thread
    JSThread* jitThread = static_cast<JitCompilationEnv&>(compilationEnv).GetJSThread();
    ASSERT(jitThread->IsJitThread());
    Jit::JitLockHolder jitlock(jitThread);

    size_t size = JitTask::ComputePayLoadSize(desc);
    const Heap* heap = hostThread->GetEcmaVM()->GetHeap();

    if (desc.isHugeObj) {
        // for cmc-gc, obj is machineCodeObj here, otherwise obj is region
        void* obj = nullptr;
        if (g_isEnableCMCGC) {
            obj = heap->GetHugeMachineCodeSpace()->AllocateFortForCMC(size + MachineCode::SIZE, hostThread, &desc);
        } else {
            obj = heap->GetHugeMachineCodeSpace()->AllocateFort(size + MachineCode::SIZE, hostThread, &desc);
        }
        if (!obj || !desc.instructionsAddr) {
            return false;
        }
        desc.hugeObjRegion = ToUintPtr(obj);
    } else {
        uintptr_t mem = heap->GetMachineCodeSpace()->JitFortAllocate(&desc);
        if (mem == ToUintPtr(nullptr)) {
            return false;
        }
        desc.instructionsAddr = mem;
    }

    if (!CopyCodeToFort(desc)) {
        return false;
    }
    return true;
}

} // namespace panda::ecmascript::kungfu

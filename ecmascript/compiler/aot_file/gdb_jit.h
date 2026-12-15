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
#ifndef ECMASCRIPT_COMPILER_GDB_JIT_H
#define ECMASCRIPT_COMPILER_GDB_JIT_H
#include <cstdint>
#ifdef LLDB_DEBUGGER
#include <cstddef>
#include <string>
#endif
namespace panda::ecmascript {
#ifdef LLDB_DEBUGGER
class GDBManager {
public:
    static constexpr char FILE_EXTENSION_AO[] = ".ao";
};
#endif

namespace jit_debug {

#ifdef LLDB_DEBUGGER
void UnregisterELFFromDebugger(const char *codeAddr);
void UnregisterELFsInRange(uintptr_t start, uintptr_t end);
inline std::string GetDebuggerFileName(const std::string &fileName)
{
    if (fileName.empty()) {
        return std::string("lldb_debug") + GDBManager::FILE_EXTENSION_AO;
    }
    auto dotPos = fileName.find_last_of('.');
    auto separatorPos = fileName.find_last_of("/\\");
    if (dotPos != std::string::npos && dotPos > 0 &&
        (separatorPos == std::string::npos || dotPos > separatorPos)) {
        return fileName.substr(0, dotPos) + GDBManager::FILE_EXTENSION_AO;
    }
    return fileName + GDBManager::FILE_EXTENSION_AO;
}

#endif
void RegisterStubAnToDebugger(const char *fileAddr);
void UnregisterStubAnFromDebugger(const char *fileAddr);
#ifdef LLDB_DEBUGGER
void UpdateAndRegisterELF(uint64_t newTextAddr, const std::string &anFileName, const std::string &realPath);
void UpdateAndRegisterJitELF(uint64_t newTextAddr, const char *data, size_t size);
#endif

}
}
#endif

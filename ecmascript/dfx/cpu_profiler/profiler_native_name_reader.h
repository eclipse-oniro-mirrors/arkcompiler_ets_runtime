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

#ifndef ECMASCRIPT_DFX_CPU_PROFILER_PROFILER_NATIVE_NAME_READER_H
#define ECMASCRIPT_DFX_CPU_PROFILER_PROFILER_NATIVE_NAME_READER_H

#include <cstdint>

#include "ecmascript/js_tagged_value.h"

namespace panda::ecmascript {
// Signal-context-safe read of a stack-resident JSFunction's own "name"
// property: the replacement for the legacy JsStackGetter::GetNativeStack
// lookup, whose JSObject::GetProperty could run getters, walk prototypes and
// invoke proxy traps inside the SIGPROF handler (issue #13618 class). Writes
// a NUL-terminated name into out and returns its byte length; returns 0
// (out[0] == '\0') whenever the function is not a JSFunctionBase (proxy
// get-traps are not replicable in-handler), the own "name" is
// absent/mangled, or the value is not a flat string. Implementation and the
// plain-loads-only safety argument live in profiler_native_name_reader.cpp.
uint32_t TryReadFunctionNameSignalSafe(JSTaggedValue function, char *out, uint32_t outCap);
} // namespace panda::ecmascript

#endif // ECMASCRIPT_DFX_CPU_PROFILER_PROFILER_NATIVE_NAME_READER_H

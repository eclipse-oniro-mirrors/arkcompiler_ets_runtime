/*
 * Copyright (c) 2023-2025 Huawei Device Co., Ltd.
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

#include "ecmascript/module/js_dynamic_import.h"
#include "ecmascript/base/path_helper.h"
#include "ecmascript/ecma_vm.h"
#include "ecmascript/interpreter/interpreter.h"
#include "ecmascript/module/dependency_extractor.h"
#include "ecmascript/module/js_module_deregister.h"
#include "ecmascript/module/js_module_manager.h"
#include "ecmascript/module/js_shared_module_manager.h"
#include "ecmascript/module/module_data_extractor.h"
#include "ecmascript/module/module_resolver.h"
#include "ecmascript/builtins/builtins_promise_job.h"
#include "ecmascript/jspandafile/js_pandafile_executor.h"
#include "ecmascript/runtime_lock.h"

namespace panda::ecmascript {
using PathHelper = base::PathHelper;
using BuiltinsPromiseJob = builtins::BuiltinsPromiseJob;

JSTaggedValue DynamicImport::ExecuteNativeOrJsonModule(JSThread *thread, const CString &specifierString,
                                                       ModuleTypes moduleType,
                                                       JSHandle<JSPromiseReactionsFunction> resolve,
                                                       JSHandle<JSPromiseReactionsFunction> reject,
                                                       const JSPandaFile *jsPandaFile,
                                                       const CString &callerRecord,
                                                       const CString &callerFile)
{
    if (moduleType != ModuleTypes::JSON_MODULE &&
        thread->GetEcmaVM()->GetJSOptions().EnableModuleDependencyLog() &&
        (!callerRecord.empty() || !callerFile.empty())) {
        DynamicImportRecorder::RecordDynamicImport(
            callerRecord, callerFile, specifierString, specifierString);
    }

    ModuleManager *moduleManager = thread->GetModuleManager();
    JSMutableHandle<JSTaggedValue> requiredModule(thread, thread->GlobalConstants()->GetUndefined());
    // IsInstantiatedModule is for lazy module to execute
    if (moduleManager->IsLocalModuleLoaded(specifierString) &&
        (!moduleManager->IsLocalModuleInstantiated(specifierString))) {
        JSHandle<SourceTextModule> moduleRecord =
            moduleManager->HostGetImportedModule(specifierString);
        moduleRecord->CheckAndThrowModuleError(thread);
        RETURN_VALUE_IF_ABRUPT_COMPLETION(thread,
            BuiltinsPromiseJob::HandleModuleException(thread, resolve, reject, specifierString));
        requiredModule.Update(moduleRecord);
    } else {
        JSHandle<SourceTextModule> moduleRecord(thread, thread->GlobalConstants()->GetUndefined());
        if (moduleType != ModuleTypes::JSON_MODULE) {
            // nativeModule
            JSHandle<JSTaggedValue> nativeModuleHld =
                ModuleResolver::ResolveNativeModule(thread, specifierString, "", moduleType);
            moduleRecord = JSHandle<SourceTextModule>::Cast(nativeModuleHld);
            if (!SourceTextModule::EvaluateNativeModule(thread, moduleRecord, moduleType)) {
                LOG_FULL(ERROR) << " dynamically loading native module" << specifierString << " failed";
            }
        } else {
            // json
            moduleRecord = SourceTextModule::LoadJsonModule(
                thread, jsPandaFile, jsPandaFile->GetJSPandaFileDesc(), specifierString);
            SourceTextModule::RecordEvaluatedOrError(thread, moduleRecord);
            RETURN_VALUE_IF_ABRUPT_COMPLETION(thread,
                BuiltinsPromiseJob::HandleModuleException(thread, resolve, reject, specifierString));
        }
        moduleManager->AddResolveImportedModule(specifierString, moduleRecord.GetTaggedValue());
        requiredModule.Update(moduleRecord);
    }

    JSHandle<JSTaggedValue> moduleNamespace = SourceTextModule::GetModuleNamespace(thread,
        JSHandle<SourceTextModule>::Cast(requiredModule));
    RETURN_VALUE_IF_ABRUPT_COMPLETION(thread,
        BuiltinsPromiseJob::HandleModuleException(thread, resolve, reject, specifierString));
    JSHandle<JSTaggedValue> undefined = thread->GlobalConstants()->GetHandledUndefined();
    EcmaRuntimeCallInfo *info =
        EcmaInterpreter::NewRuntimeCallInfo(thread,
                                            JSHandle<JSTaggedValue>(resolve),
                                            undefined, undefined, 1);
    RETURN_VALUE_IF_ABRUPT_COMPLETION(thread,
        BuiltinsPromiseJob::HandleModuleException(thread, resolve, reject, specifierString));
    info->SetCallArg(moduleNamespace.GetTaggedValue());
    return JSFunction::Call(info);
}

JSTaggedValue DynamicImport::ExecuteSharedModule(JSThread *thread, const CString &specifierString,
                                                 const JSPandaFile *jsPandaFile, const CString &entryPoint,
                                                 JSHandle<JSPromiseReactionsFunction> resolve,
                                                 JSHandle<JSPromiseReactionsFunction> reject)
{
    ModuleManager *moduleManager = thread->GetModuleManager();
    auto sharedModuleManager = SharedModuleManager::GetInstance();
    // Hold sharedMutex_ across NeedExecuteModule -> ExecuteFromAbcFile -> GetImportedModule ->
    // CheckAndThrowModuleError -> GetModuleNamespace to prevent concurrent threads from executing
    // the same shared module. RecursiveMutex allows nested locking. RuntimeLockHolder switches
    // the thread to WAIT state when locking fails, avoiding deadlock with shared GC.
    RuntimeLockHolder lock(thread, sharedModuleManager->GetSharedMutex());

    // (not load) or (loaded & instantiated)
    if (moduleManager->NeedExecuteModule(specifierString)) {
        CString fileName = jsPandaFile->GetJSPandaFileDesc();
        if (!JSPandaFileExecutor::ExecuteFromAbcFile(
            thread, fileName.c_str(), entryPoint.c_str(), false, ExecuteTypes::DYNAMIC)) {
            CString msg = "Cannot execute request dynamic-imported module : " + entryPoint;
            THROW_REFERENCE_ERROR_AND_RETURN(thread, msg.c_str(),
                BuiltinsPromiseJob::HandleModuleException(thread, resolve, reject, specifierString));
        }
    }

    JSHandle<SourceTextModule> moduleRecord = moduleManager->GetImportedModule(specifierString);
    moduleRecord->CheckAndThrowModuleError(thread);
    JSHandle<JSTaggedValue> nameSp = SourceTextModule::GetModuleNamespace(thread, moduleRecord);
    RETURN_VALUE_IF_ABRUPT_COMPLETION(thread,
        BuiltinsPromiseJob::HandleModuleException(thread, resolve, reject, specifierString));

    JSHandle<JSTaggedValue> undefined = thread->GlobalConstants()->GetHandledUndefined();
    EcmaRuntimeCallInfo *info =
        EcmaInterpreter::NewRuntimeCallInfo(thread, JSHandle<JSTaggedValue>(resolve), undefined, undefined, 1);
    RETURN_VALUE_IF_ABRUPT_COMPLETION(thread,
        BuiltinsPromiseJob::HandleModuleException(thread, resolve, reject, specifierString));
    info->SetCallArg(nameSp.GetTaggedValue());
    return JSFunction::Call(info);
}
}  // namespace panda::ecmascript

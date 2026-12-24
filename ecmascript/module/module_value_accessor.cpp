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
#include "ecmascript/ecma_string-inl.h"
#include "ecmascript/module/module_value_accessor.h"

#include "ecmascript/module/module_logger.h"
#include "ecmascript/module/module_message_helper.h"
#include "ecmascript/interpreter/slow_runtime_stub.h"
#include "ecmascript/interpreter/frame_handler.h"
#include "ecmascript/jspandafile/js_pandafile_executor.h"
#include "ecmascript/module/module_path_helper.h"
#include "ecmascript/object_fast_operator-inl.h"
#include "ecmascript/patch/quick_fix_manager.h"
#include "ecmascript/require/js_cjs_module.h"
#include "ecmascript/module/js_shared_module_manager.h"

namespace panda::ecmascript {
namespace {
// fast path to upgrade name-binding to index-binding
// follow ModuleValueAccessor::GetNativeOrCjsModuleValue native-module path
bool TryGetNativeModuleExportIndex(JSThread *thread, JSTaggedValue resolvedModule, JSTaggedValue bindingName,
                                   int32_t &index)
{
    SourceTextModule *module = SourceTextModule::Cast(resolvedModule.GetTaggedObject());
    if (!SourceTextModule::IsNativeModule(module->GetTypes())) {
        return false;
    }
    JSTaggedValue exports = module->GetModuleValue(thread, 0, false);
    if (UNLIKELY(!exports.IsJSObject())) {
        return false;
    }
    RETURN_VALUE_IF_ABRUPT_COMPLETION(thread, false);
    if (UNLIKELY(JSTaggedValue::SameValue(thread,
        bindingName, thread->GlobalConstants()->GetHandledDefaultString().GetTaggedValue()))) {
        index = SourceTextModule::UNDEFINED_INDEX;
        return true;
    }

    // refs: ObjectFastOperator::GetPropertyByValue
    ASSERT(bindingName.IsString() && EcmaStringAccessor(bindingName).IsInternString());
    if (UNLIKELY(ObjectFastOperator::TryToElementsIndex(thread, bindingName) >= 0)) {
        return false;
    }
    JSObject *obj = JSObject::Cast(exports.GetTaggedObject());
    TaggedArray *properties = TaggedArray::Cast(obj->GetProperties(thread).GetTaggedObject());
    if (!properties->IsDictionaryMode()) {
        JSHClass *jsHclass = obj->GetJSHClass();
        int entry = JSHClass::FindPropertyEntry(thread, jsHclass, bindingName);
        if (entry == -1) {
            return false;
        }
        LayoutInfo *layoutInfo = LayoutInfo::Cast(jsHclass->GetLayout(thread).GetTaggedObject());
        PropertyAttributes attr(layoutInfo->GetAttr(thread, entry));
        JSTaggedValue value = obj->GetProperty(thread, jsHclass, attr);
        if (UNLIKELY(value.IsHole())) {
            return false;
        }
        index = entry;
        return true;
    }
    NameDictionary *dict = NameDictionary::Cast(properties);
    int entry = dict->FindEntry(thread, bindingName);
    if (entry == -1) {
        return false;
    }
    JSTaggedValue value = dict->GetValue(thread, entry);
    if (UNLIKELY(value.IsHole())) {
        return false;
    }
    index = entry;
    return true;
}

bool UpdateSendableRecordBindingToNativeRecord(JSThread *thread, JSHandle<SourceTextModule> module,
                                               JSHandle<ResolvedRecordBinding> binding,
                                               int32_t index, int32_t slot)
{
    JSHandle<JSTaggedValue> moduleEnvironment(thread, module->GetCanonicalEnvironment(thread));
    if (UNLIKELY(!moduleEnvironment->IsTaggedArray())) {
        return false;
    }
    const CString *moduleRecord = binding->GetModuleRecordName();
    ASSERT(moduleRecord != nullptr);
    // Capture the original name as a handle so it survives the child allocation below; a raw tagged
    // value would dangle if GC moves the string during NewSResolvedNativeRecordBindingRecord.
    JSHandle<JSTaggedValue> bindingName(thread, binding->GetBindingName(thread));
    ASSERT(bindingName->IsString());
    // Preserve the referencing module's abc file so a later cache miss still falls back to the
    // correct lazy-load path for this sendable binding. The child stores the original BindingName
    // so snapshot restoration can rebuild a ResolvedRecordBinding without the main-thread SO cache.
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ResolvedNativeRecordBinding> nativeBinding =
        factory->NewSResolvedNativeRecordBindingRecord(*moduleRecord, module->GetEcmaModuleFilenameString(),
                                                       bindingName, index);
    JSHandle<TaggedArray>::Cast(moduleEnvironment)->Set(thread, slot,
                                                        JSHandle<JSTaggedValue>::Cast(nativeBinding));
    return true;
}
} // namespace

JSTaggedValue ModuleValueAccessor::GetModuleValueInner(JSThread *thread, int32_t index)
{
    JSTaggedValue currentModule = GetCurrentModule(thread);
    if (currentModule.IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "GetModuleValueInner currentModule failed";
    }
    return SourceTextModule::Cast(currentModule.GetTaggedObject())->GetModuleValue(thread, index, false);
}

JSTaggedValue ModuleValueAccessor::GetModuleValueInner(JSThread *thread, int32_t index, JSTaggedValue jsFunc)
{
    JSTaggedValue currentModule = JSFunction::Cast(jsFunc.GetTaggedObject())->GetModule(thread);
    if (currentModule.IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "GetModuleValueInner currentModule failed";
    }
    return SourceTextModule::Cast(currentModule.GetTaggedObject())->GetModuleValue(thread, index, false);
}

JSTaggedValue ModuleValueAccessor::GetModuleValueInner(JSThread *thread, int32_t index,
    JSHandle<JSTaggedValue> curModule)
{
    if (curModule->IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "GetModuleValueInner currentModule failed";
    }
    return SourceTextModule::Cast(curModule->GetTaggedObject())->GetModuleValue(thread, index, false);
}
JSTaggedValue ModuleValueAccessor::GetSendableModuleValueInner(JSThread* thread, int32_t index, JSTaggedValue jsFunc)
{
    ModuleManager* moduleManager = thread->GetModuleManager();
    JSTaggedValue currentModule = JSFunction::Cast(jsFunc.GetTaggedObject())->GetModule(thread);
    if (currentModule.IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "GetSendableModuleValueInner currentModule is undefined";
    }
    if (!SourceTextModule::IsSendableFunctionModule(currentModule)) {
        return SourceTextModule::Cast(currentModule)->GetModuleValue(thread, index, false);
    }
    CString referenceName = SourceTextModule::GetModuleName(currentModule);
    if (moduleManager->IsModuleLoaded(referenceName)) {
        JSHandle<SourceTextModule> currentModuleHdl = moduleManager->GetImportedModule(referenceName);
        if (currentModuleHdl->GetStatus() > ModuleStatus::INSTANTIATED) {
            return currentModuleHdl->GetModuleValue(thread, index, false);
        }
    }
    JSHandle<SourceTextModule> currentModuleHdl(thread, currentModule);
    auto isMergedAbc = !currentModuleHdl->GetEcmaModuleRecordNameString().empty();
    CString fileName = currentModuleHdl->GetEcmaModuleFilenameString();
    if (!JSPandaFileExecutor::LazyExecuteModule(thread, referenceName, fileName,
        isMergedAbc)) { // LCOV_EXCL_START
        if (thread->HasPendingException()) {
            LOG_ECMA(ERROR) << thread->GetException();
        }
        std::ostringstream oss;
        jsFunc.Dump(thread, oss);
        LOG_ECMA(FATAL) << "GetSendableModuleValueInner LazyExecuteModule failed, fileName: "
            << fileName << ", referenceName: " << referenceName << ", jsFunc info: " << oss.str();
    } // LCOV_EXCL_STOP
    ASSERT(moduleManager->IsModuleLoaded(referenceName));
    return moduleManager->GetImportedModule(referenceName)->GetModuleValue(thread, index, false);
}
JSTaggedValue ModuleValueAccessor::GetModuleValueOuter(JSThread* thread, int32_t index)
{
    JSTaggedValue currentModule = GetCurrentModule(thread);
    return GetModuleValueOuterInternal<false>(thread, index, currentModule);
}

JSTaggedValue ModuleValueAccessor::GetModuleValueOuter(JSThread* thread, int32_t index, JSTaggedValue jsFunc)
{
    JSTaggedValue currentModule = JSFunction::Cast(jsFunc.GetTaggedObject())->GetModule(thread);
    return GetModuleValueOuterInternal<false>(thread, index, currentModule);
}

JSTaggedValue ModuleValueAccessor::GetModuleValueOuter(JSThread* thread, int32_t index,
    JSHandle<JSTaggedValue> curModule)
{
    return GetModuleValueOuterInternal<false>(thread, index, curModule.GetTaggedValue());
}

JSTaggedValue ModuleValueAccessor::GetLazyModuleValueOuter(JSThread* thread, int32_t index, JSTaggedValue jsFunc)
{
    JSTaggedValue currentModule = JSFunction::Cast(jsFunc.GetTaggedObject())->GetModule(thread);
    return GetModuleValueOuterInternal<true>(thread, index, currentModule);
}

JSTaggedValue ModuleValueAccessor::GetSendableModuleValueOuter(JSThread *thread, int32_t index, JSTaggedValue jsFunc)
{
    JSTaggedValue currentModule = JSFunction::Cast(jsFunc.GetTaggedObject())->GetModule(thread);
    return GetSendableModuleValueOuterInternal<false>(thread, index, currentModule);
}

JSTaggedValue ModuleValueAccessor::GetLazySendableModuleValueOuter(JSThread* thread, int32_t index,
    JSTaggedValue jsFunc)
{
    JSTaggedValue currentModule = JSFunction::Cast(jsFunc.GetTaggedObject())->GetModule(thread);
    return GetSendableModuleValueOuterInternal<true>(thread, index, currentModule);
}

JSTaggedValue ModuleValueAccessor::GetModuleNamespace(JSThread *thread, int32_t index)
{
    JSTaggedValue currentModule = GetCurrentModule(thread);
    return GetModuleNamespaceInternal(thread, index, currentModule);
}

JSTaggedValue ModuleValueAccessor::GetModuleNamespace(JSThread *thread, int32_t index, JSTaggedValue curFunc)
{
    JSTaggedValue currentModule = JSFunction::Cast(curFunc.GetTaggedObject())->GetModule(thread);
    return GetModuleNamespaceInternal(thread, index, currentModule);
}
JSTaggedValue ModuleValueAccessor::GetNativeOrCjsModuleValue(JSThread *thread, JSHandle<SourceTextModule> module,
    int32_t index)
{
    JSHandle<JSTaggedValue> exports = GetNativeOrCjsExports(thread, module);
    RETURN_VALUE_IF_ABRUPT_COMPLETION(thread, JSTaggedValue::Exception());
    return SourceTextModule::GetValueFromExportObject(thread, exports, index);
}
JSTaggedValue ModuleValueAccessor::GetNativeOrCjsModuleValue(JSThread *thread, JSHandle<SourceTextModule> module,
    JSTaggedValue bindingName)
{
    JSHandle<JSTaggedValue> exports = GetNativeOrCjsExports(thread, module);
    RETURN_VALUE_IF_ABRUPT_COMPLETION(thread, JSTaggedValue::Exception());
    if (UNLIKELY(JSTaggedValue::SameValue(thread,
        bindingName, thread->GlobalConstants()->GetHandledDefaultString().GetTaggedValue()))) {
        return exports.GetTaggedValue();
    }
    if (exports->IsJSObject()) {
        JSTaggedValue result = ObjectFastOperator::GetPropertyByValue(thread, exports.GetTaggedValue(), bindingName);
        if (!result.IsHole()) {
            return result;
        }
    }
    return SlowRuntimeStub::LdObjByName(thread, exports.GetTaggedValue(), bindingName, false,
                                        JSTaggedValue::Undefined());
}
void ModuleValueAccessor::StoreModuleValue(JSThread *thread, int32_t index, JSTaggedValue value)
{
    JSHandle<SourceTextModule> currentModule(thread, GetCurrentModule(thread));
    StoreModuleValueInternal(thread, currentModule, index, value);
}

void ModuleValueAccessor::StoreModuleValue(JSThread *thread, int32_t index, JSTaggedValue value, JSTaggedValue jsFunc)
{
    JSHandle<SourceTextModule> currentModule(thread, JSFunction::Cast(jsFunc.GetTaggedObject())->GetModule(thread));
    StoreModuleValueInternal(thread, currentModule, index, value);
}
JSTaggedValue ModuleValueAccessor::GetCurrentModule(JSThread *thread)
{
    FrameHandler frameHandler(thread);
    JSTaggedValue currentFunc = frameHandler.GetFunction();
    JSTaggedValue module = JSFunction::Cast(currentFunc.GetTaggedObject())->GetModule(thread);
    if (SourceTextModule::IsSendableFunctionModule(module)) {
        CString recordNameStr = SourceTextModule::GetModuleName(module);
        return thread->GetModuleManager()->HostGetImportedModule(recordNameStr).GetTaggedValue();
    }
    return module;
}
JSTaggedValue ModuleValueAccessor::GetModuleValue(JSThread *thread, JSHandle<SourceTextModule> module, int index)
{
    ModuleTypes moduleType = module->GetTypes();
    if (SourceTextModule::IsNativeModule(moduleType) || SourceTextModule::IsCjsModule(moduleType)) {
        return GetNativeOrCjsModuleValue(thread, module, index);
    }
    return module->GetModuleValue(thread, index, false);
}
template <bool isLazy>
JSTaggedValue ModuleValueAccessor::GetModuleValueOuterInternal(JSThread *thread, int32_t index,
    JSTaggedValue curModule)
{
    if (curModule.IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "GetModuleValueOuterInternal currentModule failed";
        UNREACHABLE();
    }
    JSHandle<SourceTextModule> currentModuleHdl(thread, curModule);
    TemporaryJSTaggedValue moduleEnvironment = currentModuleHdl->GetEnvironment(thread);
    if (moduleEnvironment.IsUndefined()) {
        return thread->GlobalConstants()->GetUndefined();
    }
    ASSERT(moduleEnvironment.IsTaggedArray());
    JSTaggedValue resolvedBinding = TaggedArray::Cast(moduleEnvironment.GetTaggedObject())->Get(thread, index);
    GetModuleValueFromBindingInfo info { thread, currentModuleHdl, resolvedBinding, index, false };
    if (resolvedBinding.IsResolvedIndexBinding()) {
        return GetModuleValueFromIndexBinding<isLazy>(info);
    }
    if (resolvedBinding.IsResolvedBinding()) {
        return GetModuleValueFromBinding<isLazy>(info);
    }
    if (resolvedBinding.IsResolvedRecordIndexBinding()) {
        return GetModuleValueFromRecordIndexBinding<isLazy>(info);
    }
    if (resolvedBinding.IsResolvedRecordBinding()) { // LCOV_EXCL_BR_LINE
        return GetModuleValueFromRecordBinding<isLazy>(info);
    }
    std::ostringstream oss;
    curModule.Dump(thread, oss);
    LOG_ECMA(FATAL) << "Get module value failed, mistaken ResolvedBinding"
        << ", index: " << index << ", currentModule: " << oss.str(); // LCOV_EXCL_BR_LINE
    UNREACHABLE();
}

template JSTaggedValue ModuleValueAccessor::GetModuleValueOuterInternal<true>(JSThread *, int32_t, JSTaggedValue);
template JSTaggedValue ModuleValueAccessor::GetModuleValueOuterInternal<false>(JSThread *, int32_t, JSTaggedValue);

template <bool isLazy>
JSTaggedValue ModuleValueAccessor::GetSendableModuleValueOuterInternal(JSThread *thread, int32_t index,
    JSTaggedValue curModule)
{
    if (curModule.IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "GetSendableModuleValueOuterInternal currentModule failed";
        UNREACHABLE();
    }
    JSHandle<SourceTextModule> module(thread, curModule.GetTaggedObject());
    TemporaryJSTaggedValue moduleEnvironment = module->GetEnvironment(thread);
    if (moduleEnvironment.IsUndefined()) {
        return thread->GlobalConstants()->GetUndefined();
    }
    ASSERT(moduleEnvironment.IsTaggedArray());
    JSTaggedValue resolvedBinding = TaggedArray::Cast(moduleEnvironment.GetTaggedObject())->Get(thread, index);
    GetModuleValueFromBindingInfo info { thread, module, resolvedBinding, index, true };
    if (resolvedBinding.IsResolvedRecordIndexBinding()) {
        return GetModuleValueFromRecordIndexBinding<isLazy>(info);
    }
    if (resolvedBinding.IsResolvedIndexBinding()) {
        return GetModuleValueFromIndexBinding<isLazy>(info);
    }
    if (resolvedBinding.IsResolvedRecordBinding()) {
        return GetModuleValueFromRecordBinding<isLazy>(info);
    }
    std::ostringstream oss; // LCOV_EXCL_START
    module.GetTaggedValue().Dump(thread, oss);
    LOG_ECMA(FATAL) << "Unexpect binding, index: " << index << ", module: " << oss.str(); // LCOV_EXCL_STOP
    UNREACHABLE();
}

template JSTaggedValue ModuleValueAccessor::GetSendableModuleValueOuterInternal<true>(JSThread *, int32_t,
    JSTaggedValue);
template JSTaggedValue ModuleValueAccessor::GetSendableModuleValueOuterInternal<false>(JSThread *, int32_t,
    JSTaggedValue);

JSTaggedValue ModuleValueAccessor::GetModuleNamespaceInternal(JSThread *thread, int32_t index, JSTaggedValue curModule)
{
    if (curModule.IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "GetModuleNamespace currentModule failed";
        UNREACHABLE();
    }
    JSHandle<SourceTextModule> module(thread, SourceTextModule::Cast(curModule));
    JSHandle<TaggedArray> requestedModules(thread, module->GetCanonicalRequestedModules(thread));
    JSMutableHandle<SourceTextModule> requiredModule(thread,
        SourceTextModule::GetModuleFromCacheOrResolveNewOne(thread, module, requestedModules, index));
    RETURN_VALUE_IF_ABRUPT_COMPLETION(thread, JSTaggedValue::Exception());
    ASSERT(requiredModule.GetTaggedValue().IsSourceTextModule());

    ModuleTypes moduleType = requiredModule->GetTypes();
    // if requiredModule is Native module
    if (SourceTextModule::IsNativeModule(moduleType)) {
        LogModuleLoadInfo(thread, module, requiredModule, -1, false);
        return requiredModule->GetModuleValue(thread, 0, false);
    }
    // if requiredModule is CommonJS
    if (SourceTextModule::IsCjsModule(moduleType)) {
        CString cjsModuleName = SourceTextModule::GetModuleName(requiredModule.GetTaggedValue());
        JSHandle<JSTaggedValue> moduleNameHandle(thread->GetEcmaVM()->GetFactory()->NewFromUtf8(cjsModuleName));
        LogModuleLoadInfo(thread, module, requiredModule, -1, false);
        return CjsModule::SearchFromModuleCache(thread, moduleNameHandle).GetTaggedValue();
    }
    // if requiredModule is ESM
    thread->GetEcmaVM()->GetQuickFixManager()->UpdateHotReloadModule(thread, requiredModule);
    JSHandle<JSTaggedValue> moduleNamespace = SourceTextModule::GetModuleNamespace(thread, requiredModule);
    ASSERT(moduleNamespace->IsModuleNamespace());
    LogModuleLoadInfo(thread, module, requiredModule, -1, false);
    return moduleNamespace.GetTaggedValue();
}
void ModuleValueAccessor::StoreModuleValueInternal(JSThread *thread, JSHandle<SourceTextModule> &curModule,
    int32_t index, JSTaggedValue value)
{
    if (curModule.GetTaggedValue().IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "StoreModuleValue currentModule failed";
        UNREACHABLE();
    }
    JSHandle<JSTaggedValue> valueHandle(thread, value);
    SourceTextModule::StoreModuleValue(thread, curModule, index, valueHandle);
}

template <bool isLazy>
JSTaggedValue ModuleValueAccessor::GetModuleValueFromIndexBinding(const GetModuleValueFromBindingInfo &info)
{
    JSHandle<ResolvedIndexBinding> binding(info.thread, info.resolvedBinding);
    JSMutableHandle<SourceTextModule> resolvedModule(info.thread, binding->GetModule(info.thread));
    if (SourceTextModule::IsSharedModule(resolvedModule)) {
        JSTaggedValue cachedModule = JSTaggedValue::Undefined();
        if (info.thread->GetModuleManager()->TryGetEvaluatedSharedModule(
            resolvedModule->GetEcmaModuleRecordNameString(), cachedModule)) {
            // Lock-free fast path: EVALUATED shared module already cached in this VM,
            // skip the cross-thread resolve (per-VM lookup + potential lazy re-execute).
            resolvedModule.Update(JSHandle<SourceTextModule>(info.thread, cachedModule));
        } else {
            JSTaggedValue sharedModule = GetOrResolveSharedModule(info.thread, resolvedModule);
            RETURN_VALUE_IF_ABRUPT_COMPLETION(info.thread, JSTaggedValue::Exception());
            resolvedModule.Update(sharedModule);
        }
    }
    if (info.isSendable && isLazy) { // bug need fix
        SourceTextModule::Evaluate(info.thread, resolvedModule);
    } else {
        EvaluateModuleIfNeeded<isLazy>(info.thread, resolvedModule);
    }
    RETURN_VALUE_IF_ABRUPT_COMPLETION(info.thread, JSTaggedValue::Exception());
    if (!info.isSendable) {
        info.thread->GetEcmaVM()->GetQuickFixManager()->UpdateHotReloadModule(info.thread, resolvedModule);
    }
    if (SourceTextModule::IsSharedModule(resolvedModule)) {
        ModuleManager *moduleManager = info.thread->GetModuleManager();
        JSTaggedValue cachedModule = JSTaggedValue::Undefined();
        if (moduleManager->TryGetEvaluatedSharedModule(
            resolvedModule->GetEcmaModuleRecordNameString(), cachedModule)) {
            resolvedModule.Update(JSHandle<SourceTextModule>(info.thread, cachedModule));
        } else {
            JSHandle<SourceTextModule> sharedModule = SharedModuleManager::GetInstance()->GetSModule(
                info.thread, resolvedModule->GetEcmaModuleRecordNameString());
            if (!sharedModule.GetTaggedValue().IsSourceTextModule()) {
                // Winner not transferred yet; keep the binding module.
            } else if (sharedModule->GetStatus() < ModuleStatus::EVALUATED) {
                resolvedModule.Update(sharedModule);
            } else {
                // The shared-table lookup ran under SharedModuleManager::mutex_, giving the same
                // visibility guarantee as the unlocked export-slot reads below. Cache the module
                // only once its terminal EVALUATED status has been observed here.
                resolvedModule.Update(sharedModule);
                moduleManager->CacheEvaluatedSharedModule(resolvedModule->GetEcmaModuleRecordNameString(),
                                                          resolvedModule.GetTaggedValue());
            }
        }
    }
    LogModuleLoadInfo(info.thread, info.module, resolvedModule, info.index, info.isSendable);
    return GetModuleValue(info.thread, resolvedModule, binding->GetIndex());
}

template JSTaggedValue ModuleValueAccessor::GetModuleValueFromIndexBinding<true>(
    const GetModuleValueFromBindingInfo &);
template JSTaggedValue ModuleValueAccessor::GetModuleValueFromIndexBinding<false>(
    const GetModuleValueFromBindingInfo &);

template <bool isLazy>
JSTaggedValue ModuleValueAccessor::GetModuleValueFromBinding(const GetModuleValueFromBindingInfo &info)
{
    JSHandle<ResolvedBinding> binding(info.thread, info.resolvedBinding);
    JSHandle<SourceTextModule> resolvedModule(info.thread, binding->GetModule(info.thread));
    if (UNLIKELY(!SourceTextModule::IsNativeModule(resolvedModule->GetTypes()) &&
        !SourceTextModule::IsCjsModule(resolvedModule->GetTypes()))) {
        std::ostringstream oss;
        info.module.GetTaggedValue().Dump(info.thread, oss);
        LOG_ECMA(FATAL) << "Get module value failed, mistaken ResolvedBinding"
            << ", index: " << info.index << ", currentModule: " << oss.str(); // LCOV_EXCL_BR_LINE
    }
    EvaluateModuleIfNeeded<isLazy>(info.thread, resolvedModule);
    RETURN_VALUE_IF_ABRUPT_COMPLETION(info.thread, JSTaggedValue::Exception());
    LogModuleLoadInfo(info.thread, info.module, resolvedModule, info.index, false);
    return UpdateBindingAndGetModuleValue(info.thread, info.module, resolvedModule, info.index,
        JSHandle<JSTaggedValue>(info.thread, binding->GetBindingName(info.thread)));
}

template JSTaggedValue ModuleValueAccessor::GetModuleValueFromBinding<true>(const GetModuleValueFromBindingInfo &);
template JSTaggedValue ModuleValueAccessor::GetModuleValueFromBinding<false>(const GetModuleValueFromBindingInfo &);

template <bool isLazy>
JSTaggedValue ModuleValueAccessor::GetModuleValueFromRecordIndexBinding(const GetModuleValueFromBindingInfo &info)
{
    ResolvedRecordIndexBinding *rawBinding =
        ResolvedRecordIndexBinding::Cast(info.resolvedBinding.GetTaggedObject());
    if (info.isSendable) { // need fix: Check whether the 'info.isSendable' can be deleted
        JSTaggedValue moduleValue = JSTaggedValue::Hole();
        // The if judgments of isLazy and EVALUATED are equivalent.
        // The if judgment of EVALUATED already exists in TryGetEvaluatedImportedModuleValueByIndex.
        if (TryGetEvaluatedImportedModuleValueByIndex(info.thread, rawBinding->GetModuleRecordName(),
                                                      rawBinding->GetIndex(), moduleValue)) {
            return moduleValue;
        }
    }

    JSHandle<ResolvedRecordIndexBinding> binding(info.thread, rawBinding);
    const CString *moduleRecordName = binding->GetModuleRecordName();
    ASSERT(moduleRecordName != nullptr);
    const CString &requestModuleRecordName = *moduleRecordName;
    JSHandle<SourceTextModule> resolvedModule = GetResolvedModule<isLazy, ResolvedRecordIndexBinding>(
        info.thread, info.module, binding, requestModuleRecordName);
    RETURN_VALUE_IF_ABRUPT_COMPLETION(info.thread, JSTaggedValue::Exception());
    if (info.isSendable && SourceTextModule::IsSharedModule(resolvedModule) &&
        resolvedModule->GetStatus() >= ModuleStatus::EVALUATED) {
        // Slow-path exit: the module has gone through evaluation (stateVisit.mutex critical
        // section) here, so caching it lets later accesses of this VM hit the lock-free fast
        // path in TryGetEvaluatedImportedModuleValueByIndex.
        info.thread->GetModuleManager()->CacheEvaluatedSharedModule(
            requestModuleRecordName, resolvedModule.GetTaggedValue());
    }
    LogModuleLoadInfo(info.thread, info.module, resolvedModule, info.index, info.isSendable);
    return GetModuleValue(info.thread, resolvedModule, binding->GetIndex());
}

template JSTaggedValue ModuleValueAccessor::GetModuleValueFromRecordIndexBinding<true>(
    const GetModuleValueFromBindingInfo &);
template JSTaggedValue ModuleValueAccessor::GetModuleValueFromRecordIndexBinding<false>(
    const GetModuleValueFromBindingInfo &);

template <bool isLazy>
JSTaggedValue ModuleValueAccessor::GetModuleValueFromRecordBinding(const GetModuleValueFromBindingInfo &info)
{
    JSHandle<ResolvedRecordBinding> binding(info.thread, info.resolvedBinding);
    const CString *moduleRecordName = binding->GetModuleRecordName();
    ASSERT(moduleRecordName != nullptr);
    const CString &requestModuleRecordName = *moduleRecordName;
    JSHandle<SourceTextModule> resolvedModule = GetResolvedModule<isLazy, ResolvedRecordBinding>(
        info.thread, info.module, binding, requestModuleRecordName);
    RETURN_VALUE_IF_ABRUPT_COMPLETION(info.thread, JSTaggedValue::Exception());
    LogModuleLoadInfo(info.thread, info.module, resolvedModule, info.index, info.isSendable);
    JSHandle<JSTaggedValue> bindingName(info.thread, binding->GetBindingName(info.thread));
    if (info.isSendable) { // need fix: Check whether the 'info.isSendable' can be deleted
        int32_t exportIndex = SourceTextModule::UNDEFINED_INDEX;
        bool canUpdate = TryGetNativeModuleExportIndex(info.thread, resolvedModule.GetTaggedValue(),
                                                       bindingName.GetTaggedValue(), exportIndex);
        RETURN_VALUE_IF_ABRUPT_COMPLETION(info.thread, JSTaggedValue::Exception());
        if (canUpdate) {
            (void)UpdateSendableRecordBindingToNativeRecord(info.thread, info.module, binding, exportIndex,
                                                            info.index);
        }
    }
    return GetNativeOrCjsModuleValue(info.thread, resolvedModule, bindingName.GetTaggedValue());
}

template JSTaggedValue ModuleValueAccessor::GetModuleValueFromRecordBinding<true>(
    const GetModuleValueFromBindingInfo &);
template JSTaggedValue ModuleValueAccessor::GetModuleValueFromRecordBinding<false>(
    const GetModuleValueFromBindingInfo &);

JSTaggedValue ModuleValueAccessor::UpdateBindingAndGetModuleValue(JSThread *thread, JSHandle<SourceTextModule> module,
                                                                  JSHandle<SourceTextModule> requiredModule,
                                                                  int32_t index, JSHandle<JSTaggedValue> bindingName)
{
    // Get esm environment
    JSHandle<JSTaggedValue> moduleEnvironment(thread, module->GetCanonicalEnvironment(thread));
    ASSERT(!moduleEnvironment->IsUndefined());
    JSHandle<TaggedArray> environment = JSHandle<TaggedArray>::Cast(moduleEnvironment);
    // rebinding here
    JSHandle<JSTaggedValue> exports = GetNativeOrCjsExports(thread, requiredModule);
    RETURN_VALUE_IF_ABRUPT_COMPLETION(thread, JSTaggedValue::Exception());
    JSHandle<JSTaggedValue> resolution =
        SourceTextModule::ResolveExportObject(thread, requiredModule, exports, bindingName);
    // ii. If resolution is null or "ambiguous", throw a SyntaxError exception.
    if (resolution->IsNull() || resolution->IsString()) {
        CString requestMod =
            ModulePathHelper::ReformatPath(SourceTextModule::GetModuleName(requiredModule.GetTaggedValue()));
        CString recordStr = ModulePathHelper::ReformatPath(SourceTextModule::GetModuleName(module.GetTaggedValue()));
        CString msg = "the requested module '" + requestMod + SourceTextModule::GetResolveErrorReason(resolution) +
                      ModulePathHelper::Utf8ConvertToString(thread, bindingName.GetTaggedValue()) +
                      "' which imported by '" + recordStr + "'";
        THROW_NEW_ERROR_WITH_MSG_AND_RETURN_VALUE(
            thread, ErrorType::SYNTAX_ERROR, msg.c_str(), JSTaggedValue::Exception());
    }
    // iii. Call envRec.CreateImportBinding(
    // in.[[LocalName]], resolution.[[Module]], resolution.[[BindingName]]).
    ASSERT(resolution->IsResolvedIndexBinding());
    ResolvedIndexBinding *binding = ResolvedIndexBinding::Cast(resolution.GetTaggedValue());
    // for ResolvedBinding updated to ResolvedIndexBinding, set IsUpdatedFromResolvedBinding to true.
    binding->SetIsUpdatedFromResolvedBinding(true);
    environment->Set(thread, index, resolution);
    return SourceTextModule::GetValueFromExportObject(thread, exports, binding->GetIndex());
}

template <bool isLazy>
void ModuleValueAccessor::EvaluateModuleIfNeeded(JSThread* thread, JSHandle<SourceTextModule> module)
{
    if  (!isLazy) {
        return;
    }
    if (module->GetStatus() >= ModuleStatus::EVALUATED) {
        return;
    }
    const ModuleTypes moduleType = module->GetTypes();
    if (SourceTextModule::IsNativeModule(moduleType)) {
        SourceTextModule::EvaluateNativeModule(thread, module, moduleType);
        return;
    }
    SourceTextModule::Evaluate(thread, module, nullptr, 0, ExecuteTypes::LAZY);
}

template void ModuleValueAccessor::EvaluateModuleIfNeeded<true>(JSThread *, JSHandle<SourceTextModule>);
template void ModuleValueAccessor::EvaluateModuleIfNeeded<false>(JSThread *, JSHandle<SourceTextModule>);

JSHandle<JSTaggedValue> ModuleValueAccessor::GetNativeOrCjsExports(JSThread *thread, JSHandle<SourceTextModule> module)
{
    // if cjsModule is not JSObject, means cjs uses default exports.
    ModuleTypes moduleType = module->GetTypes();
    if (SourceTextModule::IsNativeModule(moduleType)) {
        JSHandle<JSTaggedValue> exports(thread, module->GetModuleValue(thread, 0, false));
        if (!exports->IsJSObject()) {
            CString moduleName = SourceTextModule::GetModuleName(module.GetTaggedValue());
            ModuleMessageHelper::PrintNativeModuleLoadFailure(thread, moduleName);
        }
        return exports;
    }
    if (SourceTextModule::IsCjsModule(moduleType)) {
        CString cjsModuleName = SourceTextModule::GetModuleName(module.GetTaggedValue());
        JSHandle<JSTaggedValue> moduleNameHandle(thread->GetEcmaVM()->GetFactory()->NewFromUtf8(cjsModuleName));
        JSHandle<JSTaggedValue> exports(thread,
            CjsModule::SearchFromModuleCache(thread, moduleNameHandle).GetTaggedValue());
        if (exports->IsHole()) {
            CString errorMsg =
                "Loading cjs module:" + SourceTextModule::GetModuleName(module.GetTaggedValue()) + ", failed";
            JSHandle<JSTaggedValue> exception(thread, JSTaggedValue::Exception());
            THROW_NEW_ERROR_WITH_MSG_AND_RETURN_VALUE(thread,
                ErrorType::SYNTAX_ERROR, errorMsg.c_str(), exception);
        }
        return exports;
    }
    return thread->GlobalConstants()->GetHandledUndefined();
}

template <bool isLazy, typename BindingType>
JSHandle<SourceTextModule> ModuleValueAccessor::GetResolvedModule(JSThread* thread, JSHandle<SourceTextModule> module,
    JSHandle<BindingType> binding, const CString& requestModuleRecordName)
{
    ModuleManager *moduleManager = thread->GetModuleManager();
    const JSHandle<JSTaggedValue> cachedModule = moduleManager->TryGetImportedModule(requestModuleRecordName);
    if (!cachedModule->IsUndefined()) {
        JSHandle<SourceTextModule> resolvedModule = JSHandle<SourceTextModule>::Cast(cachedModule);
        if (resolvedModule->GetStatus() >= ModuleStatus::EVALUATED) {
            return resolvedModule;
        }
        if (isLazy) {
            EvaluateModuleIfNeeded<isLazy>(thread, resolvedModule);
            return resolvedModule;
        }
    }
    // Lock-free short-circuit for EVALUATED shared modules. Without it every access falls into
    // LazyExecuteModule, which re-runs Instantiate + Evaluate on the already evaluated module;
    // Evaluate has no status short-circuit itself, so each miss would allocate a promise and
    // re-acquire the shared-table lock plus the per-module evaluate lock.
    JSTaggedValue evaluatedSharedModule = JSTaggedValue::Undefined();
    if (moduleManager->TryGetEvaluatedSharedModule(requestModuleRecordName, evaluatedSharedModule)) {
        return JSHandle<SourceTextModule>(thread, evaluatedSharedModule);
    }
    CString fileName;
    if constexpr (std::is_same<BindingType, ResolvedRecordIndexBinding>::value) {
        fileName = binding->GetAbcFileNameString();
    } else {
        fileName = module->GetEcmaModuleFilenameString();
    }
    bool isMergedAbc = !module->GetEcmaModuleFilenameString().empty();
    if (!JSPandaFileExecutor::LazyExecuteModule(thread, requestModuleRecordName, fileName,
        isMergedAbc)) { // LCOV_EXCL_START
        if (thread->HasPendingException()) {
            LOG_ECMA(ERROR) << thread->GetException();
        }
        std::ostringstream oss;
        module.GetTaggedValue().Dump(thread, oss);
        LOG_ECMA(FATAL) << "LazyExecuteModule failed, fileName: " << fileName << ", requestModuleRecordName: "
            << requestModuleRecordName << ", module info: " << oss.str();
    } // LCOV_EXCL_STOP
    return moduleManager->HostGetImportedModule(requestModuleRecordName);
}

template JSHandle<SourceTextModule> ModuleValueAccessor::GetResolvedModule<false, ResolvedRecordIndexBinding>(JSThread*,
    JSHandle<SourceTextModule>, JSHandle<ResolvedRecordIndexBinding>, const CString &);
template JSHandle<SourceTextModule> ModuleValueAccessor::GetResolvedModule<true, ResolvedRecordIndexBinding>(JSThread*,
    JSHandle<SourceTextModule>, JSHandle<ResolvedRecordIndexBinding>, const CString &);
template JSHandle<SourceTextModule> ModuleValueAccessor::GetResolvedModule<false, ResolvedRecordBinding>(JSThread*,
    JSHandle<SourceTextModule>, JSHandle<ResolvedRecordBinding>, const CString &);
template JSHandle<SourceTextModule> ModuleValueAccessor::GetResolvedModule<true, ResolvedRecordBinding>(JSThread*,
    JSHandle<SourceTextModule>, JSHandle<ResolvedRecordBinding>, const CString &);

// fast path of ModuleValueAccessor::GetModuleValueFromRecordIndexBinding<isLazy = false>
bool ModuleValueAccessor::TryGetEvaluatedImportedModuleValueByIndex(JSThread *thread,
    const CString *moduleRecord, int32_t index, JSTaggedValue &result)
{
    ASSERT(moduleRecord != nullptr);
    JSTaggedValue resolvedModule = JSTaggedValue::Undefined();
    (void)thread->GetModuleManager()->TryGetImportedModuleTaggedValue(*moduleRecord, resolvedModule);
    if (resolvedModule.IsUndefined()) {
        // Shared modules are erased from resolvedModules_ right after being transferred to the
        // process-wide shared table, which otherwise makes every later sendable module-var access
        // fall into the locked slow path. Fall back to the lock-free per-VM evaluated-shared cache.
        if (!thread->GetModuleManager()->TryGetEvaluatedSharedModule(*moduleRecord, resolvedModule)) {
            return false;
        }
    }
    ASSERT(resolvedModule.IsSourceTextModule());
    SourceTextModule *module = SourceTextModule::Cast(resolvedModule.GetTaggedObject());
    if (module->GetStatus() < ModuleStatus::EVALUATED) {
        return false;
    }
    JSHandle<SourceTextModule> moduleHandle(thread, module);
    result = ModuleValueAccessor::GetModuleValue(thread, moduleHandle, index);
    return true;
}

JSTaggedValue DeprecatedModuleValueAccessor::GetModuleValueInner(JSThread* thread, JSTaggedValue key)
{
    JSTaggedValue currentModule = ModuleValueAccessor::GetCurrentModule(thread);
    if (currentModule.IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "GetModuleValueInner currentModule failed";
        UNREACHABLE();
    }
    return SourceTextModule::Cast(currentModule.GetTaggedObject())->GetModuleValue(thread, key, false);
}

JSTaggedValue DeprecatedModuleValueAccessor::GetModuleValueInner(JSThread* thread, JSTaggedValue key,
    JSTaggedValue jsFunc)
{
    JSTaggedValue currentModule = JSFunction::Cast(jsFunc.GetTaggedObject())->GetModule(thread);
    if (currentModule.IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "GetModuleValueInner currentModule failed";
        UNREACHABLE();
    }
    return SourceTextModule::Cast(currentModule.GetTaggedObject())->GetModuleValue(thread, key, false);
}

JSTaggedValue DeprecatedModuleValueAccessor::GetModuleValueOuter(JSThread* thread, JSTaggedValue key)
{
    JSTaggedValue currentModule = ModuleValueAccessor::GetCurrentModule(thread);
    return GetModuleValueOuterInternal(thread, key, currentModule);
}

JSTaggedValue DeprecatedModuleValueAccessor::GetModuleValueOuter(JSThread* thread, JSTaggedValue key,
    JSTaggedValue jsFunc)
{
    JSTaggedValue currentModule = JSFunction::Cast(jsFunc.GetTaggedObject())->GetModule(thread);
    return GetModuleValueOuterInternal(thread, key, currentModule);
}

JSTaggedValue DeprecatedModuleValueAccessor::GetModuleNamespace(JSThread* thread, JSTaggedValue localName)
{
    JSTaggedValue currentModule = ModuleValueAccessor::GetCurrentModule(thread);
    return GetModuleNamespaceInternal(thread, localName, currentModule);
}

JSTaggedValue DeprecatedModuleValueAccessor::GetModuleNamespace(JSThread* thread, JSTaggedValue localName,
    JSTaggedValue curFunc)
{
    JSTaggedValue currentModule = JSFunction::Cast(curFunc.GetTaggedObject())->GetModule(thread);
    return GetModuleNamespaceInternal(thread, localName, currentModule);
}
void DeprecatedModuleValueAccessor::StoreModuleValue(JSThread* thread, JSTaggedValue key, JSTaggedValue value)
{
    JSHandle<SourceTextModule> currentModule(thread, ModuleValueAccessor::GetCurrentModule(thread));
    StoreModuleValueInternal(thread, currentModule, key, value);
}

void DeprecatedModuleValueAccessor::StoreModuleValue(JSThread* thread, JSTaggedValue key, JSTaggedValue value,
    JSTaggedValue jsFunc)
{
    JSHandle<SourceTextModule> currentModule(thread, JSFunction::Cast(jsFunc.GetTaggedObject())->GetModule(thread));
    StoreModuleValueInternal(thread, currentModule, key, value);
}
JSTaggedValue DeprecatedModuleValueAccessor::GetModuleValueOuterInternal(JSThread* thread, JSTaggedValue key,
    JSTaggedValue curModule)
{
    if (curModule.IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "GetModuleValueOutter currentModule failed";
        UNREACHABLE();
    }
    TemporaryJSTaggedValue moduleEnvironment = SourceTextModule::Cast(curModule.GetTaggedObject())
        ->GetEnvironment(thread);
    if (moduleEnvironment.IsUndefined()) {
        return thread->GlobalConstants()->GetUndefined();
    }
    int entry = NameDictionary::Cast(moduleEnvironment.GetTaggedObject())->FindEntry(thread, key);
    if (entry == -1) {
        return thread->GlobalConstants()->GetUndefined();
    }
    JSTaggedValue resolvedBinding = NameDictionary::Cast(moduleEnvironment.GetTaggedObject())->GetValue(thread, entry);
    ASSERT(resolvedBinding.IsResolvedBinding());
    ResolvedBinding *binding = ResolvedBinding::Cast(resolvedBinding.GetTaggedObject());
    JSTaggedValue resolvedModule = binding->GetModule(thread);
    ASSERT(resolvedModule.IsSourceTextModule());
    SourceTextModule *module = SourceTextModule::Cast(resolvedModule.GetTaggedObject());
    if (module->GetTypes() == ModuleTypes::CJS_MODULE) {
        CString cjsModuleName = SourceTextModule::GetModuleName(JSTaggedValue(module));
        JSHandle<JSTaggedValue> moduleNameHandle(thread->GetEcmaVM()->GetFactory()->NewFromUtf8(cjsModuleName));
        return CjsModule::SearchFromModuleCache(thread, moduleNameHandle).GetTaggedValue();
    }
    return module->GetModuleValue(thread, binding->GetBindingName(thread), false);
}
JSTaggedValue DeprecatedModuleValueAccessor::GetModuleNamespaceInternal(JSThread* thread, JSTaggedValue localName,
    JSTaggedValue curModule)
{
    if (curModule.IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "GetModuleNamespace currentModule failed";
        UNREACHABLE();
    }
    TemporaryJSTaggedValue moduleEnvironment = SourceTextModule::Cast(curModule.GetTaggedObject())
        ->GetEnvironment(thread);
    if (moduleEnvironment.IsUndefined()) {
        return thread->GlobalConstants()->GetUndefined();
    }
    int entry = NameDictionary::Cast(moduleEnvironment.GetTaggedObject())->FindEntry(thread, localName);
    if (entry == -1) {
        return thread->GlobalConstants()->GetUndefined();
    }
    JSTaggedValue moduleNamespace = NameDictionary::Cast(moduleEnvironment.GetTaggedObject())->GetValue(thread, entry);
    ASSERT(moduleNamespace.IsModuleNamespace());
    return moduleNamespace;
}

void DeprecatedModuleValueAccessor::StoreModuleValueInternal(JSThread* thread, JSHandle<SourceTextModule> &curModule,
    JSTaggedValue key, JSTaggedValue value)
{
    if (curModule.GetTaggedValue().IsUndefined()) { // LCOV_EXCL_BR_LINE
        LOG_FULL(FATAL) << "StoreModuleValue currentModule failed";
        UNREACHABLE();
    }
    JSHandle<JSTaggedValue> keyHandle(thread, key);
    JSHandle<JSTaggedValue> valueHandle(thread, value);
    SourceTextModule::StoreModuleValue(thread, curModule, keyHandle, valueHandle);
}

JSTaggedValue ModuleValueAccessor::GetOrResolveSharedModule(JSThread* thread,
    JSHandle<SourceTextModule> &bindingModule)
{
    CString recordName = bindingModule->GetEcmaModuleRecordNameString();
    ModuleManager* moduleManager = thread->GetModuleManager();
    JSHandle<SourceTextModule> sharedModule = moduleManager->GetImportedModule(recordName);
    if (sharedModule.GetTaggedValue().IsUndefined()) {
        // sharedmodule resolved in other thread.
        CString fileName = bindingModule->GetEcmaModuleFilenameString();
        JSPandaFileExecutor::LazyExecuteModule(thread, recordName, fileName, true);
        RETURN_VALUE_IF_ABRUPT_COMPLETION(thread, JSTaggedValue::Exception());
        sharedModule = SharedModuleManager::GetInstance()->GetSModule(thread, recordName);
        if (!sharedModule.GetTaggedValue().IsSourceTextModule()) {
            CString msg = "Shared module not found after resolve: " + recordName;
            THROW_REFERENCE_ERROR_AND_RETURN(thread, msg.c_str(), JSTaggedValue::Exception());
        }
    }
    return sharedModule.GetTaggedValue();
}
} // namespace panda::ecmascript

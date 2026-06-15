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

#include "ecmascript/ic/ic_runtime.h"
#include "ecmascript/ic/ic_handler.h"
#include "ecmascript/interpreter/interpreter.h"
#include "ecmascript/interpreter/slow_runtime_stub.h"
#include "ecmascript/ic/mega_ic_cache.h"
#include "ecmascript/ic/profile_type_info.h"
#include "ecmascript/interpreter/slow_runtime_stub.h"
#include "ecmascript/js_function.h"
#include "ecmascript/js_hclass-inl.h"
#include "ecmascript/js_hclass.h"
#include "ecmascript/js_primitive_ref.h"
#include "ecmascript/js_tagged_value_wrapper.h"
#ifdef ENABLE_OBJECT_MATERIALIZATION
#include "ecmascript/js_handle.h"
#include "ecmascript/js_object.h"
#include "ecmascript/object_fast_operator-inl.h"
#endif
#include "ecmascript/shared_objects/concurrent_api_scope.h"
#include "ecmascript/shared_objects/js_shared_array.h"
#if ECMASCRIPT_ENABLE_TRACE_IC
#include "ecmascript/dfx/stackinfo/js_stackinfo.h"
#endif

namespace panda::ecmascript {

bool ICRuntime::GetHandler(const ObjectOperator &op, const JSHandle<JSHClass> &hclass,
                           JSHandle<JSTaggedValue> &handlerValue)
{
    // Solve Global IC.
    if (IsGlobalLoadIC(GetICKind())) {
        // Not support global element ic
        if (op.IsElement()) {
            return false;
        }
        // Not support global not found ic
        if (!op.IsFound()) {
            return false;
        }
        // Not support global prototype ic
        if (op.IsOnPrototype()) {
            return false;
        }
        handlerValue = LoadHandler::LoadProperty(thread_, op);
        return true;
    }

    // Solve Element IC.
    if (op.IsElement()) {
        // Not support not found element ic
        if (!op.IsFound()) {
            return false;
        }
        handlerValue = LoadHandler::LoadElement(thread_, op);
        return true;
    }

    // Solve Not Found IC.
    if (!op.IsFound()) {
        // Not support not found ic for global object
        if (hclass->IsJSGlobalObject()) {
            return false;
        }
        // Not support not found ic for dictionary mode object
        if (hclass->IsDictionaryMode()) {
            return false;
        }
        JSTaggedValue proto = hclass->GetPrototype(thread_);
        // A not-found answer needs no invalidation protocol only when either holds:
        // - proto is not an ECMAObject: the chain has ended.
        // - the receiver is shared: sendable prototype chains are sealed at build time
        //   and published sendable hclasses are structurally immutable.
        // Otherwise the answer spans a mutable prototype chain and must be guarded
        // by a ProtoChangeMarker carried in a PrototypeHandler.
        if (!proto.IsECMAObject()) {
            handlerValue = LoadHandler::LoadProperty(thread_, op);
        } else if (hclass->IsJSShared()) {
            // String will be wrappered to PRIMITIVE_STRING and cannot enter this branch.
            // Bigint will be set to mega and cannot enter this branch.
            ASSERT_LOGF(proto.IsInSharedHeap(), "prototype chain MUST be immutable");
            handlerValue = LoadHandler::LoadProperty(thread_, op);
        } else {
            handlerValue = PrototypeHandler::LoadPrototype(thread_, op, hclass);
        }
        return true;
    }

    // Solve IC On itself.
    if (!op.IsOnPrototype()) {
        handlerValue = LoadHandler::LoadProperty(thread_, op);
        return true;
    }

    // Solve IC On Prototype.
    // Prototype IC is enabled for ALL sendable types: sendable prototype chains are
    // sealed at build time, and published sendable hclasses are structurally
    // immutable (AddFieldTypeToHClass), so a cached prototype answer can never be invalidated.
    // ICRuntimeStub::LoadPrototype and PrototypeHandler::LoadPrototype both skip the
    // ProtoChangeMarker protocol for shared receivers. The ProtoCell of a PrototypeHandler
    // built for a shared receiver stays Undefined.
    handlerValue = PrototypeHandler::LoadPrototype(thread_, op, hclass);
    return true;
}

void ICRuntime::UpdateLoadHandler(const ObjectOperator &op, JSHandle<JSTaggedValue> key,
                                  JSHandle<JSTaggedValue> receiver)
{
    if (nexus_.GetICState() == ProfileTypeInfoNexus::ICState::MEGA) {
        return;
    }
    ObjectFactory *factory = thread_->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> handlerValue;
    JSHandle<JSHClass> originhclass;
    if (receiver->IsNumber()) {
        receiver = JSHandle<JSTaggedValue>::Cast(
            factory->NewJSPrimitiveRef(PrimitiveType::PRIMITIVE_NUMBER, receiver));
    } else if (receiver->IsString()) {
        originhclass = JSHandle<JSHClass>(thread_, receiver->GetTaggedObject()->GetClass());
        receiver = JSHandle<JSTaggedValue>::Cast(
            factory->NewJSPrimitiveRef(PrimitiveType::PRIMITIVE_STRING, receiver));
    } else if (receiver->IsBoolean()) {
        receiver = JSHandle<JSTaggedValue>::Cast(
            factory->NewJSPrimitiveRef(PrimitiveType::PRIMITIVE_BOOLEAN, receiver));
    }
    JSHandle<JSHClass> hclass(GetThread(), receiver->GetTaggedObject()->GetClass());

    if (!GetHandler(op, hclass, handlerValue)) {
        nexus_.SetAsMega();
        return;
    }

    if (!originhclass.GetTaggedValue().IsUndefined()) {
        hclass = originhclass;
    }
    if (IsMegaIC() && receiver->IsHeapObject()) {
        MegaICCache *cache = thread_->GetLoadMegaICCache();
        ASSERT(cache != nullptr);
        cache->Set(hclass.GetObject<JSHClass>(), key.GetTaggedValue(), handlerValue.GetTaggedValue(),
                   thread_);
        return;
    }

    if (IsNamedIC(GetICKind())) {
        nexus_.AddHandlerWithoutKey(JSHandle<JSTaggedValue>::Cast(hclass), handlerValue, key, MegaICCache::Load);
    } else if (op.IsElement()) {
        nexus_.AddElementHandler(JSHandle<JSTaggedValue>::Cast(hclass), handlerValue);
    } else {
        nexus_.AddHandlerWithKey(key, JSHandle<JSTaggedValue>::Cast(hclass), handlerValue);
    }
}

void ICRuntime::UpdateLoadStringHandler(JSHandle<JSTaggedValue> receiver)
{
    if (nexus_.GetICState() == ProfileTypeInfoNexus::ICState::MEGA) {
        return;
    }
    JSHandle<JSTaggedValue> handlerValue = LoadHandler::LoadStringElement(thread_);
    JSHandle<JSHClass> hclass(GetThread(), receiver->GetTaggedObject()->GetClass());
    nexus_.AddElementHandler(JSHandle<JSTaggedValue>::Cast(hclass), handlerValue);
}

void ICRuntime::UpdateTypedArrayHandler(JSHandle<JSTaggedValue> receiver)
{
    if (nexus_.GetICState() == ProfileTypeInfoNexus::ICState::MEGA) {
        return;
    }
    JSHandle<JSTaggedValue> handlerValue =
        LoadHandler::LoadTypedArrayElement(thread_, JSHandle<JSTypedArray>(receiver));
    JSHandle<JSHClass> hclass(GetThread(), receiver->GetTaggedObject()->GetClass());
    nexus_.AddElementHandler(JSHandle<JSTaggedValue>::Cast(hclass), handlerValue);
}

void ICRuntime::UpdateStoreHandler(const ObjectOperator &op, JSHandle<JSTaggedValue> key,
                                   JSHandle<JSTaggedValue> receiver)
{
    JSHandle<JSTaggedValue> handlerValue;
    ASSERT(op.IsFound());
    if (nexus_.GetICState() == ProfileTypeInfoNexus::ICState::MEGA) {
        return;
    }

    if (op.IsTransition()) {
        if (op.IsOnPrototype()) {
            JSHandle<JSHClass> hclass(thread_, JSHandle<JSObject>::Cast(receiver)->GetClass());
            handlerValue = TransWithProtoHandler::StoreTransition(thread_, op, hclass);
        } else {
            handlerValue = TransitionHandler::StoreTransition(thread_, op);
        }
    } else if (op.IsOnPrototype()) {
        // do not support global prototype ic
        if (IsGlobalStoreIC(GetICKind())) {
            return;
        }
        JSHandle<JSHClass> hclass(thread_, JSHandle<JSObject>::Cast(receiver)->GetClass());
        handlerValue = PrototypeHandler::StorePrototype(thread_, op, hclass);
    } else {
        handlerValue = StoreHandler::StoreProperty(thread_, op);
    }

    if (IsMegaIC() && receiver->IsHeapObject()) {
        MegaICCache *cache = thread_->GetStoreMegaICCache();
        cache->Set(JSHClass::Cast(receiverHClass_->GetTaggedObject()), **key, **handlerValue, thread_);
        return;
    }

    if (IsNamedIC(GetICKind())) {
        nexus_.AddHandlerWithoutKey(receiverHClass_, handlerValue, key, MegaICCache::Store);
    } else if (op.IsElement()) {
        // do not support global element ic
        if (IsGlobalStoreIC(GetICKind())) {
            return;
        }
        nexus_.AddElementHandler(receiverHClass_, handlerValue);
    } else {
        nexus_.AddHandlerWithKey(key, receiverHClass_, handlerValue);
    }
}

JSTaggedValue LoadICRuntime::LoadValueMiss(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> key)
{
    JSTaggedValue::RequireObjectCoercible(thread_, receiver, "Cannot load property of null or undefined");
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);

    if ((!receiver->IsJSObject() || receiver->HasOrdinaryGet()) && !receiver->IsString()) {
        nexus_.SetAsMega();
        JSHandle<JSTaggedValue> propKey = JSTaggedValue::ToPropertyKey(thread_, key);
        RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);
        return JSTaggedValue::GetProperty(thread_, receiver, propKey).GetValue().GetTaggedValue();
    }
    if (receiver->IsTypedArray() || receiver->IsSharedTypedArray()) {
        return LoadTypedArrayValueMiss(receiver, key);
    }

    // The generic JSObject::GetProperty path has no ConcurrentApiScope of its own.
    // Non-JSSharedArray receivers take the SKIP mode: the scope constructor and
    // destructor touch nothing in that mode.
    ConcurrentApiScope<JSSharedArray> sharedArrayScope(thread_, receiver,
        receiver->IsJSSharedArray() ? SCheckMode::CHECK : SCheckMode::SKIP);
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);
    ObjectOperator op(GetThread(), receiver, key);
    auto result = JSHandle<JSTaggedValue>(thread_, JSObject::GetProperty(GetThread(), &op));
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);

    if (receiver->IsString()) {
         // do not cache element
        if (!op.IsFastMode()) {
            nexus_.SetAsMega();
            return result.GetTaggedValue();
        }
        UpdateLoadStringHandler(receiver);
    } else {
        if (op.GetValue().IsAccessor()) {
            op = ObjectOperator(GetThread(), receiver, key);
        }
        RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(GetThread());
        // ic-switch
        if (!GetThread()->GetEcmaVM()->ICEnabled()) {
            nexus_.SetAsMega();
            return result.GetTaggedValue();
        }
        TraceIC(GetThread(), receiver, key);
        // do not cache element
        if (!op.IsFastMode()) {
            nexus_.SetAsMega();
            return result.GetTaggedValue();
        }
        UpdateLoadHandler(op, key, receiver);
    }

    return result.GetTaggedValue();
}

static bool IsSupportedICPrimitiveType(JSHandle<JSTaggedValue> receiver)
{
    return receiver->IsString() || receiver->IsNumber() || receiver->IsBoolean();
}

JSTaggedValue LoadICRuntime::LoadMiss(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> key)
{
    if ((!receiver->IsJSObject() || receiver->HasOrdinaryGet()) &&
         !IsSupportedICPrimitiveType(receiver)) {
        return LoadOrdinaryGet(receiver, key);
    }

    ICKind kind = GetICKind();
    // global variable find from global record firstly
    if (kind == ICKind::NamedGlobalLoadIC || kind == ICKind::NamedGlobalTryLoadIC) {
        JSTaggedValue box = SlowRuntimeStub::LdGlobalRecord(thread_, key.GetTaggedValue());
        if (!box.IsUndefined()) {
            ASSERT(box.IsPropertyBox());
            if (nexus_.GetICState() != ProfileTypeInfoNexus::ICState::MEGA) {
                nexus_.AddGlobalRecordHandler(JSHandle<JSTaggedValue>(thread_, box));
            }
            return PropertyBox::Cast(box.GetTaggedObject())->GetValue(thread_);
        }
    }

    if (key->IsJSFunction()) { // key is a private getter
        return CallPrivateGetter(receiver, key);
    }

    ObjectOperator op(GetThread(), receiver, key);
    auto result = JSHandle<JSTaggedValue>(thread_, JSObject::GetProperty(GetThread(), &op));
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);
    if (op.GetValue().IsAccessor()) {
        op = ObjectOperator(GetThread(), receiver, key);
    }
    if (!op.IsFound() && kind == ICKind::NamedGlobalTryLoadIC) {
        return SlowRuntimeStub::ThrowReferenceError(GetThread(), key.GetTaggedValue(), " is not defined");
    }
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(GetThread());
    // ic-switch
    if (!GetThread()->GetEcmaVM()->ICEnabled()) {
        nexus_.SetAsMega();
        return result.GetTaggedValue();
    }
    TraceIC(GetThread(), receiver, key);

#if ENABLE_V70_OPTIMIZATION
    if (!op.IsFastMode() && (op.IsFound() || op.GetHolder()->IsJSProxy())) {
        nexus_.SetAsMegaForTraceSlowMode(op);
        return result.GetTaggedValue();
    }
#else
    if (!op.IsFastMode()) {
        nexus_.SetAsMegaForTraceSlowMode(op);
        return result.GetTaggedValue();
    }
#endif
    UpdateLoadHandler(op, key, receiver);
    return result.GetTaggedValue();
}

JSTaggedValue LoadICRuntime::LoadOrdinaryGet(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> key)
{
    nexus_.SetAsMega();
    JSHandle<JSTaggedValue> propKey = JSTaggedValue::ToPropertyKey(thread_, key);
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);
    return JSTaggedValue::GetProperty(thread_, receiver, propKey).GetValue().GetTaggedValue();
}

inline JSTaggedValue LoadICRuntime::CallPrivateGetter(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> key)
{
    JSHandle<JSTaggedValue> undefined = thread_->GlobalConstants()->GetHandledUndefined();
    EcmaRuntimeCallInfo* info =
        EcmaInterpreter::NewRuntimeCallInfo(thread_, key, receiver, undefined, 0); // 0: getter has 0 argument
    JSTaggedValue resGetter = JSFunction::Call(info);
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);
    return resGetter;
}

JSTaggedValue LoadICRuntime::LoadTypedArrayValueMiss(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> key)
{
    JSHandle<JSTaggedValue> propKey = JSTaggedValue::ToPropertyKey(GetThread(), key);
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(GetThread());
    JSTaggedValue numericIndex = JSTaggedValue::CanonicalNumericIndexString(GetThread(), propKey);
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(GetThread());
    if (!numericIndex.IsUndefined()) {
        if (!JSTypedArray::IsValidIntegerIndex(GetThread(), receiver, numericIndex) ||
            !GetThread()->GetEcmaVM()->ICEnabled()) {
            nexus_.SetAsMega();
            return JSTaggedValue::GetProperty(GetThread(), receiver, propKey).GetValue().GetTaggedValue();
        }
        UpdateTypedArrayHandler(receiver);
        JSHandle<JSTaggedValue> indexHandle(GetThread(), numericIndex);
        JSTaggedNumber integerValue = JSTaggedValue::ToInteger(GetThread(), indexHandle);
        RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(GetThread());
        uint32_t index = static_cast<uint32_t>(integerValue.ToInt32());
        JSType type = receiver->GetTaggedObject()->GetClass()->GetObjectType();
        return JSTypedArray::FastGetPropertyByIndex(GetThread(), receiver.GetTaggedValue(), index, type);
    } else {
        ObjectOperator op(GetThread(), receiver, key);
        auto result = JSHandle<JSTaggedValue>(GetThread(), JSObject::GetProperty(GetThread(), &op));
        RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(GetThread());
        if (op.GetValue().IsAccessor()) {
            op = ObjectOperator(GetThread(), receiver, key);
        }
        RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(GetThread());
        // ic-switch
        if (!GetThread()->GetEcmaVM()->ICEnabled()) {
            nexus_.SetAsMega();
            return result.GetTaggedValue();
        }
        TraceIC(GetThread(), receiver, key);
        // do not cache element
        if (!op.IsFastMode()) {
            nexus_.SetAsMega();
            return result.GetTaggedValue();
        }
        UpdateLoadHandler(op, key, receiver);
        return result.GetTaggedValue();
    }
}

JSTaggedValue StoreICRuntime::StoreMissNotJSObject(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> key,
                                                   JSHandle<JSTaggedValue> value)
{
    nexus_.SetAsMega();
    JSTaggedValue::SetProperty(GetThread(), receiver, key, value, true);
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);
    return JSTaggedValue::Undefined();
}

#ifdef ENABLE_OBJECT_MATERIALIZATION
bool StoreICRuntime::TryStore(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> key,
                              JSHandle<JSTaggedValue> value, ObjectOperator &op, bool isOwn,
                              bool isDefPropByName, bool *isAccessor, bool defineSemantics)
#else
bool StoreICRuntime::TryStore(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> value,
                              ObjectOperator &op, bool isOwn, bool isDefPropByName, bool *isAccessor)
#endif
{
    bool success = false;
#ifdef ENABLE_OBJECT_MATERIALIZATION
    if (isOwn && (!isDefPropByName || defineSemantics)) {
#else
    if (isOwn && !isDefPropByName) {
#endif
        bool enumerable = !(receiver->IsClassPrototype() || receiver->IsClassConstructor());
        PropertyDescriptor desc(thread_, value, true, enumerable, true);
        success = JSObject::DefineOwnProperty(thread_, &op, desc);
#ifdef ENABLE_OBJECT_MATERIALIZATION
        if (!success && defineSemantics) {
            success = JSObject::CreateDataProperty(thread_, JSHandle<JSObject>(receiver), key, value);
        }
#endif
    } else {
        success = JSObject::SetPropertyForData(&op, value, isAccessor);
    }
    return success;
}

JSTaggedValue StoreICRuntime::StoreMissJSSharedArray(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> key,
                                                     JSHandle<JSTaggedValue> value)
{
    bool success = JSSharedArray::SetProperty(thread_, receiver, key, value, true, SCheckMode::CHECK);
    if (thread_->HasPendingException() || !success) {
        nexus_.SetAsMega();
        return JSTaggedValue::Exception();
    }
    if (!GetThread()->GetEcmaVM()->ICEnabled()) {
        nexus_.SetAsMega();
        return JSTaggedValue::Undefined();
    }
    if (nexus_.GetICState() == ProfileTypeInfoNexus::ICState::MEGA) {
        return JSTaggedValue::Undefined();
    }
    if (GetICKind() != ICKind::StoreIC) {
        nexus_.SetAsMega();
        return JSTaggedValue::Undefined();
    }
    ObjectOperator op(GetThread(), receiver, key);
    if (!op.IsFastMode() || !op.IsElement() || !op.IsFound()) {
        nexus_.SetAsMega();
        return JSTaggedValue::Undefined();
    }
    // Build the S_ELEMENT handler without the generic StoreProperty path.
    uint64_t handler = 0;
    JSHandle<JSTaggedValue> handlerValue = StoreHandler::StoreElement(thread_, receiver, handler);
    nexus_.AddElementHandler(receiverHClass_, handlerValue);
    return JSTaggedValue::Undefined();
}

JSTaggedValue StoreICRuntime::StoreMissICDisable(ObjectOperator *op, JSHandle<JSTaggedValue> value,
                                                 bool success, bool isAccessor)
{
    nexus_.SetAsMega();
    if (!success) {
        return JSTaggedValue::Exception();
    }
    if (isAccessor) {
        return HandleAccesor(op, value);
    }
    return JSTaggedValue::Undefined();
}

JSTaggedValue StoreICRuntime::StoreMissUpdateGlobalRecord(JSTaggedValue box, JSHandle<JSTaggedValue> key,
                                                          JSHandle<JSTaggedValue> value)
{
    ASSERT(box.IsPropertyBox());
    SlowRuntimeStub::TryUpdateGlobalRecord(thread_, key.GetTaggedValue(), value.GetTaggedValue());
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);
    if (nexus_.GetICState() != ProfileTypeInfoNexus::ICState::MEGA) {
        nexus_.AddGlobalRecordHandler(JSHandle<JSTaggedValue>(thread_, box));
    }
    return JSTaggedValue::Undefined();
}

void StoreICRuntime::StoreMissUpdateIC(ObjectOperator &op, JSHandle<JSTaggedValue> receiver,
                                       JSHandle<JSTaggedValue> key, JSHandle<JSTaggedValue> value,
                                       bool success)
{
    TraceIC(GetThread(), receiver, key);
    if (success) {
        UpdateStoreHandler(op, key, receiver);
    }
    nexus_.SetAsMegaIfUndefined();
}

#ifdef ENABLE_OBJECT_MATERIALIZATION
JSTaggedValue StoreICRuntime::StoreMiss(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> key,
                                        JSHandle<JSTaggedValue> value, bool isOwn, bool isDefPropByName,
                                        bool defineSemantics)
#else
JSTaggedValue StoreICRuntime::StoreMiss(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> key,
                                        JSHandle<JSTaggedValue> value, bool isOwn, bool isDefPropByName)
#endif
{
    ICKind kind = GetICKind();
    if (IsValueIC(kind)) {
        key = JSTaggedValue::ToPropertyKey(GetThread(), key);
    }
    if (!receiver->IsJSObject() || receiver->HasOrdinaryGet()) {
        return StoreMissNotJSObject(receiver, key, value);
    }
    if (receiver->IsTypedArray() || receiver->IsSharedTypedArray()) {
        return StoreTypedArrayValueMiss(receiver, key, value);
    }

    // global variable find from global record firstly
    if (kind == ICKind::NamedGlobalStoreIC || kind == ICKind::NamedGlobalTryStoreIC) {
        JSTaggedValue box = SlowRuntimeStub::LdGlobalRecord(thread_, key.GetTaggedValue());
        if (!box.IsUndefined()) {
            return StoreMissUpdateGlobalRecord(box, key, value);
        }
    }
    UpdateReceiverHClass(JSHandle<JSTaggedValue>(GetThread(), JSHandle<JSObject>::Cast(receiver)->GetClass()));

    // Element IC for JSSharedArray stores: the store itself stays on the locked slow path. After a successful
    // in-bounds fast element store, distill a clean S_ELEMENT handler whose hit path re-reads elements/length
    // every time and conservatively fast-paths only trivially-shareable values.
    if (receiver->IsJSSharedArray()) {
        return StoreMissJSSharedArray(receiver, key, value);
    }
    if (key->IsJSFunction()) { // key is a private setter
        return CallPrivateSetter(receiver, key, value);
    }

    ObjectOperator op(GetThread(), receiver, key, isOwn ? OperatorType::OWN : OperatorType::PROTOTYPE_CHAIN);
    // Capture COW before the store replaces the backing array with a writable copy.
    op.SetElementsWereCOW(op.IsElement() && receiver->IsJSArray() &&
                         JSHandle<JSObject>::Cast(receiver)->GetElements(thread_).IsCOWArray());
    if (!op.IsFound()) {
        if (kind == ICKind::NamedGlobalStoreIC) {
            PropertyAttributes attr = PropertyAttributes::Default(true, true, false);
            op.SetAttr(attr);
        } else if (kind == ICKind::NamedGlobalTryStoreIC) {
            return SlowRuntimeStub::ThrowReferenceError(GetThread(), key.GetTaggedValue(), " is not defined");
        }
    }

    // If op is Accessor, it may change the properties of receiver or receiver's proto,
    // causing IC compute errors, so move SetPropertyForAccessor to be executed after UpdateStoreHandler.
    bool isAccessor = false;
#ifdef ENABLE_OBJECT_MATERIALIZATION
    bool success = TryStore(receiver, key, value, op, isOwn, isDefPropByName, &isAccessor, defineSemantics);
#else
    bool success = TryStore(receiver, value, op, isOwn, isDefPropByName, &isAccessor);
#endif
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);

    // IC Disable
    if (!GetThread()->GetEcmaVM()->ICEnabled() || !op.IsFastMode()) {
        return StoreMissICDisable(&op, value, success, isAccessor);
    }

    StoreMissUpdateIC(op, receiver, key, value, success);
    if (isAccessor) {
        return HandleAccesor(&op, value);
    }
    return success ? JSTaggedValue::Undefined() : JSTaggedValue::Exception();
}

inline JSTaggedValue StoreICRuntime::CallPrivateSetter(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> key,
                                                       JSHandle<JSTaggedValue> value)
{
    JSHandle<JSTaggedValue> undefined = thread_->GlobalConstants()->GetHandledUndefined();
    EcmaRuntimeCallInfo* info =
        EcmaInterpreter::NewRuntimeCallInfo(thread_, key, receiver, undefined, 1); // 1: setter has 1 argument
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);
    info->SetCallArg(value.GetTaggedValue());
    JSTaggedValue resSetter = JSFunction::Call(info);
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);
    return resSetter;
}

JSTaggedValue StoreICRuntime::StoreTypedArrayValueMiss(JSHandle<JSTaggedValue> receiver, JSHandle<JSTaggedValue> key,
                                                       JSHandle<JSTaggedValue> value)
{
    JSHandle<JSTaggedValue> propKey = JSTaggedValue::ToPropertyKey(GetThread(), key);
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(GetThread());
    JSTaggedValue numericIndex = JSTaggedValue::CanonicalNumericIndexString(GetThread(), propKey);
    RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(GetThread());
    if (!numericIndex.IsUndefined()) {
        if (!JSTypedArray::IsValidIntegerIndex(GetThread(), receiver, numericIndex) || value->IsECMAObject() ||
            !GetThread()->GetEcmaVM()->ICEnabled()) {
            nexus_.SetAsMega();
            bool success = JSTaggedValue::SetProperty(GetThread(), receiver, propKey, value, true);
            RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(GetThread());
            return success ? JSTaggedValue::Undefined() : JSTaggedValue::Exception();
        }
        UpdateTypedArrayHandler(receiver);
        JSHandle<JSTaggedValue> indexHandle(GetThread(), numericIndex);
        JSTaggedNumber integerValue = JSTaggedValue::ToInteger(GetThread(), indexHandle);
        RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(GetThread());
        uint32_t index = static_cast<uint32_t>(integerValue.ToInt32());
        JSType type = receiver->GetTaggedObject()->GetClass()->GetObjectType();
        return JSTypedArray::FastSetPropertyByIndex(GetThread(), receiver.GetTaggedValue(), index,
                                                    value.GetTaggedValue(), type);
    } else {
        UpdateReceiverHClass(JSHandle<JSTaggedValue>(GetThread(), JSHandle<JSObject>::Cast(receiver)->GetClass()));
        ObjectOperator op(GetThread(), receiver, key);

        // If op is Accessor, it may change the properties of receiver or receiver's proto,
        // causing IC compute errors, so move SetPropertyForAccessor to be executed after UpdateStoreHandler.
        bool isAccessor = false;
        bool success = JSObject::SetPropertyForData(&op, value, &isAccessor);
        RETURN_EXCEPTION_IF_ABRUPT_COMPLETION(thread_);

        // IC Disable
        if (!GetThread()->GetEcmaVM()->ICEnabled() || !op.IsFastMode()) {
            nexus_.SetAsMega();
            if (!success) {
                return JSTaggedValue::Exception();
            }
            if (isAccessor) {
                return HandleAccesor(&op, value);
            }
            return JSTaggedValue::Undefined();
        }

        TraceIC(GetThread(), receiver, key);
        if (success) {
            UpdateStoreHandler(op, key, receiver);
        }
        nexus_.SetAsMegaIfUndefined();
        if (isAccessor) {
            return HandleAccesor(&op, value);
        }
        return success ? JSTaggedValue::Undefined() : JSTaggedValue::Exception();
    }
}

JSTaggedValue StoreICRuntime::HandleAccesor(ObjectOperator *op, const JSHandle<JSTaggedValue> &value)
{
    bool success = JSObject::SetPropertyForAccessor(op, value);
    if (thread_->HasPendingException()) {
        nexus_.SetAsMega();
        return JSTaggedValue::Exception();
    }
    return success ? JSTaggedValue::Undefined() : JSTaggedValue::Exception();
}

void ICRuntime::TraceIC([[maybe_unused]] JSThread *thread,
                        [[maybe_unused]] JSHandle<JSTaggedValue> receiver,
                        [[maybe_unused]] JSHandle<JSTaggedValue> key) const
{
#if ECMASCRIPT_ENABLE_TRACE_IC
    // If BackTrace affects IC, can choose not to execute it.
    std::string strTraceIC = "Miss Func BackTrace: ";
    std::vector<JsFrameInfo> jsStackInfo = JsStackInfo::BuildJsStackInfo(thread, true);
    if (jsStackInfo.empty()) {
        strTraceIC += "empty";
    } else {
        JsFrameInfo jsFrameInfo = jsStackInfo.front();
        size_t pos = jsFrameInfo.pos.find(':', 0);
        if (pos != CString::npos) {
            int lineNumber = std::stoi(jsFrameInfo.pos.substr(0, pos));
            int columnNumber = std::stoi(jsFrameInfo.pos.substr(pos + 1));
            if (!jsFrameInfo.fileName.empty()) {
                SourceMap::GetInstance().TranslateUrlPositionBySourceMap(
                    jsFrameInfo.fileName, lineNumber, columnNumber, jsFrameInfo.packageName);
            }
        }
        strTraceIC += "funcName: " + jsFrameInfo.functionName + ", url: " +
            jsFrameInfo.fileName + ":" + jsFrameInfo.pos;
    }
    LOG_ECMA(ERROR) << strTraceIC;

    auto kind = ICKindToString(GetICKind());
    auto state = ProfileTypeInfoNexus::ICStateToString(nexus_.GetICState());
    if (key->IsString()) {
        auto keyStrHandle = JSHandle<EcmaString>::Cast(key);
        LOG_ECMA(ERROR) << kind << " miss, key is: " << EcmaStringAccessor(keyStrHandle).ToCString(thread)
                        << ", icstate is: " << state
                        << ", slotid is: " << GetSlotId();
    } else {
        LOG_ECMA(ERROR) << kind << " miss, "
                        << ", icstate is " << state
                        << ", slotid is:" << GetSlotId();
    }
    if (receiver->IsNumber()) {
        LOG_ECMA(ERROR) << "primitiveNumberIc ";
    } else if (receiver->IsBoolean()) {
        LOG_ECMA(ERROR) << "primitiveBooleanIc ";
    } else if (receiver->IsString()) {
        LOG_ECMA(ERROR) << "primitiveStringIc ";
    } else {
        JSHClass *jshclass = receiver->GetTaggedObject()->GetClass();
        LOG_ECMA(ERROR) << "receiver DictionaryMode is: " << jshclass->IsDictionaryMode()
                        << ", hclass is: "<< std::hex << jshclass;
    }
#endif
}
}  // namespace panda::ecmascript

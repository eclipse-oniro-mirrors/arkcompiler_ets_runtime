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

#ifndef ECMASCRIPT_STRING_TABLE_CHAINED_HASH_MAP_INL_H
#define ECMASCRIPT_STRING_TABLE_CHAINED_HASH_MAP_INL_H

#include "chained_hash_map.h"
#include "common_components/log/log.h"
#include "ecmascript/ecma_macros.h"
#include "ecmascript/mem/region.h"
#include "ecmascript/runtime_lock.h"
#include "ecmascript/string/base_string.h"
#include "ecmascript/string/integer_cache.h"
#include "ecmascript/string/line_string-inl.h"
#include "objects/readonly_handle.h"

namespace panda::ecmascript {
template<typename Fn>
void ChainedHashMap::ForEachBucketHeadInPartition(uint32_t partitionID, Fn&& fn,
                                                  std::memory_order order)
{
    DCHECK_CC(partitionID < ChainedHashMapConfig::SWEEP_PARTITION_COUNT);
    uint32_t begin = partitionID << sweepPartitionToMapShift_;
    uint32_t end = (partitionID + 1) << sweepPartitionToMapShift_;
    for (uint32_t index = begin; index < end; ++index) {
        ChainedHashMapEntry* bucketHead = buckets_[index].load(order);
        if (bucketHead == nullptr) {
            continue;
        }
        fn(bucketHead, index);
    }
}

template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <bool FilterByPartialHash, typename Pred>
BaseString* ChainedHashMapOperation<SlotBarrier>::FindInChain(Entry* head, uint32_t key, Pred&& pred)
{
    // No safepoint is allowed during this traversal, so one phase snapshot is enough.
    bool sweeping = chainedHashMap_->IsUpdatingWeakRef();
#if ENABLE_CHAIN_HASH_OPTIMIZATION
    const uint32_t partialKey = key >> ChainedHashMapEntry::PARTIAL_HASH_KEY_SHIFT;
    Entry* current = head;
    while (current != nullptr) {
        Entry* next = current->Overflow().load(std::memory_order_acquire);
        if (next != nullptr) {
            constexpr uint32_t prefetchLocality = 2;
            __builtin_prefetch(next, 0, prefetchLocality);
        }
        // Filter by the packed partial hash first: entries whose mix hashcode
        // differs from the key cannot match, so they are skipped without
        // dereferencing the stored string.
        if (!FilterByPartialHash) {
            BaseString* oldValue = GetValue(current, sweeping);
            if (!IsNull(oldValue) && oldValue->GetMixHashcode() == key && std::invoke(pred, oldValue)) {
                return oldValue;
            }
        } else {
            if (current->GetPartialHash() == partialKey) {
                BaseString* oldValue = GetValue(current, sweeping);
                if (!IsNull(oldValue) && oldValue->GetMixHashcode() == key && std::invoke(pred, oldValue)) {
                    return oldValue;
                }
            }
        }
        current = next;
    }
#else
    for (Entry* current = head; current != nullptr; current = current->Overflow().load(std::memory_order_acquire)) {
        auto oldValue = GetValue(current, sweeping);
        if (IsNull(oldValue)) {
            continue;
        }
        if (oldValue->GetMixHashcode() != key) {
            continue;
        }
        if (std::invoke(pred, oldValue)) {
            return oldValue;
        }
    }
#endif
    return nullptr;
}

#if ENABLE_CHAIN_HASH_OPTIMIZATION
// Publishes a fully constructed entry at the head of its bucket, see the
// declaration in chained_hash_map.h for the contract.
template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template<typename EqualsCallback>
BaseString* ChainedHashMapOperation<SlotBarrier>::PublishEntryNoClobber(
    uint32_t mapIndex, uint32_t key, Entry* newEntry, EqualsCallback&& equalsCallback)
{
    while (true) {
        Entry* head = chainedHashMap_->GetBucket(mapIndex).load(std::memory_order_acquire);
        BaseString* existing = FindInChain(head, key, equalsCallback);
        if (existing != nullptr) {
            return existing;
        }
        newEntry->Overflow().store(head, std::memory_order_release);
        Entry* expected = head;
        if (chainedHashMap_->CompareExchangeBucket(mapIndex, expected, newEntry)) {
            chainedHashMap_->AddWaitClearToSpaceTagEntry(newEntry);
            return nullptr;
        }
        // CAS failed: a concurrent insert won the race, re-scan and retry.
    }
}
#endif

template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
void ChainedHashMapOperation<SlotBarrier>::InsertWithLockHeld(JSThread* thread, uint32_t mapIndex, BaseString* value)
{
    DCHECK_CC(value != nullptr);
    value->SetIsInternString();
    IntegerCache::InitIntegerCache(value);
    Entry* newEntry = NewEntry(thread, value);
    Entry* oldEntry = Entry::ResolveForwarded(GetBucketHead(mapIndex));
    chainedHashMap_->Insert(mapIndex, oldEntry, newEntry);
    chainedHashMap_->AddWaitClearToSpaceTagEntry(newEntry);
}

// Load<false> returns an equal interned string if present.
// Load<true> is used by validity checks and returns a hash-colliding non-equal string if present.
template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <bool IsCheck, typename ReadBarrier>
BaseString* ChainedHashMapOperation<SlotBarrier>::Load(ReadBarrier&& readBarrier, uint32_t key, BaseString* value)
{
    uint32_t mapIndex = GetIDFromHash(key);
    return FindInChain<false>(GetBucketHead(mapIndex), key, [&](BaseString* oldValue) {
        bool equal = BaseString::StringsAreEqual(std::forward<ReadBarrier>(readBarrier), oldValue, value);
        if constexpr (IsCheck) {
            return !equal;
        } else {
            return equal;
        }
    });
}

#if ENABLE_CHAIN_HASH_OPTIMIZATION
// See the declaration in chained_hash_map.h.
template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <typename EqualsCallback>
BaseString* ChainedHashMapOperation<SlotBarrier>::TryPublishLockFree(uint32_t mapIndex, uint32_t key,
                                                                     Entry* newEntry, BaseString* value,
                                                                     EqualsCallback&& equalsCallback)
{
    // The loader allocates and may park at a GC safepoint; the STW string-table
    // sweep frees entries and rewrites buckets without taking this mutex, and a
    // freed entry can be reallocated and re-linked by a racing insert (ABA).
    Entry* publishBase = GetBucketHead(mapIndex);
    BaseString* found = FindInChain(publishBase, key, equalsCallback);
    if (found != nullptr) {
        return found;
    }

    // Speculatively link to the re-read head and publish without the mutex.
    newEntry->Overflow().store(publishBase, std::memory_order_release);
    Entry* expected = publishBase;
    if (LIKELY(chainedHashMap_->CompareExchangeBucket(mapIndex, expected, newEntry))) {
        chainedHashMap_->AddWaitClearToSpaceTagEntry(newEntry);
        return value;
    }

    // CAS failed: the CAS wrote the current head back into |expected|; re-scan
    // the whole chain from it before giving up.
    found = FindInChain(expected, key, equalsCallback);
    if (found != nullptr) {
        return found;
    }
    // Tell the caller to fall back to the mutex-protected publish path; the
    // caller still owns newEntry.
    return nullptr;
}
#endif

// LoadOrStore returns the existing value of the key, if it exists.
// Otherwise, call the callback function to create a value,
// store the value, and return the value
template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <bool IsLock, typename LoaderCallback, typename EqualsCallback>
BaseString* ChainedHashMapOperation<SlotBarrier>::LoadOrStore(JSThread* thread, uint32_t key,
                                                              LoaderCallback loaderCallback,
                                                              EqualsCallback equalsCallback)
{
    uint32_t mapIndex = GetIDFromHash(key);
    [[maybe_unused]] uint32_t depth = 0;
    Entry* head = GetBucketHead(mapIndex);
    BaseString* existing = FindInChain(head, key, [&](BaseString* oldValue) {
        ++depth;
        return std::invoke(equalsCallback, oldValue);
    });
    if (existing != nullptr) {
#if ECMASCRIPT_ENABLE_TRACE_STRING_TABLE
        TraceFindSuccessDepth(depth);
#endif
        return existing;
    }

#if ECMASCRIPT_ENABLE_TRACE_STRING_TABLE
    TraceFindFail();
#endif

#if ENABLE_CHAIN_HASH_OPTIMIZATION
    // Lock-free fast path: create the string via the loader, then publish it
    // with CAS instead of the mutex-protected insert.
    common::ReadOnlyHandle<BaseString> str = std::invoke(std::forward<LoaderCallback>(loaderCallback));
    BaseString* value = *str;
    DCHECK_CC(value != nullptr);
    value->SetIsInternString();
    IntegerCache::InitIntegerCache(value);
    Entry* newEntry = NewEntry(thread, value);
    BaseString* published = TryPublishLockFree(mapIndex, key, newEntry, value, equalsCallback);
    if (published != nullptr) {
        return published;
    }

    // Publication failed: fall back to the mutex-protected publish path
    // (newEntry is still owned by this thread).
    if constexpr (IsLock) {
        RuntimeLock(thread, chainedHashMap_->GetMutex());
    }
    value = *str;
    newEntry = NewEntry(thread, value);
    BaseString* found = PublishEntryNoClobber(mapIndex, key, newEntry, equalsCallback);
    if constexpr (IsLock) {
        chainedHashMap_->GetMutex().Unlock();
    }
    if (found != nullptr) {
        return found;
    }
    return value;
#else
    common::ReadOnlyHandle<BaseString> str = std::invoke(std::forward<LoaderCallback>(loaderCallback));
    // lock and double-check
    if constexpr (IsLock) {
        RuntimeLock(thread, chainedHashMap_->GetMutex());
    }

    // Re-scan unconditionally: the unlocked scan above cannot prove absence —
    // entries freed by a GC sweep while this thread was unlocked (loader call,
    // lock wait) can be reallocated at the same address (ABA), hiding a racing
    // insertion of an equal string.
    existing = FindInChain(GetBucketHead(mapIndex), key, equalsCallback);
    if (existing != nullptr) {
        if constexpr (IsLock) {
            chainedHashMap_->GetMutex().Unlock();
        }
        return existing;
    }

    BaseString* value = *str;
    InsertWithLockHeld(thread, mapIndex, value);
    if constexpr (IsLock) {
        chainedHashMap_->GetMutex().Unlock();
    }
    return value;
#endif
}

// JIT interning paths must lock the hash map before creating the string.
template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <typename LoaderCallback, typename EqualsCallback>
BaseString* ChainedHashMapOperation<SlotBarrier>::LoadOrStoreForJit(JSThread* thread, uint32_t key,
                                                                    LoaderCallback loaderCallback,
                                                                    EqualsCallback equalsCallback)
{
    uint32_t mapIndex = GetIDFromHash(key);
    BaseString* existing = FindInChain(GetBucketHead(mapIndex), key, equalsCallback);
    if (existing != nullptr) {
        return existing;
    }
    // JIT needs to lock before creating the object.
    RuntimeLock(thread, chainedHashMap_->GetMutex());

    // Re-scan unconditionally: the unlocked scan above cannot prove absence —
    // entries freed by a GC sweep while this thread was unlocked can be
    // reallocated at the same address (ABA), hiding a racing insertion of an
    // equal string.
    existing = FindInChain(GetBucketHead(mapIndex), key, equalsCallback);
    if (existing != nullptr) {
        chainedHashMap_->GetMutex().Unlock();
        return existing;
    }
    BaseString* value = std::invoke(std::forward<LoaderCallback>(loaderCallback));
    // The loader allocates and may park at a GC safepoint while the mutex is
    // held; the STW string-table sweep mutates chains and frees entries without
    // taking the mutex, so every Entry* captured above is stale now. Re-scan
    // from a fresh bucket head before inserting.
#if ENABLE_CHAIN_HASH_OPTIMIZATION
    // Publish with CAS so a racing lock-free insert is not unlinked by a
    // plain bucket store.
    value->SetIsInternString();
    IntegerCache::InitIntegerCache(value);
    Entry* newEntry = NewEntry(thread, value);
    BaseString* found = PublishEntryNoClobber(mapIndex, key, newEntry, equalsCallback);
    if (found != nullptr) {
        chainedHashMap_->GetMutex().Unlock();
        return found;
    }
    chainedHashMap_->GetMutex().Unlock();
    return value;
#else
    existing = FindInChain(GetBucketHead(mapIndex), key, equalsCallback);
    if (existing != nullptr) {
        chainedHashMap_->GetMutex().Unlock();
        return existing;
    }
    InsertWithLockHeld(thread, mapIndex, value);
    chainedHashMap_->GetMutex().Unlock();
    return value;
#endif
}

// StoreOrLoad creates the value via loaderCallback BEFORE taking the mutex:
// the loader allocates and may park at a GC safepoint, and the STW string-table
// sweep mutates bucket chains and frees entries without taking this mutex, so
// neither the lock nor any Entry* may be held across the loader call. It then
// locks, re-checks the bucket, and inserts (the created string is discarded if
// a racing thread interned an equal one first).
template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <typename LoaderCallback, typename EqualsCallback>
BaseString* ChainedHashMapOperation<SlotBarrier>::StoreOrLoad(JSThread* thread, uint32_t key,
                                                              LoaderCallback loaderCallback,
                                                              EqualsCallback equalsCallback)
{
    uint32_t mapIndex = GetIDFromHash(key);
    common::ReadOnlyHandle<BaseString> str = std::invoke(std::forward<LoaderCallback>(loaderCallback));

#if ENABLE_CHAIN_HASH_OPTIMIZATION
    // Publish with CAS (PublishEntryNoClobber) so a racing lock-free
    // insert is not unlinked by a plain bucket store. Entry construction
    // is moved out of the critical section.
    RuntimeLock(thread, chainedHashMap_->GetMutex());
    BaseString* value = *str;
    DCHECK_CC(value != nullptr);
    value->SetIsInternString();
    IntegerCache::InitIntegerCache(value);
    Entry* newEntry = NewEntry(thread, value);
    BaseString* found = PublishEntryNoClobber(mapIndex, key, newEntry, equalsCallback);
    chainedHashMap_->GetMutex().Unlock();
    if (found != nullptr) {
        return found;
    }
    return value;
#else
    // lock and double-check
    RuntimeLock(thread, chainedHashMap_->GetMutex());

    BaseString* existing = FindInChain(GetBucketHead(mapIndex), key, equalsCallback);
    if (existing != nullptr) {
        chainedHashMap_->GetMutex().Unlock();
        return existing;
    }

    BaseString* value = *str;
    InsertWithLockHeld(thread, mapIndex, value);
    chainedHashMap_->GetMutex().Unlock();
    return value;
#endif
}

// Returns the matched interned string, or nullptr if no equal string exists.
template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <typename ReadBarrier>
BaseString* ChainedHashMapOperation<SlotBarrier>::Load(ReadBarrier&& readBarrier, uint32_t key, BaseString* value)
{
    uint32_t mapIndex = GetIDFromHash(key);
    return FindInChain(GetBucketHead(mapIndex), key, [&](BaseString* oldValue) {
        return BaseString::StringsAreEqual(std::forward<ReadBarrier>(readBarrier), oldValue, value);
    });
}

// Looks up an interned string equal to string[offset, offset + utf8Len).
template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <typename ReadBarrier>
BaseString* ChainedHashMapOperation<SlotBarrier>::Load(ReadBarrier&& readBarrier, uint32_t key,
                                                       const common::ReadOnlyHandle<BaseString>& string,
                                                       uint32_t offset, uint32_t utf8Len)
{
    uint32_t mapIndex = GetIDFromHash(key);
    DCHECK_CC(!string.IsEmpty());
    const uint8_t* utf8Data = common::ReadOnlyHandle<LineString>::Cast(string)->GetDataUtf8() + offset;
    return FindInChain(GetBucketHead(mapIndex), key, [&](BaseString* oldValue) {
        return BaseString::StringIsEqualUint8Data(
            std::forward<ReadBarrier>(readBarrier), oldValue, utf8Data, utf8Len, true);
    });
}

// StoreOrLoad recomputes mapIndex from key and obtains the mutex, then
// re-checks the bucket under the lock before inserting.
template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <bool threadState, typename ReadBarrier, typename HandleType>
BaseString* ChainedHashMapOperation<SlotBarrier>::StoreOrLoad(JSThread* thread, ReadBarrier&& readBarrier, uint32_t key,
                                                              HandleType str)
{
    uint32_t mapIndex = GetIDFromHash(key);
    if constexpr (threadState) {
        RuntimeLock(thread, chainedHashMap_->GetMutex());
    } else {
        chainedHashMap_->GetMutex().Lock();
    }

#if ENABLE_CHAIN_HASH_OPTIMIZATION
    // Publish with CAS (PublishEntryNoClobber) so a racing lock-free
    // insert is not unlinked by a plain bucket store.
    BaseString* value = *str;
    value->SetIsInternString();
    IntegerCache::InitIntegerCache(value);
    Entry* newEntry = NewEntry(thread, value);
    BaseString* found = PublishEntryNoClobber(mapIndex, key, newEntry, [&](BaseString* oldValue) {
        return BaseString::StringsAreEqual(std::forward<ReadBarrier>(readBarrier), oldValue, *str);
    });
    chainedHashMap_->GetMutex().Unlock();
    if (found != nullptr) {
        return found;
    }
    return value;
#else
    BaseString* existing = FindInChain(GetBucketHead(mapIndex), key, [&](BaseString* oldValue) {
        return BaseString::StringsAreEqual(std::forward<ReadBarrier>(readBarrier), oldValue, *str);
    });
    if (existing != nullptr) {
        chainedHashMap_->GetMutex().Unlock();
        return existing;
    }

    BaseString* value = *str;
    InsertWithLockHeld(thread, mapIndex, value);
    chainedHashMap_->GetMutex().Unlock();
    return value;
#endif
}

template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
bool ChainedHashMapOperation<SlotBarrier>::CheckWeakRef(const WeakRootVisitor& visitor, uint64_t word,
                                                        uint64_t& resolvedWord)
{
    resolvedWord = word;
    auto* object = reinterpret_cast<TaggedObject*>(
        Entry::ValueFromWord<ChainedHashMapConfig::NoSlotBarrier>(word));
    // Fresh entries inserted during the concurrent window are to-space tagged and must not
    // be judged: their values were allocated after this round's marking and would read as
    // dead. One case is still judged — a value that sits in a region this round evacuates.
    // A legitimate current reference is never such an address (the read barrier forwards
    // on load), so it is an implanted stale address, and the visitor heals it to the
    // forwarding copy or kills it before the reclaim can dangle it.
    if ((word & Entry::TO_SPACE_TAG_MASK) != 0) {
        Region* valueRegion = Region::ObjectAddressToRange(object);
        if (valueRegion != nullptr && !valueRegion->IsFromRegion() && !valueRegion->InSCollectSet()) {
            return false;
        }
    }
    auto* fwd = visitor(object);
    if (fwd == nullptr) {
        resolvedWord = Entry::WithValue(word, nullptr);
        return true;
    }
    if (fwd != object) {
        resolvedWord = Entry::WithValue(word, reinterpret_cast<BaseString*>(fwd));
    }
    return false;
}

template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
void ChainedHashMapOperation<SlotBarrier>::FinalizeFreshEntries(const WeakRootVisitor& visitor, bool healForwarding)
{
    // The tag gate is required, not an optimization: an entry the worker pass already healed
    // carries a to-region value whose mark bit can read as unset, so judging it again could
    // kill a live entry; its tag was cleared by the worker. A skipped normal fresh value keeps
    // its tag and the CheckWeakRef guard skips it again.
    for (Entry* entry : chainedHashMap_->GetFreshEntries()) {
        const uint64_t word = entry->LoadWord();
        if ((word & Entry::TO_SPACE_TAG_MASK) != 0) {
            uint64_t resolvedWord;
            CheckWeakRef(visitor, word, resolvedWord);
            entry->StoreWord(resolvedWord & ~Entry::TO_SPACE_TAG_MASK);
        }
    }
    // Registration order can differ from publication order. Complete all value
    // decisions first, then skip each dead run from its surviving predecessor.
    for (Entry* entry : chainedHashMap_->GetFreshEntries()) {
        if (entry->Value<ChainedHashMapConfig::NoSlotBarrier>() == nullptr) {
            continue;
        }
        Entry* next = entry->Overflow().load(std::memory_order_relaxed);
        Entry* live = ChainedHashMap::ResolveLiveEntry(next, healForwarding);
        if (live != next) {
            entry->Overflow().store(live, std::memory_order_relaxed);
        }
    }
    chainedHashMap_->ClearFreshEntries();
}

template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <typename ReadBarrier>
bool ChainedHashMapOperation<SlotBarrier>::CheckValidity(ReadBarrier&& readBarrier, BaseString* value, bool& isValid)
{
    if (value->IsTreeString()) {
        isValid = false;
        return false;
    }
    uint32_t hashcode = value->GetHashcode(std::forward<ReadBarrier>(readBarrier));
    if (this->template Load<true>(std::forward<ReadBarrier>(readBarrier), hashcode, value) != nullptr) {
        isValid = false;
        return false;
    }
    return true;
}

template<ChainedHashMapConfig::SlotBarrier SlotBarrier>
bool ChainedHashMapOperation<SlotBarrier>::Iter(Entry* node, std::function<bool(Entry*)>& iter)
{
    if (node == nullptr) {
        return true;
    }
    for (Entry* e = node; e != nullptr; e = e->Overflow().load(std::memory_order_acquire)) {
        if (!iter(Entry::ResolveForwarded(e))) {
            return false;
        }
    }
    return true;
}

template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <ChainedHashMapConfig::LivePolicy Policy>
bool ChainedHashMapOperation<SlotBarrier>::WeakWalk(Entry* parent, uint32_t index,
                                                    const WeakRootVisitor& visitor,
                                                    const MarkVisitor& markVisitor)
{
    auto noAllocator = []() -> uintptr_t { return 0; };
    return WeakWalk<Policy>(parent, index, visitor, markVisitor, noAllocator);
}

template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <typename Allocator>
ChainedHashMapEntry* ChainedHashMapOperation<SlotBarrier>::EvacuateOrKeep(
    Entry* prev, Entry* current, Entry* next, uint32_t index, Allocator&& toSlotAllocator, uint64_t resolvedWord)
{
    ASSERT(Region::ObjectAddressToRange(reinterpret_cast<TaggedObject *>(current))->IsFromRegion());
    ASSERT((resolvedWord & (Entry::TO_SPACE_TAG_MASK | Entry::FORWARDING_TAG)) == 0);
    Entry* slot = reinterpret_cast<Entry*>(toSlotAllocator());
    ASSERT(slot != nullptr);
    Entry* newCur = new (slot) Entry(resolvedWord & ~Entry::TO_SPACE_TAG_MASK, next);
    // SetForwarding's release store publishes the copy: the acquire re-read in
    // ResolveForwarded pairs with it, so no standalone fence is needed here.
    current->SetForwarding(reinterpret_cast<uintptr_t>(newCur), resolvedWord);
    if (prev != nullptr) {
        prev->Overflow().store(newCur,
            SlotBarrier == ChainedHashMapConfig::NeedSlotBarrier
                ? std::memory_order_release : std::memory_order_relaxed);
    } else if constexpr (SlotBarrier == ChainedHashMapConfig::NoSlotBarrier) {
        chainedHashMap_->StoreBucket(index, newCur);
    }
    return newCur;
}

template <ChainedHashMapConfig::SlotBarrier SlotBarrier>
template <ChainedHashMapConfig::LivePolicy Policy, typename Allocator>
bool ChainedHashMapOperation<SlotBarrier>::WeakWalk(Entry* parent, uint32_t index,
                                                    const WeakRootVisitor& visitor,
                                                    const MarkVisitor& markVisitor,
                                                    Allocator&& toSlotAllocator)
{
    Entry* prev = nullptr;
    Entry* current = parent;
    while (current != nullptr) {
        Entry* next = current->Overflow().load(
            SlotBarrier == ChainedHashMapConfig::NeedSlotBarrier
                ? std::memory_order_acquire : std::memory_order_relaxed);
        const uint64_t word = current->LoadWord();
        uint64_t resolvedWord;
        if (CheckWeakRef(visitor, word, resolvedWord)) {
            if constexpr (SlotBarrier == ChainedHashMapConfig::NeedSlotBarrier) {
                // A dead head can remain reachable until the closing pause.
                current->StoreWord(resolvedWord);
            }
            if (prev != nullptr) {
                prev->Overflow().store(next,
                    SlotBarrier == ChainedHashMapConfig::NeedSlotBarrier
                        ? std::memory_order_release : std::memory_order_relaxed);
            } else if constexpr (SlotBarrier == ChainedHashMapConfig::NoSlotBarrier) {
                chainedHashMap_->StoreBucket(index, next);
            } else {
                prev = current;
            }
        } else {
            bool relocate = false;
            if constexpr (Policy == ChainedHashMapConfig::RelocateLive) {
                relocate = Region::ObjectAddressToRange(reinterpret_cast<TaggedObject*>(current))->IsFromRegion();
            }
            // Tagged readers bypass the object barrier. Heal those slots immediately.
            // Ordinary readers can follow the object's forwarding until the copy is published.
            if (word != resolvedWord && (!relocate || (word & Entry::TO_SPACE_TAG_MASK) != 0)) {
                current->StoreWord(resolvedWord);
            }
            if (relocate) {
                prev = EvacuateOrKeep(prev, current, next, index, toSlotAllocator, resolvedWord);
            } else {
                markVisitor(reinterpret_cast<uintptr_t>(current));
                prev = current;
            }
        }
        current = next;
    }
    return false;
}
}
#endif //ECMASCRIPT_STRING_TABLE_CHAINED_HASH_MAP_INL_H

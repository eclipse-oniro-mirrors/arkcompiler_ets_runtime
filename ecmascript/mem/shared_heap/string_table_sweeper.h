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

#ifndef ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_SWEEPER_H
#define ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_SWEEPER_H

#include "common_components/taskpool/task.h"
#include "ecmascript/platform/mutex.h"
#include "libpandabase/macros.h"

namespace panda::ecmascript {

class SharedHeap;
class StringTableSpace;

// Dedicated concurrent sweep driver for the string table space: the space is deliberately
// outside the SHARED_SWEEPING_SPACE_* range (it holds entries, not objects), so instead of
// special-casing it inside SharedConcurrentSweeper the space owns this small driver. The GC
// string-table pass requests the sweep; SharedHeap's wait/ensure/fill compositions cover both
// sweepers. taskNum_ and sweeping_ are always read and written under mutex_.
class StringTableSweeper {
public:
    StringTableSweeper(SharedHeap *heap, StringTableSpace *space);
    ~StringTableSweeper() = default;

    NO_COPY_SEMANTIC(StringTableSweeper);
    NO_MOVE_SEMANTIC(StringTableSweeper);

    // Sweeps the space: concurrently when the shared sweeper is enabled (prepare plus one posted
    // task), inline otherwise.
    void RequestSweep();

    // Waits until the posted sweep task finished.
    void WaitAllTaskFinished();
    // Helps finishing the sweep task inline (STW caller) and drains the swept chain managers.
    void EnsureTaskFinished();
    // Drains region chain managers that reported a finished sweep.
    bool TryFillSweptRegion();

    bool IsSweeping();

private:
    class SweeperTask : public common::Task {
    public:
        SweeperTask(int32_t id, StringTableSweeper *sweeper)
            : common::Task(id), sweeper_(sweeper) {};
        ~SweeperTask() override = default;
        bool Run(uint32_t threadIndex) override;

        NO_COPY_SEMANTIC(SweeperTask);
        NO_MOVE_SEMANTIC(SweeperTask);

    private:
        StringTableSweeper *sweeper_;
    };

    // Retires one finished sweep ticket and wakes every waiter.
    void FinishSweepTask();

    Mutex mutex_;
    ConditionVariable cv_;
    int taskNum_ {0};
    bool sweeping_ {false};

    SharedHeap *heap_ {nullptr};
    StringTableSpace *space_ {nullptr};
};

}  // namespace panda::ecmascript

#endif  // ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_SWEEPER_H

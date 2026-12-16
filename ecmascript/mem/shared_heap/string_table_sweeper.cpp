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

#include "ecmascript/mem/shared_heap/string_table_sweeper.h"

#include "common_components/taskpool/taskpool.h"
#include "ecmascript/mem/heap.h"
#include "ecmascript/mem/shared_heap/shared_concurrent_sweeper.h"
#include "ecmascript/mem/shared_heap/string_table_space.h"

namespace panda::ecmascript {

StringTableSweeper::StringTableSweeper(SharedHeap *heap, StringTableSpace *space)
    : heap_(heap), space_(space)
{
}

void StringTableSweeper::RequestSweep()
{
    // The enable state comes from the shared sweeper's configuration: the string table keeps no
    // switch of its own.
    if (!heap_->GetSweeper()->ConcurrentSweepEnabled()) {
        space_->Sweep();
        return;
    }
    {
        LockHolder holder(mutex_);
        if (sweeping_) {
            return;
        }
        space_->PrepareSweeping();
        ++taskNum_;
        sweeping_ = true;
    }
    common::Taskpool::GetCurrentTaskpool()->PostTask(std::make_unique<SweeperTask>(0, this));
}

void StringTableSweeper::WaitAllTaskFinished()
{
    LockHolder holder(mutex_);
    while (taskNum_ > 0) {
        cv_.Wait(&mutex_);
    }
}

void StringTableSweeper::EnsureTaskFinished()
{
    bool inFlight = false;
    {
        LockHolder holder(mutex_);
        inFlight = taskNum_ > 0;
        if (inFlight) {
            // The inline run below retires this extra ticket itself.
            taskNum_++;
        }
    }
    if (inFlight) {
        space_->AsyncSweep(true);
        FinishSweepTask();
        LockHolder holder(mutex_);
        while (taskNum_ > 0) {
            cv_.Wait(&mutex_);
        }
    }
    // Drain the finished sweeps even when nothing was in flight: the caller cannot tell whether
    // the concurrent task already reported a chain manager.
    space_->FinishFillSweptRegion();
}

bool StringTableSweeper::TryFillSweptRegion()
{
    return space_->TryFillSweptRegion();
}

bool StringTableSweeper::IsSweeping()
{
    LockHolder holder(mutex_);
    return sweeping_;
}

void StringTableSweeper::FinishSweepTask()
{
    LockHolder holder(mutex_);
    taskNum_--;
    if (taskNum_ == 0) {
        sweeping_ = false;
    }
    cv_.SignalAll();
}

bool StringTableSweeper::SweeperTask::Run([[maybe_unused]] uint32_t threadIndex)
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "StringTableSweeper::Sweep", "");
    sweeper_->space_->AsyncSweep(false);
    sweeper_->FinishSweepTask();
    return true;
}

}  // namespace panda::ecmascript

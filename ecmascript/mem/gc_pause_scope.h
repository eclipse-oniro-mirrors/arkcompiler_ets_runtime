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

#ifndef ECMASCRIPT_MEM_GC_PAUSE_SCOPE_H
#define ECMASCRIPT_MEM_GC_PAUSE_SCOPE_H

#include <chrono>
#include "ecmascript/ecma_vm.h"
#include "ecmascript/js_thread.h"

namespace panda::ecmascript {
// Measure elapsed time on the mutator. Nested work (including callbacks that
// re-enter GC) belongs to the same interval. Never log while timing a child.
class GCPauseScope final {
public:
    enum class Phase { START, MAIN, FINAL, WAIT, REMARK, COPY, SUSPEND, CALLBACK };

    GCPauseScope(JSThread *thread, TriggerGCType type, Phase phase)
        : type_(type), phase_(phase)
    {
        if (thread == nullptr || thread != JSThread::GetCurrent() || thread->IsDaemonThread() ||
            thread->IsJitThread() || thread->GetEcmaVM() == nullptr ||
            !thread->GetEcmaVM()->GetJSOptions().EnableGCTracer()) {
            return;
        }
        begin_ = Now();
        if (outer_ == nullptr) {
            outer_ = this;
        }
    }

    ~GCPauseScope()
    {
        if (begin_ == 0) {
            return;
        }
        const int64_t end = Now();
        const int64_t duration = end - begin_;
        switch (phase_) {
            case Phase::WAIT:
            case Phase::SUSPEND:
                outer_->wait_ += duration;
                break;
            case Phase::REMARK:
                outer_->remark_ += duration;
                break;
            case Phase::COPY:
                outer_->copy_ += duration;
                break;
            case Phase::START:
                outer_->start_ += duration;
                break;
            case Phase::FINAL:
                outer_->final_ = duration;
                break;
            default:
                break;
        }
        if (outer_ != this) {
            return;
        }
        outer_ = nullptr;
        LOG_GC(INFO) << "GCPause seq=" << ++sequence_ << " type=" << static_cast<int>(type_)
                     << " phase=" << static_cast<int>(phase_) << " beginNs=" << begin_ << " endNs=" << end
                     << " waitNs=" << wait_ << " remarkNs=" << remark_ << " copyNs=" << copy_
                     << " startNs=" << start_ << " finalNs=" << final_;
    }

    // An allocation request can be promoted to OldGC or FullGC by the heap.
    static void SetCollectionType(TriggerGCType type)
    {
        if (outer_ != nullptr && outer_->phase_ == Phase::MAIN) {
            outer_->type_ = type;
        }
    }

    NO_COPY_SEMANTIC(GCPauseScope);
    NO_MOVE_SEMANTIC(GCPauseScope);

private:
    static int64_t Now()
    {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    inline static thread_local GCPauseScope *outer_ {nullptr};
    inline static thread_local uint64_t sequence_ {0};
    TriggerGCType type_;
    Phase phase_;
    int64_t begin_ {0};
    int64_t wait_ {0};
    int64_t remark_ {0};
    int64_t copy_ {0};
    int64_t start_ {0};
    int64_t final_ {0};
};
}  // namespace panda::ecmascript
#endif  // ECMASCRIPT_MEM_GC_PAUSE_SCOPE_H

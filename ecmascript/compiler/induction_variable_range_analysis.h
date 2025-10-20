/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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

#ifndef ECMASCRIPT_COMPILER_INDUCTION_VARIABLE_RANGE_ANALYSIS_H
#define ECMASCRIPT_COMPILER_INDUCTION_VARIABLE_RANGE_ANALYSIS_H
#include "ecmascript/compiler/circuit_builder.h"
#include "ecmascript/compiler/graph_linearizer.h"
#include "ecmascript/compiler/number_gate_info.h"
#include "ecmascript/compiler/pass_manager.h"
#include "ecmascript/mem/chunk_containers.h"

namespace panda::ecmascript::kungfu {
class InductionVariableRangeAnalysis {
public:
    InductionVariableRangeAnalysis(Circuit* circuit, const std::string& name, Chunk* chunk,
                                   ChunkVector<RangeInfo>& rangeInfos, ChunkVector<TypeInfo>& typeInfos)
        : acc_(circuit), builder_(circuit), typeInfos_(typeInfos),
          rangeInfos_(rangeInfos), graphLinearizer_(circuit, false, name, chunk, false, true),
          methodName_(name) {}
    void Run();
    void PrintRangeInfo() const;
private:
    struct IntRange {
        int64_t min {0};
        int64_t max {0};

        bool IsSingleton() const
        {
            return min == max;
        }
    };

    struct InductionInfo {
        IntRange start;
        int64_t stride {0};
    };

    struct TripCountRange {
        int64_t min {0};
        int64_t max {0};
        int64_t atStartMin {0};
        int64_t atStartMax {0};
    };

    bool IsInt32Constant(GateRef gate) const;
    bool TryGetInt32Range(GateRef gate, IntRange &range) const;
    bool TryGetInductionInfo(GateRef gate, InductionInfo &info) const;
    bool IsInductionVariable(GateRef gate) const;
    bool IsLessOrGreaterCmp(GateRef gate) const;
    bool TryGetLoopCondition(const GraphLinearizer::LoopInfo &loop, GateRef &loopExit,
                             GateRef &conditionJump, GateRef &cmp) const;
    static bool TryCalculateLoopTimes(int64_t start, int64_t limit, int64_t stride,
                                      bool cmpFlag, bool equalFlag, int64_t &times);
    bool TryGetLoopTimes(const GraphLinearizer::LoopInfo &loop, GateRef &control,
                         TripCountRange &loopTimes) const;
    static bool TryCalculateEnd(int64_t start, int64_t stride, int64_t times, int64_t &end);
    bool TryGetControlRange(const InductionInfo &info, const TripCountRange &loopTimes,
                            RangeInfo &range) const;
    bool TryGetSecondaryRange(const InductionInfo &info, const TripCountRange &loopTimes,
                              RangeInfo &range) const;
    void UpdateRangeInfo(GateRef gate, const RangeInfo &range);
    int32_t GetInt32FromConstant(GateRef gate) const;
    void CollectInductionSelector();
    void UpdateInductionVariableRange(const GraphLinearizer::LoopInfo &loop, GateRef control,
                                      const TripCountRange &loopTimes);
    GateAccessor acc_;
    CircuitBuilder builder_;
    ChunkVector<TypeInfo>& typeInfos_;
    ChunkVector<RangeInfo>& rangeInfos_;
    GraphLinearizer graphLinearizer_;
    std::string methodName_;
};
}
#endif

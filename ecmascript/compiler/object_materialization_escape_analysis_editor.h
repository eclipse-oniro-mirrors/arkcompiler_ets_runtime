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

#ifndef ECMASCRIPT_COMPILER_OBJECT_MATERIALIZATION_ESCAPE_ANALYSIS_EDITOR_H
#define ECMASCRIPT_COMPILER_OBJECT_MATERIALIZATION_ESCAPE_ANALYSIS_EDITOR_H

#include "ecmascript/compiler/combined_pass_visitor.h"
#include "ecmascript/compiler/object_materialization_escape_analysis.h"
#include "ecmascript/compiler/gate.h"
#include "ecmascript/mem/chunk_containers.h"
#include <vector>

namespace panda::ecmascript::kungfu {

class EscapeAnalysisEditor : public PassVisitor {
public:
    EscapeAnalysisEditor(Circuit* circuit, RPOVisitor* visitor,
                         Chunk* chunk, EscapeAnalysis* result, bool isTraced)
        : PassVisitor(circuit, chunk, visitor), circuit_(circuit), result_(result),
          vObjMap_(chunk), objCreateMap_(chunk), objValuesMap_(chunk), isTraced_(isTraced) {}

    GateRef VisitFinishAllocate(GateRef gate);
    GateRef VisitGate(GateRef gate) override;
    size_t GetObjectValuesCount() const
    {
        return objValuesCount_;
    }

    size_t GetDupObjectValuesCount() const
    {
        return dupObjValuesCount_;
    }

private:
    class ObjectIdCreator {
    public:
        bool IsCreated(size_t vid);
        void SetCreated(size_t vid);
        void SetObjectId(size_t vid, GateRef gate);
        GateRef GetObjectId(size_t vid);
    private:
        std::vector<std::pair<bool, GateRef>> vObjFlags_;
    };
    struct CachedObjValues {
        GateRef curGate;
        GateRef objValues;
        CachedObjValues(GateRef curGate = Circuit::NullGate(), GateRef objValues = Circuit::NullGate())
            : curGate(curGate), objValues(objValues) {}
    };
    GateRef VisitTypedCreateObjWithBuffer(GateRef gate);
    GateRef ReplaceInWithObjValues(GateRef gate, State &state, ObjectIdCreator &creator);
    void VisitFrameValues(GateRef gate, State &state);
    GateRef CreateDupObjValues(ObjectIdCreator &creator, size_t vid, GateRef vidGate);
    bool NeedUpdate(GateRef gate);
    GateRef GetOrCreateObjValues(GateRef gate);
    GateRef VisitFrameStateOfGate(GateRef gate);
    VirtualObject *TryGetVirtualObject(GateRef gate);
    size_t HashCode(std::vector<GateRef> &inputs);
    Circuit* circuit_;
    EscapeAnalysis* result_;
    ChunkMap<GateRef, VirtualObject*> vObjMap_;
    ChunkMap<GateRef, GateRef> objCreateMap_;
    ChunkUnorderedMap<size_t, GateRef> objValuesMap_;
    size_t objValuesCount_ {0};
    size_t dupObjValuesCount_ {0};
    bool isTraced_;
};

}
#endif  // ECMASCRIPT_COMPILER_OBJECT_MATERIALIZATION_ESCAPE_ANALYSIS_EDITOR_H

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

#ifndef ECMASCRIPT_ARKSTEED_OPCODE_H
#define ECMASCRIPT_ARKSTEED_OPCODE_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <new>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include "ecmascript/arksteed/arksteed_condition_code.h"
#include "ecmascript/arksteed/arksteed_deopt_helper.h"
#include "ecmascript/arksteed/arksteed_regalloc_types.h"
#include "ecmascript/arksteed/arksteed_vertex.h"
#include "ecmascript/arksteed/arksteed_vreg.h"
#include "ecmascript/common.h"
#include "ecmascript/compiler/builtins/builtins_call_signature.h"
#include "ecmascript/compiler/deopt_type.h"
#include "ecmascript/compiler/rt_call_signature.h"
#include "ecmascript/js_hclass.h"
#include "ecmascript/js_object.h"
#include "ecmascript/mem/chunk_containers.h"
#include "ecmascript/on_heap.h"
#include "ecmascript/tagged_array.h"

namespace panda::ecmascript::arksteed {
using CommonStubID = kungfu::CommonStubCSigns::ID;
using RuntimeStubID = kungfu::RuntimeStubCSigns::ID;

// Read a matching constant node. Null and other representations return nullopt.
std::optional<int32_t> TryGetInt32Constant(const ValueVertex *value);
std::optional<int64_t> TryGetInt64Constant(const ValueVertex *value);
// Return full tagged bits only for non-heap constants; heap references require relocation.
std::optional<uint64_t> TryGetTaggedConstant(const ValueVertex *value);

class BB;
class ArkSteedState;
class ArkSteedAssembler;

enum class BinaryOpKind : uint8_t {
    ADD,
    SUB,
    MUL,
    DIV,
    MOD,
    EXP,
};

enum class BuiltinCallEntryKind : uint8_t {
    FAST_STUB,
    FAST_STUB_WITH_ARGV,
    NATIVE_CPP,
};

enum class IntBitwiseKind : uint8_t {
    BITWISE_AND,
    BITWISE_OR,
    BITWISE_XOR,
    SHIFT_LEFT,
    SHIFT_RIGHT_LOGICAL,
    SHIFT_RIGHT_ARITHMETIC,
};

constexpr const char *BinaryOpKindName(BinaryOpKind kind)
{
    switch (kind) {
        case BinaryOpKind::ADD:
            return "ADD";
        case BinaryOpKind::SUB:
            return "SUB";
        case BinaryOpKind::MUL:
            return "MUL";
        case BinaryOpKind::DIV:
            return "DIV";
        case BinaryOpKind::MOD:
            return "MOD";
        case BinaryOpKind::EXP:
            return "EXP";
    }
    return "UNKNOWN";
}

constexpr const char *IntBitwiseKindName(IntBitwiseKind kind)
{
    switch (kind) {
        case IntBitwiseKind::BITWISE_AND:
            return "BITWISE_AND";
        case IntBitwiseKind::BITWISE_OR:
            return "BITWISE_OR";
        case IntBitwiseKind::BITWISE_XOR:
            return "BITWISE_XOR";
        case IntBitwiseKind::SHIFT_LEFT:
            return "SHIFT_LEFT";
        case IntBitwiseKind::SHIFT_RIGHT_LOGICAL:
            return "SHIFT_RIGHT_LOGICAL";
        case IntBitwiseKind::SHIFT_RIGHT_ARITHMETIC:
            return "SHIFT_RIGHT_ARITHMETIC";
    }
    return "UNKNOWN";
}

namespace details {
// Helper to detect if derived class has INPUT_TYPES
template <typename T, typename = void>
struct HasInputTypes : std::false_type {};

template <typename T>
struct HasInputTypes<T, decltype(void(T::INPUT_TYPES))> : std::true_type {};

// Non-asserting helpers of the per-opcode input contracts below. The concrete
// `VerifyInputs()` implementations assert those contracts, but `ASSERT` is
// Debug-only. Each contract hook next to its opcode calls these helpers, and
// the normal Debug `ArkSteedGraphVerifier` consumes the same contract through
// `VerifyInputs()`. The stored input count is always read through the `Vertex`
// base on purpose: `FixedInputVertexMixin::GetInputCount()` is a static
// compile-time accessor that hides the stored `InputCountField`.
template <typename VertexT>
uint32_t StoredInputCount(const VertexT *vertex)
{
    return static_cast<const Vertex *>(vertex)->GetInputCount();
}

// The expected count is deliberately a 64-bit value: the descriptor-backed call
// contracts add `FIRST_ARG_INDEX + actualArgc_`, and a corrupted 32-bit actual
// argument count would wrap that sum into an accepted small stored arity. The
// bounded slot reads of those contracts would then address inputs the call was
// not allocated with, so the caller computes the sum in 64-bit arithmetic and
// the comparison against the stored (16-bit) count widens instead of truncating.
template <typename VertexT>
bool CheckStoredArity(const VertexT *vertex, uint64_t expected)
{
    return static_cast<uint64_t>(StoredInputCount(vertex)) == expected;
}

// Reads no slot when the stored arity does not cover `index`, so a real object
// whose stored arity is malformed cannot cause an out-of-bounds read here.
template <typename VertexT>
bool CheckSlotRepresentation(const VertexT *vertex, uint32_t index, ValueRepresentation expected)
{
    if (index >= StoredInputCount(vertex)) {
        return false;
    }
    const ValueVertex *input = vertex->GetInput(index);
    return input != nullptr && input->GetValueRepresentation() == expected;
}

template <typename VertexT>
bool CheckAllSlotRepresentations(const VertexT *vertex, ValueRepresentation expected)
{
    const uint32_t storedCount = StoredInputCount(vertex);
    for (uint32_t index = 0; index < storedCount; ++index) {
        if (!CheckSlotRepresentation(vertex, index, expected)) {
            return false;
        }
    }
    return true;
}
}  // namespace details

/**
 * CRTP Mixin Classes for ArkSteed Opcodes
 *
 * This design uses the Curiously Recurring Template Pattern (CRTP) to provide
 * type-safe and efficient opcode implementations on top of the Vertex hierarchy.
 *
 * Key principles:
 * - Build on Vertex/ValueVertex/ControlVertex classes
 * - CRTP mixins provide compile-time type information and helpers
 * - No virtual function overhead
 * - Each opcode class implements its own operations (GenerateCode, Dump, etc.)
 *
 * Inheritance hierarchy example for CallVertex:
 *
 *          ValueVertex (base class)
 *                  ↑
 *                  | inherits
 *        VertexMixin<ValueVertex, CallVertex>
 *                  ↑
 *                  | inherits
 *                CallVertex
 *
 * Each concrete vertex class (excluding mixins) must implement:
 * - SetValueLocationConstraints(): Prepare register allocation constraints
 * - GenerateCode(): Generate assembly code
 * - Dump(): Print parameters for debugging
 */

/**
 * CRTP mixin for vertices with known class (opcode, properties)
 * The Base class should be Vertex, ValueVertex, or ControlVertex
 * The Derived class is the actual opcode
 *
 * Each derived class must define:
 * - PROPERTIES: VertexPropertyFlag (bitmask) for this vertex
 *
 * Note: INPUT_TYPES is only required when inheriting FixedInputVertexMixin
 */
template <typename Base, typename Derived>
class VertexMixin : public Base {
public:
    template <typename... Args>
    static Derived *New(Chunk *chunk, std::initializer_list<ValueVertex *> inputs, Args &&...args)
    {
        return Vertex::New<Derived>(chunk, inputs, std::forward<Args>(args)...);
    }

    template <typename... Args>
    static Derived *New(Chunk *chunk, Span<ValueVertex *const> inputs, Args &&...args)
    {
        return Vertex::New<Derived>(chunk, inputs, std::forward<Args>(args)...);
    }

    template <typename... Args>
    static Derived *New(Chunk *chunk, size_t inputCount, Args &&...args)
    {
        return Vertex::New<Derived>(chunk, inputCount, std::forward<Args>(args)...);
    }

protected:
    template <typename... Args>
    explicit VertexMixin(Args &&...args) : Base(std::forward<Args>(args)...)
    {}
};

/**
 * CRTP mixin for vertices with fixed number of inputs
 * Provides compile-time input count checking and verification
 */
template <typename Base, typename Derived>
class FixedInputVertexMixin : public VertexMixin<Base, Derived> {
public:
    static constexpr uint32_t NUM_INPUTS = Derived::NUM_INPUTS;

    static constexpr bool HasInputs()
    {
        return NUM_INPUTS > 0;
    }

    static constexpr uint32_t GetInputCount()
    {
        return NUM_INPUTS;
    }

    void VerifyInputs() const
    {
        if constexpr (NUM_INPUTS != 0) {
            // Verify runtime input count matches compile-time count
            ASSERT(this->GetInputCount() == NUM_INPUTS);

            // Verify input types if defined in derived class
            if constexpr (details::HasInputTypes<Derived>::value) {
                static_assert(NUM_INPUTS == Derived::INPUT_TYPES.size());
                for (uint32_t i = 0; i < NUM_INPUTS; ++i) {
                    CheckValueInput(i, Derived::INPUT_TYPES[i]);
                }
            }
        }
    }

protected:
    template <typename... Args>
    explicit FixedInputVertexMixin(Args &&...args) : VertexMixin<Base, Derived>(std::forward<Args>(args)...)
    {}

    inline void CheckValueInput(uint32_t index, ValueRepresentation expectedRepr) const
    {
        [[maybe_unused]] const ValueVertex *input = this->GetInput(index);
        ASSERT(input != nullptr);
        ASSERT(input->GetValueRepresentation() == expectedRepr);
    }
};

#define COMMON_MIXINS_LIST(V)       \
    V(CommonStubID, CommonStubID)   \
    V(RuntimeStubID, RuntimeStubID) \
    V(Condition, Condition)         \
    V(Offset, int32_t)

#define DEFINE_MIXIN_TYPE(Field, Type)                          \
    class Field##Mixin {                                        \
    public:                                                     \
        explicit Field##Mixin(Type value) : value_(value) {}    \
                                                                \
        Type Get##Field() const                                 \
        {                                                       \
            return value_;                                      \
        }                                                       \
        void Set##Field(Type value)                             \
        {                                                       \
            value_ = value;                                     \
        }                                                       \
    private:                                                    \
        Type value_;                                            \
    };
COMMON_MIXINS_LIST(DEFINE_MIXIN_TYPE)
#undef DEFINE_MIXIN_TYPE

class LazyDeoptimizableMixin {
public:
    struct LazyDeoptFrameValue {
        DeoptVRegId vreg;
        ValueVertex *value;
        DeoptTranslationKind valueKind;
        InputLocation sourceLocation;

        LazyDeoptFrameValue(DeoptVRegId vregId, ValueVertex *frameValue, DeoptTranslationKind kind)
            : vreg(vregId), value(frameValue), valueKind(kind)
        {}
    };

    using LazyDeoptFrameState = ChunkVector<LazyDeoptFrameValue>;

    LazyDeoptimizableMixin() = default;

    void SetLazyDeoptFrameState(LazyDeoptFrameState *frameState, uint32_t bytecodeOffset)
    {
        ASSERT(frameState != nullptr);
        lazyDeoptFrameState_ = frameState;
        bytecodeOffset_ = bytecodeOffset;
    }

    bool HasLazyDeoptFrameState() const
    {
        return lazyDeoptFrameState_ != nullptr;
    }

    uint32_t GetDeoptFrameValueCount() const
    {
        return lazyDeoptFrameState_ == nullptr ? 0 : static_cast<uint32_t>(lazyDeoptFrameState_->size());
    }

    DeoptVRegId GetDeoptVReg(uint32_t index) const
    {
        ASSERT(lazyDeoptFrameState_ != nullptr);
        ASSERT(index < lazyDeoptFrameState_->size());
        return (*lazyDeoptFrameState_)[index].vreg;
    }

    ValueVertex *GetDeoptFrameValue(uint32_t index) const
    {
        ASSERT(lazyDeoptFrameState_ != nullptr);
        ASSERT(index < lazyDeoptFrameState_->size());
        return (*lazyDeoptFrameState_)[index].value;
    }

    DeoptTranslationKind GetDeoptValueKind(uint32_t index) const
    {
        ASSERT(lazyDeoptFrameState_ != nullptr);
        ASSERT(index < lazyDeoptFrameState_->size());
        return (*lazyDeoptFrameState_)[index].valueKind;
    }

    InputLocation *GetDeoptSourceLocation(uint32_t index)
    {
        ASSERT(lazyDeoptFrameState_ != nullptr);
        ASSERT(index < lazyDeoptFrameState_->size());
        return &(*lazyDeoptFrameState_)[index].sourceLocation;
    }

    const InputLocation *GetDeoptSourceLocation(uint32_t index) const
    {
        ASSERT(lazyDeoptFrameState_ != nullptr);
        ASSERT(index < lazyDeoptFrameState_->size());
        return &(*lazyDeoptFrameState_)[index].sourceLocation;
    }

    const LazyDeoptFrameState &GetLazyDeoptFrameState() const
    {
        ASSERT(lazyDeoptFrameState_ != nullptr);
        return *lazyDeoptFrameState_;
    }

    void AppendLazyDeoptFrameValue(int32_t vreg, ValueVertex *value, DeoptTranslationKind kind)
    {
        ASSERT(lazyDeoptFrameState_ != nullptr);
        lazyDeoptFrameState_->emplace_back(static_cast<VRegIDType>(vreg), value, kind);
    }

    void SetDeoptFrameValue(uint32_t index, ValueVertex *value, DeoptTranslationKind valueKind)
    {
        ASSERT(lazyDeoptFrameState_ != nullptr);
        ASSERT(index < lazyDeoptFrameState_->size());
        (*lazyDeoptFrameState_)[index].value = value;
        (*lazyDeoptFrameState_)[index].valueKind = valueKind;
    }

    uint32_t GetBytecodeOffset() const
    {
        ASSERT(lazyDeoptFrameState_ != nullptr);
        return bytecodeOffset_;
    }

private:
    LazyDeoptFrameState *lazyDeoptFrameState_ {nullptr};
    uint32_t bytecodeOffset_ {0};
};

class EagerDeoptimizableMixin {
public:
    struct EagerDeoptFrameValue {
        DeoptVRegId vreg;
        ValueVertex *value;
        DeoptTranslationKind valueKind;

        EagerDeoptFrameValue(DeoptVRegId vregId, ValueVertex *frameValue, DeoptTranslationKind kind)
            : vreg(vregId), value(frameValue), valueKind(kind)
        {}
    };

    using EagerDeoptFrameState = ChunkVector<EagerDeoptFrameValue>;

    EagerDeoptimizableMixin(Chunk *chunk, uint32_t bytecodeOffset) : chunk_(chunk), bytecodeOffset_(bytecodeOffset) {}

    void SetEagerDeoptFrameState(EagerDeoptFrameState frameState)
    {
        auto *stored = chunk_->New<EagerDeoptFrameState>(chunk_);
        *stored = std::move(frameState);
        SetEagerDeoptFrameState(stored);
    }

    // The shared logical frame is immutable and lives in the compilation Chunk.
    void SetEagerDeoptFrameState(const EagerDeoptFrameState *frameState)
    {
        ASSERT(frameState != nullptr);
        eagerDeoptFrameState_ = frameState;
        uint32_t count = GetDeoptFrameValueCount();
        eagerDeoptSourceLocations_ = count == 0 ? nullptr : chunk_->NewArray<InputLocation>(count);
        // Locations carry mutable next-use links as well as physical operands.
        // Chunk::NewArray supplies raw storage, so initialize every location.
        for (uint32_t index = 0; index < count; ++index) {
            new (static_cast<void *>(eagerDeoptSourceLocations_ + index)) InputLocation();
        }
    }

    DeoptVRegId GetDeoptVReg(uint32_t index) const
    {
        ASSERT(index < GetDeoptFrameValueCount());
        return (*eagerDeoptFrameState_)[index].vreg;
    }

    uint32_t GetDeoptFrameValueCount() const
    {
        return eagerDeoptFrameState_ == nullptr ? 0 : static_cast<uint32_t>(eagerDeoptFrameState_->size());
    }

    ValueVertex *GetDeoptFrameValue(uint32_t index) const
    {
        ASSERT(index < GetDeoptFrameValueCount());
        return (*eagerDeoptFrameState_)[index].value;
    }

    DeoptTranslationKind GetDeoptValueKind(uint32_t index) const
    {
        ASSERT(index < GetDeoptFrameValueCount());
        return (*eagerDeoptFrameState_)[index].valueKind;
    }

    InputLocation *GetDeoptSourceLocation(uint32_t index)
    {
        ASSERT(index < GetDeoptFrameValueCount());
        return &eagerDeoptSourceLocations_[index];
    }

    const InputLocation *GetDeoptSourceLocation(uint32_t index) const
    {
        ASSERT(index < GetDeoptFrameValueCount());
        return &eagerDeoptSourceLocations_[index];
    }

    const EagerDeoptFrameState &GetEagerDeoptFrameState() const
    {
        ASSERT(eagerDeoptFrameState_ != nullptr);
        return *eagerDeoptFrameState_;
    }

    void ReplaceEagerDeoptFrameValues(const EagerDeoptFrameState &frameState)
    {
        ASSERT(frameState.size() == GetDeoptFrameValueCount());
        eagerDeoptFrameState_ = &frameState;
    }

    uint32_t GetBytecodeOffset() const
    {
        return bytecodeOffset_;
    }

private:
    Chunk *chunk_;
    const EagerDeoptFrameState *eagerDeoptFrameState_ {nullptr};
    InputLocation *eagerDeoptSourceLocations_ {nullptr};
    uint32_t bytecodeOffset_;
};

class ThrowableMixin {
public:
    ThrowableMixin() = default;

    ThrowableMixin(BB *caughtBy, uint32_t catchPredIndex) : catchPredIndex_(catchPredIndex), caughtBy_(caughtBy)
    {
        ASSERT(caughtBy_ != nullptr);
        ASSERT(catchPredIndex_ != NULL_INDEX);
    }

    bool HasCatchBlock() const
    {
        return caughtBy_ != nullptr;
    }

    BB *GetCatchBlock()
    {
        return caughtBy_;
    }

    const BB *GetCatchBlock() const
    {
        return caughtBy_;
    }

    void LoadCatchBlock(BB *block, uint32_t catchPredIndex)
    {
        ASSERT(block != nullptr);
        ASSERT(catchPredIndex != NULL_INDEX);
        caughtBy_ = block;
        catchPredIndex_ = catchPredIndex;
    }

    uint32_t GetCatchPredecessorIndex() const
    {
        ASSERT(HasCatchBlock() && "Check required.");
        ASSERT(catchPredIndex_ != NULL_INDEX);
        return catchPredIndex_;
    }

    // Non-asserting inspection of the stored catch-predecessor index. A DCE
    // integrity check must be able to reject a malformed sentinel index before
    // the asserting accessor above is invoked, so this accessor reads the stored
    // field without asserting, mutation or allocation. It changes no layout and
    // no valid-case semantics; ordinary consumers keep using
    // `GetCatchPredecessorIndex()`. The value equals `NULL_INDEX` when no index
    // was stored.
    uint32_t GetStoredCatchPredecessorIndex() const
    {
        return catchPredIndex_;
    }

    void MarkExceptionLazyDeopt()
    {
        exceptionLazyDeopt_ = true;
    }

    bool HasExceptionLazyDeopt() const
    {
        return exceptionLazyDeopt_;
    }

private:
    static constexpr uint32_t NULL_INDEX = static_cast<uint32_t>(-1);

    uint32_t catchPredIndex_ = NULL_INDEX;
    // If exceptionLazyDeopt_ == true, then LazyDeoptimizableMixin is used instead.
    bool exceptionLazyDeopt_ = false;
    BB *caughtBy_ = nullptr;
};

//==============================================================================
// Constant Value Vertices
//==============================================================================

class Int32ConstantVertex : public FixedInputVertexMixin<ValueVertex, Int32ConstantVertex> {
public:
    using OutputRegister = ArkSteedRegister;

    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    Int32ConstantVertex(int32_t value) : FixedInputVertexMixin(), value_(value) {}

    int32_t GetValue() const
    {
        return value_;
    }

    void DoLoadToRegister(ArkSteedAssembler *, OutputRegister) const;
    void SetValueLocationConstraints();

private:
    int32_t value_;
};

class Int64ConstantVertex : public FixedInputVertexMixin<ValueVertex, Int64ConstantVertex> {
public:
    using OutputRegister = ArkSteedRegister;

    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT64;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    Int64ConstantVertex(int64_t value) : FixedInputVertexMixin(), value_(value) {}

    int64_t GetValue() const
    {
        return value_;
    }

    void DoLoadToRegister(ArkSteedAssembler *, OutputRegister) const;
    void SetValueLocationConstraints();

private:
    int64_t value_;
};

// TODO: Adaptation to 32-bit platform
using IntPtrConstantVertex = Int64ConstantVertex;

class Float64ConstantVertex : public FixedInputVertexMixin<ValueVertex, Float64ConstantVertex> {
public:
    using OutputRegister = ArkSteedDoubleRegister;

    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    Float64ConstantVertex(double value) : FixedInputVertexMixin(), value_(value) {}

    double GetValue() const
    {
        return value_;
    }

    void DoLoadToRegister(ArkSteedAssembler *, OutputRegister) const;
    void SetValueLocationConstraints();

private:
    double value_;
};

class TaggedConstantVertex : public FixedInputVertexMixin<ValueVertex, TaggedConstantVertex> {
public:
    using OutputRegister = ArkSteedRegister;

    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    TaggedConstantVertex(uint64_t value) : FixedInputVertexMixin(), value_(value) {}

    uint64_t GetValue() const
    {
        return value_;
    }

    void DoLoadToRegister(ArkSteedAssembler *, OutputRegister) const;
    void SetValueLocationConstraints();

private:
    uint64_t value_;
};

class HeapConstantVertex : public FixedInputVertexMixin<ValueVertex, HeapConstantVertex> {
public:
    using OutputRegister = ArkSteedRegister;
    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    HeapConstantVertex(uint32_t handleIndex, uint16_t staticNodeType)
        : FixedInputVertexMixin(), handleIndex_(handleIndex), staticNodeType_(staticNodeType)
    {}

    uint32_t GetHandleIndex() const
    {
        return handleIndex_;
    }

    uint16_t GetStaticNodeType() const
    {
        return staticNodeType_;
    }

    void DoLoadToRegister(ArkSteedAssembler *, OutputRegister) const;
    void SetValueLocationConstraints();

private:
    uint32_t handleIndex_;
    uint16_t staticNodeType_;
};

class InitialValueVertex : public FixedInputVertexMixin<ValueVertex, InitialValueVertex> {
public:
    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    InitialValueVertex(int32_t frameSlotIndex) : FixedInputVertexMixin(), frameSlotIndex_(frameSlotIndex) {}

    int32_t GetFrameSlotIndex() const
    {
        return frameSlotIndex_;
    }

    void SetValueLocationConstraints();

private:
    int32_t frameSlotIndex_;
};

class ActualArgcVertex : public FixedInputVertexMixin<ValueVertex, ActualArgcVertex> {
public:
    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT64;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit ActualArgcVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

// Loads one user argument from the current JS frame by its zero-based index.
class LoadActualArgumentVertex : public FixedInputVertexMixin<ValueVertex, LoadActualArgumentVertex> {
public:
    enum Indices : uint32_t {
        INDEX_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadActualArgumentVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

// Loads a TaggedValue from a fixed GlueData offset, root-register relative.
// The glue pointer is never an IR input: the code generator addresses the
// field directly through GLUE_ROOT_REGISTER (the Maglev LoadRoot pattern).
class LoadGlueTaggedFieldVertex : public FixedInputVertexMixin<ValueVertex, LoadGlueTaggedFieldVertex>,
                                  public OffsetMixin {
public:
    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadGlueTaggedFieldVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

// Loads an Int32 from a fixed GlueData offset, root-register relative.
class LoadGlueI32FieldVertex : public FixedInputVertexMixin<ValueVertex, LoadGlueI32FieldVertex>,
                               public OffsetMixin {
public:
    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadGlueI32FieldVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

// Loads TaggedValue from raw pointer
class LoadTaggedFromAddressVertex : public FixedInputVertexMixin<ValueVertex, LoadTaggedFromAddressVertex>,
                                    public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT_PTR,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadTaggedFromAddressVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

// Loads exception from glue pointer (with fixed offset)
class LoadExceptionVertex : public FixedInputVertexMixin<ValueVertex, LoadExceptionVertex> {
public:
    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_READ | VertexPropertyFlag::IS_NOT_IDEMPOTENT;

    explicit LoadExceptionVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

// Stores TaggedValue to raw pointer.
class StoreTaggedToAddressVertex : public FixedInputVertexMixin<NonControlVertex, StoreTaggedToAddressVertex>,
                                   public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT_PTR,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE;
    // 2: object and value to be stored

    explicit StoreTaggedToAddressVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

// Loads Int32 from raw pointer
class LoadI32FromAddressVertex : public FixedInputVertexMixin<ValueVertex, LoadI32FromAddressVertex>,
                                 public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT_PTR,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadI32FromAddressVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

// Stores Int32 to raw pointer.
class StoreI32ToAddressVertex : public FixedInputVertexMixin<NonControlVertex, StoreI32ToAddressVertex>,
                                public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT_PTR,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE;

    explicit StoreI32ToAddressVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

// Loads Int64 from raw pointer
class LoadI64FromAddressVertex : public FixedInputVertexMixin<ValueVertex, LoadI64FromAddressVertex>,
                                 public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT_PTR,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadI64FromAddressVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

// Stores Int64 to raw pointer.
class StoreI64ToAddressVertex : public FixedInputVertexMixin<NonControlVertex, StoreI64ToAddressVertex>,
                                public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT_PTR,
        ValueRepresentation::INT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE;

    explicit StoreI64ToAddressVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

// Loads Float64 from raw pointer
class LoadF64FromAddressVertex : public FixedInputVertexMixin<ValueVertex, LoadF64FromAddressVertex>,
                                 public OffsetMixin {
public:
    using OutputRegister = ArkSteedDoubleRegister;

    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT_PTR,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadF64FromAddressVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

// Stores Float64 to raw pointer.
class StoreF64ToAddressVertex : public FixedInputVertexMixin<NonControlVertex, StoreF64ToAddressVertex>,
                                public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT_PTR,
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE;

    explicit StoreF64ToAddressVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

class LoadTaggedFieldVertex : public FixedInputVertexMixin<ValueVertex, LoadTaggedFieldVertex>, public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadTaggedFieldVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

// Load of a 4-byte compressed tagged slot that statically holds a heap object; the raw
// decompressed value already is the canonical tagged pointer, so no special-value check is
// emitted (degenerate full-width load on non-compressed builds).
class LoadAsObjectFromCompressedFieldVertex
    : public FixedInputVertexMixin<ValueVertex, LoadAsObjectFromCompressedFieldVertex>, public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadAsObjectFromCompressedFieldVertex(int32_t offset)
        : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

class LoadInt32FieldVertex : public FixedInputVertexMixin<ValueVertex, LoadInt32FieldVertex>, public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadInt32FieldVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

class LoadTaggedElementVertex : public FixedInputVertexMixin<ValueVertex, LoadTaggedElementVertex> {
public:
    enum Indices : uint32_t {
        ELEMENTS_INDEX = 0,
        INDEX_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadTaggedElementVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class LoadSingleCharTableElementVertex : public FixedInputVertexMixin<ValueVertex, LoadSingleCharTableElementVertex> {
public:
    enum Indices : uint32_t {
        CHAR_CODE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;
    static constexpr int32_t MIN_CHAR_CODE = 1;
    static constexpr int32_t MAX_CHAR_CODE = 0x7F;

    explicit LoadSingleCharTableElementVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class TypedArrayIntLoadElementVertex : public FixedInputVertexMixin<ValueVertex, TypedArrayIntLoadElementVertex> {
public:
    enum Indices : uint32_t {
        RECEIVER_INDEX = 0,
        ELEMENT_INDEX = 1,
        STORAGE_INDEX = 2,
        NUM_INPUTS = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT32,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    TypedArrayIntLoadElementVertex(JSType elementType, bool isOnHeap)
        : FixedInputVertexMixin(), elementType_(elementType), isOnHeap_(isOnHeap)
    {}

    JSType GetElementType() const
    {
        return elementType_;
    }

    bool IsOnHeap() const
    {
        return isOnHeap_;
    }

    void SetValueLocationConstraints();

private:
    JSType elementType_;
    bool isOnHeap_;
};

class TypedArrayDoubleLoadElementVertex : public FixedInputVertexMixin<ValueVertex, TypedArrayDoubleLoadElementVertex> {
public:
    enum Indices : uint32_t {
        RECEIVER_INDEX = 0,
        ELEMENT_INDEX = 1,
        STORAGE_INDEX = 2,
        NUM_INPUTS = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT32,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    TypedArrayDoubleLoadElementVertex(JSType elementType, bool isOnHeap)
        : FixedInputVertexMixin(), elementType_(elementType), isOnHeap_(isOnHeap)
    {}

    JSType GetElementType() const
    {
        return elementType_;
    }

    bool IsOnHeap() const
    {
        return isOnHeap_;
    }

    void SetValueLocationConstraints();

private:
    JSType elementType_;
    bool isOnHeap_;
};

class LoadFunctionPrototypeVertex : public FixedInputVertexMixin<ValueVertex, LoadFunctionPrototypeVertex> {
public:
    enum Indices : uint32_t {
        FUNCTION_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadFunctionPrototypeVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

/**
 * LoadPrototypeFromNonJSProxyObject vertex - loads the [[Prototype]] of an object
 * that is statically known not to be a JSProxy, via the two-load sequence
 * (object -> hclass -> hclass->prototype). The precondition is part of the
 * contract: a JSProxy's [[GetPrototypeOf]] is a trap, so the raw field load
 * would silently return the wrong value; the graph builder must guarantee the
 * input cannot be a proxy (e.g. it is the enclosing JSFunction, whose
 * [[Prototype]] is the super constructor of a derived class).
 */
class LoadPrototypeFromNonJSProxyObjectVertex
    : public FixedInputVertexMixin<ValueVertex, LoadPrototypeFromNonJSProxyObjectVertex> {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadPrototypeFromNonJSProxyObjectVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class HasInPrototypeChainVertex : public VertexMixin<ValueVertex, HasInPrototypeChainVertex>,
                                  public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        PROTOTYPE_INDEX,
        DEPTH_INDEX,
        NUM_INPUTS,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ | VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit HasInPrototypeChainVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {
    }

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == NUM_INPUTS);
        ASSERT(GetInput(OBJECT_INDEX)->GetValueRepresentation() == ValueRepresentation::TAGGED);
        ASSERT(GetInput(PROTOTYPE_INDEX)->GetValueRepresentation() == ValueRepresentation::TAGGED);
        ASSERT(GetInput(DEPTH_INDEX)->GetValueRepresentation() == ValueRepresentation::INT32);
    }
};

class LoadHClassAddressVertex : public FixedInputVertexMixin<ValueVertex, LoadHClassAddressVertex> {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LoadHClassAddressVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class LoadPrototypeHolderByHClassVertex : public VertexMixin<ValueVertex, LoadPrototypeHolderByHClassVertex>,
                                          public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        RECEIVER_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ | VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit LoadPrototypeHolderByHClassVertex(Chunk *chunk, uint32_t holderDepth,
                                               const std::vector<uint32_t> &expectedHClassHandleIndices,
                                               uint32_t bytecodeOffset)
        : VertexMixin(),
          EagerDeoptimizableMixin(chunk, bytecodeOffset),
          holderDepth_(holderDepth),
          expectedHClassHandleIndices_(chunk)
    {
        expectedHClassHandleIndices_.assign(expectedHClassHandleIndices.begin(), expectedHClassHandleIndices.end());
    }

    uint32_t GetHolderDepth() const
    {
        return holderDepth_;
    }

    uint32_t GetExpectedHClassHandleIndex(uint32_t depth) const
    {
        ASSERT(depth < holderDepth_);
        return expectedHClassHandleIndices_[depth];
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return holderDepth_ != 0 && details::CheckStoredArity(this, NUM_INPUTS) &&
               expectedHClassHandleIndices_.size() == holderDepth_ &&
               details::CheckSlotRepresentation(this, RECEIVER_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    uint32_t holderDepth_ {0};
    ChunkVector<uint32_t> expectedHClassHandleIndices_;
};

class ConvertHoleToUndefinedVertex : public FixedInputVertexMixin<ValueVertex, ConvertHoleToUndefinedVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit ConvertHoleToUndefinedVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

enum class ArkSteedWriteBarrierKind : uint8_t {
    NO_BARRIER,
    GENERIC_BARRIER,
    SHARED_BARRIER,
};

enum class ArkSteedWriteBarrierValueKind : uint8_t {
    Unknown,
    NonHeap,
    HeapObject,
};

constexpr const char *WriteBarrierValueKindName(ArkSteedWriteBarrierValueKind kind)
{
    switch (kind) {
        case ArkSteedWriteBarrierValueKind::NonHeap:
            return "NON_HEAP";
        case ArkSteedWriteBarrierValueKind::HeapObject:
            return "HEAP_OBJECT";
        default:
            return "UNKNOWN";
    }
}

// 2: object and value inputs
class StoreTaggedFieldVertex : public FixedInputVertexMixin<NonControlVertex, StoreTaggedFieldVertex>,
                               public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE;

    static constexpr uint32_t UNKNOWN_PROPERTY_ID = UINT32_MAX;

    explicit StoreTaggedFieldVertex(int32_t offset, uint32_t propertyId = UNKNOWN_PROPERTY_ID)
        : FixedInputVertexMixin(), OffsetMixin(offset), propertyId_(propertyId)
    {}

    uint32_t GetPropertyId() const
    {
        return propertyId_;
    }

    void SetValueLocationConstraints();

private:
    uint32_t propertyId_;
};

class StoreTaggedFieldWithBarrierVertex
    : public FixedInputVertexMixin<NonControlVertex, StoreTaggedFieldWithBarrierVertex>,
      public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::IS_DEFERRED_CALL;

    explicit StoreTaggedFieldWithBarrierVertex(
        int32_t offset, ArkSteedWriteBarrierValueKind valueKind = ArkSteedWriteBarrierValueKind::Unknown)
        : FixedInputVertexMixin(), OffsetMixin(offset), valueKind_(valueKind)
    {}

    ArkSteedWriteBarrierValueKind GetValueKind() const
    {
        return valueKind_;
    }

    void SetValueKind(ArkSteedWriteBarrierValueKind valueKind)
    {
        valueKind_ = valueKind;
    }

    void SetValueLocationConstraints();

private:
    ArkSteedWriteBarrierValueKind valueKind_ {ArkSteedWriteBarrierValueKind::Unknown};
};

class StoreTaggedElementVertex : public FixedInputVertexMixin<NonControlVertex, StoreTaggedElementVertex> {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        INDEX_INDEX = 1,
        VALUE_INDEX = 2,
        NUM_INPUTS = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT32,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE;

    explicit StoreTaggedElementVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class StoreTaggedElementWithBarrierVertex
    : public FixedInputVertexMixin<NonControlVertex, StoreTaggedElementWithBarrierVertex> {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        INDEX_INDEX = 1,
        VALUE_INDEX = 2,
        NUM_INPUTS = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT32,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::IS_CALL;

    explicit StoreTaggedElementWithBarrierVertex(
        ArkSteedWriteBarrierValueKind valueKind = ArkSteedWriteBarrierValueKind::Unknown)
        : FixedInputVertexMixin(), valueKind_(valueKind)
    {}

    ArkSteedWriteBarrierValueKind GetValueKind() const
    {
        return valueKind_;
    }

    void SetValueKind(ArkSteedWriteBarrierValueKind valueKind)
    {
        valueKind_ = valueKind;
    }

    void SetValueLocationConstraints();

private:
    ArkSteedWriteBarrierValueKind valueKind_ {ArkSteedWriteBarrierValueKind::Unknown};
};

class StoreIntTypedArrayElementVertex
    : public FixedInputVertexMixin<NonControlVertex, StoreIntTypedArrayElementVertex> {
public:
    enum Indices : uint32_t {
        RECEIVER_INDEX = 0,
        INDEX_INDEX = 1,
        VALUE_INDEX = 2,
        NUM_INPUTS = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT32,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE;

    explicit StoreIntTypedArrayElementVertex(JSType type, OnHeapMode onHeapMode)
        : FixedInputVertexMixin(), type_(type), onHeapMode_(onHeapMode)
    {}

    JSType GetType() const
    {
        return type_;
    }

    OnHeapMode GetOnHeapMode() const
    {
        return onHeapMode_;
    }

    void SetValueLocationConstraints();

private:
    JSType type_ {JSType::INVALID};
    OnHeapMode onHeapMode_ {OnHeapMode::NONE};
};

class StoreFloatTypedArrayElementVertex
    : public FixedInputVertexMixin<NonControlVertex, StoreFloatTypedArrayElementVertex> {
public:
    enum Indices : uint32_t {
        RECEIVER_INDEX = 0,
        INDEX_INDEX = 1,
        VALUE_INDEX = 2,
        NUM_INPUTS = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT32,
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE;

    explicit StoreFloatTypedArrayElementVertex(JSType type, OnHeapMode onHeapMode)
        : FixedInputVertexMixin(), type_(type), onHeapMode_(onHeapMode)
    {}

    JSType GetType() const
    {
        return type_;
    }

    OnHeapMode GetOnHeapMode() const
    {
        return onHeapMode_;
    }

    void SetValueLocationConstraints();

private:
    JSType type_ {JSType::INVALID};
    OnHeapMode onHeapMode_ {OnHeapMode::NONE};
};

class StoreSharedFieldWithBarrierVertex
    : public FixedInputVertexMixin<NonControlVertex, StoreSharedFieldWithBarrierVertex>,
      public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::IS_DEFERRED_CALL;

    explicit StoreSharedFieldWithBarrierVertex(
        int32_t offset, ArkSteedWriteBarrierValueKind valueKind = ArkSteedWriteBarrierValueKind::Unknown)
        : FixedInputVertexMixin(), OffsetMixin(offset), valueKind_(valueKind)
    {}

    ArkSteedWriteBarrierValueKind GetValueKind() const
    {
        return valueKind_;
    }

    void SetValueKind(ArkSteedWriteBarrierValueKind valueKind)
    {
        valueKind_ = valueKind;
    }

    void SetValueLocationConstraints();

private:
    ArkSteedWriteBarrierValueKind valueKind_ {ArkSteedWriteBarrierValueKind::Unknown};
};

class TransitionHClassWithBarrierVertex
    : public FixedInputVertexMixin<NonControlVertex, TransitionHClassWithBarrierVertex> {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        HCLASS_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::IS_DEFERRED_CALL;

    explicit TransitionHClassWithBarrierVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class EnsureWritableElementsVertex : public FixedInputVertexMixin<ValueVertex, EnsureWritableElementsVertex> {
public:
    enum Indices : uint32_t {
        ELEMENTS_INDEX = 0,
        OBJECT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_ALLOCATE |
        VertexPropertyFlag::CAN_WRITE |
        VertexPropertyFlag::IS_DEFERRED_CALL;

    explicit EnsureWritableElementsVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class PrepareSharedStoreFieldVertex
    : public VertexMixin<ValueVertex, PrepareSharedStoreFieldVertex>,
      public ThrowableMixin,
      public LazyDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::IS_CALL | VertexPropertyFlag::CAN_READ |
                                                     VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::CAN_ALLOCATE |
                                                     VertexPropertyFlag::CAN_LAZY_DEOPT | VertexPropertyFlag::CAN_THROW;

    PrepareSharedStoreFieldVertex(uint64_t handlerInfo) : VertexMixin(), handlerInfo_(handlerInfo) {}

    size_t GetArgCount() const
    {
        return GetInputCount();
    }

    uint64_t GetHandlerInfo() const
    {
        return handlerInfo_;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, VALUE_INDEX + 1) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    uint64_t handlerInfo_;
};

class EnsurePropertiesCapacityVertex : public VertexMixin<ValueVertex, EnsurePropertiesCapacityVertex>,
                                       public ThrowableMixin,
                                       public LazyDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::IS_CALL |
                                                     VertexPropertyFlag::CAN_READ | VertexPropertyFlag::CAN_ALLOCATE |
                                                     VertexPropertyFlag::CAN_LAZY_DEOPT | VertexPropertyFlag::CAN_THROW;

    EnsurePropertiesCapacityVertex(int32_t fieldIndex) : VertexMixin(), fieldIndex_(fieldIndex) {}

    int32_t GetFieldIndex() const
    {
        return fieldIndex_;
    }

    size_t GetArgCount() const
    {
        return GetInputCount();
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, OBJECT_INDEX + 1) &&
               details::CheckSlotRepresentation(this, OBJECT_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    int32_t fieldIndex_ {0};
};

// The result aliases allocation and is the first complete, publishable object value.
// The fill is an unroll bounded by the compile-time literal objectSize.
class InitializeEmptyObjectVertex : public FixedInputVertexMixin<ValueVertex, InitializeEmptyObjectVertex> {
public:
    enum Indices : uint32_t {
        ALLOCATION_INDEX = 0,
        HCLASS_INDEX = 1,
        SIZE_INDEX = 2,
        NUM_INPUTS = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES
        = VertexPropertyFlag::CAN_READ | VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::IS_NOT_IDEMPOTENT;

    explicit InitializeEmptyObjectVertex(uint32_t objectSize): FixedInputVertexMixin(), objectSize_(objectSize) {}

    uint32_t GetObjectSize() const
    {
        return objectSize_;
    }

    void SetValueLocationConstraints();

private:
    uint32_t objectSize_ {0};
};

// Decodes the instance size in bytes from an hclass: ObjectSizeInWordsBits of
// BIT_FIELD1 holds words, so the byte size is the field shifted left by
// TAGGED_TYPE_SIZE_LOG. The emitter refolds the word-to-byte scaling into the
// field extraction as one shift and one mask.
class GetObjectSizeFromHClassVertex
    : public FixedInputVertexMixin<ValueVertex, GetObjectSizeFromHClassVertex> {
public:
    enum Indices : uint32_t {
        HCLASS_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    GetObjectSizeFromHClassVertex() = default;

    void SetValueLocationConstraints();
};

// Decodes the slack-tracking admission from an hclass: ConstructionCounterBits
// of BIT_FIELD holds the count, and any nonzero field means the layout is
// still being shaped — the Boolean BranchIfTrue input of the allocation
// sites' fill ladder.
class IsObjSizeTrackingInProgressVertex
    : public FixedInputVertexMixin<ValueVertex, IsObjSizeTrackingInProgressVertex> {
public:
    enum Indices : uint32_t {
        HCLASS_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    IsObjSizeTrackingInProgressVertex() = default;

    void SetValueLocationConstraints();
};

// The runtime-sized counterpart of InitializeEmptyObjectVertex, for allocations whose
// size is decoded at runtime: the fill is a top-tested loop over [JSObject::SIZE, SIZE)
// driven by the SIZE input, storing the INIT_VALUE input — the interpreter fill
// ladder's value: the free-object hclass while slack tracking shapes the layout,
// undefined once settled.
class InitializeEmptyObjectWithSizeVertex
    : public FixedInputVertexMixin<ValueVertex, InitializeEmptyObjectWithSizeVertex> {
public:
    enum Indices : uint32_t {
        ALLOCATION_INDEX = 0,
        HCLASS_INDEX = 1,
        SIZE_INDEX = 2,
        INIT_VALUE_INDEX = 3,
        NUM_INPUTS = 4,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT64,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_READ |
        VertexPropertyFlag::CAN_WRITE |
        VertexPropertyFlag::IS_NOT_IDEMPOTENT;

    InitializeEmptyObjectWithSizeVertex() = default;

    void SetValueLocationConstraints();
};

// Only non-reference field bits survive serialization; the literal itself is a heap-constant input.
struct CreateObjectWithBufferInfo {
    uint32_t objectSize {0};
    uint32_t fieldCount {0};
    // The graph's Chunk owns tagged primitives or raw numeric bits, never unregistered heap references.
    Span<const uint64_t> fieldValues {};
};

// Field snapshots contain no heap references. All dynamic references are explicit tagged inputs.
class InitializeObjectWithBufferVertex
    : public FixedInputVertexMixin<ValueVertex, InitializeObjectWithBufferVertex> {
public:
    enum Indices : uint32_t {
        ALLOCATION_INDEX = 0,
        LITERAL_INDEX = 1,
        HCLASS_INDEX = 2,
        NUM_INPUTS = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES
        = VertexPropertyFlag::CAN_READ | VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::IS_NOT_IDEMPOTENT;

    explicit InitializeObjectWithBufferVertex(const CreateObjectWithBufferInfo& info)
        : FixedInputVertexMixin(), info_(info)
    {
        ASSERT(info_.fieldValues.size() == info_.fieldCount);
        ASSERT(info_.fieldCount == 0 || info_.fieldValues.data() != nullptr);
        ASSERT(info_.objectSize >= JSObject::SIZE);
        ASSERT(info_.objectSize % JSTaggedValue::TaggedTypeSize() == 0);
        ASSERT(info_.fieldCount <= (info_.objectSize - JSObject::SIZE) / JSTaggedValue::TaggedTypeSize());
    }

    const CreateObjectWithBufferInfo& GetInfo() const
    {
        return info_;
    }

    void SetValueLocationConstraints();

private:
    CreateObjectWithBufferInfo info_;
};

class StoreInt32FieldVertex : public FixedInputVertexMixin<NonControlVertex, StoreInt32FieldVertex>,
                              public OffsetMixin {
public:
    enum Indices : uint32_t {
        STORE_TARGET_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE;

    explicit StoreInt32FieldVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

class StoreDoubleFieldVertex : public FixedInputVertexMixin<NonControlVertex, StoreDoubleFieldVertex>,
                               public OffsetMixin {
public:
    enum Indices : uint32_t {
        STORE_TARGET_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE;

    explicit StoreDoubleFieldVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

class StoreInt32FieldWithRepVertex : public VertexMixin<NonControlVertex, StoreInt32FieldWithRepVertex>,
                                     public EagerDeoptimizableMixin,
                                     public OffsetMixin {
public:
    enum Indices : uint32_t {
        STORE_TARGET_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::CAN_EAGER_DEOPT;

    StoreInt32FieldWithRepVertex(Chunk *chunk, int32_t offset, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset), OffsetMixin(offset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, VALUE_INDEX + 1) &&
               details::CheckSlotRepresentation(this, STORE_TARGET_INDEX, ValueRepresentation::TAGGED) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class StoreDoubleFieldWithRepVertex : public VertexMixin<NonControlVertex, StoreDoubleFieldWithRepVertex>,
                                      public EagerDeoptimizableMixin,
                                      public OffsetMixin {
public:
    enum Indices : uint32_t {
        STORE_TARGET_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::CAN_EAGER_DEOPT;

    StoreDoubleFieldWithRepVertex(Chunk *chunk, int32_t offset, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset), OffsetMixin(offset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, VALUE_INDEX + 1) &&
               details::CheckSlotRepresentation(this, STORE_TARGET_INDEX, ValueRepresentation::TAGGED) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

struct StoreTaggedFieldByHClassCase {
    uint32_t expectedHClassHandleIndex {0};
    int32_t fieldOffset {0};
    bool propertiesArray {false};
};

class StoreTaggedFieldByHClassVertex : public VertexMixin<NonControlVertex, StoreTaggedFieldByHClassVertex>,
                                       public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::CAN_READ |
                                                     VertexPropertyFlag::IS_DEFERRED_CALL |
                                                     VertexPropertyFlag::CAN_EAGER_DEOPT;

    StoreTaggedFieldByHClassVertex(Chunk *chunk, const std::vector<StoreTaggedFieldByHClassCase> &cases,
                                   ArkSteedWriteBarrierValueKind valueKind, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset), cases_(chunk), valueKind_(valueKind)
    {
        cases_.assign(cases.begin(), cases.end());
    }

    const ChunkVector<StoreTaggedFieldByHClassCase> &GetCases() const
    {
        return cases_;
    }

    ArkSteedWriteBarrierValueKind GetValueKind() const
    {
        return valueKind_;
    }

    void SetValueKind(ArkSteedWriteBarrierValueKind valueKind)
    {
        valueKind_ = valueKind;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return !cases_.empty() && details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, OBJECT_INDEX, ValueRepresentation::TAGGED) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    ChunkVector<StoreTaggedFieldByHClassCase> cases_;
    ArkSteedWriteBarrierValueKind valueKind_ {ArkSteedWriteBarrierValueKind::Unknown};
};

class StoreEnvSlotVertex : public FixedInputVertexMixin<NonControlVertex, StoreEnvSlotVertex>, public OffsetMixin {
public:
    enum Indices : uint32_t {
        ENV_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_WRITE;

    explicit StoreEnvSlotVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

class SetValueWithBarrierVertex : public FixedInputVertexMixin<NonControlVertex, SetValueWithBarrierVertex>,
                                  public OffsetMixin {
public:
    enum Indices : uint32_t {
        OBJECT_INDEX = 0,
        VALUE_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::IS_CALL | VertexPropertyFlag::CAN_WRITE;

    explicit SetValueWithBarrierVertex(int32_t offset) : FixedInputVertexMixin(), OffsetMixin(offset) {}

    void SetValueLocationConstraints();
};

class MethodSafepointPollVertex : public VertexMixin<NonControlVertex, MethodSafepointPollVertex> {
public:
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_DEFERRED_CALL | VertexPropertyFlag::IS_NOT_IDEMPOTENT;

    MethodSafepointPollVertex() = default;

    void SetValueLocationConstraints() {}

    void VerifyInputs() const {}

    void SetPollsGC(bool pollsGC)
    {
        pollsGC_ = pollsGC;
    }

    bool PollsGC() const
    {
        return pollsGC_;
    }

private:
    bool pollsGC_ {false};
};

class LoopSafepointPollVertex : public VertexMixin<NonControlVertex, LoopSafepointPollVertex> {
public:
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_DEFERRED_CALL | VertexPropertyFlag::IS_NOT_IDEMPOTENT;

    LoopSafepointPollVertex() = default;

    void SetValueLocationConstraints() {}

    void VerifyInputs() const {}
};

/**
 * CallRuntime vertex - for runtime function calls
 */
class CallRuntimeVertex : public VertexMixin<ValueVertex, CallRuntimeVertex>,
                          public ThrowableMixin,
                          public LazyDeoptimizableMixin,
                          public RuntimeStubIDMixin {
public:
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::IS_CALL | VertexPropertyFlag::CAN_READ |
                                                     VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::CAN_ALLOCATE |
                                                     VertexPropertyFlag::CAN_LAZY_DEOPT | VertexPropertyFlag::CAN_THROW;

    CallRuntimeVertex(RuntimeStubID id, SideEffectKind sideEffectKind = SideEffectKind::UNKNOWN_CALL)
        : VertexMixin(), RuntimeStubIDMixin(id), sideEffectKind_(sideEffectKind)
    {
        ASSERT(sideEffectKind_ == SideEffectKind::UNKNOWN_CALL || sideEffectKind_ == SideEffectKind::SAFE_CALL);
    }

    size_t GetArgCount() const
    {
        return GetInputCount();
    }
    SideEffectKind GetSideEffectKind() const
    {
        return sideEffectKind_;
    }

    // Installing an HClass does not initialize the remaining object fields.
    bool ReturnsUninitializedAllocation() const
    {
        return GetRuntimeStubID() == RTSTUB_ID(AllocateInYoung);
    }

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        if (ReturnsUninitializedAllocation()) {
            // 2 : See below
            ASSERT((GetArgCount() == 1 || GetArgCount() == 2) && "Allocation requires size and an optional HClass");
            ASSERT(GetInput(0)->GetValueRepresentation() == ValueRepresentation::TAGGED
                   && "Allocation requires a tagged size");
            if (GetArgCount() == 2) {  // 2: size plus HClass
                ASSERT(GetInput(1)->GetValueRepresentation() == ValueRepresentation::TAGGED
                       && "Allocation requires a tagged HClass");
            }
            if (auto* constant = GetInput(0)->TryCast<TaggedConstantVertex>()) {
                [[maybe_unused]] auto size = JSTaggedValue(constant->GetValue());
                ASSERT(size.IsInt());
                ASSERT(size.GetLargeUInt() >= TaggedArray::DATA_OFFSET
                       && size.GetLargeUInt() % JSTaggedValue::TaggedTypeSize() == 0);
            }
            // The graph verifier proves that the tagged payload is the exact
            // checked INT64 size, including the dynamic encoding chain.
            ASSERT(!HasLazyDeoptFrameState() && !HasCatchBlock() && !HasExceptionLazyDeopt()
                   && "Allocation must proceed directly to initialization");
        }
    }

private:
    SideEffectKind sideEffectKind_;
};

/**
 * One construction step of an hclass's slack tracking, run under the
 * IsObjSizeTrackingInProgress admission: the BIT_FIELD counter decrement, and
 * — when this construction retires the layout — the deferred call of the
 * typed No-GC runtime stub FinishObjSizeTracking. That stub is declared with
 * typed parameters, so its arguments go straight into the C parameter
 * registers, the CallNGCRuntime convention the write barriers use. No JS
 * runs and nothing allocates or throws in either arm, so the vertex carries
 * no catch or lazy-deopt state; keeping the call deferred leaves the main
 * path free of call-driven spills, the deferred block preserving the live
 * registers around itself.
 */
class ObjSizeTrackingStepVertex : public FixedInputVertexMixin<NonControlVertex, ObjSizeTrackingStepVertex> {
public:
    enum Indices : uint32_t {
        HCLASS_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::IS_DEFERRED_CALL |
                                                     VertexPropertyFlag::CAN_READ |
                                                     VertexPropertyFlag::CAN_WRITE |
                                                     VertexPropertyFlag::IS_NOT_IDEMPOTENT;

    ObjSizeTrackingStepVertex() = default;

    void SetValueLocationConstraints();
};

// The operand can remain unboxed after Phi selection. Ark's runtime ABI
// receives a tagged immediate, formed at the call boundary without a graph retag.
class NumberToStringVertex : public VertexMixin<ValueVertex, NumberToStringVertex>,
                             public ThrowableMixin,
                             public LazyDeoptimizableMixin {
public:
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_CALL | VertexPropertyFlag::CAN_READ | VertexPropertyFlag::CAN_WRITE |
        VertexPropertyFlag::CAN_ALLOCATE |
        VertexPropertyFlag::CAN_LAZY_DEOPT | VertexPropertyFlag::CAN_THROW;
    void SetValueLocationConstraints();
    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == 1);
        ASSERT(GetInput(0)->IsTagged() || GetInput(0)->IsInt32() || GetInput(0)->IsFloat64());
    }
};

template <class Derived>
class JSCallVertexBase : public VertexMixin<ValueVertex, Derived>,
                         public ThrowableMixin,
                         public LazyDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        TARGET_INDEX = 0,
        NEW_TARGET_INDEX = 1,
        THIS_INDEX = 2,
        FIRST_ARG_INDEX = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::IS_CALL | VertexPropertyFlag::CAN_READ |
                                                     VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::CAN_ALLOCATE |
                                                     VertexPropertyFlag::CAN_LAZY_DEOPT | VertexPropertyFlag::CAN_THROW;

    explicit JSCallVertexBase(uint32_t actualArgc)
        : VertexMixin<ValueVertex, Derived>(), actualArgc_(actualArgc)
    {}

    uint32_t GetActualArgc() const
    {
        return actualArgc_;
    }

    size_t GetArgCount() const
    {
        return this->GetInputCount();
    }

    void SetValueLocationConstraints();

    // Shared input contract for the Debug verifier and assertion wrapper.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, static_cast<uint64_t>(FIRST_ARG_INDEX) + actualArgc_);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    uint32_t actualArgc_;
};

class NewObjRangeCallInfo {
public:
    enum class CallStrategy : uint8_t { INLINE_DISPATCH, COMMON_STUB };
    enum Indices : uint32_t {
        TARGET_INDEX = 0,
        NEW_TARGET_INDEX = 1,
        THIS_INDEX = 2,
        RECEIVER_INDEX = THIS_INDEX,
        FIRST_ARG_INDEX = 3,
    };

    NewObjRangeCallInfo(uint32_t actualArgc, uint32_t expectedParameterCount, bool hasKnownExpectedParameterCount,
                        CallStrategy strategy)
        : actualArgc_(actualArgc),
          expectedParameterCount_(expectedParameterCount),
          hasKnownExpectedParameterCount_(hasKnownExpectedParameterCount),
          strategy_(strategy)
    {}

    bool UsesCommonStub() const
    {
        return strategy_ == CallStrategy::COMMON_STUB;
    }

    uint32_t GetActualArgc() const
    {
        return actualArgc_;
    }

    uint32_t GetExpectedParameterCount() const
    {
        ASSERT(hasKnownExpectedParameterCount_);
        return expectedParameterCount_;
    }

    bool HasKnownExpectedParameterCount() const
    {
        return hasKnownExpectedParameterCount_;
    }

private:
    uint32_t actualArgc_;
    uint32_t expectedParameterCount_;
    bool hasKnownExpectedParameterCount_;
    CallStrategy strategy_;
};

class CallNewObjRangeBaseVertex : public VertexMixin<ValueVertex, CallNewObjRangeBaseVertex>,
                                  public ThrowableMixin,
                                  public LazyDeoptimizableMixin,
                                  public NewObjRangeCallInfo {
public:
    static constexpr bool IS_BASE_CONSTRUCTOR = true;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::IS_CALL | VertexPropertyFlag::CAN_READ |
                                                     VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::CAN_ALLOCATE |
                                                     VertexPropertyFlag::CAN_LAZY_DEOPT | VertexPropertyFlag::CAN_THROW;

    CallNewObjRangeBaseVertex(uint32_t actualArgc, uint32_t expectedParameterCount, bool hasKnownExpectedParameterCount,
                              CallStrategy strategy)
        : VertexMixin(),
          NewObjRangeCallInfo(actualArgc, expectedParameterCount, hasKnownExpectedParameterCount, strategy)
    {}

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == FIRST_ARG_INDEX + GetActualArgc());
        for (uint32_t index = 0; index < GetInputCount(); ++index) {
            ASSERT(GetInput(index)->GetValueRepresentation() == ValueRepresentation::TAGGED);
        }
    }
};

class CallNewObjRangeDerivedVertex : public VertexMixin<ValueVertex, CallNewObjRangeDerivedVertex>,
                                     public ThrowableMixin,
                                     public LazyDeoptimizableMixin,
                                     public NewObjRangeCallInfo {
public:
    static constexpr bool IS_BASE_CONSTRUCTOR = false;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::IS_CALL | VertexPropertyFlag::CAN_READ |
                                                     VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::CAN_ALLOCATE |
                                                     VertexPropertyFlag::CAN_LAZY_DEOPT | VertexPropertyFlag::CAN_THROW;

    CallNewObjRangeDerivedVertex(uint32_t actualArgc, uint32_t expectedParameterCount,
                                 bool hasKnownExpectedParameterCount, CallStrategy strategy)
        : VertexMixin(),
          NewObjRangeCallInfo(actualArgc, expectedParameterCount, hasKnownExpectedParameterCount, strategy)
    {}

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == FIRST_ARG_INDEX + GetActualArgc());
        for (uint32_t index = 0; index < GetInputCount(); ++index) {
            ASSERT(GetInput(index)->GetValueRepresentation() == ValueRepresentation::TAGGED);
        }
    }
};

class CallVertex : public JSCallVertexBase<CallVertex> {
public:
    explicit CallVertex(uint32_t actualArgc) : JSCallVertexBase(actualArgc) {}

    void SetValueLocationConstraints();
};

class CallKnownJSFunctionVertex : public JSCallVertexBase<CallKnownJSFunctionVertex> {
public:
    CallKnownJSFunctionVertex(uint32_t actualArgc, uint32_t expectedArgc, uint32_t callCount)
        : JSCallVertexBase(actualArgc), expectedArgc_(expectedArgc), callCount_(callCount)
    {}

    uint32_t GetExpectedArgc() const
    {
        return expectedArgc_;
    }

    uint32_t GetCallCount() const
    {
        return callCount_;
    }

    void SetValueLocationConstraints();

    // Shared input contract for the Debug verifier and assertion wrapper.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, static_cast<uint64_t>(FIRST_ARG_INDEX) + GetActualArgc()) &&
               details::CheckAllSlotRepresentations(this, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    uint32_t expectedArgc_;
    uint32_t callCount_;
};

class CallKnownBuiltinVertex : public VertexMixin<ValueVertex, CallKnownBuiltinVertex>,
                               public ThrowableMixin,
                               public LazyDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        TARGET_INDEX = 0,
        NEW_TARGET_INDEX = 1,
        RECEIVER_INDEX = 2,
        FIRST_ARG_INDEX = 3,
    };
    static constexpr uint32_t MAX_FAST_STUB_WITH_ARGV_ARGS = 8U;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;

    static bool SupportsFastStubWithArgv(kungfu::BuiltinsStubCSigns::ID id)
    {
        using ID = kungfu::BuiltinsStubCSigns::ID;
        if (!kungfu::BuiltinsStubCSigns::IsFastBuiltin(id)) {
            return false;
        }
        // Conservatively allow only the 18 non-Shared constructor stubs; keep Shared* (Sendable)
        // constructors on their existing NATIVE_CPP path.
        switch (id) {
            case ID::BooleanConstructor:
            case ID::NumberConstructor:
            case ID::ProxyConstructor:
            case ID::DateConstructor:
            case ID::ArrayConstructor:
            case ID::SetConstructor:
            case ID::MapConstructor:
            case ID::Int8ArrayConstructor:
            case ID::Uint8ArrayConstructor:
            case ID::Uint8ClampedArrayConstructor:
            case ID::Int16ArrayConstructor:
            case ID::Uint16ArrayConstructor:
            case ID::Int32ArrayConstructor:
            case ID::Uint32ArrayConstructor:
            case ID::Float32ArrayConstructor:
            case ID::Float64ArrayConstructor:
            case ID::BigInt64ArrayConstructor:
            case ID::BigUint64ArrayConstructor:
                return true;
            default:
                return false;
        }
    }
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_CALL |
        VertexPropertyFlag::CAN_READ |
        VertexPropertyFlag::CAN_WRITE |
        VertexPropertyFlag::CAN_ALLOCATE |
        VertexPropertyFlag::CAN_LAZY_DEOPT |
        VertexPropertyFlag::CAN_THROW;

    CallKnownBuiltinVertex(uint32_t actualArgc, kungfu::BuiltinsStubCSigns::ID builtinId,
                           BuiltinCallEntryKind entryKind)
        : VertexMixin(), actualArgc_(actualArgc), builtinId_(builtinId), entryKind_(entryKind)
    {
    }

    uint32_t GetActualArgc() const
    {
        return actualArgc_;
    }

    kungfu::BuiltinsStubCSigns::ID GetBuiltinId() const
    {
        return builtinId_;
    }

    BuiltinCallEntryKind GetEntryKind() const
    {
        return entryKind_;
    }

    bool UsesFastStub() const
    {
        return entryKind_ == BuiltinCallEntryKind::FAST_STUB;
    }

    bool UsesFastStubWithArgv() const
    {
        return entryKind_ == BuiltinCallEntryKind::FAST_STUB_WITH_ARGV;
    }

    uint32_t GetReservedCallSlotCount() const;

    size_t GetArgCount() const
    {
        return GetInputCount();
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        if (!details::CheckStoredArity(this, static_cast<uint64_t>(FIRST_ARG_INDEX) + actualArgc_)) {
            return false;
        }
        if (!(builtinId_ > kungfu::BuiltinsStubCSigns::ID::NONE) ||
            !(builtinId_ < kungfu::BuiltinsStubCSigns::ID::NUM_OF_BUILTINS_ID) ||
            builtinId_ == kungfu::BuiltinsStubCSigns::ID::NUM_OF_BUILTINS_STUBS) {
            return false;
        }
        if (UsesFastStub()) {
            static_assert(static_cast<uint32_t>(kungfu::BuiltinsStubCSigns::ID::BUILTINS_CONSTRUCTOR_STUB_FIRST) <
                          static_cast<uint32_t>(kungfu::BuiltinsStubCSigns::ID::NUM_OF_BUILTINS_STUBS));
            return builtinId_ < kungfu::BuiltinsStubCSigns::ID::BUILTINS_CONSTRUCTOR_STUB_FIRST &&
                   actualArgc_ <= 3U;
        }
        if (UsesFastStubWithArgv()) {
            return SupportsFastStubWithArgv(builtinId_) &&
                   actualArgc_ <= MAX_FAST_STUB_WITH_ARGV_ARGS;
        }
        return entryKind_ == BuiltinCallEntryKind::NATIVE_CPP;
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    uint32_t actualArgc_;
    kungfu::BuiltinsStubCSigns::ID builtinId_;
    BuiltinCallEntryKind entryKind_;
};

class CallSelfVertex : public VertexMixin<ValueVertex, CallSelfVertex>,
                       public ThrowableMixin,
                       public LazyDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        TARGET_INDEX = 0,
        NEW_TARGET_INDEX = 1,
        RECEIVER_INDEX = 2,
        CONTEXT_INDEX = 3,
        FIRST_ARG_INDEX = 4,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_CALL |
        VertexPropertyFlag::CAN_READ |
        VertexPropertyFlag::CAN_WRITE |
        VertexPropertyFlag::CAN_ALLOCATE |
        VertexPropertyFlag::CAN_LAZY_DEOPT |
        VertexPropertyFlag::CAN_THROW;

    CallSelfVertex(uint32_t actualArgc, uint32_t expectedParameterCount)
        : VertexMixin(),
          actualArgc_(actualArgc),
          expectedParameterCount_(expectedParameterCount)
    {
    }

    uint32_t GetActualArgc() const
    {
        return actualArgc_;
    }

    uint32_t GetExpectedParameterCount() const
    {
        return expectedParameterCount_;
    }

    uint32_t GetReservedCallSlotCount() const
    {
        uint32_t logicalSlots = std::max(actualArgc_, expectedParameterCount_) + NUM_MANDATORY_JSFUNC_ARGS + 1U;
        return (logicalSlots + 1U) & ~1U;
    }

    size_t GetArgCount() const
    {
        return GetInputCount();
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, static_cast<uint64_t>(FIRST_ARG_INDEX) + actualArgc_) &&
               details::CheckAllSlotRepresentations(this, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    uint32_t actualArgc_;
    uint32_t expectedParameterCount_;
};

// Reads the current allocation protocol and unsigned bump capacity, returning
// tagged true or false without allocating. The result is a transient snapshot:
// each allocation needs a fresh check, even when glue and size are unchanged.
class CanAllocateInYoungVertex : public FixedInputVertexMixin<ValueVertex, CanAllocateInYoungVertex> {
public:
    enum Indices : uint32_t { SIZE_INDEX = 0, NUM_INPUTS = 1 };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES
        = VertexPropertyFlag::CAN_READ | VertexPropertyFlag::IS_NOT_IDEMPOTENT;

    CanAllocateInYoungVertex() = default;
    void SetValueLocationConstraints();
};

// The fast allocation path performs the bump allocation on the true edge of
// BranchIfTrue(CanAllocateInYoung). It cannot call, throw, or deopt; the
// matching initializer follows the allocation merge Phi.
class AllocateInYoungVertex : public FixedInputVertexMixin<ValueVertex, AllocateInYoungVertex> {
public:
    enum Indices : uint32_t { SIZE_INDEX = 0, NUM_INPUTS = 1 };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT64,
    };
    // The fast path has ordinary register constraints; the slow node carries the call ABI.
    static constexpr VertexPropertyFlag PROPERTIES
        = VertexPropertyFlag::CAN_ALLOCATE | VertexPropertyFlag::IS_NOT_IDEMPOTENT;

    AllocateInYoungVertex() = default;
    void SetValueLocationConstraints();
};

inline bool IsUninitializedAllocation(const Vertex* vertex)
{
    auto* call = vertex->TryCast<CallRuntimeVertex>();
    return vertex->Is<AllocateInYoungVertex>() || (call != nullptr && call->ReturnsUninitializedAllocation());
}

// The realm is a protected input: glue's current environment need not belong to this function.
class InitializeEmptyArrayVertex : public FixedInputVertexMixin<ValueVertex, InitializeEmptyArrayVertex> {
public:
    enum Indices : uint32_t {
        ALLOCATION_INDEX = 0,
        GLOBAL_ENV_INDEX = 1,
        HCLASS_INDEX = 2,
        NUM_INPUTS = 3
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {ValueRepresentation::TAGGED,
                                                                         ValueRepresentation::TAGGED,
                                                                         ValueRepresentation::TAGGED};
    static constexpr VertexPropertyFlag PROPERTIES
        = VertexPropertyFlag::CAN_READ | VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::IS_NOT_IDEMPOTENT;

    explicit InitializeEmptyArrayVertex(uint32_t objectSize): objectSize_(objectSize) {}
    uint32_t GetObjectSize() const
    {
        return objectSize_;
    }
    void SetValueLocationConstraints();

private:
    uint32_t objectSize_;
};

class InitializeArrayWithBufferVertex : public FixedInputVertexMixin<ValueVertex, InitializeArrayWithBufferVertex> {
public:
    enum Indices : uint32_t {
        ALLOCATION_INDEX = 0,
        LITERAL_INDEX = 1,
        HCLASS_INDEX = 2,
        NUM_INPUTS = 3
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {ValueRepresentation::TAGGED,
                                                                         ValueRepresentation::TAGGED,
                                                                         ValueRepresentation::TAGGED};
    static constexpr VertexPropertyFlag PROPERTIES
        = VertexPropertyFlag::CAN_READ | VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::IS_NOT_IDEMPOTENT;

    explicit InitializeArrayWithBufferVertex(uint32_t objectSize): objectSize_(objectSize) {}
    uint32_t GetObjectSize() const
    {
        return objectSize_;
    }
    void SetValueLocationConstraints();

private:
    uint32_t objectSize_;
};

/**
 * Installs the read-only TaggedArray HClass without a barrier and initializes
 * a raw allocation as the elements array for unmapped arguments.
 */
class InitializeUnmappedArgumentsElementsVertex
    : public FixedInputVertexMixin<ValueVertex, InitializeUnmappedArgumentsElementsVertex> {
public:
    enum Indices : uint32_t {
        NUM_ARGS_INDEX = 0,
        ALLOCATION_INDEX = 1,
        HCLASS_INDEX = 2,
        NUM_INPUTS = 3,
    };

    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT64,
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_READ |
        VertexPropertyFlag::CAN_WRITE;

    explicit InitializeUnmappedArgumentsElementsVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

/**
 * The STARRAYSPREAD fast arm after its allocation: initializes the freshly
 * allocated elements backing (TaggedArray header from the LENGTH/HCLASS
 * inputs), copies the source elements in a safepoint-free loop, and publishes
 * the backing and the new length into the destination array. The result is
 * the new length as a tagged int. The ALLOCATION input is the raw backing from
 * the shared AllocateInYoung pipeline; the deferred write barrier publishing
 * it into the destination is the vertex's only deferred call.
 */
class StoreArraySpreadFastVertex : public FixedInputVertexMixin<ValueVertex, StoreArraySpreadFastVertex> {
public:
    enum Indices : uint32_t {
        ARRAY_INDEX = 0,
        VALUE_INDEX = 1,
        ALLOCATION_INDEX = 2,
        LENGTH_INDEX = 3,
        HCLASS_INDEX = 4,
        NUM_INPUTS = 5,
    };

    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT32,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ |
                                                     VertexPropertyFlag::CAN_WRITE |
                                                     VertexPropertyFlag::IS_NOT_IDEMPOTENT |
                                                     VertexPropertyFlag::IS_DEFERRED_CALL;

    explicit StoreArraySpreadFastVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

/**
 * Installs the HClass and initializes a separately allocated JSArguments
 * object. Fixed reference fields are stored through write barriers emitted by
 * this node; deferred barrier calls are non-GC calls and preserve the node's
 * working registers.
 */
class InitializeUnmappedArgumentsVertex
    : public FixedInputVertexMixin<ValueVertex, InitializeUnmappedArgumentsVertex> {
public:
    enum Indices : uint32_t {
        NUM_ARGS_INDEX = 0,
        ALLOCATION_INDEX = 1,
        ELEMENTS_INDEX = 2,
        GLOBAL_ENV_INDEX = 3,
        HCLASS_INDEX = 4,
        NUM_INPUTS = 5,
    };

    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT64,
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_READ |
        VertexPropertyFlag::CAN_WRITE |
        VertexPropertyFlag::IS_DEFERRED_CALL;

    explicit InitializeUnmappedArgumentsVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

/**
 * CallBaseConstructor vertex - a [[Construct]] call to a BASE super constructor,
 * carrying the caller's real newTarget. The graph builder emits it on the
 * BranchIfBase true-arm (the same arm whose inline this allocation produced the
 * bound this) and guarantees the target is a constructible JSFunction (the
 * BranchIfJSConstructorFunction guard, or the speculation identity deopt in the
 * monomorphic shape); the codegen enters compiled supers directly with the steed
 * frame convention and routes uncompiled ones (builtin or interpreted
 * constructors) to the generic [[Construct]] trampoline (JSCallNew).
 *
 * The inline result normalization is a pure select — an explicit EcmaObject
 * return replaces this, any other value keeps this — so it cannot throw and has
 * no cold path. The only live undefined path is the callee's explicit
 * `return undefined` (the frontend compiles a base constructor's implicit return
 * as `lda a2; return`, i.e. this, an object); null and other primitives ride the
 * same fallback. The this input must survive the embedded call (the not-object
 * arm reads it after the call clobbers every register) and doubles as the deopt
 * pseudo-vreg BASE_CONSTRUCTOR_THIS_INDEX, so it is slot-constrained.
 */
class CallBaseConstructorVertex : public VertexMixin<ValueVertex, CallBaseConstructorVertex>,
                                  public ThrowableMixin,
                                  public LazyDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        TARGET_INDEX = 0,
        NEW_TARGET_INDEX = 1,
        THIS_INDEX = 2,
        FIRST_ARG_INDEX = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_CALL |
        VertexPropertyFlag::CAN_READ |
        VertexPropertyFlag::CAN_WRITE |
        VertexPropertyFlag::CAN_ALLOCATE |
        VertexPropertyFlag::CAN_LAZY_DEOPT |
        VertexPropertyFlag::CAN_THROW;

    CallBaseConstructorVertex(uint32_t actualArgc, std::optional<uint32_t> expectedParameterCount)
        : VertexMixin(), actualArgc_(actualArgc), expectedParameterCount_(expectedParameterCount) {}

    uint32_t GetActualArgc() const
    {
        return actualArgc_;
    }

    bool HasKnownExpectedParameterCount() const
    {
        return expectedParameterCount_.has_value();
    }

    uint32_t GetExpectedParameterCount() const
    {
        ASSERT(expectedParameterCount_.has_value());
        return expectedParameterCount_.value();
    }

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == FIRST_ARG_INDEX + actualArgc_);
    }

private:
    uint32_t actualArgc_;
    std::optional<uint32_t> expectedParameterCount_;
};

/**
 * CallDerivedConstructor vertex - a [[Construct]] call to a DERIVED (or builtin)
 * super constructor, carrying the caller's real newTarget. The graph builder
 * emits it on the BranchIfBase false-arm with an undefined placeholder this
 * (no allocation; the callee's own super chain re-initializes this).
 *
 * The inline result normalization is a single check — an explicit EcmaObject
 * return passes through, anything else throws TypeError on the cold path —
 * because the frontend guarantees a derived constructor never returns undefined
 * across the call boundary: all its return shapes are rewritten in bytecode
 * (implicit and `return undefined` become `return this`; the stricteq guard in
 * explicit returns only swaps undefined), so only a raw non-undefined primitive
 * can arrive here. Consequently the this input is pure call-argument forwarding
 * (never read after the call) and the deopt bundle carries no pseudo vregs
 * beyond the constant kind marker.
 */
class CallDerivedConstructorVertex : public VertexMixin<ValueVertex, CallDerivedConstructorVertex>,
                                     public ThrowableMixin,
                                     public LazyDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        TARGET_INDEX = 0,
        NEW_TARGET_INDEX = 1,
        THIS_INDEX = 2,
        FIRST_ARG_INDEX = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_CALL |
        VertexPropertyFlag::CAN_READ |
        VertexPropertyFlag::CAN_WRITE |
        VertexPropertyFlag::CAN_ALLOCATE |
        VertexPropertyFlag::CAN_LAZY_DEOPT |
        VertexPropertyFlag::CAN_THROW;

    CallDerivedConstructorVertex(uint32_t actualArgc, std::optional<uint32_t> expectedParameterCount)
        : VertexMixin(), actualArgc_(actualArgc), expectedParameterCount_(expectedParameterCount) {}

    uint32_t GetActualArgc() const
    {
        return actualArgc_;
    }

    bool HasKnownExpectedParameterCount() const
    {
        return expectedParameterCount_.has_value();
    }

    uint32_t GetExpectedParameterCount() const
    {
        ASSERT(expectedParameterCount_.has_value());
        return expectedParameterCount_.value();
    }

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == FIRST_ARG_INDEX + actualArgc_);
    }

private:
    uint32_t actualArgc_;
    std::optional<uint32_t> expectedParameterCount_;
};

/**
 * CallBaseConstructorSpread vertex - the SUPERCALLSPREAD variant of
 * CallBaseConstructor: a [[Construct]] call to a BASE super constructor whose
 * argument list is a runtime array (the spread operand), so the user argc is a
 * runtime value (the JSArray length) instead of the vertex input count. The
 * graph builder emits it behind the same guard chain as the non-spread variant
 * (super-ctor checks, BranchIfBase, newTarget admission, the inline this allocation)
 * plus the BranchIfFastSpreadArray admission, so the codegen may read the
 * array's elements directly: a tagged-elements backing (mutant kinds rejected
 * by the admission) whose iteration equals a slot copy, with holes mapped to
 * undefined (sound under the ArrayElementsGuardians admission bit). FUNC has
 * no codegen consumer (the slow-path runtime call in the graph builder reads
 * the func vreg directly); the input is retained to keep the input layout
 * aligned with the non-spread variant. The this input
 * doubles as the deopt pseudo-vreg BASE_CONSTRUCTOR_THIS_INDEX exactly like
 * the non-spread variant, so it is slot-constrained.
 */
class CallBaseConstructorSpreadVertex : public VertexMixin<ValueVertex, CallBaseConstructorSpreadVertex>,
                                        public ThrowableMixin,
                                        public LazyDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        FUNC_INDEX = 0,
        TARGET_INDEX = 1,
        NEW_TARGET_INDEX = 2,
        THIS_INDEX = 3,
        ARRAY_INDEX = 4,
        NUM_INPUTS = 5,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_CALL |
        VertexPropertyFlag::CAN_READ |
        VertexPropertyFlag::CAN_WRITE |
        VertexPropertyFlag::CAN_ALLOCATE |
        VertexPropertyFlag::CAN_LAZY_DEOPT |
        VertexPropertyFlag::CAN_THROW;

    CallBaseConstructorSpreadVertex() : VertexMixin() {}

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == NUM_INPUTS);
    }
};

/**
 * CallDerivedConstructorSpread vertex - the SUPERCALLSPREAD variant of
 * CallDerivedConstructor: a [[Construct]] call to a DERIVED (or builtin) super
 * constructor with a runtime-argc array argument list and an undefined
 * placeholder this. Same admission contract as CallBaseConstructorSpread; the
 * inline result tail is the same single object-or-throw check as the
 * non-spread variant (the frontend's no-undefined-across-the-boundary
 * guarantee is argument-delivery agnostic).
 */
class CallDerivedConstructorSpreadVertex : public VertexMixin<ValueVertex, CallDerivedConstructorSpreadVertex>,
                                           public ThrowableMixin,
                                           public LazyDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        FUNC_INDEX = 0,
        TARGET_INDEX = 1,
        NEW_TARGET_INDEX = 2,
        THIS_INDEX = 3,
        ARRAY_INDEX = 4,
        NUM_INPUTS = 5,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_CALL |
        VertexPropertyFlag::CAN_READ |
        VertexPropertyFlag::CAN_WRITE |
        VertexPropertyFlag::CAN_ALLOCATE |
        VertexPropertyFlag::CAN_LAZY_DEOPT |
        VertexPropertyFlag::CAN_THROW;

    CallDerivedConstructorSpreadVertex() : VertexMixin() {}

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == NUM_INPUTS);
    }
};

/**
 * CallBaseConstructorForwardAllArgs vertex - the SUPERCALLFORWARDALLARGS variant
 * of CallBaseConstructor: a [[Construct]] call to a BASE super constructor whose
 * argument list is the current frame's own incoming actual arguments (the
 * default derived constructor's super(...arguments) specialization), so the
 * user argc is the runtime frame argc minus the mandatory arguments, not the
 * vertex input count. The graph builder emits it behind the same guard chain
 * as the spread variant (super-ctor checks, BranchIfBase, newTarget admission,
 * FastSuperAllocateThis); no array admission exists because the argument
 * source is the frame itself. The this input doubles as the deopt pseudo-vreg
 * BASE_CONSTRUCTOR_THIS_INDEX exactly like the other variants, so it is
 * slot-constrained.
 */
class CallBaseConstructorForwardAllArgsVertex
    : public VertexMixin<ValueVertex, CallBaseConstructorForwardAllArgsVertex>,
      public ThrowableMixin,
      public LazyDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        TARGET_INDEX = 0,
        NEW_TARGET_INDEX = 1,
        THIS_INDEX = 2,
        ARGC_INDEX = 3,
        NUM_INPUTS = 4,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_CALL |
        VertexPropertyFlag::CAN_READ |
        VertexPropertyFlag::CAN_WRITE |
        VertexPropertyFlag::CAN_ALLOCATE |
        VertexPropertyFlag::CAN_LAZY_DEOPT |
        VertexPropertyFlag::CAN_THROW;

    CallBaseConstructorForwardAllArgsVertex() : VertexMixin() {}

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == NUM_INPUTS);
    }
};

/**
 * CallDerivedConstructorForwardAllArgs vertex - the SUPERCALLFORWARDALLARGS
 * variant of CallDerivedConstructor: a [[Construct]] call to a DERIVED (or
 * builtin) super constructor with the frame's incoming actual arguments and an
 * undefined placeholder this. Same admission contract as
 * CallBaseConstructorForwardAllArgs; the inline result tail is the same single
 * object-or-throw check as the other variants (the frontend's
 * no-undefined-across-the-boundary guarantee is argument-delivery agnostic).
 */
class CallDerivedConstructorForwardAllArgsVertex
    : public VertexMixin<ValueVertex, CallDerivedConstructorForwardAllArgsVertex>,
      public ThrowableMixin,
      public LazyDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        TARGET_INDEX = 0,
        NEW_TARGET_INDEX = 1,
        THIS_INDEX = 2,
        ARGC_INDEX = 3,
        NUM_INPUTS = 4,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_CALL |
        VertexPropertyFlag::CAN_READ |
        VertexPropertyFlag::CAN_WRITE |
        VertexPropertyFlag::CAN_ALLOCATE |
        VertexPropertyFlag::CAN_LAZY_DEOPT |
        VertexPropertyFlag::CAN_THROW;

    CallDerivedConstructorForwardAllArgsVertex() : VertexMixin() {}

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == NUM_INPUTS);
    }
};

/**
 * CallCommonStub vertex - for common stub calls
 */
class CallCommonStubVertex : public VertexMixin<ValueVertex, CallCommonStubVertex>,
                             public ThrowableMixin,
                             public LazyDeoptimizableMixin,
                             public CommonStubIDMixin {
public:
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::IS_CALL | VertexPropertyFlag::CAN_READ |
                                                     VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::CAN_ALLOCATE |
                                                     VertexPropertyFlag::CAN_LAZY_DEOPT | VertexPropertyFlag::CAN_THROW;

    CallCommonStubVertex(CommonStubID stubId, SideEffectKind sideEffectKind = SideEffectKind::UNKNOWN_CALL)
        : VertexMixin(), CommonStubIDMixin(stubId), sideEffectKind_(sideEffectKind)
    {
        ASSERT(sideEffectKind_ == SideEffectKind::UNKNOWN_CALL || sideEffectKind_ == SideEffectKind::SAFE_CALL);
    }

    size_t GetArgCount() const
    {
        return GetInputCount();
    }
    SideEffectKind GetSideEffectKind() const
    {
        return sideEffectKind_;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    // The inputs are the stub arguments for parameters 1..N; parameter 0
    // (glue) is installed by ArkSteedAssembler::CallCommonStub from the glue
    // root register and is not an IR input.
    bool CheckInputs() const
    {
        return details::StoredInputCount(this) >= 1;
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    SideEffectKind sideEffectKind_;
};

class LineStringLoadElementVertex : public FixedInputVertexMixin<ValueVertex, LineStringLoadElementVertex> {
public:
    enum Indices : uint32_t {
        STRING_INDEX = 0,
        ELEMENT_INDEX = 1,
        LENGTH_AND_FLAGS_INDEX = 2,
        NUM_INPUTS = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::INT32,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit LineStringLoadElementVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class TaggedIntToI32Vertex : public FixedInputVertexMixin<ValueVertex, TaggedIntToI32Vertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;

    explicit TaggedIntToI32Vertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class CheckedTaggedIntToI32Vertex : public VertexMixin<ValueVertex, CheckedTaggedIntToI32Vertex>,
                                    public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT | VertexPropertyFlag::IS_CONVERSION;

    explicit CheckedTaggedIntToI32Vertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, INPUT_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class CheckedTaggedStringVertex : public VertexMixin<ValueVertex, CheckedTaggedStringVertex>,
                                  public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit CheckedTaggedStringVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, INPUT_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class I32ConditionCheckVertex : public FixedInputVertexMixin<ValueVertex, I32ConditionCheckVertex>,
                                public ConditionMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit I32ConditionCheckVertex(Condition condition) : FixedInputVertexMixin(), ConditionMixin(condition) {}

    void SetValueLocationConstraints();
};

class I64ConditionCheckVertex : public FixedInputVertexMixin<ValueVertex, I64ConditionCheckVertex>,
                                public ConditionMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT64,
        ValueRepresentation::INT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit I64ConditionCheckVertex(Condition condition) : FixedInputVertexMixin(), ConditionMixin(condition) {}

    void SetValueLocationConstraints();
};

class F64ConditionCheckVertex : public FixedInputVertexMixin<ValueVertex, F64ConditionCheckVertex>,
                                public ConditionMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit F64ConditionCheckVertex(Condition condition) : FixedInputVertexMixin(), ConditionMixin(condition) {}

    void SetValueLocationConstraints();
};

class Float64ToBooleanVertex : public FixedInputVertexMixin<ValueVertex, Float64ToBooleanVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit Float64ToBooleanVertex(bool trueIfNonZero)
        : FixedInputVertexMixin(), trueIfNonZero_(trueIfNonZero)
    {}

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == NUM_INPUTS);
        ASSERT(GetInput(INPUT_INDEX)->GetValueRepresentation() == ValueRepresentation::FLOAT64);
    }

    bool IsTrueIfNonZero() const
    {
        return trueIfNonZero_;
    }

private:
    bool trueIfNonZero_;
};

// The input type must be proved before constructing this vertex.
class NumberToBooleanVertex : public FixedInputVertexMixin<ValueVertex, NumberToBooleanVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit NumberToBooleanVertex(bool trueIfNonZero) : FixedInputVertexMixin(), trueIfNonZero_(trueIfNonZero) {}

    void SetValueLocationConstraints();

    bool IsTrueIfNonZero() const
    {
        return trueIfNonZero_;
    }

private:
    bool trueIfNonZero_;
};

// The input type must be proved before constructing this vertex.
class DoubleToBooleanVertex : public FixedInputVertexMixin<ValueVertex, DoubleToBooleanVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit DoubleToBooleanVertex(bool trueIfNonZero) : FixedInputVertexMixin(), trueIfNonZero_(trueIfNonZero) {}

    void SetValueLocationConstraints();

    bool IsTrueIfNonZero() const
    {
        return trueIfNonZero_;
    }

private:
    bool trueIfNonZero_;
};

// The input type must be proved before constructing this vertex.
class StringToBooleanVertex : public FixedInputVertexMixin<ValueVertex, StringToBooleanVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    explicit StringToBooleanVertex(bool trueIfNonZero) : FixedInputVertexMixin(), trueIfNonZero_(trueIfNonZero) {}

    void SetValueLocationConstraints();

    bool IsTrueIfNonZero() const
    {
        return trueIfNonZero_;
    }

private:
    bool trueIfNonZero_;
};

class TaggedNumberToBooleanVertex : public VertexMixin<ValueVertex, TaggedNumberToBooleanVertex>,
                                    public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT |
        VertexPropertyFlag::CAN_EAGER_DEOPT;

    TaggedNumberToBooleanVertex(Chunk *chunk, uint32_t bytecodeOffset, bool trueIfNonZero)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset), trueIfNonZero_(trueIfNonZero)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, INPUT_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

    bool IsTrueIfNonZero() const
    {
        return trueIfNonZero_;
    }

private:
    bool trueIfNonZero_;
};

class TaggedDoubleToBooleanVertex : public VertexMixin<ValueVertex, TaggedDoubleToBooleanVertex>,
                                     public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT |
        VertexPropertyFlag::CAN_EAGER_DEOPT;

    TaggedDoubleToBooleanVertex(Chunk *chunk, uint32_t bytecodeOffset, bool trueIfNonZero)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset), trueIfNonZero_(trueIfNonZero)
    {}

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == NUM_INPUTS);
        ASSERT(GetInput(INPUT_INDEX)->GetValueRepresentation() == ValueRepresentation::TAGGED);
    }

    bool IsTrueIfNonZero() const
    {
        return trueIfNonZero_;
    }

private:
    bool trueIfNonZero_;
};

class TaggedEqualVertex : public FixedInputVertexMixin<ValueVertex, TaggedEqualVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit TaggedEqualVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class TaggedNotEqualVertex : public FixedInputVertexMixin<ValueVertex, TaggedNotEqualVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit TaggedNotEqualVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class StringEqualVertex : public FixedInputVertexMixin<ValueVertex, StringEqualVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        GLOBAL_ENV_INDEX = 2,
        NUM_INPUTS = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::IS_CALL | VertexPropertyFlag::CAN_READ |
                                                     VertexPropertyFlag::CAN_WRITE | VertexPropertyFlag::CAN_ALLOCATE;

    explicit StringEqualVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class I32AddWithOverflowVertex : public VertexMixin<ValueVertex, I32AddWithOverflowVertex>,
                                 public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit I32AddWithOverflowVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, LEFT_INDEX, ValueRepresentation::INT32) &&
               details::CheckSlotRepresentation(this, RIGHT_INDEX, ValueRepresentation::INT32);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class I32SubWithOverflowVertex : public VertexMixin<ValueVertex, I32SubWithOverflowVertex>,
                                 public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit I32SubWithOverflowVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, LEFT_INDEX, ValueRepresentation::INT32) &&
               details::CheckSlotRepresentation(this, RIGHT_INDEX, ValueRepresentation::INT32);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class I32MulWithOverflowVertex : public VertexMixin<ValueVertex, I32MulWithOverflowVertex>,
                                 public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit I32MulWithOverflowVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, LEFT_INDEX, ValueRepresentation::INT32) &&
               details::CheckSlotRepresentation(this, RIGHT_INDEX, ValueRepresentation::INT32);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class I32DivWithOverflowVertex : public VertexMixin<ValueVertex, I32DivWithOverflowVertex>,
                                 public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit I32DivWithOverflowVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, LEFT_INDEX, ValueRepresentation::INT32) &&
               details::CheckSlotRepresentation(this, RIGHT_INDEX, ValueRepresentation::INT32);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class I32DivByConstWithCheckVertex : public VertexMixin<ValueVertex, I32DivByConstWithCheckVertex>,
                                     public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit I32DivByConstWithCheckVertex(Chunk *chunk, uint32_t bytecodeOffset, int32_t divisor, int32_t magic,
                                          uint32_t shift)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset), divisor_(divisor), magic_(magic), shift_(shift)
    {}

    int32_t GetDivisor() const
    {
        return divisor_;
    }

    int32_t GetMagic() const
    {
        return magic_;
    }

    uint32_t GetShift() const
    {
        return shift_;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        constexpr int32_t MIN_DIVISOR_MAGNITUDE = 2;
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, INPUT_INDEX, ValueRepresentation::INT32) &&
               (divisor_ <= -MIN_DIVISOR_MAGNITUDE || divisor_ >= MIN_DIVISOR_MAGNITUDE);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    int32_t divisor_;
    int32_t magic_;
    uint32_t shift_;
};

class I32AddVertex : public FixedInputVertexMixin<ValueVertex, I32AddVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit I32AddVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class I32SubVertex : public FixedInputVertexMixin<ValueVertex, I32SubVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit I32SubVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class I32MulVertex : public FixedInputVertexMixin<ValueVertex, I32MulVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit I32MulVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class I32DivVertex : public FixedInputVertexMixin<ValueVertex, I32DivVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit I32DivVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class CheckedI32ModVertex : public VertexMixin<ValueVertex, CheckedI32ModVertex>, public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit CheckedI32ModVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, LEFT_INDEX, ValueRepresentation::INT32) &&
               details::CheckSlotRepresentation(this, RIGHT_INDEX, ValueRepresentation::INT32);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class I32BitwiseBinaryVertex : public FixedInputVertexMixin<ValueVertex, I32BitwiseBinaryVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit I32BitwiseBinaryVertex(IntBitwiseKind kind) : FixedInputVertexMixin(), kind_(kind) {}

    IntBitwiseKind GetKind() const
    {
        return kind_;
    }

    bool RightInputIsConstant() const
    {
        return Arg(RIGHT_INDEX).vertex()->TryCast<Int32ConstantVertex>() != nullptr;
    }

    bool IsShift() const
    {
        return kind_ == IntBitwiseKind::SHIFT_LEFT || kind_ == IntBitwiseKind::SHIFT_RIGHT_LOGICAL ||
               kind_ == IntBitwiseKind::SHIFT_RIGHT_ARITHMETIC;
    }

    void SetValueLocationConstraints();

private:
    IntBitwiseKind kind_;
};

class CheckedNonNegativeI32ToTaggedIntVertex : public VertexMixin<ValueVertex, CheckedNonNegativeI32ToTaggedIntVertex>,
                                               public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT | VertexPropertyFlag::IS_CONVERSION;

    explicit CheckedNonNegativeI32ToTaggedIntVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, INPUT_INDEX, ValueRepresentation::INT32);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class I32BNotVertex : public FixedInputVertexMixin<ValueVertex, I32BNotVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit I32BNotVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class I32NegWithOverflowVertex : public VertexMixin<ValueVertex, I32NegWithOverflowVertex>,
                                 public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit I32NegWithOverflowVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, ValueRepresentation::INT32);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

// JS increment lowering may use this node only after proving that the input is below INT32_MAX.
class I32IncVertex : public FixedInputVertexMixin<ValueVertex, I32IncVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit I32IncVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class I32IncWithOverflowVertex : public VertexMixin<ValueVertex, I32IncWithOverflowVertex>,
                                 public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit I32IncWithOverflowVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, ValueRepresentation::INT32);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class I32DecWithOverflowVertex : public VertexMixin<ValueVertex, I32DecWithOverflowVertex>,
                                 public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit I32DecWithOverflowVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, ValueRepresentation::INT32);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class I32ToF64Vertex : public FixedInputVertexMixin<ValueVertex, I32ToF64Vertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;

    explicit I32ToF64Vertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

// Sign-extends an INT32 into the raw INT64 domain (the integer sibling of I32ToF64;
// the first client is the super-this allocation size decode from an hclass bitfield).
class I32ToI64Vertex : public FixedInputVertexMixin<ValueVertex, I32ToI64Vertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::IS_CONVERSION;

    explicit I32ToI64Vertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

// The builder must prove that the tagged input is a Double before creating this node.
class TaggedDoubleToF64Vertex : public FixedInputVertexMixin<ValueVertex, TaggedDoubleToF64Vertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::IS_CONVERSION;

    explicit TaggedDoubleToF64Vertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class U32ToF64Vertex : public FixedInputVertexMixin<ValueVertex, U32ToF64Vertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;

    explicit U32ToF64Vertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class TaggedNumberToF64Vertex : public FixedInputVertexMixin<ValueVertex, TaggedNumberToF64Vertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;

    explicit TaggedNumberToF64Vertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class CheckedNumberToF64Vertex : public VertexMixin<ValueVertex, CheckedNumberToF64Vertex>,
                                 public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT | VertexPropertyFlag::IS_CONVERSION;

    explicit CheckedNumberToF64Vertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, INPUT_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

// Exact numeric conversion used when Phi selection replaces a checked
// tagged-int untag. Reject fractions, out-of-range values, NaN and minus zero.
class CheckedF64ToI32Vertex : public VertexMixin<ValueVertex, CheckedF64ToI32Vertex>,
                              public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_NOT_IDEMPOTENT | VertexPropertyFlag::CAN_EAGER_DEOPT | VertexPropertyFlag::IS_CONVERSION;

    explicit CheckedF64ToI32Vertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();
    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == NUM_INPUTS);
        ASSERT(GetInput(INPUT_INDEX)->IsFloat64());
    }
};

// Raw machine truncation. Callers must prove the input range or validate the result.
class UnsafeF64ToI32Vertex : public FixedInputVertexMixin<ValueVertex, UnsafeF64ToI32Vertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;

    explicit UnsafeF64ToI32Vertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

// Full JS ToInt32, including a non-GC runtime fallback outside the fast range.
class DoubleToInt32Vertex : public FixedInputVertexMixin<ValueVertex, DoubleToInt32Vertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::IS_DEFERRED_CALL | VertexPropertyFlag::IS_CONVERSION;

    explicit DoubleToInt32Vertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class I32ToUint8ClampedVertex : public FixedInputVertexMixin<ValueVertex, I32ToUint8ClampedVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;

    explicit I32ToUint8ClampedVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class F64ToUint8ClampedVertex : public FixedInputVertexMixin<ValueVertex, F64ToUint8ClampedVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;

    explicit F64ToUint8ClampedVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class DoubleToInt32CallVertex : public FixedInputVertexMixin<ValueVertex, DoubleToInt32CallVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT32;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::IS_CALL | VertexPropertyFlag::IS_CONVERSION;

    explicit DoubleToInt32CallVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

enum class NumberTaggingKind : uint8_t { INT32, DOUBLE, NUMBER };

// Phi retagging preserves its pre-selection numeric type. NUMBER canonicalizes
// exact int32 values; DOUBLE always keeps a double tag, including integral values.
class NumberToTaggedVertex : public VertexMixin<ValueVertex, NumberToTaggedVertex> {
public:
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;
    explicit NumberToTaggedVertex(NumberTaggingKind kind) : kind_(kind) {}
    NumberTaggingKind GetKind() const
    {
        return kind_;
    }
    void SetValueLocationConstraints();
    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == 1);
        ASSERT(GetInput(0)->IsInt32() || GetInput(0)->IsFloat64());
    }

private:
    NumberTaggingKind kind_;
};

class F64ToTaggedDoubleVertex : public FixedInputVertexMixin<ValueVertex, F64ToTaggedDoubleVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;

    explicit F64ToTaggedDoubleVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class F64NegVertex : public FixedInputVertexMixin<ValueVertex, F64NegVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit F64NegVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class F64AddVertex : public FixedInputVertexMixin<ValueVertex, F64AddVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit F64AddVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class F64SubVertex : public FixedInputVertexMixin<ValueVertex, F64SubVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit F64SubVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class F64MulVertex : public FixedInputVertexMixin<ValueVertex, F64MulVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit F64MulVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class F64DivVertex : public FixedInputVertexMixin<ValueVertex, F64DivVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::FLOAT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit F64DivVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

//==============================================================================
// Load/Store Vertices
//==============================================================================

class DeoptIfReferenceNotEqualVertex : public VertexMixin<NonControlVertex, DeoptIfReferenceNotEqualVertex>,
                                       public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT;

    DeoptIfReferenceNotEqualVertex(Chunk *chunk, uint32_t bytecodeOffset, kungfu::DeoptType deoptType)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset), deoptType_(deoptType)
    {
    }

    kungfu::DeoptType GetDeoptType() const
    {
        return deoptType_;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, LEFT_INDEX, ValueRepresentation::TAGGED) &&
               details::CheckSlotRepresentation(this, RIGHT_INDEX, ValueRepresentation::TAGGED) &&
               deoptType_ != kungfu::DeoptType::NONE;
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    kungfu::DeoptType deoptType_;
};

class DeoptIfHClassMismatchVertex : public VertexMixin<NonControlVertex, DeoptIfHClassMismatchVertex>,
                                    public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        RECEIVER_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT | VertexPropertyFlag::CAN_READ;

    explicit DeoptIfHClassMismatchVertex(Chunk *chunk, uint32_t expectedHClassHandleIndex, uint32_t bytecodeOffset)
        : VertexMixin(),
          EagerDeoptimizableMixin(chunk, bytecodeOffset),
          expectedHClassHandleIndex_(expectedHClassHandleIndex)
    {}

    uint32_t GetExpectedHClassHandleIndex() const
    {
        return expectedHClassHandleIndex_;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, RECEIVER_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    uint32_t expectedHClassHandleIndex_ {0};
};

class DeoptIfHClassNotInVertex : public VertexMixin<NonControlVertex, DeoptIfHClassNotInVertex>,
                                 public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        RECEIVER_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT | VertexPropertyFlag::CAN_READ;

    explicit DeoptIfHClassNotInVertex(Chunk *chunk, const std::vector<uint32_t> &expectedHClassHandleIndices,
                                      uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset), expectedHClassHandleIndices_(chunk)
    {
        expectedHClassHandleIndices_.assign(expectedHClassHandleIndices.begin(), expectedHClassHandleIndices.end());
    }

    uint32_t GetExpectedHClassCount() const
    {
        return expectedHClassHandleIndices_.size();
    }

    uint32_t GetExpectedHClassHandleIndex(uint32_t index) const
    {
        ASSERT(index < expectedHClassHandleIndices_.size());
        return expectedHClassHandleIndices_[index];
    }

    const ChunkVector<uint32_t> &GetExpectedHClassHandleIndices() const
    {
        return expectedHClassHandleIndices_;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return GetExpectedHClassCount() != 0 && details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, RECEIVER_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    ChunkVector<uint32_t> expectedHClassHandleIndices_;
};

class DeoptIfPrototypeChangedVertex : public VertexMixin<NonControlVertex, DeoptIfPrototypeChangedVertex>,
                                      public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        RECEIVER_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT | VertexPropertyFlag::CAN_READ;
    DeoptIfPrototypeChangedVertex(Chunk *chunk, bool checkProtoChangeMarker, bool checkNotPrototype,
                                  uint32_t bytecodeOffset)
        : VertexMixin(),
          EagerDeoptimizableMixin(chunk, bytecodeOffset),
          checkProtoChangeMarker_(checkProtoChangeMarker),
          checkNotPrototype_(checkNotPrototype)
    {}

    bool ShouldCheckProtoChangeMarker() const
    {
        return checkProtoChangeMarker_;
    }

    bool ShouldCheckNotPrototype() const
    {
        return checkNotPrototype_;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`. The receiver
    // contract is TAGGED: this class declares no `INPUT_TYPES`, so the generic
    // representation check cannot replace it, and the
    // guard's code generator (`arksteed_codegen.cpp`
    // `VisitNonControlVertex<DeoptIfPrototypeChangedVertex>`) treats the
    // receiver as a heap object, so only TAGGED is a valid receiver.
    bool CheckInputs() const
    {
        return (checkProtoChangeMarker_ || checkNotPrototype_) &&
               details::CheckStoredArity(this, RECEIVER_INDEX + 1) &&
               details::CheckSlotRepresentation(this, RECEIVER_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    bool checkProtoChangeMarker_ {false};
    bool checkNotPrototype_ {false};
};

class DeoptIfTaggedConditionVertex : public VertexMixin<NonControlVertex, DeoptIfTaggedConditionVertex>,
                                     public EagerDeoptimizableMixin,
                                     public ConditionMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit DeoptIfTaggedConditionVertex(Chunk *chunk, uint32_t bytecodeOffset, Condition condition,
                                          kungfu::DeoptType deoptType)
        : VertexMixin(),
          EagerDeoptimizableMixin(chunk, bytecodeOffset),
          ConditionMixin(condition),
          deoptType_(deoptType)
    {
        ASSERT(condition == Condition::EQUAL || condition == Condition::NOT_EQUAL);
    }

    kungfu::DeoptType GetDeoptType() const
    {
        return deoptType_;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, LEFT_INDEX, ValueRepresentation::TAGGED) &&
               details::CheckSlotRepresentation(this, RIGHT_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    kungfu::DeoptType deoptType_;
};

class DeoptIfInt32ConditionVertex : public VertexMixin<NonControlVertex, DeoptIfInt32ConditionVertex>,
                                    public EagerDeoptimizableMixin,
                                    public ConditionMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit DeoptIfInt32ConditionVertex(Chunk *chunk, uint32_t bytecodeOffset, Condition condition,
                                         kungfu::DeoptType deoptType)
        : VertexMixin(),
          EagerDeoptimizableMixin(chunk, bytecodeOffset),
          ConditionMixin(condition),
          deoptType_(deoptType)
    {}

    kungfu::DeoptType GetDeoptType() const
    {
        return deoptType_;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, LEFT_INDEX, ValueRepresentation::INT32) &&
               details::CheckSlotRepresentation(this, RIGHT_INDEX, ValueRepresentation::INT32);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    kungfu::DeoptType deoptType_;
};

class DeoptIfFloat64ConditionVertex : public VertexMixin<NonControlVertex, DeoptIfFloat64ConditionVertex>,
                                      public EagerDeoptimizableMixin,
                                      public ConditionMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit DeoptIfFloat64ConditionVertex(Chunk *chunk, uint32_t bytecodeOffset, Condition condition,
                                           kungfu::DeoptType deoptType)
        : VertexMixin(),
          EagerDeoptimizableMixin(chunk, bytecodeOffset),
          ConditionMixin(condition),
          deoptType_(deoptType)
    {}

    kungfu::DeoptType GetDeoptType() const
    {
        return deoptType_;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, LEFT_INDEX, ValueRepresentation::FLOAT64) &&
               details::CheckSlotRepresentation(this, RIGHT_INDEX, ValueRepresentation::FLOAT64);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    kungfu::DeoptType deoptType_;
};

class DeoptIfNotNumberVertex : public VertexMixin<NonControlVertex, DeoptIfNotNumberVertex>,
                               public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit DeoptIfNotNumberVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class DeoptIfNotBooleanVertex : public VertexMixin<NonControlVertex, DeoptIfNotBooleanVertex>,
                                public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit DeoptIfNotBooleanVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(),
          EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class DeoptIfNotBigIntVertex : public VertexMixin<NonControlVertex, DeoptIfNotBigIntVertex>,
                               public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit DeoptIfNotBigIntVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(),
          EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class DeoptIfNotUndefinedOrNullVertex : public VertexMixin<NonControlVertex, DeoptIfNotUndefinedOrNullVertex>,
                                        public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit DeoptIfNotUndefinedOrNullVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(),
          EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class DeoptIfNotHeapObjectVertex : public VertexMixin<NonControlVertex, DeoptIfNotHeapObjectVertex>,
                                   public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit DeoptIfNotHeapObjectVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class DeoptIfNotJSHClassVertex : public VertexMixin<NonControlVertex, DeoptIfNotJSHClassVertex>,
                                 public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ | VertexPropertyFlag::CAN_EAGER_DEOPT;

    DeoptIfNotJSHClassVertex(Chunk *chunk, uint32_t bytecodeOffset, kungfu::DeoptType deoptType)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset), deoptType_(deoptType)
    {}

    kungfu::DeoptType GetDeoptType() const
    {
        return deoptType_;
    }
    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == NUM_INPUTS);
        ASSERT(GetInput(VALUE_INDEX)->GetValueRepresentation() == ValueRepresentation::TAGGED);
        ASSERT(deoptType_ != kungfu::DeoptType::NONE);
    }

private:
    kungfu::DeoptType deoptType_;
};

class DeoptIfArrayBufferDetachedVertex : public VertexMixin<NonControlVertex, DeoptIfArrayBufferDetachedVertex>,
                                         public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        RECEIVER_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT | VertexPropertyFlag::CAN_READ;

    DeoptIfArrayBufferDetachedVertex(Chunk *chunk, uint32_t bytecodeOffset, OnHeapMode onHeapMode)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset), onHeapMode_(onHeapMode)
    {
        ASSERT(!OnHeap::IsOnHeap(onHeapMode_));
    }

    OnHeapMode GetOnHeapMode() const
    {
        return onHeapMode_;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, RECEIVER_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    OnHeapMode onHeapMode_ {OnHeapMode::NONE};
};

class DeoptIfCOWElementsVertex : public FixedInputVertexMixin<NonControlVertex, DeoptIfCOWElementsVertex>,
                                 public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        ELEMENTS_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {ValueRepresentation::TAGGED};
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_EAGER_DEOPT | VertexPropertyFlag::CAN_READ;

    DeoptIfCOWElementsVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : FixedInputVertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();
};

class DeoptIfElementsUnstableVertex : public VertexMixin<NonControlVertex, DeoptIfElementsUnstableVertex>,
                                      public EagerDeoptimizableMixin {
public:
    enum Indices : uint32_t {
        RECEIVER_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT | VertexPropertyFlag::CAN_READ;

    explicit DeoptIfElementsUnstableVertex(Chunk *chunk, uint32_t bytecodeOffset)
        : VertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset)
    {}

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, RECEIVER_INDEX, ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }
};

class DeoptVertex : public FixedInputVertexMixin<ControlVertex, DeoptVertex>, public EagerDeoptimizableMixin {
public:
    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_EAGER_DEOPT;

    explicit DeoptVertex(Chunk *chunk, kungfu::DeoptType type, uint32_t bytecodeOffset)
        : FixedInputVertexMixin(), EagerDeoptimizableMixin(chunk, bytecodeOffset), deoptType_(type)
    {}

    kungfu::DeoptType GetDeoptType() const
    {
        return deoptType_;
    }

    void SetValueLocationConstraints();

    void VerifyInputs() const
    {
        ASSERT(GetInputCount() == 0);
    }

private:
    kungfu::DeoptType deoptType_;
};

//==============================================================================
// Control Flow Vertices
//==============================================================================

class UnconditionalControlVertex : public ControlVertex {
public:
    BB *Target() const
    {
        return target_;
    }
    void SetTarget(BB *block)
    {
        target_ = block;
    }

    uint32_t GetPredecessorId() const
    {
        return predecessorId_;
    }

    void SetPredecessorId(uint32_t id)
    {
        predecessorId_ = id;
    }

protected:
    explicit UnconditionalControlVertex(BB *target) : ControlVertex(), target_(target), predecessorId_(0) {}

private:
    BB *target_;
    uint32_t predecessorId_;
};

/**
 * UnconditionalControlVertexT - CRTP mixin for unconditional control vertices
 * Provides compile-time type checking and target management for unconditional jumps
 * (Jump, JumpLoop, etc.)
 */
template <typename Derived>
class UnconditionalControlVertexT : public FixedInputVertexMixin<UnconditionalControlVertex, Derived> {
protected:
    UnconditionalControlVertexT(BB *target) : FixedInputVertexMixin<UnconditionalControlVertex, Derived>(target) {}
};

class BranchControlVertex : public ControlVertex {
public:
    BB *IfTrue() const
    {
        return ifTrue_;
    }

    BB *IfFalse() const
    {
        return ifFalse_;
    }

    void SetIfTrue(BB *block)
    {
        ifTrue_ = block;
    }

    void SetIfFalse(BB *block)
    {
        ifFalse_ = block;
    }

protected:
    BranchControlVertex(BB *ifTrue, BB *ifFalse) : ControlVertex(), ifTrue_(ifTrue), ifFalse_(ifFalse) {}

private:
    BB *ifTrue_;
    BB *ifFalse_;
};

/**
 * BranchControlVertexT - CRTP mixin for conditional control vertices
 * Provides compile-time type checking and branch target management.
 */
template <typename Derived>
class BranchControlVertexT : public FixedInputVertexMixin<BranchControlVertex, Derived> {
protected:
    BranchControlVertexT(BB *ifTrue, BB *ifFalse) : FixedInputVertexMixin<BranchControlVertex, Derived>(ifTrue, ifFalse)
    {}
};

/**
 * BranchIfTrue vertex - conditional branch based on boolean true value
 * Jumps to if_true if the condition is exactly the boolean true value,
 * otherwise jumps to if_false
 */
class BranchIfTrueVertex : public BranchControlVertexT<BranchIfTrueVertex> {
public:
    static constexpr uint32_t NUM_INPUTS = 1;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfTrueVertex(BB *ifTrue, BB *ifFalse) : BranchControlVertexT(ifTrue, ifFalse) {}

    void SetValueLocationConstraints();
};

class BranchIfTaggedNumberVertex : public BranchControlVertexT<BranchIfTaggedNumberVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfTaggedNumberVertex(BB *ifTrue, BB *ifFalse) : BranchControlVertexT(ifTrue, ifFalse) {}

    void SetValueLocationConstraints();
};

class BranchIfTaggedBooleanVertex : public BranchControlVertexT<BranchIfTaggedBooleanVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfTaggedBooleanVertex(BB *ifTrue, BB *ifFalse) : BranchControlVertexT(ifTrue, ifFalse) {}

    void SetValueLocationConstraints();
};

class BranchIfTaggedStringVertex : public BranchControlVertexT<BranchIfTaggedStringVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfTaggedStringVertex(BB *ifTrue, BB *ifFalse) : BranchControlVertexT(ifTrue, ifFalse) {}

    void SetValueLocationConstraints();
};

class BranchIfHClassInVertex : public VertexMixin<BranchControlVertex, BranchIfHClassInVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    BranchIfHClassInVertex(BB *ifTrue, BB *ifFalse, Chunk *chunk,
                           const std::vector<uint32_t> &expectedHClassHandleIndices, bool inputIsHClassAddress = false)
        : VertexMixin(ifTrue, ifFalse), expectedHClassHandleIndices_(chunk), inputIsHClassAddress_(inputIsHClassAddress)
    {
        expectedHClassHandleIndices_.assign(expectedHClassHandleIndices.begin(), expectedHClassHandleIndices.end());
    }

    uint32_t GetExpectedHClassCount() const
    {
        return expectedHClassHandleIndices_.size();
    }

    uint32_t GetExpectedHClassHandleIndex(uint32_t index) const
    {
        ASSERT(index < expectedHClassHandleIndices_.size());
        return expectedHClassHandleIndices_[index];
    }

    bool InputIsHClassAddress() const
    {
        return inputIsHClassAddress_;
    }

    void SetValueLocationConstraints();

    // Non-asserting mirror of `VerifyInputs()`: one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        return GetExpectedHClassCount() != 0 && details::CheckStoredArity(this, NUM_INPUTS) &&
               details::CheckSlotRepresentation(this, VALUE_INDEX, inputIsHClassAddress_ ? ValueRepresentation::INT64
                                                            : ValueRepresentation::TAGGED);
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

private:
    ChunkVector<uint32_t> expectedHClassHandleIndices_;
    bool inputIsHClassAddress_ {false};
};

class BranchIfInt32CompareVertex : public BranchControlVertexT<BranchIfInt32CompareVertex>, public ConditionMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT32,
        ValueRepresentation::INT32,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfInt32CompareVertex(BB *ifTrue, BB *ifFalse, Condition condition)
        : BranchControlVertexT(ifTrue, ifFalse), ConditionMixin(condition)
    {}

    void SetValueLocationConstraints();
};

class BranchIfInt64CompareVertex : public BranchControlVertexT<BranchIfInt64CompareVertex>, public ConditionMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT64,
        ValueRepresentation::INT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfInt64CompareVertex(BB *ifTrue, BB *ifFalse, Condition condition)
        : BranchControlVertexT(ifTrue, ifFalse), ConditionMixin(condition)
    {}

    void SetValueLocationConstraints();
};

class BranchIfFloat64CompareVertex : public BranchControlVertexT<BranchIfFloat64CompareVertex>, public ConditionMixin {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::FLOAT64,
        ValueRepresentation::FLOAT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfFloat64CompareVertex(BB *ifTrue, BB *ifFalse, Condition condition)
        : BranchControlVertexT(ifTrue, ifFalse), ConditionMixin(condition)
    {}

    void SetValueLocationConstraints();
};

class BranchIfReferenceEqualVertex : public BranchControlVertexT<BranchIfReferenceEqualVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfReferenceEqualVertex(BB *ifTrue, BB *ifFalse) : BranchControlVertexT(ifTrue, ifFalse) {}

    void SetValueLocationConstraints();
};

class BranchIfCallableVertex : public BranchControlVertexT<BranchIfCallableVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_READ;

    BranchIfCallableVertex(BB *ifTrue, BB *ifFalse) : BranchControlVertexT(ifTrue, ifFalse) {}

    void SetValueLocationConstraints();
};

class BranchIfECMAObjectVertex : public BranchControlVertexT<BranchIfECMAObjectVertex> {
public:
    static constexpr uint32_t NUM_INPUTS = 1;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {ValueRepresentation::TAGGED};
    static constexpr VertexPropertyFlag PROPERTIES = {};
    BranchIfECMAObjectVertex(BB *ifTrue, BB *ifFalse) : BranchControlVertexT(ifTrue, ifFalse) {}
    void SetValueLocationConstraints();
};

class BranchIfObjectTypeVertex : public BranchControlVertexT<BranchIfObjectTypeVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfObjectTypeVertex(BB *ifTrue, BB *ifFalse, JSType expectedType)
        : BranchControlVertexT(ifTrue, ifFalse), expectedType_(expectedType)
    {}

    JSType GetExpectedType() const
    {
        return expectedType_;
    }

    void SetValueLocationConstraints();

private:
    JSType expectedType_;
};

/**
 * BranchIfTaggedHeapObject vertex - branch based on whether a tagged value is a heap object.
 * Jumps to ifTrue if the value is a tagged heap object (tag bits == 0),
 * otherwise jumps to ifFalse.
 */
class BranchIfTaggedHeapObjectVertex : public BranchControlVertexT<BranchIfTaggedHeapObjectVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfTaggedHeapObjectVertex(BB *ifTrue, BB *ifFalse) : BranchControlVertexT(ifTrue, ifFalse) {}

    void SetValueLocationConstraints();
};

/**
 * BranchIfJSConstructorFunction vertex - jumps to if_true when the value is a
 * constructor JSFunction (JSType within [JS_FUNCTION_FIRST, JS_FUNCTION_LAST] and
 * the hclass constructor bit set). Both checks read the same hclass bitfield, so a
 * single vertex loads it once. Guard for the super-call fast path; requires the value
 * to be a heap object (BranchIfTaggedHeapObject first).
 */
class BranchIfJSConstructorFunctionVertex : public BranchControlVertexT<BranchIfJSConstructorFunctionVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfJSConstructorFunctionVertex(BB *ifTrue, BB *ifFalse)
        : BranchControlVertexT(ifTrue, ifFalse)
    {}

    void SetValueLocationConstraints();
};

/**
 * BranchIfNewTargetHClassReady vertex - jumps to if_true when the value is a JSFunction
 * whose proto-or-hclass slot holds a JSHClass describing JS_OBJECT instances: the
 * condition set the super-call path's inline allocation relies on, matching the
 * FastSuperAllocateThis stub's inline-path admission. An undefined
 * newTarget never reaches the guard's dereference: class constructor frames are only
 * entered through [[Construct]].
 */
class BranchIfNewTargetHClassReadyVertex : public BranchControlVertexT<BranchIfNewTargetHClassReadyVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfNewTargetHClassReadyVertex(BB *ifTrue, BB *ifFalse)
        : BranchControlVertexT(ifTrue, ifFalse)
    {}

    void SetValueLocationConstraints();
};

/**
 * BranchIfBase vertex - jumps to if_true when the value is a base constructor
 * (method FunctionKind <= CLASS_CONSTRUCTOR). Splits the super-call fast path into
 * the allocating arm (base super) and the undefined-this arm (derived or builtin
 * super); requires the value to be a constructor JSFunction
 * (the BranchIfJSConstructorFunction guard or the speculated identity first).
 */
class BranchIfBaseVertex : public BranchControlVertexT<BranchIfBaseVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfBaseVertex(BB *ifTrue, BB *ifFalse)
        : BranchControlVertexT(ifTrue, ifFalse)
    {}

    void SetValueLocationConstraints();
};

// Saved interpreter state for checks introduced by Phi selection. This is
// metadata, not an eager-deoptimizing instruction by itself.
class PhiUntaggingCheckpointMixin {
public:
    void SetPhiUntaggingFrameState(Chunk *chunk,
                                   const EagerDeoptimizableMixin::EagerDeoptFrameState &frameState,
                                   uint32_t bytecodeOffset)
    {
        ASSERT(phiUntaggingInfo_ == nullptr);
        phiUntaggingInfo_ = chunk->New<PhiUntaggingInfo>(chunk, bytecodeOffset);
        phiUntaggingInfo_->frameState.reserve(frameState.size());
        for (const auto &value : frameState) {
            phiUntaggingInfo_->frameState.emplace_back(value.vreg, value.value, value.valueKind);
        }
    }

    bool HasPhiUntaggingFrameState() const
    {
        return phiUntaggingInfo_ != nullptr;
    }

    const EagerDeoptimizableMixin::EagerDeoptFrameState &GetPhiUntaggingFrameState() const
    {
        ASSERT(HasPhiUntaggingFrameState());
        return phiUntaggingInfo_->frameState;
    }

    uint32_t GetPhiUntaggingBytecodeOffset() const
    {
        ASSERT(HasPhiUntaggingFrameState());
        return phiUntaggingInfo_->bytecodeOffset;
    }

private:
    struct PhiUntaggingInfo {
        PhiUntaggingInfo(Chunk *chunk, uint32_t offset) : frameState(chunk), bytecodeOffset(offset) {}

        EagerDeoptimizableMixin::EagerDeoptFrameState frameState;
        uint32_t bytecodeOffset;
    };

    PhiUntaggingInfo *phiUntaggingInfo_ {nullptr};
};

/**
 * BranchIfFastSpreadArray vertex - jumps to if_true when the value is a JSArray
 * whose spread-argument materialization is a pure slot copy: stable tagged
 * elements (non-dictionary, non-mutant kinds), an unmodified per-instance array
 * prototype, and a clean global Array.prototype context (iterator detector +
 * elements guardians valid), with the GENERIC kind disambiguated by the
 * canonical holey-tagged array hclass (see GetCallSpreadArgs
 * fast-path condition set, checked naked on the array instead of through a
 * witness iterator object). Holey backings are admitted only with
 * checkHoles=false: the SUPERCALLSPREAD operand is frontend-materialized and
 * hole-free. With checkHoles=true (the STARRAYSPREAD arm) any hole in the
 * copied range (the array length) is rejected to the runtime slow path, which
 * resolves it through the prototype chain instead of the copy's
 * hole-to-undefined mapping. The backing is also length-capped
 * (ArkSteedAssembler::MAX_FAST_SPREAD_ELEMENTS): the spread arms size their
 * call-slot reservation from the backing's length with no sp check at the
 * call site, so longer arrays take the runtime slow path. The global env
 * input supplies the detector/guardian bits and the canonical hclass.
 */
class BranchIfFastSpreadArrayVertex : public BranchControlVertexT<BranchIfFastSpreadArrayVertex> {
public:
    enum Indices : uint32_t {
        VALUE_INDEX = 0,
        GLOBAL_ENV_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfFastSpreadArrayVertex(BB *ifTrue, BB *ifFalse, bool checkHoles)
        : BranchControlVertexT(ifTrue, ifFalse), checkHoles_(checkHoles)
    {
    }

    bool CheckHoles() const
    {
        return checkHoles_;
    }

    void SetValueLocationConstraints();

private:
    bool checkHoles_ {false};
};

/**
 * The STARRAYSPREAD admission in one branch: the destination is a heap object
 * of JSType JS_ARRAY and the source passes the fast-spread admission (with the
 * hole scan). Lowering reuses JumpIfNotFastSpreadArray for the source checks.
 */
class BranchIfStoreArraySpreadAdmittedVertex
    : public BranchControlVertexT<BranchIfStoreArraySpreadAdmittedVertex> {
public:
    enum Indices : uint32_t {
        ARRAY_INDEX = 0,
        VALUE_INDEX = 1,
        GLOBAL_ENV_INDEX = 2,
        NUM_INPUTS = 3,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
        ValueRepresentation::TAGGED,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    BranchIfStoreArraySpreadAdmittedVertex(BB *ifTrue, BB *ifFalse)
        : BranchControlVertexT(ifTrue, ifFalse)
    {
    }

    void SetValueLocationConstraints();
};

/**
 * Jump vertex - unconditional branch
 */
class JumpVertex : public UnconditionalControlVertexT<JumpVertex>, public PhiUntaggingCheckpointMixin {
public:
    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    JumpVertex(BB *target) : UnconditionalControlVertexT(target) {}

    void SetValueLocationConstraints();
};

/**
 * JumpLoop vertex - unconditional branch to loop header (back edge)
 */
class JumpLoopVertex : public UnconditionalControlVertexT<JumpLoopVertex>, public PhiUntaggingCheckpointMixin {
public:
    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit JumpLoopVertex(Chunk *chunk, BB *target) : UnconditionalControlVertexT(target), usedVertices_(chunk) {}

    void SetValueLocationConstraints();

    using UsedVerticesType = ChunkVector<std::pair<ValueVertex *, InputLocation>>;

    void SetUsedVertices(UsedVerticesType usedVertices)
    {
        usedVertices_ = std::move(usedVertices);
    }

    const UsedVerticesType &GetUsedVertices() const
    {
        return usedVertices_;
    }

    UsedVerticesType &GetUsedVertices()
    {
        return usedVertices_;
    }

private:
    UsedVerticesType usedVertices_;
};

/**
 * Return vertex - function return
 */
class ReturnVertex : public FixedInputVertexMixin<ControlVertex, ReturnVertex> {
public:
    static constexpr uint32_t NUM_INPUTS = 1;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit ReturnVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

/**
 * Throw vertex - exception throw
 */
class ThrowVertex : public VertexMixin<ControlVertex, ThrowVertex>, public ThrowableMixin, public RuntimeStubIDMixin {
public:
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_THROW | VertexPropertyFlag::IS_CALL | VertexPropertyFlag::IS_NOT_IDEMPOTENT;

    explicit ThrowVertex(kungfu::RuntimeStubCSigns::ID id) : VertexMixin(), RuntimeStubIDMixin(id) {}

    size_t GetArgCount() const
    {
        return GetInputCount();
    }

    void SetValueLocationConstraints();

    // VerifyInputs: Variable-input vertex
    void VerifyInputs() const {}
};

class GapMoveVertex : public FixedInputVertexMixin<NonControlVertex, GapMoveVertex> {
public:
    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit GapMoveVertex(AllocatedState source, AllocatedState target)
        : FixedInputVertexMixin(), source_(source), target_(target)
    {}

    const AllocatedState &GetSource() const
    {
        return source_;
    }

    const AllocatedState &GetTarget() const
    {
        return target_;
    }

    void SetValueLocationConstraints();

private:
    AllocatedState source_;
    AllocatedState target_;
};

class ConstantGapMoveVertex : public FixedInputVertexMixin<NonControlVertex, ConstantGapMoveVertex> {
public:
    static constexpr uint32_t NUM_INPUTS = 0;
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::NONE;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit ConstantGapMoveVertex(ValueVertex *vertex, AllocatedState target)
        : FixedInputVertexMixin(), vertex_(vertex), target_(target)
    {}

    ValueVertex *GetVertex() const
    {
        return vertex_;
    }

    const AllocatedState &GetTarget() const
    {
        return target_;
    }

    void SetValueLocationConstraints();

private:
    ValueVertex *vertex_;
    AllocatedState target_;
};

// Temporary forwarding node used by graph rewrites. Removed before regalloc.
class IdentityVertex : public FixedInputVertexMixin<ValueVertex, IdentityVertex> {
public:
    enum Indices : uint32_t { INPUT_INDEX = 0, NUM_INPUTS = 1 };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = {};

    void SetValueLocationConstraints() { UNREACHABLE(); }
    void VerifyInputs() const
    {
        ASSERT(GetInput(0)->GetValueRepresentation() == GetValueRepresentation());
    }
};

/**
 * Phi vertex - SSA merge point for values from different predecessor blocks
 */
class PhiVertex : public VertexMixin<ValueVertex, PhiVertex> {
public:
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit PhiVertex(VirtualRegister owner) : VertexMixin(), owner_(owner) {}

    uint32_t GetPredecessorCount() const
    {
        return static_cast<uint32_t>(GetInputCount());
    }

    ValueVertex *GetPredecessor(int index)
    {
        return GetInput(index);
    }
    const ValueVertex *GetPredecessor(int index) const
    {
        return GetInput(index);
    }

    void SetPredecessor(int index, ValueVertex *value)
    {
        SetInput(index, value);
    }

    VirtualRegister GetOwner() const
    {
        return owner_;
    }

    void SetValueLocationConstraints();

    void SetValueRepresentation(ValueRepresentation representation)
    {
        ASSERT(GetValueRepresentation() == ValueRepresentation::TAGGED);
        SetValueRepresentationForTransform(representation);
    }

    NodeType GetType() const { return type_; }
    void SetType(NodeType type) { type_ = type; }
    void MergeType(NodeType type) { type_ = UnionNodeType(type_, type); }
    NodeType GetPostLoopType() const { return postLoopType_; }
    void SetPostLoopType(NodeType type)
    {
        ASSERT(unmergedLoopPhi_);
        postLoopType_ = type;
    }
    void MergePostLoopType(NodeType type)
    {
        ASSERT(unmergedLoopPhi_);
        postLoopType_ = UnionNodeType(postLoopType_, type);
    }
    void PromotePostLoopType()
    {
        ASSERT(unmergedLoopPhi_);
        ASSERT((static_cast<uint16_t>(postLoopType_) & ~static_cast<uint16_t>(type_)) == 0);
        type_ = postLoopType_;
    }

    // Used before RA when pruning CFG edges. Caller compacts inputs and their
    // corresponding predecessor list in the same order.
    void RetainInputs(const std::vector<uint32_t> &indices)
    {
        ASSERT(!indices.empty());
        for (uint32_t i = 0; i < indices.size(); ++i) {
            ASSERT(indices[i] >= i && indices[i] < GetInputCount());
            SetInput(i, GetInput(indices[i]));
        }
        SetInputCountForTransform(indices.size());
    }

    void ResizeExceptionInputs(uint32_t count)
    {
        ASSERT(count > 0 && count <= GetInputCount());
        SetInputCountForTransform(count);
    }

    void ReduceToSinglePredecessor()
    {
        ASSERT(GetInputCount() == 2);  // 2: inputs before the reduction
        SetInputCountForTransform(1);
        type_ = postLoopType_;
        unmergedLoopPhi_ = false;
        sameLoopUseReprHints_ = {};
    }

    void RecordUseReprHint(UseRepresentationSet hints);
    const UseRepresentationSet &GetUseReprHints() const { return useReprHints_; }
    const UseRepresentationSet &GetSameLoopUseReprHints() const { return sameLoopUseReprHints_; }
    void SetIsUnmergedLoopPhi(bool value) { unmergedLoopPhi_ = value; }
    void SetInLoopScope(bool value) { inLoopScope_ = value; }

    // Late inputs (especially loop backedges) must inherit already-recorded uses.
    void PropagateUseReprHintsToInput(uint32_t index)
    {
        GetInput(index)->MaybeRecordUseReprHint(useReprHints_);
    }

    // Non-asserting mirror of `VerifyInputs()` ("Variable-input vertex must
    // validate input count and type consistency"): one declaration of this
    // opcode's input contract, reused by the Debug assertion below and by the
    // normal Debug `ArkSteedGraphVerifier` through `VerifyInputs()`.
    bool CheckInputs() const
    {
        const uint32_t storedCount = details::StoredInputCount(this);
        if (storedCount == 0) {
            return false;
        }
        const ValueRepresentation representation = GetValueRepresentation();
        for (uint32_t index = 0; index < storedCount; ++index) {
            if (!details::CheckSlotRepresentation(this, index, representation)) {
                return false;
            }
        }
        return true;
    }

    void VerifyInputs() const
    {
        ASSERT(CheckInputs());
    }

    const VirtualRegister owner_;

private:
    // A normal loop keeps type_ unknown until its backedge is bound. The
    // optimistic header instead exposes the entry type, validated at the latch.
    NodeType type_ {NodeType::UNKNOWN};
    NodeType postLoopType_ {NodeType::UNKNOWN};
    UseRepresentationSet useReprHints_;
    UseRepresentationSet sameLoopUseReprHints_;
    bool unmergedLoopPhi_ {false};
    bool inLoopScope_ {true};
};

class I32ToTaggedIntVertex : public FixedInputVertexMixin<ValueVertex, I32ToTaggedIntVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;

    explicit I32ToTaggedIntVertex() : FixedInputVertexMixin() {}

    const ValueVertex *GetInputValue() const
    {
        return GetInput(INPUT_INDEX);
    }

    void SetValueLocationConstraints();
};

class U32ToTaggedNumberVertex : public FixedInputVertexMixin<ValueVertex, U32ToTaggedNumberVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {ValueRepresentation::INT32};

    explicit U32ToTaggedNumberVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

// Precondition: You need to ensure that the input falls in signed int32 range.
// No additional value range check is imposed for performance.
class I64ToTaggedIntVertex : public FixedInputVertexMixin<ValueVertex, I64ToTaggedIntVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::TAGGED;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;

    explicit I64ToTaggedIntVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class TaggedToRawI64Vertex : public FixedInputVertexMixin<ValueVertex, TaggedToRawI64Vertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT64;
    static constexpr VertexPropertyFlag PROPERTIES =
        VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD | VertexPropertyFlag::IS_CONVERSION;

    explicit TaggedToRawI64Vertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class I64AddVertex : public FixedInputVertexMixin<ValueVertex, I64AddVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT64,
        ValueRepresentation::INT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit I64AddVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class I64SubVertex : public FixedInputVertexMixin<ValueVertex, I64SubVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT64,
        ValueRepresentation::INT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit I64SubVertex() : FixedInputVertexMixin() {}

    void SetValueLocationConstraints();
};

class I64ShiftLeftVertex : public FixedInputVertexMixin<ValueVertex, I64ShiftLeftVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit I64ShiftLeftVertex(uint32_t shift) : FixedInputVertexMixin(), shift_(shift) {}

    uint32_t GetShift() const
    {
        return shift_;
    }

    void SetValueLocationConstraints();

private:
    uint32_t shift_;
};

class I64ShiftRightLogicalVertex : public FixedInputVertexMixin<ValueVertex, I64ShiftRightLogicalVertex> {
public:
    enum Indices : uint32_t {
        INPUT_INDEX = 0,
        NUM_INPUTS = 1,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = {};

    explicit I64ShiftRightLogicalVertex(uint32_t shift) : FixedInputVertexMixin(), shift_(shift) {}

    uint32_t GetShift() const
    {
        return shift_;
    }

    void SetValueLocationConstraints();

private:
    uint32_t shift_;
};

class I64BitwiseBinaryVertex : public FixedInputVertexMixin<ValueVertex, I64BitwiseBinaryVertex> {
public:
    enum Indices : uint32_t {
        LEFT_INDEX = 0,
        RIGHT_INDEX = 1,
        NUM_INPUTS = 2,
    };
    static constexpr ValueRepresentation VALUE_TYPE = ValueRepresentation::INT64;
    static constexpr ValueRepresentationArray<NUM_INPUTS> INPUT_TYPES = {
        ValueRepresentation::INT64,
        ValueRepresentation::INT64,
    };
    static constexpr VertexPropertyFlag PROPERTIES = VertexPropertyFlag::CAN_BE_REMOVED_IF_DEAD;

    explicit I64BitwiseBinaryVertex(IntBitwiseKind kind) : FixedInputVertexMixin(), kind_(kind) {}

    IntBitwiseKind GetKind() const
    {
        return kind_;
    }

    void SetValueLocationConstraints();

private:
    IntBitwiseKind kind_;
};

#define CASE(type) \
    case VertexOpcode::type:  \
        return getter(vertex->Cast<type##Vertex>());

#define MIXIN_GETTER(MixinType)                                                         \
    inline MixinType *MixinType##Of(Vertex *vertex)                                     \
    {                                                                                   \
        auto getter = [](auto *vertex) -> MixinType * {                                 \
            using VertexT = std::remove_cv_t<std::remove_pointer_t<decltype(vertex)>>;  \
            if constexpr (std::is_base_of_v<MixinType, VertexT>) {                      \
                return static_cast<MixinType *>(vertex);                                \
            } else {                                                                    \
                return nullptr;                                                         \
            }                                                                           \
        };                                                                              \
        switch (vertex->GetOpcode()) {                                                  \
            ALL_VERTEX_LIST(CASE)                                                       \
            default:                                                                    \
                return nullptr;                                                         \
        }                                                                               \
    }                                                                                   \
    inline const MixinType *MixinType##Of(const Vertex *vertex)                         \
    {                                                                                   \
        auto getter = [](const auto *vertex) -> const MixinType * {                     \
            using VertexT = std::remove_cv_t<std::remove_pointer_t<decltype(vertex)>>;  \
            if constexpr (std::is_base_of_v<MixinType, VertexT>) {                      \
                return static_cast<const MixinType *>(vertex);                          \
            } else {                                                                    \
                return nullptr;                                                         \
            }                                                                           \
        };                                                                              \
        switch (vertex->GetOpcode()) {                                                  \
            ALL_VERTEX_LIST(CASE)                                                       \
            default:                                                                    \
                return nullptr;                                                         \
        }                                                                               \
    }

MIXIN_GETTER(PhiUntaggingCheckpointMixin)
MIXIN_GETTER(ThrowableMixin)
MIXIN_GETTER(EagerDeoptimizableMixin)
MIXIN_GETTER(LazyDeoptimizableMixin)
#undef CASE

inline BB *CatchBlockOf(Vertex *vertex)
{
    ThrowableMixin *mixin = ThrowableMixinOf(vertex);
    return mixin != nullptr ? mixin->GetCatchBlock() : nullptr;
}

inline uint32_t CatchPredecessorIndexOf(Vertex *vertex)
{
    ThrowableMixin *mixin = ThrowableMixinOf(vertex);
    return mixin != nullptr ? mixin->GetCatchPredecessorIndex() : static_cast<uint32_t>(-1);
}

// Non-asserting counterpart of `CatchPredecessorIndexOf`: it reads the stored
// catch-predecessor index without invoking the asserting accessor, so an
// integrity check can reject a sentinel index before any indexed read. A
// non-throwable vertex answers the same sentinel as the asserting variant.
inline uint32_t StoredCatchPredecessorIndexOf(const Vertex *vertex)
{
    const ThrowableMixin *mixin = ThrowableMixinOf(vertex);
    return mixin != nullptr ? mixin->GetStoredCatchPredecessorIndex() : static_cast<uint32_t>(-1);
}

inline bool HasExceptionLazyDeopt(const Vertex *vertex)
{
    const ThrowableMixin *mixin = ThrowableMixinOf(vertex);
    return mixin != nullptr && mixin->HasExceptionLazyDeopt();
}

// =============================================================================
// Helper functions for setting location constraints
// =============================================================================

constexpr int NO_VREG = -1;

inline void DefineAsRegister(ValueVertex *vertex)
{
    vertex->Result().SetUnallocated(UnallocatedState::ExtendedPolicy::MUST_HAVE_REGISTER, NO_VREG);
}

inline void DefineAsRegisterReusingInputs(ValueVertex *vertex)
{
    DefineAsRegister(vertex);
    vertex->GetRegallocInfo()->SetCanReuseInputRegisters();
}

inline void DefineAsConstant(ValueVertex *vertex)
{
    vertex->Result().SetUnallocated(UnallocatedState::ExtendedPolicy::NONE, NO_VREG);
}

inline void DefineAsFixed(ValueVertex *vertex, uint32_t regCode)
{
    vertex->Result().SetUnallocated(UnallocatedState::ExtendedPolicy::FIXED_REGISTER, regCode, NO_VREG);
}

inline void DefineAsFixed(ValueVertex *vertex, ArkSteedRegister reg)
{
    vertex->Result().SetUnallocated(UnallocatedState::ExtendedPolicy::FIXED_REGISTER, static_cast<uint32_t>(reg.Code()),
                                    NO_VREG);
}

inline void DefineSameAsFirst(ValueVertex *vertex)
{
    vertex->Result().SetUnallocated(NO_VREG, 0);
}

inline void UseRegister(Input input)
{
    input.GetLocation()->GetOperand() = UnallocatedState(UnallocatedState::ExtendedPolicy::MUST_HAVE_REGISTER,
                                                         UnallocatedState::LifetimeFlag::USED_AT_END, NO_VREG);
}

inline void UseAndClobberRegister(Input input)
{
    input.GetLocation()->GetOperand() = UnallocatedState(UnallocatedState::ExtendedPolicy::MUST_HAVE_REGISTER,
                                                         UnallocatedState::LifetimeFlag::USED_AT_START, NO_VREG);
}

inline void UseAny(Input input)
{
    input.GetLocation()->GetOperand() = UnallocatedState(UnallocatedState::ExtendedPolicy::REGISTER_OR_SLOT_OR_CONSTANT,
                                                         UnallocatedState::LifetimeFlag::USED_AT_END, NO_VREG);
}

inline void UseSlot(Input input)
{
    input.GetLocation()->GetOperand() = UnallocatedState(UnallocatedState::ExtendedPolicy::MUST_HAVE_SLOT,
                                                         UnallocatedState::LifetimeFlag::USED_AT_END, NO_VREG);
}

inline void UseFixed(Input input, uint32_t regCode)
{
    input.GetLocation()->GetOperand() =
        UnallocatedState(UnallocatedState::ExtendedPolicy::FIXED_REGISTER, regCode, NO_VREG);
    // Hint the input's vertex towards this register to avoid a later move.
    input.vertex()->SetHint(input.GetOperand());
}

inline void UseFixed(Input input, ArkSteedRegister reg)
{
    input.GetLocation()->GetOperand() =
        UnallocatedState(UnallocatedState::ExtendedPolicy::FIXED_REGISTER, static_cast<uint32_t>(reg.Code()), NO_VREG);
    input.vertex()->SetHint(input.GetOperand());
}

inline void UseFixed(Input input, ArkSteedDoubleRegister reg)
{
    input.GetLocation()->GetOperand() = UnallocatedState(UnallocatedState::ExtendedPolicy::FIXED_FP_REGISTER,
                                                         static_cast<uint32_t>(reg.Code()), NO_VREG);
    input.vertex()->SetHint(input.GetOperand());
}

inline void UseAndClobberFixed(Input input, uint32_t regCode)
{
    input.GetLocation()->GetOperand() =
        UnallocatedState(UnallocatedState::ExtendedPolicy::FIXED_REGISTER,
                         UnallocatedState::LifetimeFlag::USED_AT_START, regCode, NO_VREG);
    input.vertex()->SetHint(input.GetOperand());
}

inline void UseAndClobberFixed(Input input, ArkSteedRegister reg)
{
    // Use this for fixed GPR inputs that are consumed at the start of a node and
    // then clobbered by the node's ABI sequence. Machine-instruction clobbers
    // that are not inputs should be modeled with RequireSpecificTemporary().
    input.GetLocation()->GetOperand() =
        UnallocatedState(UnallocatedState::ExtendedPolicy::FIXED_REGISTER,
                         UnallocatedState::LifetimeFlag::USED_AT_START, static_cast<uint32_t>(reg.Code()), NO_VREG);
    input.vertex()->SetHint(input.GetOperand());
}

inline void RequireSpecificTemporary(Vertex *vertex, ArkSteedRegister reg)
{
    vertex->GetRegallocInfo()->RequireSpecificTemporary(reg);
}

inline void RequireSpecificDoubleTemporary(Vertex *vertex, ArkSteedDoubleRegister reg)
{
    vertex->GetRegallocInfo()->RequireSpecificDoubleTemporary(reg);
}

}  // namespace panda::ecmascript::arksteed

#endif  // ECMASCRIPT_ARKSTEED_OPCODE_H

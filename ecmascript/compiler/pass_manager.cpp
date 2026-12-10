/*
 * Copyright (c) 2021-2024 Huawei Device Co., Ltd.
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

#include "ecmascript/compiler/pass_manager.h"
#include "ecmascript/compiler/pass.h"
#include "ecmascript/jit/jit.h"
#include "ecmascript/log_wrapper.h"

namespace panda::ecmascript::kungfu {
using PGOProfilerManager = pgo::PGOProfilerManager;

PassContext::PassContext(const std::string &triple, CompilerLog *log, BytecodeInfoCollector* collector,
                         IRModule *aotModule, PGOProfilerDecoder *decoder)
    : compilationEnv_(collector->GetCompilationEnv()),
      bcInfoCollector_(collector),
      bytecodes_(collector->GetByteCodes()),
      cmpCfg_(triple, &compilationEnv_->GetJSOptions()),
      log_(log),
      jsPandaFile_(collector->GetJSPandaFile()),
      aotModule_(aotModule),
      decoder_(decoder)
{
}


void PassManager::CompileValidFiles(AOTFileGenerator &generator, bool &ret, AotCompilerStats &compilerStats)
{
    for (uint32_t i = 0 ; i < fileInfos_.size(); ++i) {
        JSPandaFile *jsPandaFile = fileInfos_[i].jsPandaFile_.get();
        auto &collector = *bcInfoCollectors_[i];
        const std::string &extendedFilePath = fileInfos_[i].extendedFilePath_;
        LOG_COMPILER(INFO) << "AOT compile: " << extendedFilePath;
        generator.SetCurrentCompileFileName(jsPandaFile->GetNormalizedFileDesc());
        if (!Compile(jsPandaFile, extendedFilePath, generator, compilerStats, collector)) {
            ret = false;
            continue;
        }
    }
}

bool PassManager::Compile(JSPandaFile *jsPandaFile, const std::string &fileName, AOTFileGenerator &gen,
                          AotCompilerStats &compilerStats, BytecodeInfoCollector &collector)
{
    [[maybe_unused]] EcmaHandleScope handleScope(compilationEnv_->GetJSThread());

    // Checking released/debuggable pandafile uses method literals, which are initialized in BytecodeInfoCollector,
    // should after it.
    if (!IsReleasedPandaFile(jsPandaFile)) {
        LOG_COMPILER(ERROR) << "The input panda file [" << fileName
                            << "] of AOT Compiler is debuggable version, do not use for performance test!";
    }
    LOptions lOptions(optLevel_, FPFlag::RESERVE_FP, relocMode_);
    CompilationDriver cmpDriver(profilerDecoder_,
                                &collector,
                                &gen,
                                fileName,
                                triple_,
                                &lOptions,
                                log_,
                                log_->OutputASM(),
                                maxMethodsInModule_);

    cmpDriver.Run(*callMethodFlagMap_, [this, &fileName, &collector](const CString recordName,
                                                const std::string &methodName,
                                                MethodLiteral *methodLiteral,
                                                uint32_t methodOffset,
                                                const MethodPcInfo &methodPCInfo,
                                                MethodInfo &methodInfo,
                                                Module *m) {
        PassContext ctx(triple_, log_, &collector, m->GetModule(), &profilerDecoder_);
        auto jsPandaFile = ctx.GetJSPandaFile();
        auto cmpCfg = ctx.GetCompilerConfig();
        auto module = m->GetModule();
        log_->SetMethodLog(fileName, methodName, logList_);

        std::string fullName = module->GetFuncName(methodLiteral, jsPandaFile);
        bool enableMethodLog = log_->GetEnableMethodLog();
        if (enableMethodLog) {
            LOG_COMPILER(INFO) << "\033[34m" << "aot method [" << fullName
                               << "] recordName [" << recordName << "] log:" << "\033[0m";
        }
        // std::cout << "now method name:" << fullName << std::endl;

        Circuit circuit(compilationEnv_->GetNativeAreaAllocator(), ctx.GetAOTModule()->GetDebugInfo(),
                        fullName.c_str(), cmpCfg->Is64Bit(), FrameType::OPTIMIZED_JS_FUNCTION_FRAME);

        PGOProfilerDecoder defDecoder;
        PGOProfilerDecoder *decoder = passOptions_->EnableOptPGOType() ? &profilerDecoder_ : &defDecoder;

        BytecodeCircuitBuilder builder(jsPandaFile, methodLiteral, methodPCInfo, &circuit,
                                       ctx.GetByteCodes(), enableMethodLog && log_->OutputCIR(),
                                       passOptions_->EnableTypeLowering(), passOptions_->EnableTraceCallNum(),
                                       fullName, recordName, decoder, false);
        {
            TimeScope timeScope("BytecodeToCircuit", methodName, methodOffset, log_, &circuit);
            builder.BytecodeToCircuit();
        }

        PassData data(&builder, &circuit, &ctx, log_, fullName, &methodInfo, recordName,
                      methodLiteral, methodOffset, callMethodFlagMap_, fileInfos_,
                      compilationEnv_->GetNativeAreaAllocator(), decoder, passOptions_,
                      optBCRange_);
        PassRunner<PassData> pipeline(&data);
        if (!pipeline.RunPass<PreCompileCheckPass>()) {
            return;
        }
        pipeline.RunPass<RunFlowCyclesVerifierPass>();
        pipeline.RunPass<RedundantPhiEliminationPass>();
        if (builder.EnableLoopOptimization()) {
            pipeline.RunPass<LoopOptimizationPass>();
            pipeline.RunPass<RedundantPhiEliminationPass>();
        }
        pipeline.RunPass<PGOTypeInferPass>();
        pipeline.RunPass<TSInlineLoweringPass>();
        pipeline.RunPass<RedundantPhiEliminationPass>();
        pipeline.RunPass<AsyncFunctionLoweringPass>();
        pipeline.RunPass<TypeBytecodeLoweringPass>();
        pipeline.RunPass<UselessGateEliminationPass>();
        pipeline.RunPass<InductionVariableAnalysisPass>();
        pipeline.RunPass<RedundantPhiEliminationPass>();
        pipeline.RunPass<NTypeBytecodeLoweringPass>();
        pipeline.RunPass<UselessGateEliminationPass>();
        pipeline.RunPass<EarlyEliminationPass>();
        pipeline.RunPass<NumberSpeculativePass>();
        pipeline.RunPass<UselessGateEliminationPass>();
        pipeline.RunPass<LaterEliminationPass>();
#ifdef CONTROLFLOW_OPTIMIZATION
        pipeline.RunPass<ControlFlowOptimizationPass>();
#endif
        pipeline.RunPass<ValueNumberingPass>();
        pipeline.RunPass<StateSplitLinearizerPass>();
        pipeline.RunPass<EscapeAnalysisPass>();
        pipeline.RunPass<StringOptimizationPass>();
        pipeline.RunPass<NTypeHCRLoweringPass>();
        pipeline.RunPass<TypeHCRLoweringPass>();
        pipeline.RunPass<UselessGateEliminationPass>();
        pipeline.RunPass<LaterEliminationPass>();
        pipeline.RunPass<EarlyEliminationPass>();
        pipeline.RunPass<LCRLoweringPass>();
        pipeline.RunPass<UselessGateEliminationPass>();
        pipeline.RunPass<ConstantFoldingPass>();
#ifdef ENABLE_BRANCH_ELIMINATION
        pipeline.RunPass<BranchEliminationPass>();
#endif
#ifdef ENABLE_BRANCH_PROFILE
        pipeline.RunPass<BranchProfilePass>();
#endif
        pipeline.RunPass<ValueNumberingPass>();
        pipeline.RunPass<SlowPathLoweringPass>();
        pipeline.RunPass<ValueNumberingPass>();
        pipeline.RunPass<InstructionCombinePass>();
        pipeline.RunPass<EarlyEliminationPass>();
        pipeline.RunPass<UselessGateEliminationPass>();
        if (passOptions_->EnableVerifierPass()) {
            pipeline.RunPass<VerifierPass>();
        }
        pipeline.RunPass<GraphLinearizerPass>(!g_isEnableCMCGC);
        pipeline.RunPass<CGIRGenPass>();
    });

    compilerStats.SetCompilerMethodCount(cmpDriver.GetCompilerMethodCount());
    LOG_COMPILER(INFO) << collector.GetBytecodeInfo().GetSkippedMethodSize()
                       << " methods have been skipped";
    LOG_COMPILER(INFO) << compilerStats.GetCompilerMethodCount() << " methods have been compiled";
    return true;
}

bool PassManager::IsReleasedPandaFile(const JSPandaFile *jsPandaFile) const
{
    MethodLiteral* methodLiteral = jsPandaFile->GetMethodLiterals();
    if (methodLiteral == nullptr) {
        LOG_COMPILER(ERROR) << "There is no mehtod literal in " << jsPandaFile->GetJSPandaFileDesc();
        return false;
    }

    panda_file::File::EntityId methodId = methodLiteral->GetMethodId();
    ASSERT(methodId.IsValid());
    DebugInfoExtractor *debugInfoExtractor = JSPandaFileManager::GetInstance()->GetJSPtExtractor(jsPandaFile);
    LocalVariableTable lvt = debugInfoExtractor->GetLocalVariableTable(methodId);
    return lvt.empty();
}
} // namespace panda::ecmascript::kungfu

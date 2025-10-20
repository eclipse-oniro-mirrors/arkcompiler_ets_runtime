/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#include "llvm_interface.h"

#include <memory>
#include <string>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wshadow"
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif

#include "llvm/Transforms/Scalar.h"
#include "llvm/ADT/Triple.h"
#include "llvm/Analysis/TargetTransformInfo.h"
#include "llvm/IR/LegacyPassManager.h"
#include "llvm/IR/Module.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/CBindingWrapping.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/Transforms/IPO/PassManagerBuilder.h"
#if defined(PANDA_TARGET_MACOS)
#include "llvm/CodeGen/BuiltinGCs.h"
#else
#include "llvm/IR/BuiltinGCs.h"
#endif

namespace {
std::unique_ptr<llvm::TargetMachine> CreateTargetMachine(llvm::Module *module, std::string &error)
{
    llvm::Triple moduleTriple(module->getTargetTriple());
    const llvm::Target *target = llvm::TargetRegistry::lookupTarget(moduleTriple.getTriple(), error);
    if (target == nullptr) {
        return nullptr;
    }

    llvm::TargetOptions targetOptions;
    llvm::Optional<llvm::Reloc::Model> relocModel = llvm::None;
    llvm::Optional<llvm::CodeModel::Model> codeModel = llvm::None;
    auto targetMachine = std::unique_ptr<llvm::TargetMachine>(target->createTargetMachine(
        moduleTriple.getTriple(), "", "", targetOptions, relocModel, codeModel, llvm::CodeGenOpt::Aggressive));
    if (targetMachine == nullptr) {
        error = "createTargetMachine failed for: " + moduleTriple.getTriple();
    }
    return targetMachine;
}

}  // namespace

llvm::ModulePass *LLVMCreateRewriteStatepointsForGCLegacyPass()
{
    return llvm::createRewriteStatepointsForGCLegacyPass();
}

LLVMBool LLVMRunPassesWithTargetInfo(LLVMModuleRef moduleRef, unsigned optLevel)
{
    llvm::Module *module = llvm::unwrap(moduleRef);
    if (module == nullptr) {
        return 1;
    }

    std::string error;
    std::unique_ptr<llvm::TargetMachine> targetMachine = CreateTargetMachine(module, error);
    if (targetMachine == nullptr) {
        return 1;
    }

    llvm::PassManagerBuilder pmBuilder;
    pmBuilder.OptLevel = optLevel;
    pmBuilder.SizeLevel = 0;
    pmBuilder.DisableUnrollLoops = false;

    llvm::legacy::PassManager gcStatepointsPm;
    llvm::legacy::PassManager modulePm;
    llvm::legacy::FunctionPassManager functionPm(module);
    modulePm.add(llvm::createTargetTransformInfoWrapperPass(targetMachine->getTargetIRAnalysis()));
    functionPm.add(llvm::createTargetTransformInfoWrapperPass(targetMachine->getTargetIRAnalysis()));
    pmBuilder.populateModulePassManager(modulePm);
    pmBuilder.populateFunctionPassManager(functionPm);

    gcStatepointsPm.add(llvm::createRewriteStatepointsForGCLegacyPass());
    gcStatepointsPm.run(*module);
    functionPm.doInitialization();
    for (llvm::Function &function : *module) {
        functionPm.run(function);
    }
    functionPm.doFinalization();
    modulePm.run(*module);
    return 0;
}

void LLVMLinkAllBuiltinGCs(void)
{
    llvm::linkAllBuiltinGCs();
}

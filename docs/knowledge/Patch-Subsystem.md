# Patch 子系统知识

[补丁运行时指南](../../ecmascript/patch/AGENTS.md) · [Quick Fix 命令行指南](../../ecmascript/quick_fix/AGENTS.md)

本文只记录 `ecmascript/patch/` 全量热重载和冷补丁机制：方法替换、常量池更新、Quick Fix 生命周期管理。模块加载机制见 `ecmascript/module/`，Hot Reload Manager 见 `docs/knowledge/Debugger-Subsystem.md`，JSPandaFile 解析见 `ecmascript/jspandafile/`。已有子模块 AGENTS.md：`ecmascript/patch/AGENTS.md`。

## 概述

Patch 子系统用补丁 .abc 文件中的 `MethodLiteral` 替换方法，更新 callField、codeEntryPoint、nativePointer 和 constantPool。**方法替换必须在方法不在当前调用栈上时进行**。当前热重载阶段存于各 `JSThread` 的 `GlueData::stageOfHotReload_`，模块加载和生成的代码均可能读取该字段。

## 核心模型和主链路

本节同时承担路由：按"触发词或任务"定位组件，根据"优先入口"读取代码，遵守"不变式/维护点"。

### 方法替换链路

```
QuickFixManager::LoadPatch(thread, patchFileName, baseFileName)
  → PatchLoader::LoadPatchInternal(thread, baseFile, patchFile, patchInfo, baseClassInfo)
    → ① GeneratePatchInfo(patchFile)
        └─ 遍历 patch 文件的 MethodLiteral，构建 PatchMethodIndex → MethodLiteral* 映射
    → ② 由 PatchInfo 持有常量池句柄
        └─ 冷补丁通知调试器后返回，热补丁继续替换方法
    → ③ FindAndReplaceSameMethod(thread, baseFile, patchFile, patchInfo, baseClassInfo)
        └─ FindSameMethod() 查找匹配 → SaveBaseMethodInfo() 保存原始数据 → ReplaceMethod()
            ├─ destMethod->SetCallField(src->GetCallField())
            ├─ destMethod->SetLiteralInfo(srcLiteralInfo)
            ├─ destMethod->SetCodeEntryPoint(srcCodeEntryPoint)
            ├─ destMethod->SetNativePointer(srcNativePointer)
            └─ constpool 替换
    → ④ ExecuteFuncOrPatchMain(thread, patchFile, patchInfo, loadPatch=true)
        └─ 切换 StageOfHotReload 并执行 patch 入口

QuickFixManager::UnloadPatch(thread, patchFileName)
  → PatchLoader::UnloadPatchInternal(thread, patchFileName, baseFileName, patchInfo)
    → 有已替换方法时，按常量池索引恢复方法并重新执行原入口
    → 通知调试器卸载，返回成功后由 QuickFixManager 删除补丁记录
```

**关键时序**：步骤③（ReplaceMethod）必须在步骤④（ExecuteFuncOrPatchMain）之前——先替换方法，再执行 patch 入口。

每份 `PatchInfo` 通过 `SustainingJSHandle` 保持常量池存活。热补丁按索引把已缓存的原文件常量池句柄保存到 `baseConstpools`，并持有补丁文件的全部常量池。方法替换和恢复都使用这份索引表，避免在可能触发 GC 的操作中持有运行时共享表的迭代器。冷补丁有方法时只预先持有方法表中第一个方法所在的常量池，其余常量池按需创建。

有方法需要恢复时，卸载流程在 `ClearPatchInfo` 重置全局补丁并触发 Full GC 前释放常量池句柄。没有方法需要恢复时，`QuickFixManager` 删除 `methodInfos_` 中的补丁记录，随之释放句柄。冷补丁初始化失败时，丢弃补丁记录也会释放句柄。

冷启动时，`CheckAndGetPatch` 匹配到补丁方法且目标模块尚未缓存时，会执行补丁入口。补丁初始化抛出异常或未生成目标模块时，`ExecuteColdPatch` 恢复原模块映射和热重载阶段，清理本次生成的补丁模块。运行时放弃该补丁并返回 `Hole`，由调用方创建原方法。同一虚拟机保留该文件的查询记录，避免再次加载失败的补丁。这个过程不会撤销补丁代码已经执行的外部操作，也不会更改系统的补丁安装状态。

### 组件路由表

| 触发词或任务 | 主链路/运行时模型 | 优先入口 | 不变式/维护点 |
|---|---|---|---|
| Quick Fix / patch / 补丁 / 方法替换 | `PatchLoader::ReplaceMethod` 执行 callField/literalInfo/codeEntryPoint/nativePointer/constpool 五项替换 | `ecmascript/patch/patch_loader.h` — `ReplaceMethod()` | **严格禁止在方法可能正在执行时替换**——必须先确保线程安全点；五项替换字段变更需全量验证 Hot Reload + Cold Reload 两个路径 |
| 显式加载 | `QuickFixManager::LoadPatch` 接收文件名或缓冲区，再调用 `LoadPatchInternal` | [quick_fix_manager.cpp](../../ecmascript/patch/quick_fix_manager.cpp) | 检查文件读取、重复加载和返回的错误码 |
| 冷补丁自动查询 | `LoadPatchIfNeeded` 调用通过 `RegisterQuickFixQueryFunc` 注册的回调 | [quick_fix_manager.cpp](../../ecmascript/patch/quick_fix_manager.cpp) | 未注册回调时直接返回，已检查的 base 文件会跳过查询 |
| UnloadPatch / 补丁卸载 | `UnloadPatchInternal` 恢复方法，`QuickFixManager::UnloadPatch` 在成功后删除补丁记录 | `patch_loader.cpp`、`quick_fix_manager.cpp` | 卸载后不能继续引用已删除的 `PatchInfo` |
| StageOfHotReload / 热重载阶段 | 每个 `JSThread` 的 glue 字段，影响模块加载、变量获取和编译器生成的代码 | [js_thread.h](../../ecmascript/js_thread.h) | 保持现有状态转换时序，变更阶段时核对 module 和 compiler 中的读取点 |
| Cold Patch / 冷补丁 | 启动时替换方法，`StageOfColdReload` 标记 | `patch_loader.h` — `UpdateModuleForColdPatch()` | 与 Hot Reload 路径不同，需分别验证 |
| QuickFixHelper | 轻量工具：`CreateMainFuncWithPatch` — 为 patch 入口函数创建 JSFunction | `ecmascript/patch/quick_fix_helper.h` | 仅一个方法，边界清晰 |
| PatchInfo | `baseMethodInfo` 保存原始方法，`baseConstpools` 按原始索引保存常量池句柄 | `patch_loader.h` | 句柄的有效期由 `constpoolRoots` 管理 |
| PatchMethodIndex / BaseMethodIndex | 两个关键标识符：前者用字符串三元组 (recordName, className, methodName)，后者用索引三元组 (constpoolNum, constpoolIndex, literalIndex) | `patch_loader.h` | 两者必须能相互映射；`FindSameMethod` 匹配可能返回 nullptr——不要假设一一对应 |

## 边界和分类

| 概念 | 本模块实现 | 不要混用 |
|---|---|---|
| Patch / Quick Fix | 运行时方法替换（Hot Reload + Cold Patch），替换 callField/codeEntryPoint 等 | 不是 Debugger Hot Reload Manager（在 `ecmascript/debugger/`）；不是 AOT 重编译 |
| PatchInfo | 单个 patch 文件的完整运行时元数据 | patch 卸载后立刻失效——不要缓存跨 Load/Unload 周期 |
| baseMethodInfo | 保存被替换方法的原始数据，用于卸载时恢复 | 卸载后必须恢复原值——否则方法永久损坏 |
| MethodLiteral | 方法元数据，补丁加载的核心替换单元 | 不要假设 base 和 patch 中的 MethodLiteral 一一对应 |
| ConstantPool / constpool | 常量池替换影响所有引用该池的方法 | 不要用裸指针保存——GC 管理对象必须在 handle scope 中保护 |

## 约束规则

- **禁止**在方法可能正在执行时调用 `ReplaceMethod()`——必须先确保线程安全点
- **禁止**在 `UnloadPatchInternal` 后仍持有 `PatchInfo` 中的裸指针
- 依赖自动查询冷补丁时，在 `LoadPatchIfNeeded` 执行前注册回调。
- **禁止**假设 patch 文件和 base 文件中的方法一一对应——`FindSameMethod` 可能返回 nullptr
- **禁止**在 `StageOfHotReload` 中间状态下执行模块操作——状态值有特定语义
- **禁止**让 `methodInfos_` 无限累积——`LoadPatch` 追加，需 `UnloadPatch` 清理
- **禁止**在编译器代码中忽略 `StageOfHotReload`——CircuitBuilder/StubBuilder 在 Hot Reload 期间有不同代码生成路径
- **禁止**用裸指针保存 `baseConstpools`——必须用 `JSHandle` 防 GC 回收
- **必须**保证 `ReplaceMethod` 在 `ExecuteFuncOrPatchMain` 之前执行——先替换方法，再执行入口
- 当前设计假设单线程调用 `LoadPatch`——多线程场景需额外保护

## 修改前检查

- 改 `ReplaceMethod` 替换字段集合前，确认所有五个字段（callField/literalInfo/codeEntryPoint/nativePointer/constpool）的正确性
- 改 `StageOfHotReload` 状态机前，检查所有读取该状态的代码路径（`js_thread.h`、`module/`、`compiler/`）
- 改 `FindSameMethod` 匹配逻辑前，确认 base 和 patch 方法可能不一一对应
- 改 `PatchInfo` 内存管理前，检查有无方法替换两种卸载路径和冷补丁初始化失败路径的句柄释放情况
- 涉及 Hot Reload 与 Debugger 交互前，确认交互时序（两者都操作 StageOfHotReload）
- 改 `PatchLoader` 前，确认是否影响 `QuickFixManager` 的 callback 注册和 `methodInfos_` 管理

## 代码和测试

### 代码锚点

| 功能 | 入口文件 |
|---|---|
| 补丁加载/卸载引擎 | `ecmascript/patch/patch_loader.cpp` |
| Quick Fix 生命周期 | `ecmascript/patch/quick_fix_manager.cpp` |
| Patch 入口函数创建 | `ecmascript/patch/quick_fix_helper.cpp` |
| StageOfHotReload 枚举与状态字段 | [patch_loader.h](../../ecmascript/patch/patch_loader.h)、[js_thread.h](../../ecmascript/js_thread.h) |
| 模块系统交互（HotReload 分支） | `ecmascript/module/js_module_source_text.cpp` |
| 编译器交互（StageOfHotReload 读取） | `ecmascript/compiler/`（CircuitBuilder/StubBuilder） |

### 测试锚点

| 变更类型 | 测试目标 |
|---|---|
| 方法替换逻辑（ReplaceMethod） | `ark_quickfix_test`（位于 `test/quickfix/`） |
| StageOfHotReload 状态机 | `ark_quickfix_test` + 模块/编译器相关测试 |
| Quick Fix API | `ark_quickfix_test` + NAPI 测试（`Jsnapi_001_Test` 等） |
| 跨模块影响（module/compiler） | 对应模块的测试目标 |

以下命令从 OpenHarmony 源码根目录执行。Patch 模块的回归用例位于 `test/quickfix/`。 [测试目标定义](../../test/quickfix/BUILD.gn)

```bash
./build.sh --product-name rk3568 --build-target ark_quickfix_test
```

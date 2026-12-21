# AI Fast-Start 索引（NRFW Open Beta Trainer）

> **0 秒分诊规则**：禁止整文件通读 5 大巨型文件（`memory_engine.cpp` 11.7k / `ui_main.cpp` 10.9k / `remote_server.cpp` 5.2k / `mobile.js` 4.6k / `pc.js` 3.1k）。查表 1 定范围 → 按表 2 锚点 grep → 仅读 ≤100 行切片。发布规范见 [AGENTS.md](../AGENTS.md)；双轨版本详见 [versioning-workflow.md](versioning-workflow.md)。

## 1. 需求直达路由表

| 需求类型 | 按顺序改（文件 → 锚点） | 必跑验证 |
| --- | --- | --- |
| 新开关 / 滑条 / QoL | `src/trainer_api.hpp` (`QolToggles`/`QolPatch`) → `src/demo_data.hpp` (`BuildDemoSnapshot`) → `src/memory_engine.cpp` (`ApplyQolPatch` / `ApplyRealTimeToggles` / `ReadHeroSnapshot` / `TransitionTo` / `RestoreAllToggledFlags` / `TickDemoOnce`) → `src/ui_main.cpp` (`LayoutControls` / `OnCommand` / `PollAllSnapshots`) → `src/remote_server.cpp` (`SerializeSnapshot` / `ParseQolField` / `/api/capabilities`) → `web/pc/pc.js` & `web/mobile/mobile.js` | `-Dev` + `build-android.ps1 -Dev -SkipIcons` + `test-session.ps1` |
| 新帧内动作（SimBridge） | `src/memory_engine.cpp`：`kSimBridgeVersion`/`kSimBridgeLayout` → `kSimOp*` & `SimBridgeMailbox` → `ResolveSimTargets` → `BuildSimBridgeStub` → `InstallBridgeForSession`/`InvokeSimBridge` → `ExecutePendingCommands` | `-TestUpgradeCosts` + `-TestToggles` |
| 新一次性命令 / HTTP API | `src/trainer_api.hpp` (`Request*` 带 `revision`) → `src/memory_engine.cpp` (`TrainerCommand::Type` → `EnqueueCommand`/`EnqueueWorldCommand` → `ExecutePendingCommands`/`ApplyDemoCommands`) → `src/remote_server.cpp` (`HandleApiPost`) → `web/shared/api.js` → `pc.js`/`mobile.js` | `test-session.ps1` |
| Win32 UI 修复 / 新增 | `src/ui_main.cpp`：ID 枚举 → Create → 页签集合 → `LayoutControls` → `OnDrawItem`/`Paint*` → `OnCommand`/`OnHotKey`/`WndProc` → `PollAllSnapshots`/`SyncEditPermissions`/`ApplyLanguage`/`BuildPaletteCommands` | `-Dev` + `-TestClassGrid` + `-TestShortcuts` |
| 闪退 / 重置 / 联机异常 | 先查 `CrashDumps` 与 `NRFWOpenBetaTrainer` 日志 → `src/memory_engine.cpp` (`ResolveActiveWorldWithRetry` / `RefreshWritableWorld` / `TransitionTo`) + `src/toggle_update.S` (`NrfwToggleUpdate`/`NrfwQolToggleUpdate`) + `src/remote_server.cpp` (`HandleStatic`/`HandleApiAssets`) | `-TestToggles` + `test-session.ps1` |
| 逆向新游戏机制 | 先查 `beta-catalog.tsv` / `beta-all.jsonl` → 用 `Iced.dll` 查 `global-metadata.dat` + `GameAssembly.dll` (`$sections[1]`=`il2cpp`) → 运行时经 `il2cpp.FindClass/FindMethod/GetFieldOffset` 动态解析（禁硬编码 RVA） | 对应测试 + 实机验证 |

## 2. 巨型文件锚点地图 & 可复用原语

| 文件 | Grep 锚点（函数 / 符号） |
| --- | --- |
| `src/memory_engine.cpp` | `GetHeroComponentLoc`, `ResolveBlockHeapPtr`, `kSimOp*`, `BuildSimBridgeStub`, `ApplyQolPatch`, `TransitionTo`, `ResolveSimTargets`, `InvokeSimBridge`, `InstallBridgeForSession`, `ResolveActiveWorldWithRetry`, `RefreshWritableWorld`, `ApplyRealTimeToggles`, `RestoreAllToggledFlags`, `SetPersonalValue`, `ExecutePendingCommands`, `ReadHeroSnapshot`, `ApplyDemoCommands`, `TickDemoOnce` |
| `src/ui_main.cpp` | `ReadComboItemText`, `ApplyLanguage`, `LayoutControls`, `PollAllSnapshots`, `SyncEditPermissions`, `OnCommand`, `OnHotKey`, `BuildPaletteCommands`, `OnDrawItem`, `WndProc` |
| `src/remote_server.cpp` | `SerializeSnapshot`, `HandleStatic`, `HandleApiAssets`, `ParseQolField`, `HandleApiPost` |
| `web/pc/pc.js` | `bindEvents`, `renderUpgradeControl`, `syncDraftFromSelectedBagItem`, 元素 ID（如 `rangeParryMult` / `btnCerimUnlockAll`） |
| `web/mobile/mobile.js` | `applyTranslations`, `renderCapabilitiesGrid`, `bindEvents`, 元素 ID / `t(` |
| `web/shared/api.js` | `PERSONAL_TOGGLES`, `canEditRealm`, `frameLabel`, `itemTarget`, 封装 API 方法 |

- **可复用原语（勿重复造轮子）**：`il2cpp.FindClass`/`FindMethod`/`FindMethodWithParamSpecs`/`GetFieldOffset`、`ResolveBlockHeapPtr`、`GetHeroComponentLoc`、`SetPersonalValue`、`InvokeSimBridge`、`kSimOpResolveAssets`（复用 `recipeGuids[64]` 批量 `Frame::FindAsset`）、`ReadComboItemText`。

## 3. 本机逆向 / 调试路径与工具陷阱

- **游戏二进制**：`D:\SteamLibrary\steamapps\common\NoRestForTheWicked\GameAssembly.dll`（`il2cpp` 代码在 `$sections[1]`，非 `.text`）；`D:\SteamLibrary\steamapps\common\NoRestForTheWicked\NoRestForTheWicked_Data\il2cpp_data\Metadata\global-metadata.dat`。
- **Quantum 数据导出**：`C:\Users\yuri\Desktop\nrfw-encyclopedia\open beta\quantum\beta-catalog.tsv`、`beta-all.jsonl`。
- **反汇编器**：`C:\Users\yuri\.nuget\packages\iced\1.21.0\lib\netstandard2.0\Iced.dll`（PS 5.1：`[uint64]0x180000000` 勿用 `UL`；调用 `$fmt.Format([ref]$instr, $out)`）。
- **日志与崩溃**：`C:\Users\yuri\AppData\Local\NRFWOpenBetaTrainer`、`C:\Users\yuri\AppData\Local\CrashDumps`。
- **工具链**：`node` = `$env:LOCALAPPDATA\Programs\nodejs`；`git` = `C:\Users\yuri\AppData\Local\Programs\Git\cmd\git.exe`；`zig` 由 `build.ps1` 自动定位。
- **Shell**：Windows PowerShell 5.1（用 `;` 不用 `&&`/`||`；跑 `.ps1` 加 `powershell -NoProfile -ExecutionPolicy Bypass -File ...`）。

## 4. 六条不可破硬红线

1. **禁抛 C++ 异常**：Zig `-static` 下未捕获异常会在 `libc++abi::__do_dyncast` 栈溢出闪退；禁用 `.at()`/`std::stoi/stod/stof`/未判空 `.substr()`，改 `.find()`/`wcstoll`/`wcstod`/`ParseDoubleToken`。
2. **SimBridge & 汇编边界**：`kSimBridgeCodeSz = kSimBridgePageSz = 0x2000`（8 KB）+ `kSimBridgeDataSz = 0x1000`；`InstallBridgeForSession` 保留 v3–v9 `+0x1000` 排空兼容；[toggle_update.S](../src/toggle_update.S) 保持组件上限 `4096` 与块偏移校验。
3. **防会话误重置**：`RefreshWritableWorld` 必须走 `ResolveActiveWorldWithRetry`。
4. **Win32 陷阱**：`CBS_OWNERDRAWFIXED` 必同时挂 `WM_MEASUREITEM`+`OnDrawItem` 并用 `ReadComboItemText`；`Tr()` 只接字面量（拼串用 `IsEnglish() ? ... : ...`）；`RECT` 与 `int` 混用显式 `std::min<LONG>`。
5. **Web ↔ Android 派生资源**：`src/web_assets.pak` 与 `android/app/src/main/assets/{web,nrfw_assets.pak}` 已 `.gitignore` 不入库。`build.ps1` 与 `test-session.ps1` 会自动跑 `scripts/pack_web.mjs --skip-icons --if-stale` 增量重打 `src/web_assets.pak`（图标变更时加 `-RebuildWeb`）；改 `web/` 后打包 APK 时仍须跑 `build-android.ps1` 全量同步资源。
6. **PE & 署名审计**：禁引入非系统 DLL（`libstdc++`/`libgcc`/`winpthread`/`vcruntime`/`msvcp`），保留 MoonKnight（Venompool888 / venompool）免费禁倒卖声明。

## 5. 双轨版本与按需专题

- **节奏 B**（详见 [versioning-workflow.md](versioning-workflow.md)）：`main`=`0.3.x` 正式/热修，`dev`=`0.4.0-dev` 日常集成，已发正式号永不复用；改版只用 `node scripts/bump_version.mjs <ver>`（同步 4 文件 + `versionCode`）；`-Dev` 输出 `dist/dev/*_DEV.*`（Android `.dev` 同机共存），`-Release` 拦截 `-dev`。
- **多对话并行开发**：开工先看 `scripts/wt.ps1 list` 与当前分支；主目录固定留给 `dev` 集成与日常自玩，非集成的并行开发任务走独立 worktree（`scripts/wt.ps1 new <name>`），合完即删。
- **专题文档（仅改对应域时再读）**：[quantum-memory-spec.md](quantum-memory-spec.md)（内存/Quantum） | [item-spawner-spec.md](item-spawner-spec.md)（刷装/词条） | [finley-world-memory-spec.md](finley-world-memory-spec.md)（芬利/世界） | [free-upgrades.md](free-upgrades.md)（免费升级/F7） | [multiplayer.md](multiplayer.md)（联机边界） | [ui-overhaul-design-spec.md](ui-overhaul-design-spec.md)（UI规范）。

## 6. 复制即用命令（PowerShell 5.1）

```powershell
$env:PATH = "$env:LOCALAPPDATA\Programs\nodejs;$env:PATH"
node scripts/bump_version.mjs --check

# 日常自玩 DEV 构建（dist/dev/）
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Dev -RebuildWeb
powershell -NoProfile -ExecutionPolicy Bypass -File .\build-android.ps1 -Dev -SkipIcons

# 正式发布构建（版本号含 -dev 时会被拦截）
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Release -RebuildWeb
powershell -NoProfile -ExecutionPolicy Bypass -File .\build-android.ps1 -Release -SkipIcons

# 全套测试
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -TestToggles
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -TestUpgradeCosts
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -TestClassGrid
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -TestShortcuts
powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\test-session.ps1

# 多对话并行 Worktree 管理
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\wt.ps1 list
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\wt.ps1 new my-task
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\wt.ps1 remove my-task -DeleteBranch
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\wt.ps1 prune
```

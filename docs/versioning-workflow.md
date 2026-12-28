# 版本与发布双轨工作流（节奏 B）

本仓库采用 **热修轨（`0.3.x`）+ 新功能开发轨（`0.4.0-dev`）** 双轨管理，避免未正式发布的自玩产物与已发布的正式版混淆。

## 一、分支与版本号规则

| 分支 | 用途 | 当前版本号示例 | 说明 |
| --- | --- | --- | --- |
| `main` | 正式版 & 紧急热修轨 | `0.3.9` → `0.3.10` | 永远只保留最新已发布正式版（对应 GitHub `Latest` 与夸克公开目录）。 |
| `dev` | 新功能长期集成分支 | `0.4.0-dev` | 已完成的新功能与修复合并至此，供日常自玩构建。 |
| `feat/*` / `fix/*` | 单个需求或实验分支 | 跟随父分支 | 大型实验/半成品原型留在独立分支，不污染 `dev`。 |

- **已发布的正式版本号永不复用**。
- 更新器 [updater.cpp](../src/updater.cpp) 已支持 SemVer 2.0 预发布比较：`0.3.9 < 0.3.10 < 0.4.0-dev < 0.4.0-beta.1 < 0.4.0`。自玩 `0.4.0-dev` 时不会误报旧正式版更新；`0.4.0` 发布后又能正常提示升级。

## 二、产物通道隔离

| 通道 | 命令 | 输出路径 | 特点 |
| --- | --- | --- | --- |
| **自玩开发包** | `.\build.ps1 -Dev` | `dist/dev/NRFW_OpenBeta_Trainer_DEV.exe` | 固定文件名直接覆盖，桌面可建快捷方式；标题自动带 `(sha)` 或 `(sha+dirty)`，诊断文本含 `Channel: dev` 与 `Commit:`。 |
| **手机开发包** | `.\build-android.ps1 -Dev` | `dist/dev/NRFW_OpenBeta_Companion_DEV.apk` | 包名后缀 `.dev`、桌面显示 `NRFW 伴侣 Dev`，可与正式版同机共存不覆盖。 |
| **正式发布包** | `.\build.ps1 -Release` / `.\build-android.ps1 -Release` | `dist/NRFW_OpenBeta_Trainer_vX.Y.Z.exe` / `.apk` | 拒绝 `-dev` 版本号，严格符合 [AGENTS.md](../AGENTS.md) 发布规范。 |

> 当版本号本身包含 `-dev` 时，不传 `-Release` 也会自动走 Dev 通道输出到 `dist/dev/`。

## 三、统一版本号脚本

使用 [scripts/bump_version.mjs](../scripts/bump_version.mjs) 一次同步 4 处版本号：

- `src/updater_api.hpp`（`kTrainerVersion`）
- `src/app.rc`（`FILEVERSION` / `PRODUCTVERSION` / `FileVersion` / `ProductVersion` / `OriginalFilename`）
- `android/app/build.gradle.kts`（`versionCode` / `versionName`）
- `android/app/src/main/res/values/strings.xml`（`version_badge`）

常用命令：

```powershell
node scripts/bump_version.mjs --check      # 校验 4 处版本号是否一致
node scripts/bump_version.mjs 0.4.0-dev    # 切换到开发版
node scripts/bump_version.mjs 0.4.0-beta.1 # 可选：发 GitHub Pre-release 给小范围实测
node scripts/bump_version.mjs 0.4.0        # 正式转正（自动计算单调递增 versionCode）
```

## 四、常见操作流程

### 1. 日常自玩
在开发分支上完成功能后：
```powershell
.\build.ps1 -Dev -RebuildWeb
.\build-android.ps1 -Dev -SkipIcons
```
直接启动 `dist/dev/NRFW_OpenBeta_Trainer_DEV.exe`（或手机安装 `dist/dev/NRFW_OpenBeta_Companion_DEV.apk`）。

### 2. 紧急热修（`0.3.x`）
1. 从 `main` 拉出 `fix/...` 分支完成修复。
2. `node scripts/bump_version.mjs 0.3.10` 并全量测试。
3. 使用 `-Release` 构建正式双端包，按 [AGENTS.md](../AGENTS.md) 同步发布 GitHub Release + 夸克网盘并打 `v0.3.10` tag。
4. 将 `main` 的热修提交合并回 `dev`（保持 `dev` 版本号仍为 `0.4.0-dev`）。

### 3. 大版本发布（`0.4.0`）
1. （可选）先在 `dev` 切 `0.4.0-beta.1`，发 GitHub **Pre-release**（不设 Latest、不更新夸克公开目录）供小范围实测。
2. 稳定后运行 `node scripts/bump_version.mjs 0.4.0`，跑完 `./build.ps1 -Release`、`./build.ps1 -TestToggles`、`./build-android.ps1 -Release` 及相关测试。
3. 合入 `main`、打 `v0.4.0` tag，同步发布 GitHub Latest + 夸克永久分享。
4. 回到 `dev` 立即运行 `node scripts/bump_version.mjs 0.5.0-dev`（或 `0.4.1-dev`），继续下一轮开发。

## 五、多对话并行开发规范（Worktree 隔离）

- **主目录职责单一**：`Desktop/nrfw/nrfw-openbeta-trainer` 固定只保留 `dev` 分支（用于集成与日常自玩构建），不要在主目录同时开多个对话改代码。
- **1 对话 = 1 worktree = 1 分支**：统一用 `.\scripts\wt.ps1` 在 `%LOCALAPPDATA%\NRFW\nrfw-openbeta-trainer-wt\<任务名>` 下创建与清理短命工作区（绝不污染桌面或主仓同级目录），合并完成后立刻清理。

```powershell
# 查看当前所有 worktree 与漂移状态（含落后 dev 提示）
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\wt.ps1 list
# 从 dev 新建并行工作区（默认分支 feat/<name>，修 Bug 用 -Kind fix）
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\wt.ps1 start -Name my-task
# 从 main 新建紧急热修工作区（默认分支 fix/<name>）
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\wt.ps1 start -Name hotfix-crash -Base main
# 追齐最新 dev（干净工作区 rebase）
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\wt.ps1 sync -Name my-task
# 获授权合并后快进合入 dev 并清理工作区与分支
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\wt.ps1 finish -Name my-task
# 清理无效记录并查看已合并可删的 worktree（旧目录工作树可用 remove 清理）
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\wt.ps1 prune
```

- **派生构建产物已移出 Git**：`src/web_assets.pak`、`android/app/src/main/assets/web/` 和 `android/app/src/main/assets/nrfw_assets.pak` 均已加入 `.gitignore`。`build.ps1` 与 `tests/test-session.ps1` 会通过 `scripts/pack_web.mjs --skip-icons --if-stale` 自动增量重打 `src/web_assets.pak`；`build-android.ps1` 会全量同步 APK 资源。多个分支同时修改 `web/` 时不再产生 `.pak` 二进制合并冲突。
- **热区并行原则**：

| 场景 | 建议 |
| --- | --- |
| 逆向调研/文档/数据表、纯 `web/` 或 Android、独立模块（雷达/预设/更新器/单测）、`main` 热修 vs `dev` 新功能 | 放心并行 |
| 同时修改 `SimBridge` 协议布局 / `kSimOp*`、同时重构 `ui_main.cpp` 页签排版、同时大改 `QolToggles` | 尽量串行或拆成顺序合入 |

- **推荐集成顺序**：先将小改动合入 `dev` → 其余分支 `rebase`/`merge dev` 后重新测试 → 再合入 `dev` → 最后只在主目录跑自玩 `-Dev` 构建。
- **本机全局共享资源提醒**：worktree 隔离了代码和 `obj/`、`dist/`，但不会隔离以下 3 项本机唯一状态——实机联调时错开使用：
  1. 同一个游戏进程 `NoRestForTheWicked.exe`（尤其不同分支的 SimBridge 版本不同时）；
  2. 同一个 `%LOCALAPPDATA%\NRFWOpenBetaTrainer` 配置与日志目录；
  3. 手机上唯一的 `.dev` 伴侣 APK 包名（后安装的会覆盖先安装的）。

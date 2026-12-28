# 工单与试玩验收

维护者用自然语言提需求、授权合并/部署/推送、反馈试玩结果。AI 负责下面的操作。任意会话都从主工作树操作同一个 [GitHub Issues](https://github.com/Venompool888/nrfw-openbeta-trainer/issues)。使用 Windows PowerShell 5.1（或 PowerShell 7）、Git、已登录的 GitHub CLI（`gh`）、Node.js 与 Zig 工具链。工单和评论按公开标准脱敏。

本仓库保持**双轨分支模型**：`dev` 是日常集成与自玩主干（等价于 `wicked-eclipse` 的 `main`）；`main` 专供正式发布（GitHub Release + 夸克网盘同步）与紧急热修。

## 查进度与历史

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\issues.ps1 overview
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\issues.ps1 list -Area engine -All
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\issues.ps1 list -Search '锁血'
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\issues.ps1 show 25
```

`overview` 独立读取本机 `dist/dev/NRFW_OpenBeta_Trainer_DEV.exe`、部署台账（`%LOCALAPPDATA%\NRFW\nrfw-trainer.deployed.json`）、最近启动日志（`%LOCALAPPDATA%\NRFWOpenBetaTrainer\latest.log`）、工作树和 GitHub Issues，按 `area/*` 列出未关工单与当前已装构建涉及的历史工单。断网时仍可用 `.\scripts\deploy-local.ps1 -Status` 和 `.\scripts\wt.ps1 list`。无法查证的部分明确报告未知。

| 总览信息 | 如何判断 |
| --- | --- |
| 待部署 | 已登记测试结果。尚未进入 `dev`、仍有未测改动或缺少合并授权时，先说明阻碍。 |
| 已装旧提交 | 同一张工单有新的已测提交，本机还是上一次构建。 |
| 已装，GitHub 待同步 | 本机部署成功，先运行 `issues.ps1 sync` 补写工单，不能再次构建部署。 |
| 最近启动仍是旧构建 | `latest.log` 匹配此前安装的构建。新版 EXE 尚未确认启动加载。 |
| 已装且最近启动匹配 | 已核实加载版本。还需核对具体功能与维护者的实机反馈。 |
| 来源待核实 | 不能依据文件时间或普通版本号推断包含了哪些改动。 |

一个可独立验收的行为对应一张工单。标签体系：`area/<区域>`（`engine` / `ui` / `web` / `forge` / `android` / `coop` / `release` / `ops`）、类型（`bug` 或 `enhancement`）、唯一的 `进度/<状态>`（`待处理` / `开发中` / `待部署` / `待试玩` / `已验证` / `已重开` / `待核实`）。

## AI 操作步骤

先执行 `git status -sb`、`.\scripts\wt.ps1 list` 和工单查重。主脚本对同机写操作加互斥锁（`Local\NRFW-OpenBetaTrainer-IssuesAndDeploy`）。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\issues.ps1 new -Area engine -Kind fix -Title '标题' -Note '范围与验收标准'
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\issues.ps1 start 25 -Worktree $checkout
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\issues.ps1 note 25 -Note '排查进展'
```

- **短命工作树**：一律由 `.\scripts\wt.ps1 start -Name <slug> [-Kind feat|fix] [-Base dev|main]` 创建在 `%LOCALAPPDATA%\NRFW\nrfw-openbeta-trainer-wt\` 下，严禁占用桌面或主仓同级目录。
- **跨工作树操作**：在独立工作树开发时，仍然调用**主工作树**的 `scripts\issues.ps1`，传入 `-Worktree <工作树根目录>`。同分支已有人认领 `开发中` 工单时，必须先隔离工作树再认领。
- **追齐与合并**：落后 `dev` 时在干净工作树执行 `.\scripts\wt.ps1 sync -Name <slug>` 并重测。**仅在获得合并授权后**执行 `.\scripts\wt.ps1 finish -Name <slug>`（要求两边干净且快进合并）。
- **提交规范**：正文专行写 `Refs #编号`（多单可写 `Refs #12, #13`）。严禁使用 `Fixes #N` / `Closes #N` / `Resolves #N` 等自动关单关键字。
- **交付登记**：完成必跑测试并提交后，从主工作树登记：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\issues.ps1 ready 25 -Worktree $checkout -Note '已测范围与验收方法'
```

`ready` 会校验产品源码/构建脚本/测试目录已干净提交，校验 `src/ui_main.cpp` 与 `src/app.rc` 的启动指纹标记，并记录关联本单的提交 SHA。**未经维护者明确授权，不合并、不部署自玩包、不推送远端。**

## 统一本地部署（自玩 DEV 包）

维护者明确授权本次部署且 `NRFW_OpenBeta_Trainer_DEV.exe` 未在运行时，从**主工作树 `dev`** 执行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\deploy-local.ps1 -Issues '25,26' -Note '一句话变更摘要'
```

- 可选 `-RebuildWeb`（改图标时）或 `-Android`（同步构建 `.dev` 伴侣 APK）。
- 脚本在互斥锁内复核已装 EXE 指纹、Git 祖先关系、未选中提交拦截与干净工作区，生成唯一 `buildId = trainer-<32位hex>` 注入 `obj/build_stamp.h` → PE `ProductVersion` 与启动日志 `%LOCALAPPDATA%\NRFWOpenBetaTrainer\latest.log` 的 `Build:` 行。
- 首次接管无台账的旧 `dist/dev/NRFW_OpenBeta_Trainer_DEV.exe` 时，需经维护者确认后传 `-AcceptLegacy`。备份保存在主仓 `backups/`（已 `.gitignore`），台账与 `.previous` 副本保存在 `%LOCALAPPDATA%\NRFW\nrfw-trainer.deployed.json`。
- 部署成功但 GitHub 回写失败时，运行 `.\scripts\issues.ps1 sync` 仅补写未完成工单，不重复构建部署。

## 逐项关单与复发

| 维护者反馈或查证结果 | AI 操作 |
| --- | --- |
| 对应构建实机试玩通过，明确指明本项 | `.\scripts\issues.ps1 verify <N> -Confirmed -Note '<结果>'` |
| 对应构建试玩失败 | `.\scripts\issues.ps1 fail <N> -Note '<现象>'`（退回 `开发中`） |
| 旧构建、加载不明或尚未试玩 | 保持原状，必要时用 `note` 记录差异 |
| 已关闭的原问题同因复发 | `.\scripts\issues.ps1 reopen <N> -Note '<证据>'`，再认领 |
| 不同原因或新功能回归 | 新建工单，在正文与旧单评论交叉引用 |
| 重复登记 | `.\scripts\issues.ps1 duplicate <N> -DuplicateOf <原单> -Note '<摘要>'` |
| 明确放弃或停止验证 | `.\scripts\issues.ps1 cancel <N> -Confirmed -Note '<原因>'` |

`verify -Confirmed` 严格要求：处于 `待试玩`、台账与当前 EXE `ProductVersion` 一致、无待同步工单、且 `%LOCALAPPDATA%\NRFWOpenBetaTrainer\latest.log` 中存在完整且大小写敏感匹配的 `Build: <ProductVersion>` 行。自动化 `--demo` 测试不会覆盖 `latest.log`。

## 离线测试

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\workflow-worktree.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\workflow-issues.ps1
```

两套测试都在 `.tmp/` 下创建临时 Git 仓库、桩 EXE 和模拟 GitHub 接口，不会触碰真实 GitHub、桌面或 `dist/dev/`。

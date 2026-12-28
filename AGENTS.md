# 修改器发布守则

本文件适用于整个仓库。**每次发布 GitHub Release，都要在同一次任务中同步更新夸克网盘，无需用户另行提醒。** 仅构建、推送提交或保存草稿时不切换公开下载目录。用户明确指定其他发布范围时按其要求执行。

## 固定渠道与目录

- [GitHub Releases](https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest) 与 [夸克永久分享](https://pan.quark.cn/s/f2975fac53da) 使用同一份 EXE 和同一份 APK。
- 使用夸克网盘的 `恶意不息修改器_发布管理/恶意不息_OpenBeta外部修改器/`。在原共享文件夹内更新，保持永久有效、免提取码。不要删除或重建该文件夹、另建分享链接或改动 `nrfw_zh` 汉化包目录。
- 以下 `X.Y.Z` 表示当次版本号，不含前缀 `v`。公开目录只保留最新版，文件名、编号和层级保持如下格式。

```text
恶意不息_OpenBeta外部修改器/
├── 【必看】当前最新_vX.Y.Z_使用与更新说明.txt
├── NRFW_OpenBeta_Trainer_vX.Y.Z.exe
├── NRFW_OpenBeta_Companion_vX.Y.Z.apk
└── 01_使用图文指南与说明书/
    ├── 01_一图看懂使用_高清功能图解.png
    ├── 02_详细使用说明与常见问题FAQ.txt
    └── 03_更新日志_vX.Y.Z.txt
```

## 发布前

1. 核对目标提交（默认远端 `main`）、标签 `vX.Y.Z` 和两端版本。从目标提交运行 `./build.ps1`、`./build.ps1 -TestToggles`、`./build-android.ps1` 及本版相关测试，检查构建结果和 APK 签名。只选择上表中正式命名的 EXE 和 APK，不上传测试包、补丁、源码或整个 `dist/`。
2. 使用 [scripts/build_quark_stage.mjs](scripts/build_quark_stage.mjs) 生成 `dist/quark_stage_vX.Y.Z/`。脚本会清空并重建输出目录，重跑前先保存手工修订。脚本允许缺少 APK，发布前必须确认两份安装包都在。
   - 现有图解仍适用时，运行 `node scripts/build_quark_stage.mjs --version X.Y.Z --skip-guide`，保留网盘中的原图。
   - 需要更新图解时，去掉 `--skip-guide`，用 `--tab0`、`--tab1`、`--tab2` 分别传入「基础与职业」「物品栏与词条」「检测升级」截图。按模板中的图文内容配对，检查成图的页签名称、热键和版本。
3. 按实际变更校对必看说明、FAQ 和更新日志。更新使用步骤、常见问题、版本号、下载地址和本版变更，保留历史记录。将两份安装包的文件名、字节数和 SHA-256 写入必看说明、更新日志及 GitHub Release 说明。遵守 [LICENSE](LICENSE) 和 [NOTICE](NOTICE)，保留 MoonKnight（Venompool888 / venompool）署名、永久免费及禁止倒卖声明。
4. **每次发布 GitHub Release，标题和正文都必须中英文双语，英文在前，中文在后。** 标题示例为 `vX.Y.Z — English title / 中文标题`。正文先写完整英文版，再写内容一致的中文版。发布前分别核对标题和正文的语言顺序与内容完整性。

## 发布与归档

1. 用目标提交创建 GitHub Release，核对标签、说明及两个附件。正式版发布为 Latest。通过公开下载链接取回两个附件，逐个与本地 SHA-256 比对。
2. 使用 `quarkclouddrive` 技能核对永久链接与网盘目录。先在非公开位置暂存新版 EXE、APK、必看说明、FAQ、更新日志及需要更换的图解，下载回验后再切换。新版校验通过前保持旧版可下载。
3. 将新版安装包和必看说明移入原共享文件夹，确认公开可见。把旧 FAQ 和旧更新日志移入归档，再将新版 FAQ 和更新日志放入原说明书目录，避免出现同名副本。换图时先归档旧图。确认新版文件齐全后，再移走旧版安装包与必看说明。
4. 旧文件统一移到共享目录外的 `恶意不息修改器_发布管理/历史归档/v<旧版本号>/`，按原文件名平铺保存，不删除。重试时先检查现状，只补缺失步骤，避免覆盖归档或重复上传。

## 完成检查

- 重新打开 GitHub Release 公开页面，分别确认标题和正文均为英文在前、中文在后，且两种语言的内容完整一致。
- 从原永久分享链接重新打开两个目录，逐项核对上表。确认没有旧版、重名副本或测试文件，图解可见，历史归档齐全。
- 确认 GitHub 标签指向目标提交，正式版为 Latest。两端安装包的 SHA-256 必须逐个与本地一致。
- 两个渠道都验证通过后，向用户报告版本、两个下载链接、校验和归档结果。同步受阻时保留或恢复可用版本，说明已发布的渠道、具体阻塞和待补步骤，不把单端成功报告为全部完成。

---

## 日常开发与 AI 速查

- **开工先读**：[docs/ai-dev-guide.md](docs/ai-dev-guide.md)（0 秒分诊、巨型文件锚点、逆向/日志路径、命令速查）。禁止整读 5 个大文件，按锚点 grep + ≤100 行切片读取。
- **每次新增功能都必须通过下方两套单人开关回归测试**，包括仅新增界面、网页或安卓功能。与开发指南中各类任务的必跑验证合并执行，重复项只跑一次。
- **双轨版本与并行（节奏 B）**：详见 [docs/versioning-workflow.md](docs/versioning-workflow.md)。改版只用 `node scripts/bump_version.mjs <ver>`；日常自玩走 `-Dev`（`dist/dev/`），正式发布前转正版本号再走 `-Release`；多对话并行开发走 `scripts/wt.ps1` 短命 worktree（主目录固定留给 `dev` 集成与自玩）。
- **三条底线**：禁抛 C++ 异常（Zig 静态构建会栈溢出闪退）；`src/web_assets.pak` 与 `android/app/src/main/assets/{web,nrfw_assets.pak}` 为 `.gitignore` 派生构建物（构建/测试自动增量生成，改图标加 `-RebuildWeb`，发 APK 必跑 `build-android.ps1`）；PS 5.1 用 `;` 不用 `&&`/`||`，`.ps1` 加 `-ExecutionPolicy Bypass`，保留 PE 无非系统 DLL 与 MoonKnight 署名。

### DEV 目录自动整理（每次由 AI 执行，无需提醒）

- `dist/dev/` 只允许保留 `NRFW_OpenBeta_Trainer_DEV.exe` 和 `NRFW_OpenBeta_Companion_DEV.apk`。保持这两个文件的原名和位置，整理时不得覆盖、删除或为补齐缺件而擅自构建、部署。
- 每次任务开始时检查，凡涉及 DEV 构建、部署或向该目录写入文件，结束时再次检查。将其余文件和子目录全部自动移到本工作树的 `backups/dev/`，保留原修改时间，同名加后缀防止覆盖。截图、临时包和带版本号的副本不要放进 `dist/dev/`。
- 归档核对成功后，递归统计 `backups/dev/` 下的所有文件，**合计只留最新 7 个文件**。按 `LastWriteTimeUtc` 降序，同一时间按相对路径升序，每个文件单独计数（同版 EXE 和 APK 算 2 个）。从第 8 个起自动移入回收站，清理空子目录，最后复核两处目录。
- 清理前核对实际路径，禁止跟随符号链接或目录联接。仅对 `backups/dev/` 执行限额清理，严禁波及 `backups/deploy-*/`、正式发布包或夸克历史归档。遇到文件占用、路径异常或归档校验失败，保留原件并报告，暂停删旧。

### 全自动异步开发工作流（模仿 wicked-eclipse，由 AI 执行，维护者只提需求）

详见 [docs/issue-workflow.md](docs/issue-workflow.md)。

1. **开工前自动分流（不问维护者、不撞车）**：动手改代码前先查 `git status -sb`、`.\scripts\wt.ps1 list` 与 `.\scripts\issues.ps1 list`：
   - **修 Bug / 小改**：默认在 `dev` 做（若 `dev` 已有未提交无关改动或已有同分支认领的 `开发中` 工单，禁止混写，用 `.\scripts\wt.ps1 start -Kind fix -Name <slug>` 隔离）。
   - **大重构 / 双会话并行**：用 `.\scripts\wt.ps1 start -Kind feat -Name <slug>` 创建短命 worktree。
   - **紧急正式热修**：用 `.\scripts\wt.ps1 start -Kind fix -Name <slug> -Base main` 从 `main` 切出。
   - **严禁污染桌面或主仓同级目录**：所有临时 worktree 一律由 `scripts/wt.ps1 start` 创建在 `%LOCALAPPDATA%\NRFW\nrfw-openbeta-trainer-wt\` 下。
2. **短命分支防漂移**：落后 `dev` 时先跑 `.\scripts\wt.ps1 sync -Name <slug>` 追齐 `dev` 并重测；**仅在获得合并授权后**执行 `.\scripts\wt.ps1 finish -Name <slug>` 快进合并并清理。
3. **先查工单再改代码**：所有会话共用 [GitHub Issues](https://github.com/Venompool888/nrfw-openbeta-trainer/issues) 与 [工单操作说明](docs/issue-workflow.md)。用**主工作树**的 `.\scripts\issues.ps1 list -Area <area> -All` 查重，`show` 看历史；新需求 `new` 后 `start` 认领，跨工作树传 `-Worktree`。
4. **本地提交与 `ready` 交付**：提交正文专行写 `Refs #N`（多单 `Refs #12, #13`），严禁使用 `Fixes`/`Closes`/`Resolves` 等自动关单关键字。通过必跑测试并本地提交后执行 `ready` 记录已测提交 SHA。**未经维护者明确授权，不合并、不部署自玩包、不自动推送远端。**
5. **任意会话统一查账**：问到安装、进度或版本时从主工作树运行 `.\scripts\issues.ps1 overview`，区分开发中、待部署、已装、最近启动加载及待核实。断网或不一致必须说明未知。
6. **维护者明确授权本地部署时**：确认 `NRFW_OpenBeta_Trainer_DEV.exe` 未在运行（不强杀进程），从主工作树 `dev` 运行 `.\scripts\deploy-local.ps1 -Issues '<编号列表>' -Note '<一句话变更>'`（可选 `-RebuildWeb`、`-Android`）。脚本注入唯一 `buildId = trainer-<32位hex>` 至 PE `ProductVersion` 与 `%LOCALAPPDATA%\NRFWOpenBetaTrainer\latest.log` 的 `Build:` 行，并写入本机台账 `%LOCALAPPDATA%\NRFW\nrfw-trainer.deployed.json`。
7. **维护者试玩验收**：先按台账与 `latest.log` 的 `Build:` 行核实实际加载版本。对明确反馈通过的单项执行 `verify -Confirmed` 关单，失败用 `fail` 退回 `开发中`，复发用 `reopen`，回写失败用 `sync` 补写不重复部署。

### 隐私与公开仓库规范

- 源码、提交、工单、评论与附件一律按公开标准处理。严禁写入本机绝对路径、真实邮箱、SteamID、角色名、存档文件名或服务器地址。
- 提交身份使用 GitHub noreply 邮箱；推送前对全部待推补丁和提交信息跑正则隐私扫描，确认零命中：

```powershell
git log -p --format='%an <%ae>%n%B' origin/dev..HEAD |
  Select-String -Pattern '[A-Za-z]:[\\/]Users[\\/]', '\b7656119\d{10}\b', '(?<!noreply)@(?!users\.noreply\.github\.com)[\w-]+\.[a-z]{2,}'
```

- 试玩日志、截图、部署备份（`backups/`）与临时测试目录（`.tmp/`）仅留本机，不入库。

### 新功能必测：防止单人锁血、无限体力、无限专注等开关意外失效

- **开关持续生效与关闭清理** — `powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -TestToggles`
- **单人读图与会话恢复** — `powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\test-session.ps1`

功能相关代码稳定后，在两个独立进程中并行启动两套测试。测试期间继续审查改动、整理说明等不影响测试输入的工作。无需每次小改都重跑。本次任务内，已通过且输入未变的测试结果可复用。后续修改只重跑受影响的测试，涉及共用逻辑或影响范围不明时两套都重跑。

交付前分别确认两套测试退出码为 0，并简报结果。失败时修复后复测，受阻时说明原因。不得为赶进度跳过测试、削弱断言或在测试未通过时宣告完成。

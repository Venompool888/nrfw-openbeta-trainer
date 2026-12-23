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
- **双轨版本与并行（节奏 B）**：详见 [docs/versioning-workflow.md](docs/versioning-workflow.md)。改版只用 `node scripts/bump_version.mjs <ver>`；日常自玩走 `-Dev`（`dist/dev/`），正式发布前转正版本号再走 `-Release`；多对话并行开发走 `scripts/wt.ps1` 独立 worktree（主目录只留 `dev` 集成与自玩）。
- **三条底线**：禁抛 C++ 异常（Zig 静态构建会栈溢出闪退）；`src/web_assets.pak` 与 `android/app/src/main/assets/{web,nrfw_assets.pak}` 为 `.gitignore` 派生构建物（构建/测试自动增量生成，改图标加 `-RebuildWeb`，发 APK 必跑 `build-android.ps1`）；PS 5.1 用 `;` 不用 `&&`/`||`，`.ps1` 加 `-ExecutionPolicy Bypass`，保留 PE 无非系统 DLL 与 MoonKnight 署名。
- **完结即备份推送（远端 `dev`）**：每次开发任务改动完成并**通过全部必跑测试**后，无需用户另行提醒，自动在当前分支执行：① 检查 `git status` 与差异，确认不含临时文件、截图、日志、私钥或 `.gitignore` 派生构建物；② 规范撰写提交信息并执行 `git commit`；③ 推送到 GitHub 远端同名分支（在 `dev` 分支上即 `git push origin dev`；在独立 worktree 分支上即推送对应分支，不要强推 `git push --force`）。**未通过测试、存在冲突或用户明确要求暂不提交/推送时停止并说明原因。** 此备份推送不动 `main` 分支、标签、GitHub Release 或夸克网盘公开目录；交付时报告提交哈希与远端分支链接。

### 新功能必测：防止单人锁血、无限体力、无限专注等开关意外失效

- **开关持续生效与关闭清理** — `powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -TestToggles`
- **单人读图与会话恢复** — `powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\test-session.ps1`

功能相关代码稳定后，在两个独立进程中并行启动两套测试。测试期间继续审查改动、整理说明等不影响测试输入的工作。无需每次小改都重跑。本次任务内，已通过且输入未变的测试结果可复用。后续修改只重跑受影响的测试，涉及共用逻辑或影响范围不明时两套都重跑。

交付前分别确认两套测试退出码为 0，并简报结果。失败时修复后复测，受阻时说明原因。不得为赶进度跳过测试、削弱断言或在测试未通过时宣告完成。

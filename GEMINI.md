# Gemini 在 nrfw-openbeta-trainer 的工作规则

先阅读并遵守 [AGENTS.md](AGENTS.md) 与 [docs/ai-dev-guide.md](docs/ai-dev-guide.md)。

- 保持**双轨分支**：`dev` 为日常集成与自玩主干，`main` 专供正式发布（GitHub Release + 夸克网盘同步）与热修。
- 任何对话开工前先查主工作树的 `scripts/issues.ps1 overview`（及 `git status -sb`、`scripts/wt.ps1 list`）。按 [工单与验收](docs/issue-workflow.md) 查重、认领、登记已测提交和逐项回填反馈。
- 临时 worktree 一律由 `scripts/wt.ps1 start` 建在 `%LOCALAPPDATA%\NRFW\nrfw-openbeta-trainer-wt\` 下，禁止污染桌面或主仓同级目录。
- 提交正文专行写 `Refs #编号`，禁用自动关单关键字；**未经维护者明确授权不合并、不部署自玩包、不自动推送远端**。
- 仅在维护者明确授权部署时，由主工作树 `dev` 运行 `scripts/deploy-local.ps1`（先确认 `NRFW_OpenBeta_Trainer_DEV.exe` 未在运行，不强杀进程）。
- 提交、工单与文档严格遵守公开仓库隐私规则，不写本机绝对路径、真实邮箱、SteamID 或存档名。

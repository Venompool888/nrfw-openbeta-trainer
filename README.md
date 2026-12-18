# NRFW Open Beta External Trainer / 恶意不息 Open Beta 外部修改器 (`v0.2.3`)

A standalone, zero-dependency, pure-external Windows desktop trainer for **No Rest for the Wicked — Open Beta** (Unity 6 / IL2CPP / Photon Quantum), with automatic **Chinese / English** OS language detection and instant 1-click live UI switching.

适用于 **《恶意不息》（No Rest for the Wicked）Open Beta** 的纯外部单文件 Windows 桌面修改器，支持**自动识别系统语言（中文 / English）与界面一键实时切换**。

---

## Quick Overview (English)

- **True Single-File `.exe` (Zero Dependencies)**: All 2,232 embedded Open Beta item icons, 25 class crests, authentic painterly UI kit sprites, and default update endpoints live inside a single standalone `NRFW_OpenBeta_Trainer.exe` (only standard Windows system DLLs — no DLL injection, no game-folder modifications).
- **Bilingual Auto-Detect & Live Switch (`中文 / EN`)**: Automatically opens in Chinese on Chinese Windows and **English** on non-Chinese Windows, with a 1-click **`EN` / `中文`** toggle button in the top bar (preference persisted to `%LOCALAPPDATA%\NRFWOpenBetaTrainer\updater_config.json`).
- **Tab 1 — Core & Classes**:
  - Real-time 20Hz painterly **HP / Stamina / Focus** bars.
  - Global hotkeys (**F1–F5**, avoiding F8/F9): **Lock HP**, **Lock Stamina**, **Infinite Focus**, **Invincible / Prevent Death**, **Invisibility** — all cleanly restored on toggle-off or exit.
  - **Level Editor (1–60)** + **24-Class Insights Editor (0–60,000)** with real class crests and batch actions.
- **Tab 2 — Visual Inventory & Affixes**:
  - Game-authentic 5-column visual inventory grid with 6 hand-painted category tabs, real item icons, rarity frames, equipped badges, **click-to-edit inline quantity popover** (for stackables; non-stackable gear safely guarded), and **Gold / Gloamseed** currency editing.
  - **2,244-Item In-Place Spawner / Transformer** (search by English/Chinese name, category, weapon type, or set; equipped cross-category safety guard) + **1,010-Affix Search & Editor** (up to 6 affixes, Tier 1–10, Exalt 0–3, 1-click Max Exalt, instant live stats recalculation).
- **Tab 3 — Updates**:
  - Dual-channel updates (**GitHub Releases** worldwide + **Quark Drive** for China mainland, with automatic GitHub Releases API fallback) and **F9 Hot-Reload** for the companion Chinese patch (`nrfw_zh`).

### Download Links

| Package | International (GitHub Releases) | China Mainland (Quark Drive · No Passcode) |
| --- | --- | --- |
| **Open Beta Trainer (`NRFW_OpenBeta_Trainer.exe`)** | [GitHub Latest Release](https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest) | [夸克网盘永久链接](https://pan.quark.cn/s/1815c6081126) |
| **Companion Chinese Patch (`nrfw_zh`)** | [GitHub Latest Release](https://github.com/Venompool888/nrfw-zh/releases/latest) | [夸克网盘永久链接](https://pan.quark.cn/s/41f4b68413eb) |

---

## 中文说明

### 核心特点

- **真正单文件 `.exe` · 开箱即用**：所有图标资源与默认更新源配置均内置于单个 `NRFW_OpenBeta_Trainer.exe` 中，**无需附带任何配置文件或第三方 DLL**，拷贝即运行。
- **自动识别系统语言 + 一键切换中/英文 (`中文 / EN`)**：中文系统默认中文，非中文系统自动显示全英文界面；点击顶栏 `EN` / `中文` 按钮可零重启实时切换并自动记住偏好。
- **纯外部进程内存安全架构**：仅使用标准 Windows API（`OpenProcess` / `ReadProcessMemory` / `WriteProcessMemory`），**不注入 DLL、不创建远程线程、不篡改游戏安装目录**。
- **零外部运行库依赖**：Zig C++20 静态编译，仅依赖 Windows 系统 DLL，无 `libstdc++` / `libgcc` / `winpthread` / `vcruntime` 外部依赖。
- **游戏原版暗黑手绘视觉风格**：内置官方 Open Beta UI 套件、**2,232 个物品实景图标**与 **25 个职业徽章**（通过 Windows 原生 WIC + `AlphaBlend` + 256 项有界 LRU 缓存渲染），高 DPI 自适应（支持 100%–250% 缩放），闲置 CPU 占用 `< 1%`。
- **双帧同步与安全还原**：后台自适应内存引擎同时同步 Quantum **Verified + Predicted** 帧；关闭保护开关或退出修改器时自动恢复游戏原始标记。
- **完全兼容汉化补丁（`nrfw_zh`）**：全局热键使用 `F1–F5` 避让 `F8/F9`，并支持一键 **F9 零重启热重载汉化** 与游戏运行中词库 JSON 实时热更新。

### 功能总览

#### 1. 基础与职业页签 (`Core & Classes`)
| 模块 | 功能 | 说明 |
| --- | --- | --- |
| 顶部状态栏 | 连接状态 / PID / 语言切换 / 窗口置顶 | 自动检测并附加 `NoRestForTheWicked.exe`，支持 `EN/中文` 一键切换与置顶显示 |
| 实时状态 | 原版手绘 HP / 体力 / 专注条 | 20Hz 实时监控当前值与上限 |
| 实时保护开关 | `F1` 实时锁血 / `F2` 实时锁体力 / `F3` 无限专注 / `F4` 无敌防死 / `F5` 隐身模式 | 关闭开关或退出修改器时自动恢复游戏原始标记 |
| 角色等级编辑 | 等级修改（1–60） | 实时显示当前等级与经验，支持输入目标等级或 `-1` / `+1` / `+5` / `设为 60` |
| 职业洞察编辑 | 当前装备职业快捷栏 + 全部 24 职业完整列表 | 含实景职业徽章，上限 `60000`，支持单项修改、`全部职业 +10000 洞察`、`解锁全部职业发现` |

#### 2. 物品栏与词条页签 (`Inventory & Affixes`)
| 模块 | 功能 | 说明 |
| --- | --- | --- |
| 原版风格可视化物品栏 | 6 大手绘分类标签 + 5 列实景图标网格 | 顶部手绘分类图标配金色光环选中效果；每格显示真实物品图标、稀有度手绘底纹、已装备角标与数量；支持按名称或词条搜索背包并修改 **金币 / 坩埚货币** |
| | **点击格子快捷改数量浮层** | 点击任意可堆叠物品格子即弹出内联浮动数量条，输入数字回车（或点 `×10` / `×99`）即时生效；装备/工具类自动防误堆叠 |
| 物品详情与快捷属性 | 大图预览 + 一键属性编辑 | 右上角显示选中物品大图预览与详情，支持一键修改等级（1–40）、稀有度（白/蓝/紫/金）、数量、满耐久、解锁 3 个额外宝石槽 |
| 刷装备 / 物品替换 | 内置 **2,244** 项 Open Beta 全量物品库 | 带实景缩略图，按中/英文名、武器类型、职业或套装关键词及分类筛选，原地安全替换选中背包槽位并触发即时属性重算（已装备槽位自动拦截跨类型替换） |
| 装备词条搜索与编辑 | 内置 **1,010** 条词条库 + 最多 6 条词条 | 按属性关键词（如 `暴击`/`生命`/`攻击`/`crit`/`health`）及类型搜索（中英文均已去重标注版本/来源），支持添加、替换、移除、清空、自定义阶级（1–10）与升华（0–3）、一键 `全满级升华` 并立即写入重算 |

#### 3. 检测升级页签 (`Updates`)
- **单文件内置默认更新源**：已内置 `https://nrfw-openbeta-update.venompool.fun`（无需外部配置文件）；若主更新源不可达，自动回退至 **GitHub Releases API** 探测最新版本；自定义配置自动保存至 `%LOCALAPPDATA%\NRFWOpenBetaTrainer\updater_config.json`。
- **双通道下载**：修改器与汉化包均提供 **夸克网盘(国内)** 与 **GitHub(海外)** 一键跳转（直链模式支持 SHA-256 校验与自动替换）。
- **F9 零重启热重载汉化**：不抢占游戏焦点直接向运行中的游戏发送 `F9` 热重载指令并验证 `nrfw_zh_patch.log` 刷新结果；直链模式下词库 `runtime_patch_delta.json` 支持游戏运行中实时热更新。

## Build From Source / 从源码构建

Requirements: Windows x64 + [Zig 0.17.1](https://ziglang.org/) (`zig` in `PATH` or `%LOCALAPPDATA%\Programs\zig\`) + Node.js (only when regenerating the item catalog or repacking icons).

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

Outputs `dist\NRFW_OpenBeta_Trainer.exe` and automatically audits the PE import table to guarantee zero third-party runtime DLLs.

## Self-Hosted Update Backend (Cloudflare Worker)

`cloudflare-worker/` (packaged in `dist/nrfw-update-worker.zip`) provides the ready-to-deploy Cloudflare Worker source, R2/KV/Quark+GitHub manifest templates, `scripts/publish-release.ps1`, and deployment guide [cloudflare-worker/README-部署说明.md](cloudflare-worker/README-部署说明.md).

## Safety Notes / 免责与提示

- Intended for single-player / offline save testing and experimentation; back up your character and realm saves before editing progression or gear.
- If the inventory or class screen is open during external edits, close and reopen the panel (or switch tabs) to refresh Unity UI tooltips/icons; simulation stats recalculate automatically on the next tick.

## License

MIT License

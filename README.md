# 恶意不息 Open Beta 外部修改器 / NRFW Open Beta Trainer (`v0.2.2`)

适用于 **《恶意不息》（No Rest for the Wicked）Open Beta**（Unity 6 / IL2CPP / Photon Quantum）的纯外部单文件 Windows 桌面修改器。

## 下载方式（国内 / 海外双通道）

| 资源 | 国内推荐（夸克网盘 · 永久免提取码） | 海外推荐（GitHub Releases） |
| --- | --- | --- |
| **Open Beta 外部修改器 (`NRFW_OpenBeta_Trainer.exe`)** | [夸克网盘永久链接](https://pan.quark.cn/s/1815c6081126) | [GitHub Latest Release](https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest) |
| **配套 Open Beta 汉化优化包 (`nrfw_zh`)** | [夸克网盘永久链接](https://pan.quark.cn/s/8fa2911ac20e) | [GitHub Latest Release](https://github.com/Venompool888/nrfw-zh/releases/latest) |

> 建议收藏永久夸克网盘链接，后续新版直接在同一分享目录内更新，无需重新找链接。

## 核心特点

- **真正单文件 `.exe` · 开箱即用**：所有图标资源与默认更新源配置均内置于单个 `NRFW_OpenBeta_Trainer.exe` 中，**无需附带任何配置文件或第三方 DLL**，拷贝即运行。
- **纯外部进程内存安全架构**：仅使用标准 Windows API（`OpenProcess` / `ReadProcessMemory` / `WriteProcessMemory`），**不注入 DLL、不创建远程线程、不篡改游戏安装目录**。
- **零外部运行库依赖**：Zig C++20 静态编译，仅依赖 Windows 系统 DLL，无 `libstdc++` / `libgcc` / `winpthread` / `vcruntime` 外部依赖。
- **游戏原版暗黑手绘视觉风格**：内置官方 Open Beta UI 套件、**2,232 个物品实景图标**与 **25 个职业徽章**（通过 Windows 原生 WIC + `AlphaBlend` + 256 项有界 LRU 缓存渲染），高 DPI 自适应（支持 100%–250% 缩放），闲置 CPU 占用 `< 1%`。
- **双帧同步与安全还原**：后台自适应内存引擎同时同步 Quantum **Verified + Predicted** 帧；关闭保护开关或退出修改器时自动恢复游戏原始标记。
- **完全兼容汉化补丁（`nrfw_zh`）**：全局热键使用 `F1–F5` 避让 `F8/F9`，并支持一键 **F9 零重启热重载汉化** 与游戏运行中词库 JSON 实时热更新。

## 功能总览

### 1. 基础与职业页签
| 模块 | 功能 | 说明 |
| --- | --- | --- |
| 顶部状态栏 | 连接状态 / PID / 窗口置顶 | 自动检测并附加 `NoRestForTheWicked.exe`，支持重连与置顶显示 |
| 实时状态 | 原版手绘 HP / 体力 / 专注条 | 20Hz 实时监控当前值与上限 |
| 实时保护开关 | `F1` 实时锁血 | 锁定生命值并维持满血 |
| | `F2` 实时锁体力 | 锁定体力并维持满体力 |
| | `F3` 无限专注 | 锁定专注值并维持满专注 |
| | `F4` 无敌防死 | 开启防死与无敌状态 |
| | `F5` 隐身模式 | 开启隐身（敌人忽略玩家） |
| 角色等级编辑 | 等级修改（1–60） | 实时显示当前等级与经验，支持输入目标等级或 `-1` / `+1` / `+5` / `设为 60` |
| 职业洞察编辑 | 当前装备职业快捷栏 | 带实景职业徽章显示当前职业中英文名与 `当前/累计` 洞察（上限 `60000`），支持 `设为` / `+1000` / `+10000` / `设满` |
| | 全部 24 职业完整列表 | 覆盖 Open Beta 全部 6 大阵营 24 个可玩职业（含实景职业徽章），支持单项修改、`全部职业 +10000 洞察`、`解锁全部职业发现` |

### 2. 物品栏与词条页签（游戏风格 5 列图标网格 + 纯外部实时修改）
| 模块 | 功能 | 说明 |
| --- | --- | --- |
| 原版风格可视化物品栏 | 6 大手绘分类标签 + 5 列实景图标网格 | 顶部手绘分类图标配金色光环选中效果（全部 / 装备 / 食物 / 消耗 / 材料 / 杂物）；每格显示真实物品图标、稀有度手绘底纹、已装备角标与数量；支持按名称或词条搜索背包并修改 **金币 / 坩埚货币** |
| | **点击格子快捷改数量浮层** | 点击任意可堆叠物品格子即弹出内联浮动数量条，输入数字回车（或点 `×10` / `×99`）即时生效；装备/工具类自动防误堆叠 |
| 物品详情与快捷属性 | 大图预览 + 一键属性编辑 | 右上角显示选中物品大图预览与详情，支持一键修改等级（1–40）、稀有度（白/蓝/紫/金）、数量、满耐久、解锁 3 个额外宝石槽 |
| 刷装备 / 物品替换 | 内置 **2,244** 项 Open Beta 全量物品库 | 带实景缩略图，按中/英文名、武器类型、职业或套装关键词及分类筛选，原地安全替换选中背包槽位并触发即时属性重算（已装备槽位自动拦截跨类型替换） |
| 装备词条搜索与编辑 | 内置 **1,010** 条词条库 + 最多 6 条词条 | 按属性关键词（如 `暴击`/`生命`/`攻击`/`专注`/`吸血`/`护甲`）及类型搜索（自动标注 `新版`/`旧版`/来源无重名歧义），支持添加、替换、移除、清空、自定义阶级（1–10）与升华（0–3）、一键 `全满级升华` 并立即写入重算 |

### 3. 检测升级页签（国内夸克网盘 + 海外 GitHub Release · F9 热重载）
- **单文件内置默认更新源**：已内置 `https://nrfw-openbeta-update.venompool.fun`（无需外部配置文件）；若主更新源不可达，自动回退至 **GitHub Releases API** 探测最新版本；自定义配置自动保存至 `%LOCALAPPDATA%\NRFWOpenBetaTrainer\updater_config.json`。
- **修改器升级**：一键探测新版本，提供 **夸克网盘(国内)** 与 **GitHub(海外)** 双下载通道（直链模式亦支持 SHA-256 校验后自动替换并重启）。
- **汉化包升级 & F9 零重启热重载**：
  - 自动识别游戏目录及本地 `nrfw_zh` 版本（优先读取 `version.dll` 的 PE `VS_VERSION_INFO` 版本资源，回退本地记录与 SHA-256 指纹）。
  - 提供 **夸克网盘(国内)** 与 **GitHub(海外)** 双下载通道；直链模式下词库 `runtime_patch_delta.json` 支持**游戏运行中零重启实时热更新**并自动发送 `F9` 刷新游戏内文本（未安装汉化时弹窗二次确认，仅升级 `version.dll` 时提示先关闭游戏）。
  - **一键「F9 热重载汉化」**：不抢占游戏焦点直接向运行中的游戏发送 `F9` 热重载指令，并检查 `nrfw_zh_patch.log` 确认刷新结果。

## 快速上手

1. 通过上方**夸克网盘（国内）**或 **GitHub Releases（海外）**下载单个 `NRFW_OpenBeta_Trainer.exe` 到任意目录（**无需放到游戏目录**）。
2. 启动《恶意不息》Open Beta 并进入游戏世界，双击运行 `NRFW_OpenBeta_Trainer.exe`（若游戏以管理员权限启动，请同样右键以管理员身份运行修改器）。
3. 顶部显示绿色 `已连接 · PID · V+P` 后即可使用全部功能与 `F1–F5` 全局热键。

## 从源码构建

环境要求：Windows x64 + [Zig 0.17.1](https://ziglang.org/)（将 `zig` 加入 `PATH` 或安装至 `%LOCALAPPDATA%\Programs\zig\`）+ Node.js（仅在需要重新打包图标资源或重新生成物品目录时使用）。

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

构建完成后产出 `dist\NRFW_OpenBeta_Trainer.exe`，脚本会自动审计 PE 导入表确认零第三方运行库依赖。

## 自建更新源（Cloudflare Worker）

`cloudflare-worker/`（以及打包好的 `dist/nrfw-update-worker.zip`）包含完整的 Cloudflare Worker 后端源码、R2/KV/夸克+GitHub 清单模板、`scripts/publish-release.ps1` 一键哈希清单生成脚本，以及详细的中文部署指南 [cloudflare-worker/README-部署说明.md](cloudflare-worker/README-部署说明.md)（含国内直连自定义域名绑定说明）。

## 目录结构

```text
OpenBetaTrainer/
├── build.ps1                      # Zig 0.17.1 一键构建脚本（含 PE 导入表零依赖审计）
├── README.md                      # 项目说明
├── cloudflare-worker/             # Cloudflare Worker 更新后端源码与中文部署文档
├── scripts/
│   ├── generate_catalog.mjs       # 从 Open Beta 数据集生成内置物品与词条目录
│   └── pack_assets.mjs            # 打包 Open Beta UI 套件、物品图标与职业徽章为 NPAK
├── docs/
│   ├── quantum-memory-spec.md     # Open Beta Quantum & IL2CPP 外部内存规范
│   ├── item-spawner-spec.md       # 装备/物品替换与词条编辑器外部内存规范
│   └── ui-kit-inventory.md        # UI 套件与图标资源清单
├── src/
│   ├── trainer_api.hpp            # 引擎与界面之间的线程安全接口
│   ├── memory_engine.hpp/.cpp     # 自适应外部内存引擎（Verified + Predicted 双帧同步）
│   ├── il2cpp_resolver.hpp/.cpp   # 无硬编码 RVA 的 IL2CPP / Quantum 动态地址解析
│   ├── item_catalog.hpp/.cpp      # 内置 2,244 物品 + 1,010 词条 UTF-16 目录
│   ├── updater_api.hpp/.cpp       # WinHTTP + BCrypt SHA-256 + PE 版本、GitHub 回退与 F9 热重载
│   ├── asset_manifest.hpp/.cpp    # NPAK 嵌入式资源索引表
│   ├── asset_loader.hpp/.cpp      # Windows 原生 WIC + AlphaBlend 256 项 LRU 图标缓存
│   ├── class_catalog.hpp          # Open Beta 24 个可玩职业目录
│   ├── theme.hpp                  # 暗黑手绘配色与零分配 GDI / DWM 工具
│   ├── ui_main.cpp                # Win32 三页签高 DPI 原生桌面界面
│   ├── app.manifest               # Per-Monitor V2 DPI & Common Controls v6 清单
│   └── app.rc                     # Win32 资源脚本（嵌入 manifest、版本信息与 nrfw_assets.pak）
└── dist/
    ├── NRFW_OpenBeta_Trainer.exe  # 构建产出的单文件独立修改器
    ├── nrfw-update-worker.zip     # Cloudflare Worker 一键部署压缩包
    └── 使用说明.txt               # 中文玩家快速上手说明
```

## 安全与免责声明

- 仅建议在单人 / 离线存档测试与体验使用，修改等级、洞察、装备或词条前建议先备份角色与国度存档。
- **游戏内界面刷新提示**：
  - **背包替换与词条修改**：底层属性在下一帧自动重算；若修改时正打开着背包界面，关闭并重开背包（或移开鼠标再悬停）即可刷新图标与文字提示。已装备槽位请先卸下再跨类型替换。
  - **职业洞察**：上限 `60000`；若修改时已打开职业面板，关闭重开或切换职业标签即可刷新。
  - **角色等级**：改级后自动重算属性；HUD 经验条文字在下次获取经验或切换菜单后刷新。

## License

MIT License

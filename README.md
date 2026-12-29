# NRFW Open Beta External Trainer / 恶意不息 Open Beta 外部修改器 (`v0.4.7`)

> **⚠️ 版权与防倒卖严正声明 / COPYRIGHT & ANTI-RESALE NOTICE**
>
> - **原创作者 / Original Author**: **MoonKnight (`Venompool888` / `venompool`)**
> - **★ 允许免费传播与非商业二次开发（须完整保留原作者 `MoonKnight / Venompool888` 署名并保持同等免费无偿）。严禁任何形式的盈利、倒卖、收费整合打包及去除作者署名！若您花钱买到本工具，请立刻申请退款并举报倒卖商！**
> - **★ 100% FREEWARE · Non-commercial sharing & forks permitted ONLY with full author attribution & free terms · NO MONETIZATION / NO RESALE / NO ATTRIBUTION REMOVAL. If you paid for this tool, demand a refund immediately!**
> - **许可协议 / License**: Non-Commercial Attribution License（非商业署名许可协议，保留所有权利，详见 [LICENSE](LICENSE) 与 [NOTICE](NOTICE)）。未经作者明确书面授权，严禁使用人工或 AI 工具移除、篡改作者署名与免费声明。
> - **官方免费下载渠道**: [GitHub Releases](https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest) · [夸克网盘（永久免提取码）](https://pan.quark.cn/s/f2975fac53da) · [百度网盘](https://pan.baidu.com/s/1Lumh8FP1W9fK_2gofd68bA?pwd=3068)（提取码 `3068`）

A standalone, zero-dependency, pure-external Windows desktop trainer for **No Rest for the Wicked — Open Beta** (Unity 6 / IL2CPP / Photon Quantum), with automatic **Chinese / English** OS language detection and instant 1-click live UI switching.

适用于 **《恶意不息》（No Rest for the Wicked）Open Beta** 的纯外部单文件 Windows 桌面修改器，支持**自动识别系统语言（中文 / English）与界面一键实时切换**。

---

> **[v0.4.7](https://github.com/Venompool888/nrfw-openbeta-trainer/releases/tag/v0.4.7) · Gear Forge 2.0 and solo one-hit kill fix** — In a local solo realm, open **Core → Extras → Instagib** or press **Numpad 6** with Num Lock on. In-game testing on build 37081 confirmed that one-hit kills work and normal damage returns when you switch them off. Disable Instagib before scripted boss fights.
>
> Gear Forge 2.0 adds class and weapon filters, tool enchants and previews for a fifth or sixth affix on eligible gear. This release also improves toggle recovery after fast travel and prevents gathering multipliers from stacking across reloads. Back up your save before editing. Install the matching Android APK and reconnect, or refresh the web app.
>
> **[v0.4.7](https://github.com/Venompool888/nrfw-openbeta-trainer/releases/tag/v0.4.7) · 装备工坊 2.0 与单人一击必杀修复** — 在本地单人王国打开**核心与职业 → 扩展 · Num → 秒杀(单人慎用)**，或开启 Num Lock 后按**小键盘 6**。已在游戏 37081 版实测，开启后秒杀生效，关闭后伤害恢复正常。剧情首领战前建议关闭。
>
> 装备工坊 2.0 支持按职业和武器类型筛选、给采集工具附魔，并可在符合条件的装备上预览第五、第六条词条。本版还改善了低语传送后的开关恢复，修复了读图后重复叠加采集倍率的问题。修改前请备份存档。安卓伴侣请安装同版本 APK 并重新连接，网页端请刷新。

> **v0.4.6 · Windows update fix** — The trainer now waits until the update file is ready before closing. If an older version closes without reopening, download the [latest release](https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest) and run the new EXE manually once.
>
> **v0.4.6 · 修复 Windows 更新后未重启** — 从 v0.4.6 起，修改器会等新文件准备好再退出。旧版点「更新并重启」后若没有重新打开，请手动下载[最新版](https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest)并运行一次新版 EXE。

> **v0.4.5 · Steam 27657695 / game 37081** — F7 supports local solo realms on 37081, 37072 and 36880. The Scribe Table now includes the Lantern recipe. [Offline checks](docs/build-37081.md) cover all nine F7 locations and the updated catalogs. In-game transactions and saves on 37081 remain unverified.
>
> **v0.4.5 · Steam 27657695 / 游戏 37081** — F7 支持 37081、37072 和 36880 的本地单人王国，抄写台新增提灯配方。[离线核对](docs/build-37081.md)覆盖 F7 的九处费用判断和新版数据目录。37081 的游戏内交易和存档结果仍待验证。

## Quick Overview (English)

- **True Single-File `.exe` (Zero Dependencies)**: All 2,234 embedded Open Beta item icons, 25 class crests, authentic painterly UI kit sprites, 235 shortcut `InstanceGuid` entries (182 fixed world shortcuts across 56 zone bounds), device-aware LAN Web UIs, multi-res **Cerim Whisper** icon, and permanent update links live inside a single standalone `NRFW_OpenBeta_Trainer_v0.4.7.exe` (only standard Windows system DLLs — pure external with a W^X simulation bridge, zero DLL injection, zero remote threads, and zero game-folder modifications).
- **Updated for Open Beta Build `27544212` (`36880`) (`v0.3.9`)**: Re-aligned all shifted `Quantum._globals_` / `WeatherSystemState` offsets (`WeatherState`, `PersistentClock`, `PlagueState`, `ItemsPendingStatsUpdate`, `RealmDifficultyLevel`, fishing/trait flags) and relocated all F7 free-upgrade sites (splitting Danos into two single-qword atomic patches, 9 sites total with widened 32-bit recovery journal), plus the new 5-tab UI, 6×4 class badge grid, Finley dashboard, Isola Sacra world map, experimental co-op local hero controls, exit recovery hardening (#11), and shortcut radar fixes (#14).
- **Attach Reliability, UAC Handoff & Built-In Diagnostics (`v0.3.8+`)**: Automatically acquires `SeDebugPrivilege` when elevated, scans all candidate PIDs (skipping exited zombies), detects stripped handles / Win32 access errors directly in the status pill, cleanly hands off from an existing non-admin window when relaunched as Administrator (fixing the single-instance UAC bounce-back trap), and provides 1-click **Restart as Admin** and **Copy Diagnostics** buttons on the Updates tab.
- **Real-Time LAN / VPN Web & Android Companion App (`v0.3.7+`)**: Remote control is **strictly OFF by default** on every launch. Enable it manually from the top-bar **`LAN`** button to spin up a zero-dependency WinSock2 HTTP/SSE server on an **OS-assigned dynamic port** with **mDNS (`_nrfw-trainer._tcp.local.`)** auto-discovery, optional 4-digit pairing PIN, **LAN/VPN adapter selector + multi-IP QR pairing**, and built-in **Windows Firewall UAC allow/remove** buttons. Includes both a **PC Web UI (`/pc/`)** matching the desktop trainer and a **Material Design 3 Mobile Web UI (`/mobile/`)**, plus the native Kotlin **`NRFW_OpenBeta_Companion_v0.4.7.apk`** (Cerim Whisper Adaptive Icon, bundled icons, punch-hole cutout safe areas).
- **Single-Instance Guard**: Prevents running two trainer processes simultaneously (cross-UAC aware via named kernel mutex + UIPI-safe window activation, with automatic non-admin -> Admin elevation takeover) to avoid memory bridge, flag-restore, and hotkey conflicts.
- **Bilingual Auto-Detect & Live Switch (`中文 / EN`)**: Automatically opens in Chinese on Chinese Windows and **English** on non-Chinese Windows, with a 1-click **`EN` / `中文`** toggle button in the top bar (preference persisted to `%LOCALAPPDATA%\NRFWOpenBetaTrainer\updater_config.json`).
- **Tab 1 — Core**:
  - XP and Insight rates run from 1.00× to 10.00× in 0.05× steps. Gathering uses whole-number multipliers in solo play.
  - Real-time 20Hz painterly **HP / Stamina / Focus** bars.
  - Global hotkeys (**F1–F6**, avoiding F8/F9): **Lock HP**, **Lock Stamina**, **Infinite Focus**, **Invincible / Prevent Death**, **Invisibility**, **Infinite Durability**. After a crash or forced exit, each simulation frame releases the flags set by this trainer on its next update. If paused, cleanup runs when simulation resumes. Refills stop immediately. Previously restored HP, stamina, focus and durability remain available for normal use. **Infinite Durability (F6)** continuously keeps equipped gear, tools, torches, fishing rods, and damaged bag items at max durability so all active `*ScalesWithDurability` affixes stay at maximum bonus (items already broken at `0` durability before enabling F6 may need to be unequipped and re-equipped to refresh modifiers).
  - **[F7 · Free gear upgrades, enchants, gem insertion and Danos projects](docs/free-upgrades.md)** works in local solo realms only. Version 0.4.5 supports `37081`, `37072` and `36880`. Wait for F7 to turn on before opening the vendor menu. Gem insertion still uses the selected gem. Level limits, project requirements, construction time and shop prices stay in effect. Turn F7 off and reopen the menu to restore normal costs.
  - **Level Editor (1–60)** + **Cerim Core Currency Editor (0–99,999)** + **24-Class Insights Editor (0–60,000)** with real class crests and batch actions.
- **Tab 2 — World & Nav**
  - **v0.4.4 map hotfix** aligns the player, Whispers and Finley with the Isola Sacra terrain on Windows, web and Android. Update both apps and reopen any browser tabs. Black Trench retains its separate map.
  - View Finley locations and Whisper points on the Isola Sacra map. Vendor restocking, clock and weather controls require a local solo realm.
  - Version 0.4.5 adds **Snow** and **Heavy Rain** to World & Nav. Heavy Rain has no thunder. Choose **Storm** for lightning and strong wind. Turn automatic weather back on to let the game control the forecast.
- **Tab 3 — Items & Bag**
  - Worn shows the active equipment slots. Gear lists unequipped items, including spare copies of a worn item.
  - Select gear to save a preset or forge the selected item. Grant creates the base item with the preset level and rarity. Re-select the target after switching characters or replacing an item.
  - Game-authentic 5-column visual inventory grid with 6 hand-painted category tabs, real item icons, rarity frames, equipped badges, **click-to-edit inline quantity popover** (for stackables; non-stackable gear safely guarded), and native **Gold / Silver / Copper (`1G = 100S = 10,000C`) + Gloamseed** currency editing (with `+10G` / `+100G` quick buttons and in-game HUD refresh).
  - **2,246-Item Native Grant & In-Place Spawner**: Grant any item directly into your bag using the game's own `InventoryAPI::CreateInto` logic (auto-stacks, allocates new slots, rolls native stats/affixes, triggers in-game loot toasts, and drops overflow at your feet in local solo play only), or transform an existing slot in place + **1,071-Affix Search & Editor** (including 128 retired traits for identification; up to 6 affixes with `4 non-purple + 2 purple` Potential guardrails, Tier 1–10, Exalt 0–3, 1-click Max Exalt, instant live stats recalculation).
  - **Open Beta Potential System Editor**: Dedicated controls for **Gem Sockets** (`1–4` White / `0–3` Enchanted / `+0–3` Unique Extra), **Fusion Links** (`0–2`, White non-offhand Potential gear requiring `sockets >= links * 2`), and **Stored Potential** (`0–999`), with capability-aware guardrails (Pipes forced White-only for Build `27503322` safety; Rings/Quivers capped at Magic).
  - **1-Click Scribe Table Recipe Unlock (`950` entries in the 37081 catalog)** shows live progress and skips recipes already learned. The trainer processes up to 64 recipes per frame and refreshes the Scribe Table without showing a notification for each entry.
  - **Keyboard Shortcuts**: `Ctrl+F` focuses the catalog/affix search box (`Shift+Ctrl+F` focuses bag search), `Esc` clears search text or closes the quantity popover, and `Up`/`Down` navigate search results directly from the search box.
- **Shortcuts and Radar (Tab 2)**
  - Real-time proximity scanner (active only while viewing the Radar view; paused automatically when away or minimized) detecting nearby **kick-down ladders/ropes, drawbridges, one-way shortcut doors, gate/bridge/elevator levers, trapdoors, key doors, and turnable push-cog cranks** with live Hero `(X, Y, Z)` + zone name, exact distance, 8-way compass direction, height delta (`ΔY`), and live **Closed / Open / Reusable / Locked** state badges.
  - Built-in bilingual catalog covering **182 physical Open Beta shortcuts** (`235` runtime `InstanceGuid`s across all zones & multi-state puzzle swaps) with Core-Only, Closed-Only, Type, Radius (`20m / 50m / 100m / All Loaded`), and `Ctrl+F` keyword filters.
  - Opening, closing, repairing and resetting mechanisms require a local solo realm. Radar remains available in co-op.
  - **Open** leaves an open shortcut alone. Double-click, `Enter` and **Open Nearest Closed** also open only. **Close** restores supported mechanisms. Cranks have separate **Turn** and **Reset** actions.
  - **Recover a stuck gate** by loading the affected area, showing all states, selecting the gate and choosing **Open** or **Repair**. The radar checks the linked platform even after reloading the realm. Select the gate again after changing realms or characters. Wait for moving parts to stop before retrying. Four pre-opened puzzle variants have no reversible actuator, so Close is unavailable.
  - Desktop, web and Android use the same controls. The host rechecks the live target and linked states in the verified frame before calling `TriggerEntity` or `UntriggerEntity` through SimBridge v9. Back up the realm before changing persistent shortcuts.
- **Tab 4 — Forge**
  - Press **Ctrl+4** for the native Windows editor, or select **Forge** on a gear item in Inventory. The tab works without WebView2 or a running LAN service. The optional browser editor remains available at `/forge/`.
  - Select **Gathering tools** to enchant a pickaxe, shovel, woodcutter’s axe or fishing rod. Start with **Add affix** even on a Common tool. Fishing rods support up to Magic rarity.
  - **Add affix** also works when all four regular slots are full. On eligible gear, choose a Plagued buff, class trait or curse to add a fifth or sixth affix. The picker previews any rarity increase or empty socket used. Each socket shares a slot with a regular affix. Socketed gems stay in place. If the item has fusion links, change its rarity manually first.
  - **Fixed equipment** can be Common, Magic, Plagued or Unique. Existing items keep their actual rarity. On fixed weapons, shields and rings, switch to **Free mode** to add, replace or remove extra affixes. Innate effects count toward the six-affix limit and stay locked. Sockets and automatic fusion are independent. On a new item, editing the affix list applies the displayed tiers and exaltation values, including those on innate effects.
  - Pick worn gear, a bag item or **New**. Check the level-scaled armor preview, current durability and effects before applying. Hover over **T** or **+** to preview the available tiers and exaltation stacks. Click to cycle them. The game calculates each roll from its tier and scaling curve. **Saved** stores local desktop designs separately from browser presets.
- **Tab 5 — Updates**:
  - Checks **GitHub Releases API** directly; displays the **Update (GitHub)** button **only when GitHub is reachable** (clicking it opens the latest GitHub Release page).
  - Always displays & provides 1-click access to the permanent **Quark Drive** links (`https://pan.quark.cn/s/f2975fac53da` & `https://pan.quark.cn/s/41f4b68413eb`) plus **F9 Hot-Reload** for the companion Chinese patch (`nrfw_zh`).

### Download Links

The filenames below match this source revision. Check the download page for the latest published version.

下表文件名对应当前源码，已发布的版本以下载页为准。

| Package | GitHub Releases | Quark Drive · 免提取码 | Baidu Netdisk · 永久链接 |
| --- | --- | --- | --- |
| **Open Beta Trainer (`NRFW_OpenBeta_Trainer_v0.4.7.exe`)** | [GitHub Latest Release](https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest) | [夸克网盘永久链接](https://pan.quark.cn/s/f2975fac53da) | [百度网盘](https://pan.baidu.com/s/1Lumh8FP1W9fK_2gofd68bA?pwd=3068)（提取码 `3068`） |
| **Android Companion App (`NRFW_OpenBeta_Companion_v0.4.7.apk`)** | [GitHub Latest Release](https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest) | [夸克网盘永久链接](https://pan.quark.cn/s/f2975fac53da) | [百度网盘](https://pan.baidu.com/s/1Lumh8FP1W9fK_2gofd68bA?pwd=3068)（提取码 `3068`） |
| **Companion Chinese Patch (`nrfw_zh`)** | [GitHub Latest Release](https://github.com/Venompool888/nrfw-zh/releases/latest) | [夸克网盘永久链接](https://pan.quark.cn/s/41f4b68413eb) | [百度网盘](https://pan.baidu.com/s/1saW6_cbAy3s7u5jBrmXj7w?pwd=d2zg)（提取码 `d2zg`） |

### Linux (Steam / Proton)

Community-tested on CachyOS with Proton-cachyos-11 and trainer v0.4.6. Not officially supported. The phone/web companion has not been tested on Linux.

1. Save the trainer `.exe` to a folder with no spaces in its path, such as `/home/YOU/nrfw/`.
2. In Steam, open the game's **Properties → General → Launch Options** and paste the following, replacing `YOU` and the version number as needed:

   ```
   PROTON_REMOTE_DEBUG_CMD="/home/YOU/nrfw/NRFW_OpenBeta_Trainer_v0.4.6.exe" PRESSURE_VESSEL_FILESYSTEMS_RW="/home/YOU/nrfw" %command%
   ```

3. Start the game from Steam. The trainer opens alongside it and attaches automatically. Borderless or windowed mode makes it easier to switch between them.

**Updating:** download the new `.exe` manually and change the filename in Launch Options. The built-in updater relies on PowerShell and may not work under Proton.

---

## Mobile App & Web Companion Connection Guide / 手机 App 与网页版连接教程

> **Recommended / 推荐网络环境**：**Please connect your PC and phone to the same Wi-Fi or same LAN (local area network)** — PC on Ethernet + phone on the same router's Wi-Fi works seamlessly.  
> **请将电脑与手机连接到同一 Wi-Fi 或同一局域网下使用**（电脑插网线 + 手机连接同一路由器 Wi-Fi 同属一个局域网）。

### English Steps
1. **Enable Remote Control on PC (OFF by default on every launch)**:
   - Open `NRFW_OpenBeta_Trainer_v0.4.7.exe` and click **`LAN`** in the top bar (or Tab 5 → `LAN Companion`).
   - **First-time Firewall Setup**: Click **`Allow Firewall (UAC)`** to add program-based inbound rules for TCP and mDNS (`UDP 5353`) across Private/Domain/Public profiles (works with dynamic ports & VPN adapters; click **`Remove Rule`** anytime to undo).
   - Click **`Start`** — port `0` automatically picks a free dynamic port; optionally set/clear the 4-digit pairing PIN.
2. **Connect from Your Phone or Another PC (Choose Any)**:
   - **Android Companion App (Recommended — Auto Discovery)**: Install `NRFW_OpenBeta_Companion_v0.4.7.apk` (bundled icons, Material 3 × Dark Painterly UI, Cerim Whisper Adaptive Icon). Open it on the **same Wi-Fi / LAN** → it automatically discovers your PC via **mDNS (`_nrfw-trainer._tcp.local.`)** → tap **Connect**.
   - **QR Code / Zero-Install Web**: Scan the QR code from the PC panel using the Android App (**Scan QR**) or your phone camera/browser. The server automatically detects mobile vs desktop and opens `/mobile/` (Material 3 touch UI) or `/pc/` (desktop UI).
   - **VPN Mesh (Tailscale / ZeroTier / WireGuard)**: Select the `[VPN]` adapter in the PC LAN panel dropdown and scan the QR code (encodes primary + alternate IPs `&ips=...` for automatic fastest-IP failover), or enter `VPN IP + Dynamic Port + PIN` manually.
3. **Troubleshooting**:
   - Disable **AP Isolation / Guest Wi-Fi** on your router so devices on the same Wi-Fi can reach each other.
   - If the phone finds the PC via mDNS but cannot connect, click **`Allow Firewall (UAC)`** in the PC LAN panel.
   - For security, remote control always resets to **OFF** when you restart the trainer.

### 中文步骤
1. **电脑端开启远程服务（默认严格关闭，每次重启需手动开启）**：
   - 运行 `NRFW_OpenBeta_Trainer_v0.4.7.exe`，点击顶栏 **`网页`** 按钮（或在「升级与伴侣」页签点击 **`手机/网页伴侣`**）。
   - **首次放行防火墙**：点击 **`申请放行防火墙 (UAC)`**，一键为当前 `.exe` 添加 **TCP 入站**与 **mDNS（UDP 5353）入站**规则（覆盖 `Private / Domain / Public` 配置文件，动态端口与 VPN 网卡均有效；随时可点 **`移除放行规则`** 撤销）。
   - 点击 **`启动服务`**：端口留 `0` 由系统自动分配空闲动态端口，可按需设置或清空 4 位配对 PIN 码。
2. **手机 / 其他设备连接（三种方式任选其一）**：
   - **方式 A — 安卓伴侣 App 自动发现（推荐）**：安装 `NRFW_OpenBeta_Companion_v0.4.7.apk`（内置完整 2,234 物品实景图标、低语 Adaptive Icon、挖孔/状态栏安全区适配）。保持与电脑**同一 Wi-Fi / 同一局域网**打开 App → 通过 **mDNS（`_nrfw-trainer._tcp.local.`）** 自动发现电脑 → 点击 **连接**。
   - **方式 B — 二维码扫码 / 免安装网页版**：用安卓 App 的 **扫码配对** 或手机相机/浏览器扫描电脑端二维码。网页版自动识别设备类型并跳转至 **Material 3 手机版 (`/mobile/`)** 或 **桌面版 (`/pc/`)**。
   - **方式 C — VPN 组网（Tailscale / ZeroTier / WireGuard）**：在电脑面板的网卡下拉框切换到 **`[VPN]`** 地址后重新扫码（二维码内含主备多 IP，手机自动探测最快可达线路），或手动填写 `VPN IP + 动态端口 + PIN`。
3. **常见问题排查**：
   - 若手机搜不到电脑，请确认双方在**同一 Wi-Fi / 同一局域网**下，且路由器未开启 **AP 隔离 / 访客网络**；也可直接用二维码配对。
   - 若能发现电脑但无法连上，请在电脑端点击 **`申请放行防火墙 (UAC)`**，或检查第三方安全软件是否拦截了局域网入站。

---

## 中文说明

### 核心特点

- **真正单文件 `.exe` · 开箱即用**：所有图标资源、182 处全地图固定捷径双语索引（235 个运行时 `InstanceGuid`）、双端局域网网页、官方「低语」多分辨率图标与夸克/GitHub 永久更新地址均内置于单个 `NRFW_OpenBeta_Trainer_v0.4.7.exe` 中，**无需附带任何配置文件或第三方 DLL**，拷贝即运行。
- **适配 Open Beta Build `27544212` (`36880`) (`v0.3.9`)**：全面校准位移的 `Quantum._globals_` / `WeatherSystemState` 偏移，重定位并拆分加固 `F7` 免费升级/附魔/达诺斯 9 处单字原子点位（32 位恢复日志）；同步带来 5 页签视觉改版、6×4 职业徽章网格、芬利仪表盘与圣地岛大地图、实验性联机、`#11` 退出清理加固与 `#14` 捷径修复。
- **进程附加加固、管理员平滑接管与一键诊断 (`v0.3.8+`)**：提权后自动启用 `SeDebugPrivilege`，完整遍历多进程 PID（跳过僵尸进程），顶栏状态胶囊实时区分「权限被拒 / 句柄被拦截 / 进程快照失败」，修复单实例下“以管理员运行却被弹回旧普通窗口”的陷阱，并在「升级与伴侣」页签提供一键**「以管理员重启」**与**「复制诊断信息」**按钮。
- **手机 App 与局域网/VPN 实时网页版 (`v0.3.7+`)**：远程服务默认严格关闭，手动开启后采用**系统动态随机端口 + mDNS（`_nrfw-trainer._tcp.local.`）自动发现**、可选 4 位 PIN 码、**LAN/VPN 网卡选择与多 IP 二维码**、内置 **Windows 防火墙 UAC 一键放行/移除**；提供还原桌面风格的 PC 网页版、融合 Material 3 质感的手机网页版，以及内置全量图标与低语 Adaptive Icon 的安卓伴侣 App。
- **防多开保护 / Single-Instance Guard**：内置跨 UAC 权限单实例互斥锁与跨 UIPI 窗口唤醒机制，自动禁止同时运行两个修改器进程（若以管理员权限启动且已有普通权限窗口，会自动关闭旧窗口并由真正的管理员实例平滑接管），避免双份内存桥接与热键冲突。
- **兼容新版 `GameAssembly.dll`**：`il2cpp_image_get_class` 与 `il2cpp_domain_get_assemblies` 指令序列在 Build `27544212` (`36880`) 上动态解析全部 Quantum 偏移。
- **自动识别系统语言 + 一键切换中/英文 (`中文 / EN`)**：中文系统默认中文，非中文系统自动显示全英文界面；点击顶栏 `EN` / `中文` 按钮可零重启实时切换并自动记住偏好。
- **纯外部进程内存安全架构（W^X 模拟桥）**：基于标准 Windows API（`OpenProcess` / `ReadProcessMemory` / `WriteProcessMemory`，以及用于实时保护和原生操作的 W^X 远程模拟桥 `VirtualAllocEx` / `VirtualProtectEx`，严格分离 `PAGE_EXECUTE_READ` 代码页与 `PAGE_READWRITE` 通信页），**不注入 DLL、不创建远程线程（无 `CreateRemoteThread`）、不篡改游戏安装目录**。
- **零外部运行库依赖**：Zig C++20 静态编译，仅依赖 Windows 系统 DLL，无 `libstdc++` / `libgcc` / `winpthread` / `vcruntime` 外部依赖。
- **游戏原版暗黑手绘视觉风格**：内置官方 Open Beta UI 套件、**2,234 个物品实景图标**与 **25 个职业徽章**（通过 Windows 原生 WIC + `AlphaBlend` + 256 项有界 LRU 缓存渲染），高 DPI 自适应（支持 100%–250% 缩放），闲置 CPU 占用 `< 1%`。
- **双帧同步与安全还原**：`F1–F5` 分别记录 Quantum **Verified** 和 **Predicted** 帧里由本次修改器设置的标记。关掉开关、正常退出、崩溃或强制结束进程后，各帧在下次更新时解除这些标记。游戏暂停时，恢复模拟后生效。`F1–F3` 和 `F6` 停止补充后，已有的血量、体力、专注和耐久按游戏规则继续消耗。
- **完全兼容汉化补丁（`nrfw_zh`）**：全局热键使用 `F1–F7` 避让 `F8/F9`，并支持一键 **F9 零重启热重载汉化** 与游戏运行中词库 JSON 实时热更新。

### 功能总览

#### 1. 核心与职业页签 (`Core`)

在「核心与职业」打开「倍率调节」。经验、职业洞察支持 1.00× 至 10.00×，每档 0.05×。采集掉落为 1 至 10 的整数倍，默认限单人王国。调回 1× 可恢复原倍率。

| 模块 | 功能 | 说明 |
| --- | --- | --- |
| 顶部状态栏 | 连接状态 / PID / 语言切换 / 窗口置顶 | 自动检测并附加 `NoRestForTheWicked.exe`，支持 `EN/中文` 一键切换与置顶显示 |
| 一击必杀 | `Num 6` 切换「扩展 · Num」中的秒杀 | 仅限适配版本的本地单人王国，护盾、免疫和防死机制仍然生效。剧情首领战前建议关闭。 |
| [免费升级与建造](docs/free-upgrades.md) | `F7` 装备升级、附魔、宝石镶嵌与达诺斯建造免费 | 限本地单人王国。本版支持 `37081`、`37072` 和 `36880`。等 F7 提示已开启再打开商人菜单。镶嵌仍需所选宝石。装备等级上限、项目条件、施工时间和商店价格不变。关闭后重新打开菜单恢复原费用。 |
| 实时状态 | 原版手绘 HP / 体力 / 专注条 | 20Hz 实时监控当前值与上限 |
| 实时保护开关 | `F1` 实时锁血 / `F2` 实时锁体力 / `F3` 无限专注 / `F4` 无敌防死 / `F5` 隐身模式 / `F6` 无限耐久 | `F6` 实时将已装备装备、工具、火把、鱼竿及背包内受损物品保持满耐久，使所有 `*ScalesWithDurability` 词条始终保持最高加成（开启 `F6` 前已归 `0` 损坏的物品如需恢复词条加成请卸下重装） |
| 角色等级与塞利姆核心 | 等级修改（1–60）与核心货币（0–99,999） | 实时显示当前等级、经验与未花费塞利姆核心，支持手动输入或等级（`-1` / `+1` / `+5` / `设为 60`）与核心（`-1` / `+1` / `+5` / `+10`）（双帧写入，重开核心界面刷新显示，联机存档另待核对） |
| 职业洞察编辑 | 当前装备职业快捷栏 + 6 列 × 4 行职业徽章 | 按游戏中的阵营顺序排列。未发现的徽章呈灰色，职业名下显示当前洞察（1–99 橙红色，100 起浅蓝色，0 或无数据时留空）。点击徽章或用方向键选择编辑目标，金圈标出选择，右侧显示对应立绘、发现状态和当前／累计洞察。单项上限 `60000`，支持 `全部职业 +10000 洞察` 和 `解锁全部职业发现` |

#### 2. 世界与导航页签 (`World & Nav`)

「世界与导航」支持黑沟渠地图。圣地岛使用 Open Beta 底图，隐藏尚未开放区域的完整地形，保留原有标记坐标。

**v0.4.4 地图热修复** 修正电脑、网页和安卓端圣地岛地图上玩家、低语和芬利标记的偏移。请同步更新电脑端与安卓伴侣，重新打开网页。黑沟渠继续使用独立地图。

在圣地岛地图上查看芬利和低语点。图鉴会列出候选位置，实际位置以当前王国读取结果为准。商人补货、调整时间和天气仅限本地单人王国。

v0.4.5 在「世界与导航」加入了**雪天**和**暴雨**。暴雨不带雷电，想要雷电和强风可选「雷暴」。电脑端点击「固定天气」可恢复动态天气，网页或安卓伴侣点击「自动」即可恢复。

#### 3. 物品与背包页签 (`Items & Bag`)

「物品与背包」新增「全身」。当前主副手、护甲、戒指和六个工具槽按穿戴位置显示。已装备的物品从「装备」页隐藏，同款备用件仍可选。

选择一件装备后可以保存预设。「锻造选中」修改所选装备，「生成新件」按预设的等级和稀有度创建基础物品。切换角色或替换物品后，请重新选择目标。

| 模块 | 功能 | 说明 |
| --- | --- | --- |
| 原版风格可视化物品栏 | 6 大手绘分类标签 + 5 列实景图标网格 | 顶部手绘分类图标配金色光环选中效果；每格显示真实物品图标、稀有度手绘底纹、已装备角标与数量；支持按名称或词条搜索背包，并通过原生游戏逻辑修改 **金/银/铜金钱（含 `+10金` / `+100金` 快捷按钮）与坩埚货币** |
| | **点击格子快捷改数量浮层** | 点击任意可堆叠物品格子即弹出内联浮动数量条，输入数字回车（或点 `×10` / `×99`）即时生效；装备/工具类自动防误堆叠 |
| 物品详情与潜能编辑 | 大图预览 + 双行属性/潜能编辑 | 上行一键修改等级（常规强化上限 34 级）、稀有度（白/蓝/紫/金）、数量与满耐久；下行直接编辑 **潜能宝石槽（白装 1–4 孔 / 附魔 0–3 孔 / 独特外孔 0–3）、融合链（0–2，白装非副手且 `孔位≥链×2`）与已存潜能（0–999）**，并按游戏规则自动拦截不合法组合 |
| 刷装备 · 凭空添加 / 原地替换 | 内置 **2,246** 项 Open Beta 全量物品库（**2,234** 个内嵌图标） | 支持**直接凭空添加到背包**（调用游戏原生 `InventoryAPI::CreateInto` 逻辑，自动堆叠/开新格/触发拾取提示，本地单人满包时溢出物品掉在脚下，联机只请求入包；烟斗自动锁定普通白品质防止断言崩溃，戒指/箭袋最高魔法蓝品质）；亦支持原地安全替换选中槽位并触发即时属性重算 |
| 装备词条搜索与编辑 | 本版收录 **1,071** 条词条（含 128 条已退役职业词条）+ 最多 6 条词条 | 按属性关键词（如 `暴击`/`生命`/`攻击`/`crit`/`health`）及类型搜索（支持 `Ctrl+F` 快捷搜索、`Esc` 清空、上下方向键选结果），支持添加、替换、移除、清空、自定义阶级（1–10）与升华（0–3）、一键 `全满级升华` 并遵循潜能孔数校验（非紫词条+孔位≤4，允许 4 常规+2 紫顶配）立即写入重算 |
| 抄写台配方全解锁 | 本版按 `37081` 配置收录 **950** 项配方，含提灯 | 底部实时显示已学数量。每帧最多处理 64 项，跳过已学配方并刷新抄写台，不逐项弹窗。 |

##### 世界与导航中的捷径与雷达 (`Radar`)
| 模块 | 功能 | 说明 |
| --- | --- | --- |
| 实时捷径雷达 | 距离 / 8 向方位 / 高度差 (`ΔY`) + 实时开关状态 | 仅在切入本页签且窗口未最小化时以 ~5Hz 扫描周围 **踢落梯子/绳索、吊桥、单向捷径门、闸门/桥梁/升降梯拉杆、活板门、钥匙门与转动舵轮**；内置 Open Beta 全图 **182 处物理捷径（235 个 `InstanceGuid`）** 中英文地标描述与 56 个区域坐标框 |
| 多维筛选与搜索 | 核心捷径 / 未开启 / 类型 / 半径 (`20m–全图`) / `Ctrl+F` 搜索 | 默认开启「仅核心捷径」并保留「包含已开启」状态，便于实时观察捷径由「未开启」切换为「已开启」。使用 `↑/↓` 切换，按 `Enter` 或双击可开启选中项 |
| 开启与关闭（本地单人） | 桌面、网页和 Android 均提供独立按钮 | 「开启」和「开启最近未开捷径」不会反向关闭已开的通道。「关闭/还原」可复位支持还原的机关。舵轮使用「转动」和「复位」。没有可逆机关的剧情捷径无法关闭。 |
| 修复卡住的捷径（本地单人） | 读档后仍可按平台或门的实际位置修复 | 先备份王国存档。进入受影响区域，选择「包含已开启」，找到对应拉杆，点击「开启捷径」或「修复捷径」。等待机关停止移动后刷新确认。目标卸载、切换王国或更换角色后，请重新选中捷径。 |

#### 4. 装备工坊页签 (`Forge`)

按 **Ctrl+4** 打开原生工坊，或在背包选中装备后点「工坊精修」。桌面工坊无需 WebView2，也不会自动启动局域网服务。浏览器版仍可通过 `/forge/` 访问。

- 在「原版规则」和「深度自由」之间切换。常规强化上限为 34 级。可按职业、武器类型筛选图鉴。替换武器模板前，请在游戏里卸下武器。
- 在「采集工具」中选择镐、铲、樵夫斧或钓竿。普通品质的工具可直接点「添加词条」。钓竿最高为魔法品质。
- 已有四条常规词条时，点「添加词条」选择瘟疫增益、职业特质或诅咒。支持瘟疫（紫）品质的装备最多可加到六条。常规词条与宝石孔共用四格，候选列表会提示需要提升的品质和要收回的空孔。已镶嵌的宝石会保留。已有融合链接时，请先在「基础」页手动调整品质。
- 固定模板也有白、蓝、紫、金四种品质。编辑背包装备时保留实物品质。固定模板的武器、盾牌和戒指可切到**深度自由**，添加、替换或删除额外词条。固有词条保留在内，总计最多六条，宝石孔和自动融合单独计算。新锻造时如果改动了词条列表，固有词条也会采用预览中的阶级和升华值。

从「穿戴」「背包」选择已有装备，或点「新锻造」浏览图鉴。中间显示按装备等级计算的护甲预览、当前耐久和附魔效果。点词条可替换，点 **T** 调整阶级，点 **+** 调整升华。悬停可预览各档数值。游戏按词条曲线计算效果，例如「猪鼻子大师的斗篷」的暴击伤害词条未升华时，T3 为 13%，T4 为 14%。核对装备后再点「应用修改」或「锻造新装备」。桌面预设保存在本机，与浏览器预设分开。

#### 5. 升级与伴侣页签 (`Updates`)
- **直连 GitHub Releases 检测 + 条件显示更新按钮**：启动时自动探测 GitHub Releases API，**仅当 GitHub 可连通时显示「更新 (GitHub)」按钮**，点击直接在浏览器打开最新 Release 页面；无多余中转服务器依赖。
- **永久保留夸克网盘更新地址**：界面固定展示并可一键打开修改器（`https://pan.quark.cn/s/f2975fac53da`）与汉化包（`https://pan.quark.cn/s/41f4b68413eb`）永久免提取码夸克网盘地址，任何网络环境均能获取最新版本。
- **F9 零重启热重载汉化**：不抢占游戏焦点直接向运行中的游戏发送 `F9` 热重载指令并验证 `nrfw_zh_patch.log` 刷新结果；游戏目录与语言偏好保存在 `%LOCALAPPDATA%\NRFWOpenBetaTrainer\updater_config.json`。

## 实验性联机 / Experimental co-op

**0.3.9 测试版已在双人共享王国验证本机读取，联机修改效果仍在测试。** F1 的满血回读只反映本机。队友能否看见恢复、重算后能否保留均未证实，详见[回血同步与离线重算](docs/multiplayer.md#回血在何时能被队友看见)。把配套的 Windows 程序和安卓伴侣一起更新，浏览器重新加载页面。操作前，请在状态栏核对实验性联机标识和本人的 P 编号。

- F1 持续按本人当前上限补满生命，F4 独立控制无敌与防死。F2、F3、F5 和 F6 分别对应锁体力、无限专注、AI 不选定本人和持续修复本人耐久。省略号表示尚未在本机确认。
- 等级、核心、职业、金钱、坩埚货币、个人背包和配方沿用原功能。联机添加物品只请求放进本人背包，请预留空位。装备预设会核对原会话、物品引用和 GUID。收到请求后仍需在游戏里核对结果。
- 可查看芬利、地图、捷径雷达、时间、天气和战斗面板。即使共享王国只剩自己，F7、小键盘额外开关、商人补货、时间和天气修改、机关操作仍限本地单人。
- “本机预测 +3 帧”表示本机预测帧比确认帧领先 3 帧。这个数字不代表网络延迟或队友状态。“成员变化中”表示本机两帧的成员列表暂时不同。
- 其他玩家的客户端独立模拟。回滚、不同步、仇恨转移和重连后数值丢失仍可能发生。使用可丢弃的测试角色，避免在重要的共享王国试用。详见[每项实测范围与限制](docs/multiplayer.md)。

Experimental co-op supports F1–F6 and personal editing for the identified local player in co-op. F7, extra toggles, restocking, time and weather edits, and world triggers require a local solo realm. Install the matching desktop and companion builds and reload the web client. Live testing covered read-only observations on one client in a two-player shared realm. Edits were tested with local fixtures. Peer agreement, combat outcomes and persistence after reconnect remain unverified. See [multiplayer verification](docs/multiplayer.md).

## Build From Source / 从源码构建

Requirements: Windows x64 + [Zig 0.17.1](https://ziglang.org/) (`zig` in `PATH` or `%LOCALAPPDATA%\Programs\zig\`) + Node.js (only when regenerating the item catalog or repacking icons).

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

Outputs `dist\NRFW_OpenBeta_Trainer_v<version>.exe` (currently `NRFW_OpenBeta_Trainer_v0.4.7.exe`) and automatically audits the PE import table to guarantee zero third-party runtime DLLs.

Run `powershell -ExecutionPolicy Bypass -File .\build.ps1 -TestToggles` to exercise the F1–F6 lifecycle in isolated test processes. This test works without the game and leaves the desktop build untouched.

Run `powershell -ExecutionPolicy Bypass -File .\build.ps1 -TestShortcuts` for the isolated radar, native bridge, Win32 selection, LAN handler and web client tests. The shortcut client test requires Node.js. You can combine the switch with `-TestToggles -TestUpgradeCosts`.

Run `.\build.ps1 -TestClassGrid` to check the 24 desktop class buttons, per-class Insight values, embedded artwork, keyboard navigation and layout across window sizes and DPI settings using demo data.

The LAN API accepts `POST /api/shortcuts/trigger` with a nonzero signed `instanceGuid` and an optional `action` of `open` (default) or `close`. Return the radar row's `worldId`, `entityIndex` and `entityVersion` with each action. The host rejects stale selections even if the same gate appears in another realm. Requests without `worldId` use the world active when the request is queued. Clients use `POST /api/shortcuts/close` for Close so an older host cannot interpret it as Open. Check `canOpen` and `canClose` before enabling controls. A successful POST acknowledges queueing. The next snapshot or vitals event carries the result.

To build the Android Companion APK (`dist\NRFW_OpenBeta_Companion_v0.4.7.apk`):

```powershell
powershell -ExecutionPolicy Bypass -File .\build-android.ps1
```

## Safety Notes / 免责与提示

- Use disposable test characters and realms. Back up local saves before editing progression or gear. A local backup cannot guarantee recovery of shared progress.
- If the inventory or class screen is open during external edits, close and reopen the panel (or switch tabs) to refresh Unity UI tooltips/icons; simulation stats recalculate automatically on the next tick.

## License / 许可协议

**Non-Commercial Attribution License (Freeware)** — **允许免费传播与非商业二次开发（须保留完整署名并保持同等免费无偿）；严禁任何形式的盈利、倒卖、收费打包及去除作者署名。**

Copyright (c) 2026 **MoonKnight (`Venompool888` / `venompool`)**. All Rights Reserved.
See [LICENSE](LICENSE) and [NOTICE](NOTICE) for full terms. This license applies from this commit and all subsequent versions forward.

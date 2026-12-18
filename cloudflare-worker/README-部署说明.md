# 恶意不息 Open Beta 修改器 & 汉化包 — Cloudflare Worker 更新服务部署说明

本目录（及打包文件 `nrfw-update-worker.zip`）是给《恶意不息 (No Rest for the Wicked)》Open Beta 外部修改器内置的**「探测修改器升级」**与**「探测汉化包升级」**功能配套的 Cloudflare Worker 后端。

支持 **两种更新模式**（每个通道 `trainer` / `zh_patch` 可独立配置、随时切换）：
1. **`"mode": "external_link"`（推荐：国内夸克网盘 + 海外 GitHub Release 双通道）**：
   - 修改器从本 Worker 秒级拉取最新版本清单（若 Worker 不可达，客户端自动回退至 GitHub Releases API 探测！）；
   - 国内玩家点击 **「夸克网盘(国内)」** 直达永久免密分享页，海外玩家点击 **「GitHub(海外)」** 直达 GitHub Release；
   - **零大文件流量成本、1 分钟即可上线**。
2. **`"mode": "direct"`（R2 直连一键全自动升级）**：
   - 修改器通过 WinHTTP 直接从本 Worker 下载新文件，使用系统原生 BCrypt 进行 **SHA-256 完整性校验** 后自动替换：
   - **修改器通道 (`trainer`)**：校验通过 + 验证 PE 头 -> 自动拉起临时替换脚本 -> 当前进程退出 -> 原子替换 `.exe` 并自动重启新版本。
   - **汉化包通道 (`zh_patch`)**：自动探测游戏目录与 `version.dll` PE 版本号；若仅词库 `runtime_patch_delta.json` 更新，**支持游戏运行中零重启热更新并自动发送 F9 实时生效**；若涉及 `version.dll` 更新则安全提醒先关闭游戏，旧文件自动备份 `.bak` 并在异常时自动回滚。

---

## 永久官方分发地址（v0.2.3 已内置）

- **主更新清单 Worker**：`https://nrfw-openbeta-update.venompool.fun`
- **修改器（国内夸克网盘，永久免密）**：`https://pan.quark.cn/s/1815c6081126`
- **修改器（海外 GitHub Release）**：`https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest`
- **汉化包（国内夸克网盘，永久免密）**：`https://pan.quark.cn/s/41f4b68413eb`
- **汉化包（海外 GitHub Release）**：`https://github.com/Venompool888/nrfw-zh/releases/latest`

---

## ⚠️ 重要：中国大陆访问必须绑定「自定义域名」

> **切勿在正式发布时使用 Cloudflare 默认分配的 `*.workers.dev` 或 `*.r2.dev` 域名！**
> `workers.dev` 与 `r2.dev` 在中国大陆地区大概率无法直连或存在严重 DNS 污染。

**正确做法（免费且极稳）：**
1. 准备一个已托管在 Cloudflare DNS 上的自定义域名（任意二级域名均可，例如 `update.your-domain.com`）。
2. 在 Cloudflare 控制台打开本 Worker -> **Settings（设置）** -> **Domains & Routes（域和路由）** -> 点击 **Add（添加）** -> 选择 **Custom Domain（自定义域）** -> 输入自定义域名 -> 确认。
   - Cloudflare 会自动配置 DNS 记录并签发免费 HTTPS 证书，中国大陆用户可直接通过 HTTPS 访问。

---

## 目录结构

```text
cloudflare-worker/
├── package.json                         # Wrangler CLI 配置
├── wrangler.toml                        # Worker 路由 / R2 / KV / 环境变量配置
├── src/
│   └── index.js                         # Worker 核心代码（零第三方依赖，支持直接粘贴部署）
├── manifest.production.json             # 线上 R2 可直接上传的 v0.2.3 / v0.2.9 生产清单
├── manifest.quark-github.example.json   # 国内夸克网盘 + 海外 GitHub Release 双通道模板
├── manifest.example.json                # R2 直连一键升级 (direct) 清单模板
├── scripts/
│   └── publish-release.ps1              # PowerShell 一键算 SHA-256、生成 manifest.json 并上传 R2
└── README-部署说明.md                   # 本说明文档
```

### Worker API 接口一览

| 路径 | 方法 | 说明 |
|---|---|---|
| `/` 或 `/health` | `GET` / `HEAD` | 健康检查，返回当前 R2 / KV / GitHub 代理绑定状态 |
| `/manifest.json` 或 `/api/v1/manifest` | `GET` / `HEAD` | 返回更新清单 JSON。优先级：**R2 `manifest.json` > KV `manifest.json` > `src/index.js` 内置 `DEFAULT_MANIFEST`** |
| `/files/<文件名>` | `GET` / `HEAD` | 流式下载发布文件（如 `NRFW_OpenBeta_Trainer.exe`、`version.dll`、`runtime_patch_delta.json`）。优先级：**R2 存储桶 > `GITHUB_RELEASE_BASE` 代理** |

---

## 快速部署指南（3 种方案任选其一）

### 方案 A（推荐）：Worker + 夸克网盘(国内) + GitHub Release(海外)

1. 部署 Worker 后，可直接将 `manifest.production.json` 上传到 R2 存储桶作为 `manifest.json`：
   ```powershell
   npx wrangler r2 object put "nrfw-openbeta-releases/manifest.json" --file ".\manifest.production.json" --content-type "application/json; charset=utf-8" --remote
   ```
2. 或不启用 R2，直接在 Cloudflare Dashboard -> Worker -> **Edit code** 粘贴 `src/index.js` 并修改顶部 `DEFAULT_MANIFEST` 保存部署即可！

### 方案 B：Cloudflare Worker + R2 存储桶（支持一键自动下载升级）

R2 免费额度每月包含 **10 GB 存储 + 100 万次写入 + 1000 万次读取，且出站流量永久免费（$0 Egress）**：

```powershell
# 1. 解压 nrfw-update-worker.zip 并进入目录
cd cloudflare-worker

# 2. 安装 wrangler 并登录 Cloudflare 账号
npm install
npx wrangler login

# 3. 创建 R2 存储桶
npx wrangler r2 bucket create nrfw-openbeta-releases

# 4. 打开 wrangler.toml，取消 [[r2_buckets]] 与 routes(自定义域名) 的注释并保存

# 5. 部署 Worker
npx wrangler deploy

# 6. 使用脚本自动计算 SHA-256、生成 manifest.json 并上传到 R2
.\scripts\publish-release.ps1 `
    -TrainerVersion "0.2.3" `
    -TrainerExe "..\dist\NRFW_OpenBeta_Trainer.exe" `
    -ZhVersion "0.2.9" `
    -ZhDir "D:\path\to\NRFW_OpenBeta_ZH_Standalone" `
    -UploadToR2 -BucketName "nrfw-openbeta-releases"
```

### 方案 C：Worker + GitHub Release 中转代理（免 R2 支持一键自动升级）

在 `wrangler.toml` 的 `[vars]` 下取消注释并填写：
```toml
GITHUB_RELEASE_BASE = "https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest/download"
```
当客户端请求 `/files/NRFW_OpenBeta_Trainer.exe` 时，Worker 会通过你的自定义域名边缘流式代理返回文件。

---

## 客户端配置（内置单文件配置，无需外置 JSON）

修改器已将默认配置直接**内嵌到单文件 `NRFW_OpenBeta_Trainer.exe` 中**（默认指向 `https://nrfw-openbeta-update.venompool.fun`），玩家仅需下载单个 `.exe` 即可开箱即用，无需同目录放置 `updater_config.json`！

配置读取优先级：
1. 若用户手动在 `.exe` 同目录放置了 `updater_config.json`，优先读取；
2. 若用户在界面「检测升级」卡片保存了自定义域名或游戏目录，自动写入 `%LOCALAPPDATA%\NRFWOpenBetaTrainer\updater_config.json`（保持 `.exe` 目录干净无杂项文件）；
3. 默认使用内置配置，且当主 Worker 不可达时自动回退至 GitHub Releases API 探测！

---

## 常见问题

- **Q：修改器如何判断玩家当前装的是哪个版本的汉化包？**
  - A：按以下优先级自动识别：
    1. 直接读取游戏根目录 `version.dll` 内嵌的 Windows PE `VS_VERSION_INFO`（`ProductVersion` / `FileVersion`）；
    2. 读取本地记录文件 `nrfw_zh_version.json`；
    3. 计算本地 `version.dll` 与 `runtime_patch_delta.json` 的 SHA-256 与已知版本指纹比对。
- **Q：同时填写 `mode: "direct"`、`externalUrl` 和 `githubUrl` 会怎样？**
  - A：客户端优先支持一键自动下载与 SHA-256 / PE 版本校验替换，同时依然保留国内夸克网盘与海外 GitHub Release 按钮作为备用下载通道。
- **Q：更新清单 JSON 缓存多久生效？**
  - A：默认 `MANIFEST_CACHE_SECONDS = 60`（60 秒），上传新 `manifest.json` 后最多等待 1 分钟所有玩家即可探测到新版本。

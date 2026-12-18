# 恶意不息 Open Beta 修改器 & 汉化包 — Cloudflare Worker 更新服务部署说明

本目录（及打包文件 `nrfw-update-worker.zip`）是给《恶意不息 (No Rest for the Wicked)》Open Beta 外部修改器内置的**「探测修改器升级」**与**「探测汉化包升级」**功能配套的 Cloudflare Worker 后端。

支持 **两种更新模式**（每个通道 `trainer` / `zh_patch` 可独立配置、随时切换）：
1. **`"mode": "direct"`（一键全自动升级）**：修改器通过 WinHTTP 直接从本 Worker 下载新文件，使用系统原生 BCrypt 进行 **SHA-256 完整性校验** 后自动替换：
   - **修改器通道 (`trainer`)**：校验通过 + 验证 PE 头 -> 自动拉起临时替换脚本 -> 当前进程退出 -> 原子替换 `.exe` 并自动重启新版本。
   - **汉化包通道 (`zh_patch`)**：自动探测游戏目录（运行中进程路径 -> Steam 注册表与 `libraryfolders.vdf` -> 自定义目录）；先检查游戏是否正在运行（若在运行则友好提示先关闭游戏，防止破坏被锁定的 `version.dll`）；全部下载并校验 SHA-256 通过后，自动将旧 `version.dll` / `runtime_patch_delta.json` 备份为 `.bak`，原子替换并写入 `nrfw_zh_version.json`（若失败自动回滚）。
2. **`"mode": "external_link"`（外链下载模式，例如 QQ 闪传）**：修改器探测到新版本并展示更新日志，点击「前往下载」后直接调用默认浏览器打开指定分享链接（如 `https://qfile.qq.com/q/...`），**零存储成本、1 分钟即可上线**。

---

## ⚠️ 重要：中国大陆访问必须绑定「自定义域名」

> **切勿在正式发布时使用 Cloudflare 默认分配的 `*.workers.dev` 或 `*.r2.dev` 域名！**
> `workers.dev` 与 `r2.dev` 在中国大陆地区大概率无法直连或存在严重 DNS 污染。

**正确做法（免费且极稳）：**
1. 准备一个已托管在 Cloudflare DNS 上的自定义域名（任意二级域名均可，例如 `update.your-domain.com`）。
2. 在 Cloudflare 控制台打开本 Worker -> **Settings（设置）** -> **Domains & Routes（域和路由）** -> 点击 **Add（添加）** -> 选择 **Custom Domain（自定义域）** -> 输入 `update.your-domain.com` -> 确认。
   - Cloudflare 会自动配置 DNS 记录并签发免费 HTTPS 证书，中国大陆用户可直接通过 HTTPS 访问。
3. 随后只需把修改器目录下的 `updater_config.json` 中的 `workerBaseUrl` 改为 `https://update.your-domain.com` 即可！

---

## 目录结构

```text
cloudflare-worker/
├── package.json                       # Wrangler CLI 配置
├── wrangler.toml                      # Worker 路由 / R2 / KV / 环境变量配置
├── src/
│   └── index.js                       # Worker 核心代码（零第三方依赖，支持直接粘贴部署）
├── manifest.example.json              # 直连一键升级 (direct) 清单模板
├── manifest.qq-share.example.json     # QQ 闪传外链 (external_link) 清单模板
├── scripts/
│   └── publish-release.ps1            # PowerShell 一键算 SHA-256、生成 manifest.json 并上传 R2
└── README-部署说明.md                 # 本说明文档
```

### Worker API 接口一览

| 路径 | 方法 | 说明 |
|---|---|---|
| `/` 或 `/health` | `GET` | 健康检查，返回当前 R2 / KV / GitHub 代理绑定状态 |
| `/manifest.json` 或 `/api/v1/manifest` | `GET` / `HEAD` | 返回更新清单 JSON。优先级：**R2 `manifest.json` > KV `manifest.json` > `src/index.js` 内置 `DEFAULT_MANIFEST`** |
| `/files/<文件名>` | `GET` / `HEAD` | 流式下载发布文件（如 `NRFW_OpenBeta_Trainer.exe`、`version.dll`、`runtime_patch_delta.json`）。优先级：**R2 存储桶 > `GITHUB_RELEASE_BASE` 代理** |

---

## 快速部署指南（3 种方案任选其一）

### 方案 A（推荐）：Cloudflare Worker + R2 存储桶（支持一键自动升级）

R2 免费额度每月包含 **10 GB 存储 + 100 万次写入 + 1000 万次读取，且出站流量永久免费（$0 Egress）**，非常适合分发几百 KB 的修改器和汉化包！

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
    -TrainerVersion "0.2.1" `
    -TrainerExe "..\dist\NRFW_OpenBeta_Trainer.exe" `
    -ZhVersion "0.2.5" `
    -ZhDir "D:\path\to\NRFW_OpenBeta_ZH_Standalone" `
    -UploadToR2 -BucketName "nrfw-openbeta-releases"
```

部署完成后，在浏览器访问 `https://update.your-domain.com/manifest.json` 能看到 JSON 即表示成功！

---

### 方案 B（最省事，1 分钟上线）：纯 Worker + QQ 闪传外链（无需 R2）

如果你暂时不想开通 R2，只想发 **QQ 闪传** 链接：

1. 在 Cloudflare Dashboard -> **Workers & Pages** -> **Create** -> **Create Worker** -> 命名（如 `nrfw-openbeta-updater`）-> **Deploy**。
2. 点击 **Edit code**，将本包内 `src/index.js` 的全部代码复制粘贴进去。
3. 修改代码顶部的 `DEFAULT_MANIFEST`：
   - 将 `trainer.mode` 和/或 `zh_patch.mode` 改为 `"external_link"`；
   - 将 `externalUrl` 改为你的 QQ 闪传分享链接（如 `"https://qfile.qq.com/q/xxxxxxxx"`）；
   - 更新 `version` 和 `changelog`。
4. 点击 **Deploy**，并在 **Settings -> Domains & Routes** 中绑定你的自定义域名（如 `update.your-domain.com`）。
5. 以后每次发新版本（如汉化包升到 `0.2.6`），只需在网页编辑器里改一下 `version`、`changelog` 和新的 QQ 闪传链接，点保存立即生效！

---

### 方案 C：Worker + GitHub Release 中转代理（免 R2 支持一键自动升级）

如果你习惯把文件发在 GitHub Release，但希望国内玩家通过你的自定义域名高速直连一键升级：
1. 在 `wrangler.toml` 的 `[vars]` 下取消注释并填写：
   ```toml
   GITHUB_RELEASE_BASE = "https://github.com/你的用户名/你的仓库名/releases/latest/download"
   ```
2. 将 `NRFW_OpenBeta_Trainer.exe`、`version.dll`、`runtime_patch_delta.json` 上传到 GitHub Release。
3. 更新 `DEFAULT_MANIFEST`（或 KV `manifest.json`）中的版本号与 SHA-256 后执行 `npx wrangler deploy`。
4. 当客户端请求 `https://update.your-domain.com/files/version.dll` 时，Worker 会自动从 GitHub Release 拉取并通过你的自定义域名边缘流式返回给玩家！

---

## 配置修改器客户端（内置单文件配置，无需外置 JSON）

修改器已将默认配置直接**内嵌到单文件 `NRFW_OpenBeta_Trainer.exe` 中**（默认指向 `https://nrfw-openbeta-update.venompool.fun`），玩家仅需下载单个 `.exe` 即可开箱即用，无需同目录放置 `updater_config.json`！

配置读取优先级：
1. 若用户手动在 `.exe` 同目录放置了 `updater_config.json`，优先读取；
2. 若用户在界面「检测升级」卡片保存了自定义域名或游戏目录，自动写入 `%LOCALAPPDATA%\NRFWOpenBetaTrainer\updater_config.json`（保持 `.exe` 目录干净无杂项文件）；
3. 默认使用内置配置：

```json
{
  "workerBaseUrl": "https://nrfw-openbeta-update.venompool.fun",
  "manifestPath": "/manifest.json",
  "gameDirOverride": "",
  "autoCheckOnStartup": false
}
```

- `workerBaseUrl`：填写你绑定到 Worker 的**自定义域名**（不要带末尾 `/`）。
- `manifestPath`：默认 `"/manifest.json"`，一般无需修改。
- `gameDirOverride`：默认留空（自动通过运行中的游戏进程和 Steam 注册表/`libraryfolders.vdf` 探测游戏目录）；仅当玩家使用非标准路径且未运行游戏时才需手动填写。
- `autoCheckOnStartup`：是否启动修改器时自动探测更新（默认 `false`，由玩家手动点击探测按钮）。

---

## 常见问题

- **Q：修改器如何判断玩家当前装的是哪个版本的汉化包？**
  - A：按以下优先级自动识别：
    1. 直接读取游戏根目录 `version.dll` 内嵌的 Windows PE `VS_VERSION_INFO`（`ProductVersion` / `FileVersion`）；
    2. 读取本地记录文件 `nrfw_zh_version.json`；
    3. 计算本地 `version.dll` 与 `runtime_patch_delta.json` 的 SHA-256 与已知版本指纹（如 v0.2.5）比对。
- **Q：当使用 QQ 闪传外链（`mode: "external_link"`）时，修改器能自动发现新上传的文件吗？能静默后台下载吗？**
  - A：**能自动发现新上传的文件与时间，但不能静默直链下载**：
    - 修改器会以纯只读方式读取 QQ 闪传分享页公开 SSR 数据中的最近上传时间（北京时间）以及 `version.dll` / `runtime_patch_delta.json` 的 `file_sha1`，与本地文件 SHA-1 比对，一旦发现文件变化即提示更新并显示最新上传时间；
    - 由于 QQ 闪传分享页公开数据不包含免鉴权直链（`physical.url` 为空，下载需由浏览器/QQ 客户端签发临时下载票据），点击「前往下载」会打开浏览器供玩家手动下载。
    - **如需一键全自动后台下载 + 校验 + 替换**：只需将新文件上传到已开通的 Cloudflare R2 存储桶（`nrfw-openbeta-releases`），并将 `manifest.json` 对应通道的 `"mode"` 改为 `"direct"` 即可！
- **Q：同时填写 `mode: "direct"` 和 `externalUrl` 会怎样？**
  - A：客户端优先执行一键自动下载与 SHA-256 / PE 版本校验替换，同时依然保留 `externalUrl` 作为备用外链按钮（如网盘/QQ 闪传备用下载）。
- **Q：更新清单 JSON 缓存多久生效？**
  - A：默认 `MANIFEST_CACHE_SECONDS = 60`（60 秒），上传新 `manifest.json` 后最多等待 1 分钟所有玩家即可探测到新版本。

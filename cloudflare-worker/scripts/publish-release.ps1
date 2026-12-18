<#
.SYNOPSIS
    计算修改器与汉化包文件的 SHA-256 / 字节大小，生成 manifest.json，并可选上传至 Cloudflare R2。

.EXAMPLE
    # 仅生成 manifest.json（直连 R2 一键升级模式）
    .\scripts\publish-release.ps1 `
        -TrainerVersion "0.2.3" `
        -TrainerExe "..\dist\NRFW_OpenBeta_Trainer.exe" `
        -ZhVersion "0.2.9" `
        -ZhDir "D:\path\to\NRFW_OpenBeta_ZH_Standalone"

.EXAMPLE
    # 生成 manifest.json 并自动上传所有文件到 Cloudflare R2
    .\scripts\publish-release.ps1 `
        -TrainerVersion "0.2.3" `
        -TrainerExe "..\dist\NRFW_OpenBeta_Trainer.exe" `
        -ZhVersion "0.2.9" `
        -ZhDir "D:\path\to\NRFW_OpenBeta_ZH_Standalone" `
        -UploadToR2 -BucketName "nrfw-openbeta-releases"

.EXAMPLE
    # 使用国内夸克网盘 + 海外 GitHub Release 双通道外链模式（无需 R2 上传大文件）
    .\scripts\publish-release.ps1 `
        -TrainerVersion "0.2.3" -TrainerMode "external_link" -TrainerExternalUrl "https://pan.quark.cn/s/1815c6081126" `
        -ZhVersion "0.2.9" -ZhMode "external_link" -ZhExternalUrl "https://pan.quark.cn/s/41f4b68413eb"
#>
param(
    [string]$TrainerVersion = "0.2.3",
    [ValidateSet("direct", "external_link")]
    [string]$TrainerMode = "direct",
    [string]$TrainerExe = "..\dist\NRFW_OpenBeta_Trainer.exe",
    [string]$TrainerChangelog = "恶意不息 Open Beta 外部修改器更新。",
    [string]$TrainerExternalUrl = "https://pan.quark.cn/s/1815c6081126",
    [string]$TrainerExternalLabel = "夸克网盘(国内)",
    [string]$TrainerGitHubUrl = "https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest",

    [string]$ZhVersion = "0.2.9",
    [ValidateSet("direct", "external_link")]
    [string]$ZhMode = "direct",
    [string]$ZhDir = "",
    [string]$ZhChangelog = "恶意不息 Open Beta 独立汉化优化补丁更新（version.dll + runtime_patch_delta.json）。",
    [string]$ZhExternalUrl = "https://pan.quark.cn/s/41f4b68413eb",
    [string]$ZhExternalLabel = "夸克网盘(国内)",
    [string]$ZhGitHubUrl = "https://github.com/Venompool888/nrfw-zh/releases/latest",

    [string]$Notice = "",
    [string]$OutManifest = ".\manifest.json",
    [switch]$UploadToR2,
    [string]$BucketName = "nrfw-openbeta-releases"
)

$ErrorActionPreference = "Stop"

function Get-FileEntry([string]$Path, [string]$RemoteName) {
    if (-not (Test-Path -LiteralPath $Path)) {
        throw "找不到文件：$Path"
    }
    $item = Get-Item -LiteralPath $Path
    $hash = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
    return [ordered]@{
        name   = $RemoteName
        url    = "/files/$RemoteName"
        sha256 = $hash
        size   = [int64]$item.Length
    }
}

$filesToUpload = @()
$trainerFiles = @()
if ($TrainerMode -eq "direct") {
    $resolvedTrainer = Resolve-Path -LiteralPath $TrainerExe
    $trainerFiles += Get-FileEntry -Path $resolvedTrainer.Path -RemoteName "NRFW_OpenBeta_Trainer.exe"
    $filesToUpload += @{ Local = $resolvedTrainer.Path; Remote = "NRFW_OpenBeta_Trainer.exe"; ContentType = "application/octet-stream" }
}

$zhFiles = @()
if ($ZhMode -eq "direct") {
    if ([string]::IsNullOrWhiteSpace($ZhDir)) {
        throw "ZhMode 为 direct 时请提供 -ZhDir（包含 version.dll 与 runtime_patch_delta.json 的目录）。"
    }
    $dllPath  = Join-Path $ZhDir "version.dll"
    $jsonPath = Join-Path $ZhDir "runtime_patch_delta.json"
    $zhFiles += Get-FileEntry -Path $dllPath -RemoteName "version.dll"
    $zhFiles += Get-FileEntry -Path $jsonPath -RemoteName "runtime_patch_delta.json"
    $filesToUpload += @{ Local = (Resolve-Path -LiteralPath $dllPath).Path;  Remote = "version.dll";              ContentType = "application/octet-stream" }
    $filesToUpload += @{ Local = (Resolve-Path -LiteralPath $jsonPath).Path; Remote = "runtime_patch_delta.json"; ContentType = "application/json; charset=utf-8" }
}

$nowUtc = (Get-Date).ToUniversalTime()
$manifest = [ordered]@{
    schemaVersion = 1
    updatedAt     = $nowUtc.ToString("yyyy-MM-ddTHH:mm:ssZ")
    notice        = $Notice
    channels      = [ordered]@{
        trainer  = [ordered]@{
            version       = $TrainerVersion
            publishedAt   = $nowUtc.ToString("yyyy-MM-dd")
            mode          = $TrainerMode
            changelog     = $TrainerChangelog
            externalUrl   = $TrainerExternalUrl
            externalLabel = $TrainerExternalLabel
            githubUrl     = $TrainerGitHubUrl
            files         = $trainerFiles
        }
        zh_patch = [ordered]@{
            version       = $ZhVersion
            publishedAt   = $nowUtc.ToString("yyyy-MM-dd")
            mode          = $ZhMode
            changelog     = $ZhChangelog
            externalUrl   = $ZhExternalUrl
            externalLabel = $ZhExternalLabel
            githubUrl     = $ZhGitHubUrl
            files         = $zhFiles
        }
    }
}

$jsonText = $manifest | ConvertTo-Json -Depth 8
$outFull = [System.IO.Path]::GetFullPath((Join-Path (Get-Location).Path $OutManifest))
$outDir = Split-Path -Parent $outFull
if (-not (Test-Path -LiteralPath $outDir)) {
    New-Item -ItemType Directory -Force -Path $outDir | Out-Null
}
[System.IO.File]::WriteAllText($outFull, $jsonText + "`n", (New-Object System.Text.UTF8Encoding($false)))

Write-Host "已生成更新清单：$outFull" -ForegroundColor Green
if ($trainerFiles.Count -gt 0 -or $zhFiles.Count -gt 0) {
    Write-Host "`n文件 SHA-256 摘要："
    ($trainerFiles + $zhFiles) | ForEach-Object {
        Write-Host ("  {0,-28} {1,10} B  {2}" -f $_.name, $_.size, $_.sha256)
    }
}

if ($UploadToR2) {
    Write-Host "`n正在上传文件到 Cloudflare R2 存储桶 [$BucketName] ..." -ForegroundColor Cyan
    foreach ($f in $filesToUpload) {
        Write-Host "  -> $($f.Remote)"
        & npx wrangler r2 object put "$BucketName/$($f.Remote)" --file "$($f.Local)" --content-type "$($f.ContentType)" --remote
        if ($LASTEXITCODE -ne 0) {
            throw "上传 $($f.Remote) 失败（退出码 $LASTEXITCODE）"
        }
    }
    Write-Host "  -> manifest.json"
    & npx wrangler r2 object put "$BucketName/manifest.json" --file "$outFull" --content-type "application/json; charset=utf-8" --remote
    if ($LASTEXITCODE -ne 0) {
        throw "上传 manifest.json 失败（退出码 $LASTEXITCODE）"
    }
    Write-Host "全部文件及 manifest.json 已上传至 R2！" -ForegroundColor Green
}

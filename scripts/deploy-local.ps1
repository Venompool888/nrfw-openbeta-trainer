# ============================================================================
# Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
# NON-COMMERCIAL ATTRIBUTION LICENSE - 100% FREE / NOT FOR SALE.
# Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
#                    https://pan.quark.cn/s/f2975fac53da
# Free non-commercial sharing & derivative works are permitted ONLY if 100%
# free with full MoonKnight / Venompool888 attribution preserved. Commercial
# use, monetization, resale, paid bundling, or removing author attribution
# (manually or via automated/AI tools) is strictly prohibited.
# See LICENSE and NOTICE in the repository root.
# ============================================================================
param(
    [string[]]$Issues,
    [string]$Note,
    [ValidateSet('dev', 'main')][string]$Branch = 'dev',
    [switch]$RebuildWeb,
    [switch]$Android,
    [switch]$AcceptLegacy,
    [switch]$Status,
    [ref]$InstalledIssues,
    [switch]$SyncIssues,
    [string]$BackupRoot
)

$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false) } catch {}

$repoRoot = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot 'issue-lib.ps1')

function Write-DeployLedger {
    param([System.Collections.IDictionary]$Entries)
    $ledgerPath = Get-TrainerLedgerPath
    $ledgerDir = Split-Path -Parent $ledgerPath
    if (-not (Test-Path -LiteralPath $ledgerDir -PathType Container)) {
        New-Item -ItemType Directory -Path $ledgerDir -Force | Out-Null
    }
    $doc = [ordered]@{
        schemaVersion = 1
        updatedAt     = (Get-Date).ToString('yyyy-MM-dd HH:mm:ss')
        entries       = $Entries
    }
    $json = $doc | ConvertTo-Json -Depth 6
    $temp = "$ledgerPath.$([guid]::NewGuid().ToString('N')).tmp"
    [IO.File]::WriteAllText($temp, $json, [Text.UTF8Encoding]::new($false))
    if ([IO.File]::Exists($ledgerPath)) {
        [IO.File]::Replace($temp, $ledgerPath, "$ledgerPath.previous")
    } else {
        [IO.File]::Move($temp, $ledgerPath)
    }
}

function Get-LastLoadedBuild($Entry) {
    foreach ($candidate in @($Entry, $Entry.lastLoaded)) {
        if ($candidate -and (Test-TrainerLoaded $candidate.productVersion)) {
            return [pscustomobject]@{
                productVersion = $candidate.productVersion
                buildId        = $candidate.buildId
                issueNumbers   = @($candidate.issueNumbers)
            }
        }
    }
    return $null
}

function Assert-TrainerStopped {
    if (Get-Process -Name 'NRFW_OpenBeta_Trainer_DEV' -ErrorAction SilentlyContinue) {
        throw 'DEV 修改器正在运行，已停止部署。请由维护者退出，不结束进程。'
    }
}

function Show-InstalledStatus {
    $ledger = Read-DeployLedger
    $target = Join-Path $repoRoot $trainerDevExeRel
    $exists = Test-Path -LiteralPath $target -PathType Leaf
    $entry = $ledger[$trainerDevExeRel]

    Write-Output '===== NRFW Open Beta Trainer 当前已装状态（只读）====='
    if (Get-Process -Name 'NRFW_OpenBeta_Trainer_DEV' -ErrorAction SilentlyContinue) {
        Write-Output '检测到 DEV 修改器正在运行，禁止部署。'
    }

    if ($exists) {
        $item = Get-Item -LiteralPath $target
        $liveVer = Get-ExeProductVersion $target
        $writtenAt = $item.LastWriteTime.ToString('yyyy-MM-dd HH:mm')
        Write-Output "[DEV] $trainerDevExeRel | 文件时间: $writtenAt"
        if ($liveVer) {
            Write-Output "  EXE指纹: $liveVer"
        }
        if ($entry -and -not (Test-TrainerVersion $entry $liveVer)) {
            Write-Output '  警告：台账与当前 EXE 不匹配或缺少唯一构建号，来源待核实。'
            $entry = $null
        }
        if ($entry) {
            if ($InstalledIssues) {
                foreach ($id in $entry.issueNumbers) {
                    $InstalledIssues.Value += [pscustomobject]@{
                        number  = [int]$id
                        commit  = $entry.readyCommits."$id"
                        pending = $id -in $entry.pendingIssues
                    }
                }
            }
            Write-Output "  已装工单 #$($entry.issueNumbers -join ', #') | 构建 $($entry.buildId)"
            $loaded = Get-LastLoadedBuild $entry
            if ($loaded -and $loaded.buildId -eq $entry.buildId) {
                Write-Output '  最近启动日志已匹配此构建，具体功能以实机试玩为准。'
            } elseif ($loaded) {
                Write-Output "  最近启动仍是旧构建 $($loaded.buildId) | 工单 #$($loaded.issueNumbers -join ', #')，新构建尚未确认加载。"
            } else {
                Write-Output '  仅确认已安装，最近启动加载版本未知。'
            }
            if ($entry.pendingIssues) {
                Write-Output "  GitHub 待同步 #$($entry.pendingIssues -join ', #')，运行 scripts/issues.ps1 sync。"
            }
            Write-Output "  台账记录: $($entry.branch) @ $($entry.shortCommit) | 部署于 $($entry.deployedAt)"
            if ($entry.note) { Write-Output "  部署备注: $($entry.note)" }
            if ($entry.androidApk) { Write-Output "  配套 APK: $($entry.androidApk)" }
        } else {
            Write-Output '  来源待核实，所含工单及最近启动加载版本未知。'
        }

        try {
            $statusArgs = @('status', '--porcelain', '-uall', '--') + $trainerCleanPaths
            $dirty = @(Get-TrainerGit $repoRoot $statusArgs | Where-Object { $_ -and ([string]$_).Trim() })
            if ($dirty.Count -gt 0) {
                Write-Output "  源码同步: 当前工作区有 $($dirty.Count) 项未提交改动（产品/构建/测试）"
            } elseif ($entry -and $entry.repoCommit) {
                $newer = @(Get-TrainerChanges $repoRoot "$($entry.repoCommit)..HEAD" $trainerProductPaths)
                if ($newer.Count -gt 0) {
                    Write-Output "  源码同步: 当前分支新增 $($newer.Count) 条未部署产品提交"
                } else {
                    Write-Output '  源码同步: 已是最新'
                }
            }
        } catch {
            Write-Output '  源码同步: Git 状态未知'
        }
    } else {
        Write-Output "（尚未安装 $trainerDevExeRel）"
        if ($entry) {
            Write-Output "  警告：台账中的 $trainerDevExeRel 已缺失，不能确认已装。"
        }
    }

    $logPath = Get-TrainerLatestLogPath
    if (Test-Path -LiteralPath $logPath -PathType Leaf) {
        $buildLine = Select-String -LiteralPath $logPath -Pattern 'Build:\s+.+$' -Encoding UTF8 -ErrorAction SilentlyContinue | Select-Object -Last 1
        if ($buildLine) {
            Write-Output "  latest.log: $($buildLine.Line.Trim())"
        }
    }
    Write-Output '只读查询。文件存在不能证明已加载或试玩通过。'
}

if ($Status) {
    Show-InstalledStatus
    return
}

function Sync-DeploymentIssues($Entries) {
    $failures = @()
    foreach ($entry in $Entries.Values) {
        if (-not $entry.pendingIssues) { continue }
        $exePath = Join-Path $repoRoot $entry.relativeLabel
        $live = Get-ExeProductVersion $exePath
        if (-not (Test-TrainerVersion $entry $live)) {
            $failures += '已装 EXE 版本与台账不符，暂停回写。'
            continue
        }
        foreach ($id in @($entry.pendingIssues)) {
            try { Send-TrainerDeployment $entry $id }
            catch { $failures += "#$id $($_.Exception.Message)"; continue }
            $entry.pendingIssues = @($entry.pendingIssues | Where-Object { $_ -ne $id })
            Write-DeployLedger $Entries
        }
    }
    if ($failures.Count) { throw ($failures -join [Environment]::NewLine) }
}

function Get-DeliveryPlan($Previous, [string]$Head, [string]$ProductHead, [int[]]$Requested) {
    $commits = [ordered]@{}
    $added = @()
    $range = $Head
    if ($Previous) {
        if ($Previous.pendingIssues) { throw '上次部署尚未回写，请先运行 scripts/issues.ps1 sync。' }
        if (-not (Test-TrainerAncestor $repoRoot $Previous.repoCommit $Head)) {
            throw "$Branch 未包含已装版本，已阻止覆盖。请先整合原有改动。"
        }
        $range = "$($Previous.repoCommit)..$Head"
        foreach ($id in $Previous.issueNumbers) {
            $was = $Previous.readyCommits."$id"
            if (-not (Test-TrainerAncestor $repoRoot $was $Head)) { throw "无法保留已装工单 #$id，停止部署。" }
            $commits["$id"] = $was
        }
    }
    foreach ($id in $Requested) {
        $ticket = Get-TrainerIssue $id
        $commit = Get-ReadyCommit $ticket
        if ($commits["$id"] -eq $commit -and (Get-IssueStage $ticket) -in '待试玩', '已验证') { continue }
        if ($ticket.state -ne 'open' -or (Get-IssueStage $ticket) -ne '待部署') { throw "#$id 尚未进入待部署。" }
        if (-not (Test-TrainerAncestor $repoRoot $commit $Head)) { throw "#$id 的已测提交未进入 $Branch。" }
        $logArgs = @('log', '-1', '--format=%H', $commit, '--') + $trainerProductPaths
        if ((Get-TrainerGit $repoRoot $logArgs) -ne $commit) {
            throw "#$id 的已测提交没有修改产品源码。"
        }
        $commits["$id"] = $commit
        $added += $id
    }
    if (-not $added) { return $null }
    if ($ProductHead -notin $commits.Values) { throw '最新产品源码与已测提交不符，需重新验证并登记 ready。' }
    foreach ($record in (Get-TrainerChanges $repoRoot $range $trainerProductPaths)) {
        $change = $record.commit
        $message = $record.message
        # On first install, skip imported history predating the issue tool.
        if (-not $Previous -and -not (Get-TrainerGit $repoRoot @('log', '-1', '--format=%H', $change, '--', 'scripts/issues.ps1'))) {
            continue
        }
        if ($message -match '(?im)^This reverts commit [a-f0-9]+') {
            throw '检测到撤销提交，请人工核对已装工单，禁止自动覆盖。'
        }
        $refs = @(Get-ReferencedIssues $message)
        if (-not $refs.Count) {
            throw '产品源码的新提交缺少工单引用，无法确认授权范围。'
        }
        foreach ($ref in $refs) {
            if ($ref -notin $Requested) { throw "此次构建还包含未选中的 #$ref，请核实授权范围。" }
            if ($change -ne $commits["$ref"] -and -not (Test-TrainerAncestor $repoRoot $change $commits["$ref"])) {
                throw "#$ref 存在未被该单已测提交覆盖的改动，请整合、重测后再登记 ready。"
            }
        }
    }
    [pscustomobject]@{ readyCommits = $commits; pendingIssues = $added }
}

function Install-TrainerBuild {
    Assert-TrainerStopped
    if (-not $Issues -or [string]::IsNullOrWhiteSpace($Note)) {
        throw '请明确指定 -Issues <工单号，多个用英文逗号分隔> -Note <本次变化>。'
    }
    Assert-IssueText $Note
    $numbers = ($Issues -join ',') -split ','
    if (@($numbers | Where-Object { $_ -notmatch '^[1-9]\d*$' }).Count) { throw '无效的工单号。' }
    $requested = @($numbers | ForEach-Object { [int]$_ } | Sort-Object -Unique)

    $currentBranch = Get-TrainerGit $repoRoot @('branch', '--show-current')
    if ($currentBranch -ne $Branch) { throw "仅允许从主工作树 $Branch 部署（当前为 $currentBranch）。" }

    $target = Join-Path $repoRoot $trainerDevExeRel
    $ledger = Read-DeployLedger
    $previous = $ledger[$trainerDevExeRel]
    $exists = Test-Path -LiteralPath $target -PathType Leaf
    $live = Get-ExeProductVersion $target
    if ($previous.buildId) {
        if (-not (Test-TrainerVersion $previous $live)) { throw '已装 EXE 与台账不符，已阻止覆盖。' }
    } elseif ($exists -or $previous) {
        if (-not $AcceptLegacy -or $live -match 'trainer-[a-f0-9]{32}$' -or $previous.issueNumbers) {
            throw '旧安装缺少可信台账。核实来源并经维护者明确同意后，首次接管旧版可用 -AcceptLegacy。'
        }
        $previous = $null
    }

    $head = Get-TrainerGit $repoRoot @('rev-parse', 'HEAD')
    $shortSha = Get-TrainerGit $repoRoot @('rev-parse', '--short', 'HEAD')
    $productHead = Get-CleanProductHead $repoRoot
    $plan = Get-DeliveryPlan $previous $head $productHead $requested
    if (-not $plan) { Write-Output '所选工单已安装，未重复部署。'; return }

    $buildId = [guid]::NewGuid().ToString('N')
    $targetDir = Split-Path -Parent $target
    New-Item -ItemType Directory -Path $targetDir -Force | Out-Null
    $stagePath = Join-Path $targetDir ".stage-$buildId.exe"

    $buildParams = @{
        Dev        = $true
        BuildNote  = "trainer-$buildId"
        OutputPath = $stagePath
    }
    if ($RebuildWeb) { $buildParams['RebuildWeb'] = $true }
    $global:LASTEXITCODE = 0
    & (Join-Path $repoRoot 'build.ps1') @buildParams
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $stagePath -PathType Leaf)) {
        if (Test-Path -LiteralPath $stagePath -PathType Leaf) { Remove-Item -LiteralPath $stagePath -Force }
        throw 'DEV 修改器构建失败，未部署。'
    }

    $product = Get-ExeProductVersion $stagePath
    $tag = "$shortSha ($Branch, clean)"
    if (-not $product.Contains($tag) -or -not $product.EndsWith("trainer-$buildId") -or
        (Get-TrainerGit $repoRoot @('rev-parse', 'HEAD')) -ne $head -or
        (Get-CleanProductHead $repoRoot) -ne $productHead) {
        if (Test-Path -LiteralPath $stagePath -PathType Leaf) { Remove-Item -LiteralPath $stagePath -Force }
        throw "构建指纹或源码发生变化（ProductVersion='$product'），已阻止安装。"
    }

    $androidApkInfo = ''
    if ($Android) {
        & (Join-Path $repoRoot 'build-android.ps1') -Dev -SkipIcons
        if ($LASTEXITCODE -ne 0) {
            if (Test-Path -LiteralPath $stagePath -PathType Leaf) { Remove-Item -LiteralPath $stagePath -Force }
            throw '配套 Android DEV APK 构建失败，未部署。'
        }
        $apkRel = 'dist/dev/NRFW_OpenBeta_Companion_DEV.apk'
        $apkPath = Join-Path $repoRoot $apkRel
        if (Test-Path -LiteralPath $apkPath -PathType Leaf) {
            $apkTime = (Get-Item -LiteralPath $apkPath).LastWriteTime.ToString('yyyy-MM-dd HH:mm')
            $androidApkInfo = "$apkRel ($apkTime)"
        }
    }

    $entry = [pscustomobject][ordered]@{
        relativeLabel  = $trainerDevExeRel
        branch         = $Branch
        repoCommit     = $head
        shortCommit    = $shortSha
        productCommit  = $productHead
        productVersion = $product
        deployedAt     = (Get-Date).ToString('yyyy-MM-dd HH:mm:ss')
        note           = $Note.Trim()
        buildId        = $buildId
        lastLoaded     = Get-LastLoadedBuild $previous
        issueNumbers   = @($plan.readyCommits.Keys | ForEach-Object { [int]$_ })
        readyCommits   = $plan.readyCommits
        pendingIssues  = $plan.pendingIssues
        androidApk     = $androidApkInfo
    }
    $ledger[$trainerDevExeRel] = $entry

    Assert-TrainerStopped
    if ((Test-Path -LiteralPath $target -PathType Leaf) -ne $exists -or (Get-ExeProductVersion $target) -cne $live) {
        if ([IO.File]::Exists($stagePath)) { [IO.File]::Delete($stagePath) }
        throw '部署准备期间目标 EXE 发生了变化，已停止。'
    }
    $backup = ''
    if ($exists) {
        if (-not $BackupRoot) { $BackupRoot = Join-Path $repoRoot "backups/deploy-$buildId" }
        $backup = Join-Path $BackupRoot 'NRFW_OpenBeta_Trainer_DEV.exe'
        New-Item -ItemType Directory -Path (Split-Path -Parent $backup) -Force | Out-Null
        [IO.File]::Copy($target, $backup, $false)
    }

    try {
        if ((Get-ExeProductVersion $stagePath) -cne $product) { throw '候选 EXE 在替换前发生变化。' }
        Assert-TrainerStopped
        if ($exists) { [IO.File]::Replace($stagePath, $target, "$stagePath.old") }
        else { [IO.File]::Move($stagePath, $target) }
        try {
            if ((Get-ExeProductVersion $target) -cne $product) { throw '安装后的版本指纹不符。' }
            Write-DeployLedger $ledger
        } catch {
            if ($exists) { [IO.File]::Replace("$stagePath.old", $target, $stagePath) }
            else { [IO.File]::Move($target, $stagePath) }
            throw
        }
        if ($exists) { [IO.File]::Delete("$stagePath.old") }
    } finally {
        if ([IO.File]::Exists($stagePath)) { [IO.File]::Delete($stagePath) }
    }

    Write-Output "已安装 $trainerDevExeRel | #$($entry.issueNumbers -join ', #') | 构建 $buildId | $Note"
    if ($backup) { Write-Output "备份 backups/deploy-$buildId/NRFW_OpenBeta_Trainer_DEV.exe" }
    if ($androidApkInfo) { Write-Output "已构建配套 APK: $androidApkInfo" }
    try {
        Sync-DeploymentIssues $ledger
    } catch {
        throw "实际安装已成功，GitHub 回写未完成。运行 scripts/issues.ps1 sync，勿重复部署。$($_.Exception.Message)"
    }
}

Invoke-TrainerWriter {
    Assert-TrainerCheckout $repoRoot
    if ($SyncIssues) { Sync-DeploymentIssues (Read-DeployLedger); return }
    Install-TrainerBuild
}

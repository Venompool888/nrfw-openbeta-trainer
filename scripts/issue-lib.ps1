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
# Shared by the primary checkout's issue and deployment commands. No I/O on import.

$trainerRepo = 'Venompool888/nrfw-openbeta-trainer'
$trainerIssueStates = @('待处理', '开发中', '待部署', '待试玩', '已验证', '已重开', '待核实')
$trainerAreas = @('engine', 'ui', 'web', 'forge', 'android', 'coop', 'release', 'ops')
$trainerDevExeRel = 'dist/dev/NRFW_OpenBeta_Trainer_DEV.exe'
$trainerProductPaths = @(
    'src',
    'web',
    'android',
    'build.ps1',
    'build-android.ps1',
    'scripts/pack_web.mjs',
    'scripts/pack_assets.mjs',
    'scripts/bump_version.mjs'
)
$trainerCleanPaths = $trainerProductPaths + @(
    'tests',
    'scripts/wt.ps1',
    'scripts/issues.ps1',
    'scripts/issue-lib.ps1',
    'scripts/deploy-local.ps1'
)

function Resolve-TrainerGit {
    $fnCmd = Get-Command git -CommandType Function -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($fnCmd) { return 'git' }
    $appCmd = Get-Command git -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($appCmd) { return $appCmd.Source }

    $candidates = @()
    if ($env:LOCALAPPDATA) { $candidates += (Join-Path $env:LOCALAPPDATA 'Programs\Git\cmd\git.exe') }
    if ($env:ProgramFiles) { $candidates += (Join-Path $env:ProgramFiles 'Git\cmd\git.exe') }
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path -LiteralPath $candidate -PathType Leaf)) { return $candidate }
    }
    throw 'git executable not found on PATH or standard install locations.'
}

function Resolve-TrainerGh {
    $fnCmd = Get-Command gh -CommandType Function -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($fnCmd) { return [pscustomobject]@{ IsFunction = $true; Path = 'gh' } }
    $appCmd = Get-Command gh -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($appCmd) { return [pscustomobject]@{ IsFunction = $false; Path = $appCmd.Source } }

    $candidates = @()
    if ($env:LOCALAPPDATA) {
        $candidates += (Join-Path $env:LOCALAPPDATA 'Programs\GitHub CLI\bin\gh.exe')
        $candidates += (Join-Path $env:LOCALAPPDATA 'Programs\gh\bin\gh.exe')
        $wingetDir = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages'
        if (Test-Path -LiteralPath $wingetDir -PathType Container) {
            $found = Get-ChildItem -LiteralPath $wingetDir -Directory -Filter 'GitHub.cli*' -ErrorAction SilentlyContinue
            foreach ($dir in $found) {
                $candidates += (Join-Path $dir.FullName 'bin\gh.exe')
                $candidates += (Join-Path $dir.FullName 'gh.exe')
            }
        }
    }
    if ($env:ProgramFiles) {
        $candidates += (Join-Path $env:ProgramFiles 'GitHub CLI\gh.exe')
    }
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path -LiteralPath $candidate -PathType Leaf)) {
            return [pscustomobject]@{ IsFunction = $false; Path = $candidate }
        }
    }
    throw 'GitHub CLI (gh.exe) not found on PATH or standard install locations.'
}

function Invoke-TrainerWriter([scriptblock]$Work) {
    # Serialize check + mutation across all local conversations, including worktrees.
    $mutex = [Threading.Mutex]::new($false, 'Local\NRFW-OpenBetaTrainer-IssuesAndDeploy')
    $held = $false
    try {
        try { $held = $mutex.WaitOne(120000) }
        catch [Threading.AbandonedMutexException] { $held = $true }
        if (-not $held) { throw '其他会话仍在处理工单或部署，请稍后重试。' }
        & $Work
    } finally {
        if ($held) { $mutex.ReleaseMutex() }
        $mutex.Dispose()
    }
}

function Invoke-TrainerApi([string]$Path, [string]$Method = 'GET', $Data) {
    $ghInfo = Resolve-TrainerGh
    $endpoint = "repos/$trainerRepo/$Path"
    $OutputEncoding = [Text.UTF8Encoding]::new($false)
    if ($Method -eq 'GET') {
        if ($ghInfo.IsFunction) { $raw = & gh api $endpoint }
        else { $raw = & $ghInfo.Path api $endpoint }
    } else {
        $payload = ConvertTo-Json -InputObject $Data -Depth 8 -Compress
        if ($ghInfo.IsFunction) {
            $raw = $payload | & gh api $endpoint --method $Method --input -
        } else {
            $tmp = [IO.Path]::GetTempFileName()
            try {
                [IO.File]::WriteAllText($tmp, $payload, [Text.UTF8Encoding]::new($false))
                $raw = & $ghInfo.Path api $endpoint --method $Method --input $tmp
            } finally {
                if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue }
            }
        }
    }
    if ($LASTEXITCODE -ne 0 -or -not $raw) { throw "GitHub $Method $Path 失败，请核实远端状态。" }
    $response = ($raw -join [Environment]::NewLine) | ConvertFrom-Json
    # Windows PowerShell 5.1 emits a JSON array as one object.
    foreach ($row in $response) { $row }
}

function Get-TrainerPages([string]$Path) {
    $sep = if ($Path.Contains('?')) { '&' } else { '?' }
    for ($page = 1; ; $page++) {
        $rows = @(Invoke-TrainerApi "$Path$($sep)per_page=100&page=$page")
        $rows
        if ($rows.Count -lt 100) { break }
    }
}

function Get-TrainerIssues([string]$State = 'open') {
    Get-TrainerPages "issues?state=$State" | Where-Object { -not $_.pull_request }
}

function Get-TrainerIssue([int]$Id) {
    if ($Id -lt 1) { throw '需要提供正整数工单号。' }
    $item = Invoke-TrainerApi "issues/$Id"
    if ($item.pull_request -or $item.number -ne $Id) { throw "#$Id 不是目标工单。" }
    $item
}

function Get-IssueArea($Item) {
    $areaLabel = @($Item.labels.name | Where-Object { $_ -like 'area/*' })
    if ($areaLabel.Count -ne 1 -or $areaLabel[0] -notmatch '^area/([a-zA-Z0-9_.-]+)$') { return '' }
    $Matches[1]
}

function Get-IssueStage($Item) {
    $labels = @($Item.labels.name | Where-Object { $_ -like '进度/*' })
    if ($labels.Count -eq 1) { return $labels[0].Substring(3) }
    if ($Item.state -eq 'closed') { return "已关闭/$($Item.state_reason)" }
    '未分流'
}

function Get-ReadyCommit($Item) {
    $markers = [regex]::Matches([string]$Item.body, '<!-- trainer-ready:([0-9a-f]{40}) -->')
    if ($markers.Count -eq 1) { return $markers[0].Groups[1].Value }
    throw "#$($Item.number) 缺少唯一的已测提交，请重新登记 ready。"
}

function Assert-IssueText([string]$Text) {
    if ([string]::IsNullOrWhiteSpace($Text) -or $Text.Length -gt 1600) {
        throw '请提供简短的脱敏说明或验收记录。'
    }
    if ($Text -match '(?i)[a-z]:[\\/]|\\\\|7656119\d{10}|[\w.+-]+@[\w.-]+\.\w+|https?://|(?:\d{1,3}\.){3}\d{1,3}|\.(sav|save|local\.json|log)\b|<!--|@[\w-]+') {
        throw '说明可能包含本机路径、账号、原始日志或其他私人信息，未发送。'
    }
}

function Add-TrainerComment($Item, [string]$Text) {
    $null = Invoke-TrainerApi "issues/$($Item.number)/comments" POST @{ body = $Text }
}

function Set-TrainerStage($Item, [string]$Stage, [string]$Message, [string]$Commit, [string]$CloseReason, [string]$ExtraLabel, [string]$ClaimBranch) {
    if ($Stage -and $Stage -notin $trainerIssueStates) { throw "未知进度 $Stage" }
    $labels = @($Item.labels.name | Where-Object { $_ -and $_ -notlike '进度/*' })
    if ($Item.state -eq 'closed') { $labels = @($labels | Where-Object { $_ -notin 'duplicate', 'wontfix' }) }
    if ($Stage) { $labels += "进度/$Stage" }
    if ($ExtraLabel -and $ExtraLabel -notin $labels) { $labels += $ExtraLabel }
    $changes = @{ labels = $labels }
    if ($ClaimBranch) {
        $body = ([string]$Item.body -replace '<!-- trainer-branch:[^<>]+ -->', '').TrimEnd()
        $changes.body = $body + [Environment]::NewLine + "<!-- trainer-branch:$ClaimBranch -->"
    }
    if ($Commit) {
        $body = ([string]$Item.body -replace '<!-- trainer-ready:[0-9a-f]{40} -->', '').TrimEnd()
        $changes.body = $body + [Environment]::NewLine + "<!-- trainer-ready:$Commit -->"
    }
    if ($CloseReason) {
        $changes.state = 'closed'
        $changes.state_reason = $CloseReason
    } elseif ($Item.state -eq 'closed') {
        $changes.state = 'open'
        $changes.state_reason = 'reopened'
    }
    # Leave the old stage intact if recording the evidence fails.
    # On sync retry after a failed PATCH, reuse the exact deployment comment.
    if ($Stage -ne '待试玩' -or -not (Get-TrainerPages "issues/$($Item.number)/comments" | Where-Object { $_.body -ceq $Message } | Select-Object -First 1)) {
        Add-TrainerComment $Item $Message
    }
    $updated = Invoke-TrainerApi "issues/$($Item.number)" PATCH $changes
    if (($Stage -and (Get-IssueStage $updated) -ne $Stage) -or
        ($CloseReason -and $updated.state -ne 'closed') -or (-not $CloseReason -and $updated.state -ne 'open')) {
        throw "请检查 GitHub #$($Item.number) 的状态，更新未获确认。"
    }
    Write-Output "#$($updated.number) [$(Get-IssueStage $updated)] $($updated.title)"
}

function Get-TrainerGit([string]$Root, [string[]]$GitArgs) {
    $gitExe = Resolve-TrainerGit
    $result = & $gitExe -C $Root --no-optional-locks @GitArgs
    if ($LASTEXITCODE -ne 0) { throw "Git 查询失败，无法核实 $($GitArgs[0])。" }
    $result
}

function Assert-TrainerCheckout([string]$Primary, [string]$Worktree) {
    # A linked checkout can also have a branch named dev/main; its .git is a file.
    $commonArgs = @('rev-parse', '--path-format=absolute', '--git-common-dir')
    $common = [IO.Path]::GetFullPath((Get-TrainerGit $Primary $commonArgs)).TrimEnd('\', '/')
    $expectedCommon = [IO.Path]::GetFullPath((Join-Path $Primary '.git')).TrimEnd('\', '/')
    if ($common -ine $expectedCommon) {
        throw '请使用主工作树中的脚本，跨工作树认领和登记请传 -Worktree。'
    }
    if ($Worktree -and ([IO.Path]::GetFullPath($Worktree).TrimEnd('\', '/') -ine [IO.Path]::GetFullPath($Primary).TrimEnd('\', '/'))) {
        $actual = [IO.Path]::GetFullPath((Get-TrainerGit $Worktree $commonArgs)).TrimEnd('\', '/')
        $top = [IO.Path]::GetFullPath((Get-TrainerGit $Worktree @('rev-parse', '--show-toplevel'))).TrimEnd('\', '/')
        $wtNorm = [IO.Path]::GetFullPath((Resolve-Path -LiteralPath $Worktree).ProviderPath).TrimEnd('\', '/')
        if ($actual -ine $common -or $top -ine $wtNorm) {
            throw '-Worktree 必须指向同一仓库的工作树根目录。'
        }
    }
}

function Get-CleanTrainerCommit([string]$Root) {
    foreach ($req in @('src/ui_main.cpp', 'src/app.rc')) {
        if (-not (Test-Path -LiteralPath (Join-Path $Root $req) -PathType Leaf)) {
            throw "当前工作树缺少核心源码 $req，请检查分支。"
        }
    }
    $statusArgs = @('status', '--porcelain', '-uall', '--') + $trainerCleanPaths
    $pending = Get-TrainerGit $Root $statusArgs
    if ($pending) { throw '存在未提交的产品源码、构建脚本、工作流脚本或测试改动，不能登记为已测构建。' }

    $gitExe = Resolve-TrainerGit
    & $gitExe -C $Root grep -q -F 'Build: ' HEAD -- 'src/ui_main.cpp'
    if ($LASTEXITCODE -ne 0) { throw 'src/ui_main.cpp 缺少启动日志 Build: 标记，请先补齐。' }
    & $gitExe -C $Root grep -q -F 'kBuildStampUtf8' HEAD -- 'src/ui_main.cpp' 'src/updater_api.hpp'
    if ($LASTEXITCODE -ne 0) { throw '源码缺少 kBuildStampUtf8 构建指纹定义，请先补齐。' }
    & $gitExe -C $Root grep -q -F 'NRFW_RC_PRODUCT_VERSION' HEAD -- 'src/app.rc'
    if ($LASTEXITCODE -ne 0) { throw 'src/app.rc 缺少 NRFW_RC_PRODUCT_VERSION，请先补齐。' }

    $logArgs = @('log', '-1', '--format=%H', '--') + $trainerProductPaths
    $commit = Get-TrainerGit $Root $logArgs
    if (-not $commit -or $commit -notmatch '^[0-9a-f]{40}$') {
        $commit = Get-TrainerGit $Root @('rev-parse', 'HEAD')
    }
    if ($commit -notmatch '^[0-9a-f]{40}$') { throw '没有可追溯的提交。' }
    $commit
}

function Get-CleanProductHead([string]$Root) {
    $statusArgs = @('status', '--porcelain', '-uall', '--') + $trainerCleanPaths
    $pending = Get-TrainerGit $Root $statusArgs
    if ($pending) { throw '存在未提交的产品源码、构建脚本或测试改动，已阻止部署。' }
    $logArgs = @('log', '-1', '--format=%H', '--') + $trainerProductPaths
    $commit = Get-TrainerGit $Root $logArgs
    if (-not $commit -or $commit -notmatch '^[0-9a-f]{40}$') { throw '无法确定最近的产品源码提交。' }
    $commit
}

function Test-TrainerAncestor([string]$Root, [string]$Commit, [string]$Head) {
    if ($Commit -notmatch '^[0-9a-f]{40}$' -or $Head -notmatch '^[0-9a-f]{40}$') { return $false }
    $gitExe = Resolve-TrainerGit
    & $gitExe -C $Root merge-base --is-ancestor $Commit $Head
    if ($LASTEXITCODE -gt 1) { throw '提交不可用，无法确认是否保留原有改动。' }
    $LASTEXITCODE -eq 0
}

function Get-ReferencedIssues([string]$Text) {
    if ($Text -match '\b(?:close[sd]?|fix(?:es|ed)?|resolve[sd]?)\s*:?\s*(?:(?:[\w.-]+/[\w.-]+)?#|https?://github\.com/[\w.-]+/[\w.-]+/issues/)\d+') {
        throw '提交包含自动关单关键字，请改用独立的 Refs 行，保留试玩验收。'
    }
    foreach ($line in ($Text -split '\r?\n')) {
        if ($line -match '^\s*Refs\s+#[1-9]\d*(?:\s*,\s*#[1-9]\d*)*\s*$') {
            foreach ($match in [regex]::Matches($line, '#(\d+)')) {
                [int]$match.Groups[1].Value
            }
        }
    }
}

function Get-TrainerChanges([string]$Root, [string]$Range, [string[]]$Paths) {
    if (-not $Paths -or $Paths.Count -eq 0) { $Paths = $trainerProductPaths }
    $gitArgs = @('log', '--topo-order', '--no-merges', '--full-history', '--format=%x1e%H%x1f%B', $Range, '--') + $Paths
    $history = Get-TrainerGit $Root $gitArgs
    foreach ($record in (($history -join [Environment]::NewLine) -split [char]30)) {
        if (-not $record.Trim()) { continue }
        if ($record -notmatch '^([0-9a-f]{40})\x1f') { throw '无法读取提交历史。' }
        [pscustomobject]@{ commit = $Matches[1]; message = $record.Substring(41) }
    }
}

function Get-TrainerLedgerPath {
    Join-Path $env:LOCALAPPDATA 'NRFW/nrfw-trainer.deployed.json'
}

function Get-TrainerLatestLogPath {
    Join-Path $env:LOCALAPPDATA 'NRFWOpenBetaTrainer/latest.log'
}

function Get-ExeProductVersion([string]$ExePath) {
    if (-not (Test-Path -LiteralPath $ExePath -PathType Leaf)) { return '' }
    try {
        $ver = [System.Diagnostics.FileVersionInfo]::GetVersionInfo($ExePath).ProductVersion
        if ($null -eq $ver) { return '' }
        return $ver.Trim()
    } catch {
        return ''
    }
}

function Test-TrainerVersion($Entry, [string]$LiveVersion) {
    $Entry -and $Entry.buildId -match '^[a-f0-9]{32}$' -and
        $Entry.repoCommit -match '^[a-f0-9]{40}$' -and $Entry.issueNumbers -and
        $LiveVersion -ceq $Entry.productVersion -and $LiveVersion.EndsWith("trainer-$($Entry.buildId)")
}

function Test-TrainerLoaded([string]$ProductVersion) {
    $logPath = Get-TrainerLatestLogPath
    if (-not $ProductVersion -or -not (Test-Path -LiteralPath $logPath -PathType Leaf)) { return $false }
    $pattern = '^\s*(?:\[[^\]\r\n]*\]\s*)*Build:\s+' + [regex]::Escape($ProductVersion) + '\s*$'
    try { return [bool](Select-String -LiteralPath $logPath -Pattern $pattern -CaseSensitive -Quiet -Encoding UTF8 -ErrorAction Stop) }
    catch { return $false }
}

function Read-DeployLedger {
    $ledgerPath = Get-TrainerLedgerPath
    $entries = [ordered]@{}
    if (-not (Test-Path -LiteralPath $ledgerPath -PathType Leaf)) {
        return $entries
    }
    try {
        $raw = Get-Content -Raw -Encoding UTF8 -LiteralPath $ledgerPath
        if ([string]::IsNullOrWhiteSpace($raw)) { throw '台账为空。' }
        $parsed = $raw | ConvertFrom-Json
        if ($parsed.entries -isnot [pscustomobject] -or $parsed.schemaVersion -ne 1) { throw '台账格式不受支持。' }
        foreach ($prop in $parsed.entries.PSObject.Properties) {
            $entry = $prop.Value
            if ($prop.Name -ne $trainerDevExeRel -or $entry -isnot [pscustomobject]) {
                throw '台账中的产物路径或记录无效。'
            }
            if ($entry.buildId -or $entry.issueNumbers -or $entry.readyCommits -or $entry.pendingIssues) {
                if ($entry.relativeLabel -ne $prop.Name -or
                    -not (Test-TrainerVersion $entry $entry.productVersion)) { throw '产物或构建记录不匹配。' }
                $ids = @($entry.issueNumbers | Sort-Object -Unique)
                if ($ids.Count -ne @($entry.issueNumbers).Count -or $ids.Count -ne @($entry.readyCommits.PSObject.Properties).Count) {
                    throw '工单列表与已测提交数量不匹配。'
                }
                foreach ($id in $ids) {
                    if ($id -notmatch '^[1-9]\d*$' -or $entry.readyCommits."$id" -notmatch '^[a-f0-9]{40}$') { throw '工单或已测提交无效。' }
                }
                foreach ($id in $entry.pendingIssues) {
                    if ($id -notin $ids) { throw '待同步的工单未包含在本次构建中。' }
                }
            }
            $entries[$prop.Name] = $entry
        }
    } catch {
        throw "台账数据异常，已停止写入。$($_.Exception.Message)"
    }
    return $entries
}

function Send-TrainerDeployment($Entry, [int]$Id) {
    $item = Get-TrainerIssue $Id
    if ($item.state -ne 'open') { throw "#$Id 状态已变，请核对部署记录。" }
    $stage = Get-IssueStage $item
    if ($stage -notin '待部署', '待试玩' -or (Get-ReadyCommit $item) -ne $Entry.readyCommits."$Id") {
        throw "#$Id 待部署提交已变，不自动覆盖新状态。"
    }
    if ($stage -eq '待部署') {
        Set-TrainerStage $item '待试玩' "已部署本地 DEV 修改器，构建 $($Entry.buildId)，$($Entry.branch) 提交 $($Entry.repoCommit)。等待维护者启动并试玩本项。"
    }
}

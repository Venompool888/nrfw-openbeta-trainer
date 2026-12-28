# ============================================================================
# Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
# NON-COMMERCIAL ATTRIBUTION LICENSE - 100% FREE / NOT FOR SALE.
# See LICENSE and NOTICE in the repository root.
# ============================================================================
# Offline integration suite for scripts/issue-lib.ps1, issues.ps1, deploy-local.ps1.
# All branches, stub EXE builds, logs, and ledgers live under .tmp/workflow-<guid>/.
$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false) } catch {}

function Resolve-TestGit {
    $cmd = Get-Command git -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cmd) { return $cmd.Source }
    foreach ($c in @((Join-Path $env:LOCALAPPDATA 'Programs\Git\cmd\git.exe'), 'C:\Program Files\Git\cmd\git.exe')) {
        if ($c -and (Test-Path -LiteralPath $c -PathType Leaf)) { return $c }
    }
    throw 'git executable not found.'
}

$cscExe = 'C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (-not (Test-Path -LiteralPath $cscExe -PathType Leaf)) {
    throw "csc.exe not found at $cscExe"
}

$gitExe = Resolve-TestGit
$repo = Split-Path -Parent $PSScriptRoot
$base = [IO.Path]::GetFullPath((Join-Path $repo '.tmp'))
$testDir = Join-Path $base ('workflow-' + [guid]::NewGuid().ToString('N'))
$oldLocal = $env:LOCALAPPDATA
$oldPath = $env:PATH
$env:PATH = "$(Split-Path -Parent $gitExe);$env:PATH"
$fixture = Join-Path $testDir 'repo'
$board = Join-Path $fixture 'scripts/issues.ps1'
$wt = Join-Path $fixture 'scripts/wt.ps1'
$deploy = Join-Path $fixture 'scripts/deploy-local.ps1'
$fake = @{ tickets = @{}; events = @{}; offline = $false; running = $false; failPatch = 0; checks = 0 }

function Assert-That($Ok, [string]$Description) {
    if (-not $Ok) { throw "FAILED $Description" }
    $fake.checks++
    Write-Host "PASS $Description"
}
function Assert-Rejected([scriptblock]$Call, [string]$Expected) {
    try { $null = & $Call } catch {
        if ($_.Exception.Message -notmatch $Expected) { throw }
        Assert-That $true "rejected $Expected"
        return
    }
    throw "Expected error $Expected"
}
function Invoke-FixtureGit {
    & $gitExe -C $fixture @args
    if ($LASTEXITCODE -ne 0) { throw "Fixture Git failed: $args" }
}
function Get-Process {
    param([string]$Name, [string]$ErrorAction)
    if ($fake.running -and $Name -eq 'NRFW_OpenBeta_Trainer_DEV') { 'fixture' }
}
function gh {
    Set-Variable -Name LASTEXITCODE -Scope 1 -Value 0
    if ($args[0] -ne 'api' -or $args[1] -notlike 'repos/Venompool888/nrfw-openbeta-trainer/*') {
        throw "Unexpected endpoint: $($args -join ' ')"
    }
    $path = $args[1] -replace '^repos/[^/]+/[^/]+/', ''
    $payload = $null
    $inText = ($input -join '')
    if ($inText) { $payload = $inText | ConvertFrom-Json }
    $method = if ($args[2] -eq '--method') { $args[3] } else { 'GET' }

    if ($path -like 'issues?state=*') {
        $reply = @($fake.tickets.Values | Where-Object { $path -like '*state=all*' -or $_.state -eq 'open' })
    } elseif ($path -like 'labels*') {
        $reply = @(
            [pscustomobject]@{ name = 'area/engine' },
            [pscustomobject]@{ name = '进度/待处理' }
        )
    } elseif ($path -eq 'issues' -and $method -eq 'POST') {
        $n = $fake.tickets.Count + 1
        $reply = [pscustomobject]@{
            number       = $n
            state        = 'open'
            state_reason = $null
            title        = $payload.title
            body         = $payload.body
            labels       = @($payload.labels | ForEach-Object { [pscustomobject]@{ name = $_ } })
        }
        $fake.tickets[$n] = $reply
    } elseif ($path -match '^issues/(\d+)(/comments)?') {
        $ticketId = [int]$Matches[1]
        $reply = $fake.tickets[$ticketId]
        if ($Matches[2]) {
            if ($fake.offline) { throw 'Simulated connection failure' }
            if (-not $fake.events.ContainsKey($ticketId)) { $fake.events[$ticketId] = @() }
            if ($method -eq 'POST') { $fake.events[$ticketId] += $payload.body }
            $reply = @($fake.events[$ticketId] | ForEach-Object { [pscustomobject]@{ body = $_; created_at = '2026-12-26T00:00:00Z' } })
        } elseif ($method -eq 'PATCH') {
            if ($fake.failPatch -eq $ticketId) { throw 'Simulated PATCH failure after a successful comment' }
            $reply.labels = @($payload.labels | ForEach-Object { [pscustomobject]@{ name = $_ } })
            if ($payload.state) { $reply.state = $payload.state; $reply.state_reason = $payload.state_reason }
            if ($payload.body) { $reply.body = $payload.body }
        }
    } else {
        throw "Unknown test route: $path"
    }
    ConvertTo-Json -InputObject $reply -Depth 8 -Compress
}

function Add-FixtureRevision([int]$Id) {
    Add-Content -Encoding UTF8 -LiteralPath "$fixture/src/ui_main.cpp" -Value "// feature $Id"
    Invoke-FixtureGit add src
    Invoke-FixtureGit commit -q -m "feat(ui): feature $Id" -m "Refs #$Id"
    & $board ready $Id -Note 'Fixture build and tests passed'
}

function Invoke-TemporaryHistory([scriptblock]$Test) {
    $suffix = [guid]::NewGuid().ToString('N')
    $tickets = $fake.tickets
    $fake.tickets = @{}
    foreach ($key in $tickets.Keys) {
        $fake.tickets[$key] = $tickets[$key] | ConvertTo-Json -Depth 8 | ConvertFrom-Json
    }
    Invoke-FixtureGit branch -m "saved-$suffix"
    Invoke-FixtureGit switch -q -c dev
    try { & $Test } finally {
        Invoke-FixtureGit branch -m "example-$suffix"
        Invoke-FixtureGit switch -q "saved-$suffix"
        Invoke-FixtureGit branch -m dev
        $fake.tickets = $tickets
    }
}

try {
    $env:LOCALAPPDATA = Join-Path $testDir 'local'
    New-Item -ItemType Directory -Path "$fixture/scripts", "$fixture/src", "$fixture/dist/dev", "$env:LOCALAPPDATA/NRFWOpenBetaTrainer" -Force | Out-Null
    foreach ($name in 'issue-lib.ps1', 'issues.ps1', 'deploy-local.ps1', 'wt.ps1') {
        Copy-Item -LiteralPath "$repo/scripts/$name" -Destination "$fixture/scripts"
    }

    # Stub build.ps1 compiles a minimal PE .exe with exact ProductVersion stamp via csc.exe
    $stubBuild = @'
param(
    [switch]$Dev,
    [switch]$RebuildWeb,
    [string]$BuildNote = "",
    [string]$OutputPath = ""
)
$ErrorActionPreference = 'Stop'
$gitExe = '__GIT_EXE__'
$cscExe = '__CSC_EXE__'
$root = $PSScriptRoot
$sha = (& $gitExe -C $root rev-parse --short HEAD | Out-String).Trim()
$branch = (& $gitExe -C $root rev-parse --abbrev-ref HEAD | Out-String).Trim()
$dirty = (& $gitExe -C $root status --porcelain | Out-String).Trim()
$dirtyLabel = if ($dirty) { 'dirty' } else { 'clean' }
$stampSha = if ($dirty) { "$sha+dirty" } else { $sha }
$stamp = "0.4.6 | $stampSha ($branch, $dirtyLabel) | 2026-12-26 01:00"
if ($BuildNote) { $stamp = "$stamp | note: $BuildNote" }
$csPath = Join-Path $env:TEMP ("stub-" + [guid]::NewGuid().ToString('N') + ".cs")
$escaped = $stamp.Replace('\', '\\').Replace('"', '\"')
$csBody = 'using System.Reflection; [assembly: AssemblyInformationalVersion("' + $escaped + '")] class P { static void Main() {} }'
Set-Content -LiteralPath $csPath -Value $csBody -Encoding UTF8
try {
    & $cscExe /nologo /target:exe /out:$OutputPath $csPath | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Stub csc failed" }
} finally {
    if (Test-Path -LiteralPath $csPath) { Remove-Item -LiteralPath $csPath -Force }
}
'@.Replace('__GIT_EXE__', $gitExe.Replace("'", "''")).Replace('__CSC_EXE__', $cscExe.Replace("'", "''"))
    Set-Content -LiteralPath "$fixture/build.ps1" -Value $stubBuild -Encoding UTF8

    # Cross-runspace writer mutex serialization
    . "$fixture/scripts/issue-lib.ps1"
    $worker = [PowerShell]::Create()
    $begun = [Threading.ManualResetEventSlim]::new($false)
    $null = $worker.AddScript({
        param($lib, $signal)
        . $lib
        $signal.Set()
        Invoke-TrainerWriter { 'acquired' }
    }).AddArgument("$fixture/scripts/issue-lib.ps1").AddArgument($begun)
    try {
        Invoke-TrainerWriter {
            $fake.job = $worker.BeginInvoke()
            Assert-That ($begun.Wait(5000) -and -not $fake.job.AsyncWaitHandle.WaitOne(150)) 'another writer must wait'
        }
        Assert-That ($fake.job.AsyncWaitHandle.WaitOne(5000) -and $worker.EndInvoke($fake.job)[0] -eq 'acquired') 'writer released after previous session'
    } finally {
        $worker.Dispose()
        $begun.Dispose()
    }

    Set-Content -LiteralPath "$fixture/.gitignore" -Value 'dist/', 'obj/', 'backups/', '.tmp/' -Encoding ASCII
    Set-Content -LiteralPath "$fixture/src/ui_main.cpp" -Value '// Build: placeholder kBuildStampUtf8' -Encoding ASCII
    Set-Content -LiteralPath "$fixture/src/app.rc" -Value '// NRFW_RC_PRODUCT_VERSION' -Encoding ASCII
    Invoke-FixtureGit init --quiet --initial-branch=dev
    Invoke-FixtureGit config user.name 'WorkflowFixture'
    Invoke-FixtureGit config core.autocrlf false
    Invoke-FixtureGit config user.email 'fixture@users.noreply.github.com'
    Invoke-FixtureGit config commit.gpgSign false
    Invoke-FixtureGit add .gitignore src build.ps1
    Invoke-FixtureGit commit -qm 'fixture base' -m 'Refs #99'
    Invoke-FixtureGit add scripts
    Invoke-FixtureGit commit -qm 'enable workflow'
    $baseCommit = Invoke-FixtureGit rev-parse HEAD

    $exe = Join-Path $fixture 'dist/dev/NRFW_OpenBeta_Trainer_DEV.exe'
    $log = Join-Path $env:LOCALAPPDATA 'NRFWOpenBetaTrainer/latest.log'
    $ledger = Join-Path $env:LOCALAPPDATA 'NRFW/nrfw-trainer.deployed.json'

    & $board new -Kind fix -Area engine -Title '锁血失效' -Note '检查单人场景'
    & $board new -Kind fix -Area engine -Title '锁血 失效' -Note 'same'
    Assert-That ($fake.tickets.Count -eq 1) 'deduplicate open issue'
    Assert-Rejected { & $board note 1 -Note 'do not post https://' } '私人信息'
    & $board start 1
    Assert-Rejected { & $board start 1 } '再次认领'

    & $board new -Kind feat -Area ui -Title '快捷键' -Note 'check key'
    Assert-Rejected { & $board start 2 } '隔离工作树'

    & $wt start -Kind feat -Name parallel
    $parallel = Join-Path $env:LOCALAPPDATA 'NRFW/nrfw-openbeta-trainer-wt/parallel'
    & $board start 2 -Worktree $parallel
    Assert-That ($fake.tickets[2].body -match 'trainer-branch:feat/parallel') 'second session claims separate checkout via primary script'
    Set-Content -LiteralPath "$parallel/src/feature2.hpp" -Value '// feature 2' -Encoding UTF8
    & $gitExe -C $parallel add src
    & $gitExe -C $parallel commit -qm 'feat(ui): feature two' -m 'Refs #2'
    & $board ready 2 -Worktree $parallel -Note 'tested in separate checkout'
    Assert-Rejected { & $deploy -Issues 2 -Note 'premature' } '未进入 dev'
    Assert-Rejected { & $board ready 1 -Note 'test' } '缺少 Refs'
    Assert-That (-not @(Get-ReferencedIssues 'mentioned Refs #1, related to #2').Count) 'prose Refs is ignored'
    Assert-That ((@(Get-ReferencedIssues "features`n`nRefs #1, #2") -join ',') -eq '1,2') 'standalone Refs supports multiple issues'

    Invoke-TemporaryHistory {
        Set-Content -LiteralPath "$fixture/src/ui_main.cpp" -Value '// missing markers' -Encoding ASCII
        Invoke-FixtureGit add src
        Invoke-FixtureGit commit -qm 'fix(ui): missing startup diagnostics' -m 'Refs #1'
        Assert-Rejected { & $board ready 1 -Note 'test' } 'Build:'
    }
    Invoke-TemporaryHistory {
        Add-Content -Encoding UTF8 -LiteralPath "$fixture/src/ui_main.cpp" -Value '// bad close'
        Invoke-FixtureGit add src
        Invoke-FixtureGit commit -qm 'fix(ui): bad auto close' -m 'Refs #1' -m 'Fixes #1'
        Assert-Rejected { & $board ready 1 -Note 'test' } '自动关单'
    }
    Invoke-TemporaryHistory {
        Add-Content -Encoding UTF8 -LiteralPath "$fixture/src/ui_main.cpp" -Value '// untracked'
        Invoke-FixtureGit add src
        Invoke-FixtureGit commit -qm 'feat(ui): not requested'
        Add-FixtureRevision 1
        Assert-Rejected { & $deploy -Issues 1 -Note 'untracked' } '缺少工单引用'
        Assert-That (-not (Test-Path -LiteralPath $exe)) 'first install rejects untracked post-workflow changes'
    }

    Add-FixtureRevision 1
    $origBody = $fake.tickets[1].body
    $fake.tickets[1].body += "<!-- trainer-ready:$baseCommit -->"
    Assert-Rejected { & $deploy -Issues 1 -Note 'dup' } '已测提交'
    $fake.tickets[1].body = $origBody
    Assert-Rejected { & $deploy } '请明确指定'

    Add-Content -Encoding UTF8 -LiteralPath "$fixture/src/ui_main.cpp" -Value '// dirty'
    Assert-Rejected { & $deploy -Issues 1 -Note 'dirty' } '未提交'
    Invoke-FixtureGit checkout -- src/ui_main.cpp

    Assert-Rejected { & $board verify 1 -Confirmed -Note 'early' } '待试玩阶段'
    $fake.running = $true
    Assert-Rejected { & $deploy -Issues 1 -Note 'running' } '正在运行'
    $fake.running = $false

    Set-Content -LiteralPath $exe -Value 'legacy' -Encoding ASCII
    Assert-Rejected { & $deploy -Issues 1 -Note 'legacy' } '旧安装'
    & $deploy -Issues 1 -Note 'first deploy' -AcceptLegacy
    $first = (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion
    Assert-That ($first -match 'trainer-[a-f0-9]{32}$' -and '进度/待试玩' -in $fake.tickets[1].labels.name) 'fresh stamp and post-deploy transition'

    $knownLedger = Get-Content -LiteralPath $ledger -Raw -Encoding UTF8
    $badLedger = $knownLedger | ConvertFrom-Json
    $badLedger.entries.'dist/dev/NRFW_OpenBeta_Trainer_DEV.exe'.issueNumbers = @(1, 99)
    $badLedger | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $ledger -Encoding UTF8
    Assert-Rejected { & $deploy -Status } '台账数据异常'
    $badLedger = $knownLedger | ConvertFrom-Json
    $badLedger.entries.'dist/dev/NRFW_OpenBeta_Trainer_DEV.exe'.relativeLabel = 'other.exe'
    $badLedger | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $ledger -Encoding UTF8
    Assert-Rejected { & $board sync } '台账数据异常'
    Set-Content -LiteralPath $ledger -Value $knownLedger -Encoding UTF8

    Assert-Rejected { & $board verify 1 -Note 'no confirm' } 'Confirmed'
    Assert-Rejected { & $board verify 1 -Confirmed -Note 'no log' } '实际启动版本'
    Set-Content -LiteralPath $log -Encoding UTF8 -Value "[2026-12-26 01:00:00] [NRFWTrainer] LastBuild: $first", "[2026-12-26 01:00:00] [NRFWTrainer] Build: $first-stale", "[2026-12-26 01:00:00] [NRFWTrainer] Build: $($first.ToUpperInvariant())"
    Assert-Rejected { & $board verify 1 -Confirmed -Note 'partial match' } '实际启动版本'
    Assert-That ($fake.tickets[1].state -eq 'open') 'partial or wrong-case Build line cannot close issue'

    Assert-That (((& $deploy -Issues 1 -Note 'dup') -join ' ') -match '未重复部署') 'same request does not reinstall'
    Set-Content -LiteralPath $log -Encoding UTF8 -Value "[2026-12-26 01:01:00] [NRFWTrainer] Build: $first"
    & $board verify 1 -Confirmed -Note 'verified by maintainer'
    Assert-That ($fake.tickets[1].state_reason -eq 'completed') 'verified closure'

    $view = (& $board overview) -join "`n"
    Assert-That ($view -match 'feat/parallel' -and $view -match '已验证.+锁血失效（已装版本' -and $view -match '快捷键.+尚未进入 dev') 'overview shows installed closed item and unmerged worktree'

    & $board new -Kind fix -Area engine -Title '锁血失效' -Note 'dup'
    Assert-That ($fake.tickets.Count -eq 2) 'deduplicate closed issue'

    $unmerged = Get-ReadyCommit $fake.tickets[2]
    & $wt sync -Name parallel
    & $wt finish -Name parallel
    Assert-Rejected { & $deploy -Issues 2 -Note 'old ready sha' } '未进入 dev'
    & $board ready 2 -Note 'retested after rebase'
    Assert-That ((Get-ReadyCommit $fake.tickets[2]) -ne $unmerged) 'rebase refreshes ready commit without recreating issue'

    $fake.offline = $true
    Assert-Rejected { & $deploy -Issues 2 -Note 'deploy 2' } '实际安装已成功'
    $fake.offline = $false
    $second = (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion
    $firstId = ($first -split 'trainer-')[-1]
    $view = (& $board overview) -join "`n"
    Assert-That ($second -ne $first) 'new build identity'
    Assert-That ($view -match "最近启动仍是旧构建 $firstId" -and $view -match '快捷键.+已装，GitHub 待同步') 'overview reports older load and pending GitHub sync separately'
    Assert-Rejected { & $deploy -Issues 2 -Note 'blocked by pending' } '尚未回写'

    & $board sync
    $entry = (Get-Content -LiteralPath $ledger -Encoding UTF8 -Raw | ConvertFrom-Json).entries.'dist/dev/NRFW_OpenBeta_Trainer_DEV.exe'
    Assert-That (($entry.issueNumbers -join ',') -eq '1,2' -and -not $entry.pendingIssues) 'retained previous issue and recovered pending sync'

    Set-Content -LiteralPath $log -Encoding UTF8 -Value "[2026-12-26 01:02:00] [NRFWTrainer] Build: $second"
    & $board fail 2 -Note 'failed playtest'
    Assert-That ('进度/开发中' -in $fake.tickets[2].labels.name) 'failed playtest returns to development'
    Assert-Rejected { & $board ready 2 -Note 'unchanged' } '上次'

    & $board reopen 1 -Note 'reproduced'
    Assert-That ($fake.tickets[1].state -eq 'open' -and '进度/已重开' -in $fake.tickets[1].labels.name) 'reopen with history'
    & $board new -Area engine -Kind fix -Title 'duplicate' -Note 'test'
    & $board duplicate 3 -DuplicateOf 1 -Note 'same symptom'
    Assert-That ('duplicate' -in $fake.tickets[3].labels.name -and $fake.tickets[3].state -eq 'closed') 'duplicate cross-reference'
    Assert-Rejected { & $board cancel 1 -Note 'no confirm' } '明确取消'
    & $board cancel 1 -Note 'ended' -Confirmed
    Assert-That ($fake.tickets[1].state_reason -eq 'not_planned') 'cancel closes as not_planned'

    & $board new -Area engine -Kind fix -Title 'additional fix' -Note 'test'
    & $board new -Area ui -Kind feat -Title 'new feature' -Note 'test'
    $fake.tickets[4].labels[2].name = '进度/开发中'
    $fake.tickets[5].labels[2].name = '进度/开发中'
    Add-FixtureRevision 4
    Add-FixtureRevision 5
    Assert-Rejected { & $deploy -Issues 4 -Note 'partial' } '最新产品源码与已测提交不符'
    Assert-Rejected { & $deploy -Issues 5 -Note 'missing 4' } '还包含未选中的 #4'

    $fake.failPatch = 4
    Assert-Rejected { & $deploy -Issues '4,5' -Note 'combined' } '实际安装已成功'
    $fake.failPatch = 0
    $combined = (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion
    $entry = (Get-Content -LiteralPath $ledger -Encoding UTF8 -Raw | ConvertFrom-Json).entries.'dist/dev/NRFW_OpenBeta_Trainer_DEV.exe'
    Assert-That (($entry.issueNumbers -join ',') -eq '1,2,4,5' -and $combined -ne $second) 'combine authorized changes while retaining earlier issues'
    Assert-That (($entry.pendingIssues -join ',') -eq '4' -and '进度/待试玩' -in $fake.tickets[5].labels.name) 'failed PATCH on #4 does not block #5'

    Set-Content -LiteralPath $log -Encoding UTF8 -Value "[2026-12-26 01:03:00] [NRFWTrainer] Build: $combined"
    & $board verify 5 -Confirmed -Note 'confirmed only 5'
    Assert-That ($fake.tickets[4].state -eq 'open' -and $fake.tickets[5].state -eq 'closed') 'verify #5 independently while #4 sync is pending'
    & $board sync
    Assert-That (@($fake.events[4] | Where-Object { $_ -like "*$($entry.buildId)*" }).Count -eq 1) 'sync does not duplicate deployment comment'
    Assert-That ((Get-Item -LiteralPath $exe).VersionInfo.ProductVersion -ceq $combined -and '进度/待试玩' -in $fake.tickets[4].labels.name) 'sync updates #4 without reinstalling'

    Invoke-FixtureGit switch -q -c other $baseCommit
    Assert-Rejected { & $deploy -Issues 1 -Note 'wrong branch' } '主工作树 dev'
    Invoke-FixtureGit branch -m dev old-dev
    Invoke-FixtureGit branch -m dev
    Assert-Rejected { & $deploy -Issues 1 -Note 'diverged' } '未包含已装版本'
    Assert-That ((Get-Item -LiteralPath $exe).VersionInfo.ProductVersion -ceq $combined) 'divergence preserves installed EXE'

    Remove-Item -LiteralPath $exe
    Assert-That (((& $board overview) -join "`n") -match '台账中的 dist/dev/NRFW_OpenBeta_Trainer_DEV.exe 已缺失') 'overview reports missing EXE'
    Set-Content -LiteralPath $exe -Value 'different' -Encoding ASCII
    Assert-Rejected { & $deploy -Issues 2 -Note 'tampered' -AcceptLegacy } '与台账不符'
    Set-Content -LiteralPath $ledger -Value 'bad json' -Encoding UTF8
    Assert-Rejected { & $deploy -Issues 2 -Note 'bad ledger' } '台账数据异常'

    Write-Host "PASS all $($fake.checks) issue-flow checks"
} finally {
    $env:LOCALAPPDATA = $oldLocal
    $env:PATH = $oldPath
    $full = [IO.Path]::GetFullPath($testDir)
    if ((Split-Path -Parent $full) -eq $base -and (Split-Path -Leaf $full) -match '^workflow-[0-9a-f]{32}$' -and (Test-Path -LiteralPath $full)) {
        Remove-Item -LiteralPath $full -Recurse -Force
    }
}

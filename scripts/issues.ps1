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
[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [ValidateSet('list', 'overview', 'show', 'new', 'start', 'note', 'ready', 'fail', 'verify', 'reopen', 'duplicate', 'cancel', 'sync')]
    [string]$Action = 'list',
    [Parameter(Position = 1)][int]$Number,
    [Alias('Mod')][string]$Area,
    [ValidateSet('fix', 'feat')][string]$Kind,
    [string]$Title,
    [string]$Note,
    [string]$Search,
    [switch]$All,
    [switch]$Confirmed,
    [int]$DuplicateOf,
    [string]$Worktree,
    [ValidateSet('dev', 'main')][string]$TargetBranch = 'dev'
)

$ErrorActionPreference = 'Stop'
if (-not $Worktree) { $Worktree = Split-Path -Parent $PSScriptRoot }
try { [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false) } catch {}
. (Join-Path $PSScriptRoot 'issue-lib.ps1')

function Show-IssueList([object[]]$Installed = @()) {
    $installedIds = @($Installed | ForEach-Object { $_.number })
    $scope = if ($All -or $Search -or $Installed.Count) { 'all' } else { 'open' }
    $items = @(Get-TrainerIssues $scope | Where-Object {
        ($All -or $Search -or $_.state -eq 'open' -or $_.number -in $installedIds) -and
        (-not $Area -or (Get-IssueArea $_) -eq $Area) -and
        (-not $Search -or "$($_.title) $($_.body)" -match [regex]::Escape($Search))
    } | Sort-Object number)
    if (-not $items.Count) { Write-Output '没有匹配的工单。'; return }
    Write-Output '===== GitHub Issues ====='
    foreach ($group in ($items | Group-Object -Property { Get-IssueStage $_ })) {
        Write-Output "$($group.Name) $($group.Count) 项  #$($group.Group.number -join ', #')"
    }
    foreach ($item in ($items | Sort-Object { Get-IssueArea $_ }, number)) {
        $stage = Get-IssueStage $item
        $areaName = Get-IssueArea $item
        if (-not $areaName) { $areaName = 'unscoped' }
        $revision = $null
        try { $revision = Get-ReadyCommit $item } catch {}
        $detail = ''
        if ($stage -eq '开发中' -and $item.body -match '<!-- trainer-branch:([^<>]+) -->') { $detail = " @ $($Matches[1])" }
        if ($stage -eq '待部署') {
            try {
                $commit = Get-ReadyCommit $item
                $detail = " @ $($commit.Substring(0, 7))"
                $targetHead = Get-TrainerGit $Worktree @('rev-parse', $TargetBranch)
                if (-not (Test-TrainerAncestor $Worktree $commit $targetHead)) { $detail += "（尚未进入 $TargetBranch）" }
            } catch { $detail += '（提交待核实）' }
        }
        $matchesOnDisk = @($Installed | Where-Object { $_.number -eq $item.number })
        if ($matchesOnDisk.Count) {
            $installedRecord = $matchesOnDisk[0]
            if ($matchesOnDisk.Count -ne 1 -or -not $revision) {
                $detail += '（工单与台账无法对应，版本待核实）'
            } elseif ($installedRecord.commit -ne $revision) {
                $detail += '（已装旧提交，当前修订未安装）'
            } elseif ($installedRecord.pending) {
                $detail += '（已装，GitHub 待同步）'
            } elseif ($stage -in '已重开', '开发中') {
                $detail += '（已装上次提交，本轮仍待处理）'
            } else { $detail += '（已装版本含此单的改动记录）' }
        } elseif ($Action -eq 'overview' -and $stage -eq '待试玩') {
            $detail += '（本机安装情况待核实）'
        }
        $kindLabel = if ('bug' -in $item.labels.name) { '修复' } elseif ('enhancement' -in $item.labels.name) { '功能' } else { '未分类' }
        Write-Output "#$($item.number) [$stage] area/$areaName | $kindLabel | $($item.title)$detail"
    }
}

if ($Action -eq 'list') { Show-IssueList; return }
if ($Action -eq 'overview') {
    # Each source is independently useful, including when GitHub is unavailable.
    $problems = @()
    $installed = @()
    try {
        & "$PSScriptRoot/deploy-local.ps1" -Status -InstalledIssues ([ref]$installed)
    } catch { $problems += "已装状态未知，$($_.Exception.Message)" }
    try { & "$PSScriptRoot/wt.ps1" list } catch { $problems += "工作树未知，$($_.Exception.Message)" }
    try { Show-IssueList $installed } catch { $problems += "工单状态未知，$($_.Exception.Message)" }
    if ($problems.Count) { throw ($problems -join [Environment]::NewLine) }
    return
}
if ($Action -eq 'show') {
    $item = Get-TrainerIssue $Number
    Write-Output "#$Number [$(Get-IssueStage $item)] $($item.title)" $item.body
    foreach ($c in (Get-TrainerPages "issues/$Number/comments")) {
        Write-Output "----- $($c.created_at) -----" $c.body
    }
    return
}
if ($Action -eq 'sync') {
    & "$PSScriptRoot/deploy-local.ps1" -SyncIssues
    return
}

function New-TrainerIssue {
    if (-not $Area -or $Area -notin $trainerAreas -or -not $Kind) {
        throw "需要 -Area ($($trainerAreas -join '|')) 和 -Kind fix 或 feat。"
    }
    Assert-IssueText $Title
    Assert-IssueText $Note
    $same = @(Get-TrainerIssues 'all' | Where-Object {
        (Get-IssueArea $_) -eq $Area -and ($_.title -replace '\s', '') -eq ($Title -replace '\s', '')
    })
    if ($same.Count) {
        foreach ($i in $same) { Write-Output "已存在 #$($i.number) [$(Get-IssueStage $i)] $($i.title)，请先查看历史。" }
        return
    }
    $labels = @(Get-TrainerPages 'labels')
    if ("area/$Area" -notin $labels.name) {
        $null = Invoke-TrainerApi 'labels' POST @{ name = "area/$Area"; color = 'C2E0C6' }
    }
    if ('进度/待处理' -notin $labels.name) {
        $null = Invoke-TrainerApi 'labels' POST @{ name = '进度/待处理'; color = 'C5DEF5' }
    }
    $type = if ($Kind -eq 'fix') { 'bug' } else { 'enhancement' }
    $newItem = Invoke-TrainerApi 'issues' POST @{
        title  = $Title.Trim()
        body   = $Note.Trim()
        labels = @($type, "area/$Area", '进度/待处理')
    }
    Write-Output "#$($newItem.number) [待处理] $($newItem.title)"
}

function Get-TestedBuild($Item) {
    $ledger = Read-DeployLedger
    $entries = @($ledger.Values | Where-Object { $Item.number -in $_.issueNumbers })
    if ($entries.Count -ne 1) { throw '无法从本机台账确认该工单，先核对安装版本。' }
    $entry = $entries[0]
    $exePath = Join-Path (Split-Path -Parent $PSScriptRoot) $entry.relativeLabel
    $live = Get-ExeProductVersion $exePath
    if (-not (Test-TrainerVersion $entry $live) -or $Item.number -in $entry.pendingIssues -or
        $entry.readyCommits."$($Item.number)" -ne (Get-ReadyCommit $Item) -or
        -not (Test-TrainerLoaded $live)) {
        throw '实际启动版本未确认或工单回写未完成。先检查 -Status、latest.log Build 行及待同步记录。'
    }
    $entry.buildId
}

Invoke-TrainerWriter {
    Assert-TrainerCheckout (Split-Path -Parent $PSScriptRoot) $Worktree
    if ($Action -eq 'new') { New-TrainerIssue; return }
    $item = Get-TrainerIssue $Number
    $stage = Get-IssueStage $item
    $areaName = Get-IssueArea $item
    if ($item.state -ne 'open' -and $Action -notin 'reopen', 'note') { throw '已关闭，请先核实是否需要重开。' }
    if ($Action -ne 'start') { Assert-IssueText $Note }
    switch ($Action) {
        'start' {
            if ($stage -notin '待处理', '已重开', '待核实') { throw "不能从 $stage 再次认领，请查看原工作记录。" }
            $branch = Get-TrainerGit $Worktree @('branch', '--show-current')
            if ($branch -notmatch '^[a-zA-Z0-9._/-]+$') { throw '请使用已检出的开发分支。' }
            Assert-IssueText $branch
            $others = @(Get-TrainerIssues | Where-Object {
                $_.number -ne $Number -and (Get-IssueStage $_) -eq '开发中'
            })
            $sameBranch = @($others | Where-Object {
                ($branch -eq 'dev' -and $_.body -match '<!-- trainer-branch:dev -->') -or
                ($_.body -match [regex]::Escape("<!-- trainer-branch:$branch -->"))
            })
            if ($sameBranch.Count) {
                throw "同分支 $branch 上已有 #$($sameBranch.number -join ', #') 在开发中。请先用 scripts/wt.ps1 start 隔离工作树后认领。"
            }
            Set-TrainerStage $item '开发中' "已认领，工作分支 $branch。" -ClaimBranch $branch
        }
        'note' { Add-TrainerComment $item $Note; Write-Output "#$Number 已追加记录。" }
        'ready' {
            if ($stage -notin '开发中', '待核实', '待部署') { throw "不能从 $stage 交付。" }
            $productHead = Get-CleanTrainerCommit $Worktree
            $commit = $null
            foreach ($change in (Get-TrainerChanges $Worktree 'HEAD' $trainerCleanPaths)) {
                if ($Number -in @(Get-ReferencedIssues $change.message)) {
                    $commit = $change.commit
                    break
                }
            }
            if (-not $commit) { throw "提交历史缺少 Refs #$Number，请核对交付范围。" }
            if ($stage -eq '开发中' -and $item.body -match "<!-- trainer-ready:$commit -->") {
                throw '仍是上次登记的提交，请先核对试玩失败或重开的原因并提交本轮改动。'
            }
            Set-TrainerStage $item '待部署' "本项提交 $commit，已测版本 $productHead。$Note" $commit
        }
        'verify' {
            if ($stage -ne '待试玩' -or -not $Confirmed) { throw '仅允许在待试玩阶段凭维护者明确通过的反馈加 -Confirmed 关单。' }
            $build = Get-TestedBuild $item
            Set-TrainerStage $item '已验证' "维护者确认通过。构建 $build。$Note" -CloseReason completed
        }
        'fail' {
            if ($stage -ne '待试玩') { throw '该单尚未进入待试玩。' }
            $build = Get-TestedBuild $item
            Set-TrainerStage $item '开发中' "试玩未通过。构建 $build。$Note"
        }
        'reopen' {
            if ($item.state -ne 'closed') { throw '原单仍在进行中，直接追加记录即可。' }
            Set-TrainerStage $item '已重开' "重新打开。$Note"
        }
        'cancel' {
            if (-not $Confirmed) { throw '需要维护者明确取消或确认停止验证。' }
            Set-TrainerStage $item '' "未按验证成功处理。$Note" -CloseReason not_planned -ExtraLabel wontfix
        }
        'duplicate' {
            if ($DuplicateOf -eq $Number -or $DuplicateOf -le 0) { throw '需要另一张原始工单。' }
            $original = Get-TrainerIssue $DuplicateOf
            if ($areaName -and (Get-IssueArea $original) -and (Get-IssueArea $original) -ne $areaName) {
                throw '请核实两单是否属于同一区域。'
            }
            Add-TrainerComment $original "合并来自 #$Number 的记录。$Note"
            Set-TrainerStage $item '' "Duplicate of #$DuplicateOf" -CloseReason not_planned -ExtraLabel duplicate
        }
    }
}

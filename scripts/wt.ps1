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
# Short-lived Git worktree helper (wicked-eclipse model, PowerShell 5.1+).
# Worktrees are created under %LOCALAPPDATA%\NRFW\nrfw-openbeta-trainer-wt\
# so Desktop and sibling folders stay clean.
#
# Usage:
#   .\scripts\wt.ps1 list
#   .\scripts\wt.ps1 start -Name <slug> [-Kind feat|fix] [-Base dev|main]
#   .\scripts\wt.ps1 sync -Name <slug|branch> [-Base dev|main]
#   .\scripts\wt.ps1 finish -Name <slug|branch> [-Base dev|main] [-KeepBranch]
#   .\scripts\wt.ps1 remove -Name <slug|branch> [-Force] [-DeleteBranch]
#   .\scripts\wt.ps1 prune

param(
    [Parameter(Position = 0)]
    [ValidateSet('list', 'start', 'sync', 'finish', 'remove', 'prune', 'help')]
    [string]$Action = 'list',
    [string]$Name = '',
    [ValidateSet('feat', 'fix')]
    [string]$Kind = 'feat',
    [ValidateSet('dev', 'main')]
    [string]$Base = 'dev',
    [switch]$KeepBranch,
    [switch]$Force,
    [switch]$DeleteBranch
)

$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false) } catch {}

if ($Base -eq 'main' -and -not $PSBoundParameters.ContainsKey('Kind')) {
    $Kind = 'fix'
}

function Resolve-GitExe {
    $fnCmd = Get-Command git -CommandType Function -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($fnCmd) { return 'git' }
    $appCmd = Get-Command git -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($appCmd) { return $appCmd.Source }

    $candidates = @()
    if ($env:LOCALAPPDATA) {
        $candidates += (Join-Path $env:LOCALAPPDATA 'Programs\Git\cmd\git.exe')
    }
    if ($env:ProgramFiles) {
        $candidates += (Join-Path $env:ProgramFiles 'Git\cmd\git.exe')
    }
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path -LiteralPath $candidate -PathType Leaf)) {
            return $candidate
        }
    }
    throw 'git executable not found on PATH or standard install locations.'
}

function Normalize-Path([string]$p) {
    if ([string]::IsNullOrWhiteSpace($p)) { return '' }
    return ([System.IO.Path]::GetFullPath($p)).TrimEnd('\', '/')
}

function Get-WorktreeBaseDir {
    if ([string]::IsNullOrWhiteSpace($env:LOCALAPPDATA)) {
        throw 'LOCALAPPDATA environment variable is not set.'
    }
    return (Join-Path $env:LOCALAPPDATA 'NRFW\nrfw-openbeta-trainer-wt')
}

function Test-IsLegacyLocation {
    param(
        [string]$TargetPath,
        [string]$MainRoot
    )
    if ([string]::IsNullOrWhiteSpace($TargetPath)) { return $false }
    $normTarget = Normalize-Path $TargetPath
    $parent = Split-Path -Parent $normTarget
    if ([string]::IsNullOrWhiteSpace($parent)) { return $false }

    $desktop = [Environment]::GetFolderPath('Desktop')
    if (-not [string]::IsNullOrWhiteSpace($desktop)) {
        $normDesktop = Normalize-Path $desktop
        if ($parent -ieq $normDesktop) { return $true }
    }

    if (-not [string]::IsNullOrWhiteSpace($MainRoot)) {
        $legacySibling = Normalize-Path (Join-Path (Split-Path -Parent $MainRoot) ((Split-Path -Leaf $MainRoot) + '-wt'))
        if ($parent -ieq $legacySibling) { return $true }
    }
    return $false
}

function Get-AllWorktrees {
    param(
        [string]$GitExe,
        [string]$RepoRoot
    )
    $rawLines = @(& $GitExe -C $RepoRoot -c core.quotepath=false worktree list --porcelain 2>$null)
    if ($LASTEXITCODE -ne 0) {
        throw 'Failed to query git worktree list.'
    }

    $null = & $GitExe -C $RepoRoot rev-parse --verify --quiet 'refs/heads/dev' 2>$null
    $hasDevRef = ($LASTEXITCODE -eq 0)
    $null = & $GitExe -C $RepoRoot rev-parse --verify --quiet 'refs/heads/main' 2>$null
    $hasMainRef = ($LASTEXITCODE -eq 0)

    $entries = [Collections.Generic.List[object]]::new()
    $curPath = $null
    $curHead = ''
    $curBranch = '(detached)'

    $flush = {
        param($pathVal, $headVal, $branchVal, $index)
        if (-not $pathVal) { return }
        $normalized = Normalize-Path ($pathVal.Trim())
        $folder = Split-Path -Leaf $normalized
        $isMain = ($index -eq 0)
        $aheadDev = 0
        $behindDev = 0
        $aheadMain = 0
        $behindMain = 0
        if ($hasDevRef -and $branchVal -and $branchVal -ne 'dev' -and $branchVal -ne '(detached)') {
            $counts = & $GitExe -C $RepoRoot rev-list --left-right --count "dev...$branchVal" 2>$null
            if ($LASTEXITCODE -eq 0 -and $counts) {
                $parts = ([string]($counts | Select-Object -First 1)).Trim() -split '\s+'
                if ($parts.Count -ge 2) {
                    $behindDev = [int]$parts[0]
                    $aheadDev = [int]$parts[1]
                }
            }
        }
        if ($hasMainRef -and $branchVal -and $branchVal -ne 'main' -and $branchVal -ne '(detached)') {
            $counts = & $GitExe -C $RepoRoot rev-list --left-right --count "main...$branchVal" 2>$null
            if ($LASTEXITCODE -eq 0 -and $counts) {
                $parts = ([string]($counts | Select-Object -First 1)).Trim() -split '\s+'
                if ($parts.Count -ge 2) {
                    $behindMain = [int]$parts[0]
                    $aheadMain = [int]$parts[1]
                }
            }
        }
        $exists = Test-Path -LiteralPath $normalized -PathType Container
        $dirtyCount = -1
        if ($exists) {
            $statusLines = @(& $GitExe -C $normalized --no-optional-locks status --porcelain 2>$null | Where-Object {
                $_ -and ([string]$_).Trim().Length -gt 0
            })
            if ($LASTEXITCODE -eq 0) {
                $dirtyCount = $statusLines.Count
            }
        }
        $entries.Add([pscustomobject]@{
            Path       = $normalized
            FolderName = $folder
            Head       = if ($headVal.Length -ge 7) { $headVal.Substring(0, 7) } else { $headVal }
            FullHead   = $headVal
            Branch     = $branchVal
            IsMain     = $isMain
            Exists     = $exists
            HasDevRef  = $hasDevRef
            HasMainRef = $hasMainRef
            AheadDev   = $aheadDev
            BehindDev  = $behindDev
            AheadMain  = $aheadMain
            BehindMain = $behindMain
            DirtyCount = $dirtyCount
        })
    }

    foreach ($raw in $rawLines) {
        $line = [string]$raw
        if ([string]::IsNullOrWhiteSpace($line)) {
            if ($curPath) {
                & $flush $curPath $curHead $curBranch $entries.Count
                $curPath = $null
                $curHead = ''
                $curBranch = '(detached)'
            }
            continue
        }
        if ($line.StartsWith('worktree ')) {
            $curPath = $line.Substring(9).Trim()
        } elseif ($line.StartsWith('HEAD ')) {
            $curHead = $line.Substring(5).Trim()
        } elseif ($line.StartsWith('branch ')) {
            $ref = $line.Substring(7).Trim()
            if ($ref.StartsWith('refs/heads/')) {
                $curBranch = $ref.Substring(11)
            } else {
                $curBranch = $ref
            }
        } elseif ($line -eq 'detached') {
            $curBranch = '(detached)'
        }
    }
    if ($curPath) {
        & $flush $curPath $curHead $curBranch $entries.Count
    }

    return $entries
}

function Find-WorktreeByName {
    param(
        [System.Collections.IEnumerable]$Worktrees,
        [string]$TargetName
    )
    if ([string]::IsNullOrWhiteSpace($TargetName)) {
        throw 'Missing -Name.'
    }
    $n = $TargetName.Trim()
    $nNorm = $null
    if ($n -match '[\\/:]') {
        try { $nNorm = Normalize-Path $n } catch { $nNorm = $null }
    }
    $hits = @()
    foreach ($wt in $Worktrees) {
        if ($wt.IsMain) { continue }
        if ($wt.Branch -ieq $n -or
            $wt.Branch -ieq "feat/$n" -or
            $wt.Branch -ieq "fix/$n" -or
            $wt.FolderName -ieq $n -or
            $wt.FolderName -ieq "nrfw-openbeta-trainer-$n" -or
            ($nNorm -and $wt.Path -ieq $nNorm)) {
            $hits += $wt
        }
    }
    if ($hits.Count -eq 0) {
        throw "No active non-main worktree matched '$TargetName'. Run './scripts/wt.ps1 list' to see active worktrees."
    }
    if ($hits.Count -gt 1) {
        throw "Multiple worktrees matched '$TargetName'. Use an exact branch name or folder slug."
    }
    return $hits[0]
}

function Show-Help {
    Write-Output @'
Short-Lived Worktree Helper (NRFW Open Beta Trainer)

Usage:
  .\scripts\wt.ps1 list
      List all active worktrees with branch, dirty count, and ahead/behind counts.

  .\scripts\wt.ps1 start -Name <slug> [-Kind feat|fix] [-Base dev|main]
      Create a worktree under %LOCALAPPDATA%\NRFW\nrfw-openbeta-trainer-wt\<slug>.
      Default base is 'dev' (Kind 'feat'); when -Base main is passed without -Kind, Kind defaults to 'fix'.

  .\scripts\wt.ps1 sync -Name <slug|branch> [-Base dev|main]
      Rebase a clean worktree onto the latest base branch (default: dev).

  .\scripts\wt.ps1 finish -Name <slug|branch> [-Base dev|main] [-KeepBranch]
      Fast-forward merge a clean, up-to-date worktree into the primary checkout on -Base,
      then remove the worktree (and delete the branch unless -KeepBranch).

  .\scripts\wt.ps1 remove -Name <slug|branch> [-Force] [-DeleteBranch]
      Safely remove a secondary worktree (useful for cleaning legacy worktrees).

  .\scripts\wt.ps1 prune
      Run 'git worktree prune -v' and list clean worktrees already merged into dev.
'@
}

$repoRoot = Split-Path -Parent $PSScriptRoot
$gitExe = Resolve-GitExe
$worktrees = Get-AllWorktrees -GitExe $gitExe -RepoRoot $repoRoot
if ($worktrees.Count -eq 0) {
    throw 'No git worktrees found.'
}
$mainWt = $worktrees[0]
$mainRoot = $mainWt.Path

switch ($Action) {
    'help' {
        Show-Help
    }

    'list' {
        Write-Output '===== NRFW Trainer Worktrees（只读）====='
        foreach ($wt in $worktrees) {
            $roleTag = if ($wt.IsMain) { '[main]' } else { '[wt]  ' }
            $dirtyLabel = if ($wt.DirtyCount -lt 0) { '状态未知' } elseif ($wt.DirtyCount -gt 0) { "dirty($($wt.DirtyCount))" } else { 'clean' }
            if ($wt.IsMain) {
                Write-Output "$roleTag $($wt.FolderName) | $($wt.Branch) @ $($wt.Head) | $dirtyLabel"
            } else {
                $legacyNote = if (Test-IsLegacyLocation -TargetPath $wt.Path -MainRoot $mainRoot) { ' (在旧目录/桌面，建议合完清理)' } else { '' }
                $cmp = if ($wt.HasDevRef) {
                    "ahead $($wt.AheadDev) / behind $($wt.BehindDev) vs dev"
                } elseif ($wt.HasMainRef) {
                    "ahead $($wt.AheadMain) / behind $($wt.BehindMain) vs main"
                } else {
                    'vs base unknown'
                }
                if ($wt.HasMainRef -and ($wt.Branch -like 'fix/*' -or $wt.Branch -like 'release/*')) {
                    $cmp += " | ahead $($wt.AheadMain) / behind $($wt.BehindMain) vs main"
                }
                Write-Output "$roleTag $($wt.FolderName) | $($wt.Branch) @ $($wt.Head) | $dirtyLabel | $cmp$legacyNote"
                if ($wt.HasDevRef -and $wt.BehindDev -gt 0 -and -not ($wt.Branch -like 'release/*')) {
                    Write-Output "       ⚠ 落后 dev $($wt.BehindDev) 个提交，建议先 sync（wt.ps1 sync -Name $($wt.Branch)）"
                }
            }
        }
    }

    'start' {
        if ([string]::IsNullOrWhiteSpace($Name) -or ($Name -notmatch '^[a-zA-Z0-9][a-zA-Z0-9._-]{0,40}$')) {
            throw "Invalid -Name '$Name'. Use 1-41 chars matching ^[a-zA-Z0-9][a-zA-Z0-9._-]*$."
        }
        $null = & $gitExe -C $mainRoot rev-parse --verify --quiet "refs/heads/$Base" 2>$null
        if ($LASTEXITCODE -ne 0) {
            throw "Base branch '$Base' does not exist."
        }
        $branch = "$Kind/$Name"
        $wtBase = Get-WorktreeBaseDir
        if (-not (Test-Path -LiteralPath $wtBase -PathType Container)) {
            New-Item -ItemType Directory -Path $wtBase -Force | Out-Null
        }
        $targetPath = Join-Path $wtBase $Name
        if (Test-Path -LiteralPath $targetPath) {
            throw "Target worktree folder already exists: %LOCALAPPDATA%\NRFW\nrfw-openbeta-trainer-wt\$Name"
        }
        $null = & $gitExe -C $mainRoot rev-parse --verify --quiet "refs/heads/$branch" 2>$null
        if ($LASTEXITCODE -eq 0) {
            throw "Branch already exists: $branch"
        }

        & $gitExe -C $mainRoot -c core.longpaths=true worktree add -b $branch $targetPath $Base
        if ($LASTEXITCODE -ne 0) {
            throw "Failed to create worktree for branch $branch."
        }

        Write-Output '===== Worktree Created ====='
        Write-Output "Path:   %LOCALAPPDATA%\NRFW\nrfw-openbeta-trainer-wt\$Name"
        Write-Output "Branch: $branch (branched from $Base)"
        Write-Output 'Note:   未占用桌面或主仓同级目录；提交后用主工作树 scripts/issues.ps1 ready -Worktree <path> 登记。'
    }

    'sync' {
        $wt = Find-WorktreeByName -Worktrees $worktrees -TargetName $Name
        if ($wt.DirtyCount -lt 0 -or $wt.Branch -eq '(detached)') {
            throw '工作树或分支状态未知，无法同步。'
        }
        if ($wt.DirtyCount -gt 0) {
            throw "Worktree '$($wt.FolderName)' ($($wt.Branch)) has $($wt.DirtyCount) uncommitted change(s). Commit or stash them before running sync."
        }
        $null = & $gitExe -C $mainRoot rev-parse --verify --quiet "refs/heads/$Base" 2>$null
        if ($LASTEXITCODE -ne 0) {
            throw "Base branch '$Base' does not exist."
        }

        & $gitExe -C $wt.Path rebase $Base
        if ($LASTEXITCODE -ne 0) {
            Write-Output "存在冲突，请解决后运行 git rebase --continue，或 git rebase --abort 取消。"
            exit 1
        }
        Write-Output "Synced '$($wt.FolderName)' ($($wt.Branch)) onto latest $Base."
    }

    'finish' {
        $wt = Find-WorktreeByName -Worktrees $worktrees -TargetName $Name
        if ($wt.DirtyCount -lt 0 -or $mainWt.DirtyCount -lt 0 -or $wt.Branch -eq '(detached)') {
            throw '工作树或分支状态未知，无法合并。'
        }
        $null = & $gitExe -C $mainRoot rev-parse --verify --quiet "refs/heads/$Base" 2>$null
        if ($LASTEXITCODE -ne 0) {
            throw "Base branch '$Base' does not exist."
        }
        $behindBase = if ($Base -eq 'main') { $wt.BehindMain } else { $wt.BehindDev }
        if ($behindBase -gt 0) {
            throw "工作树落后 $Base，请先执行 wt.ps1 sync -Name $($wt.Branch) -Base $Base 并重测。"
        }
        if ($wt.DirtyCount -gt 0) {
            throw "Worktree '$($wt.FolderName)' ($($wt.Branch)) has $($wt.DirtyCount) uncommitted change(s). Commit them before running finish."
        }
        if ($mainWt.Branch -ne $Base) {
            throw "Primary worktree '$($mainWt.FolderName)' is on '$($mainWt.Branch)', not '$Base'. Switch it to '$Base' first."
        }
        if ($mainWt.DirtyCount -gt 0) {
            throw "Primary worktree '$($mainWt.FolderName)' ($Base) has $($mainWt.DirtyCount) uncommitted change(s). Commit or clean them before running finish."
        }

        & $gitExe -C $mainRoot merge --ff-only $wt.Branch
        if ($LASTEXITCODE -ne 0) {
            throw "无法快进合并，已保留工作树。请先执行 wt.ps1 sync -Name $($wt.Branch) -Base $Base 并重测。"
        }

        & $gitExe -C $mainRoot -c core.longpaths=true worktree remove $wt.Path
        if ($LASTEXITCODE -ne 0) {
            throw "Merged '$($wt.Branch)' into $Base, but failed to remove worktree '$($wt.FolderName)'."
        }
        & $gitExe -C $mainRoot worktree prune

        $branchStatus = 'kept (-KeepBranch)'
        if (-not $KeepBranch) {
            & $gitExe -C $mainRoot branch -d $wt.Branch
            if ($LASTEXITCODE -ne 0) {
                throw "Merged and removed worktree, but failed to delete branch '$($wt.Branch)'."
            }
            $branchStatus = 'deleted'
        }

        Write-Output '===== Worktree Finished ====='
        Write-Output "Merged:  $($wt.Branch) -> $Base"
        Write-Output "Removed: $($wt.FolderName)"
        Write-Output "Branch:  $branchStatus"
        Write-Output "Next:    请在 $Base 上重跑受影响测试并更新对应工单 ready 记录。"
    }

    'remove' {
        $wt = Find-WorktreeByName -Worktrees $worktrees -TargetName $Name
        if (-not $Force) {
            if ($wt.Exists -and [int]$wt.DirtyCount -gt 0) {
                throw "Worktree '$($wt.FolderName)' has $($wt.DirtyCount) uncommitted/untracked entries. Commit/clean first or pass -Force."
            }
            $unmergedDev = ($wt.HasDevRef -and [int]$wt.AheadDev -gt 0)
            $unmergedMain = ($wt.HasMainRef -and [int]$wt.AheadMain -gt 0)
            if ($unmergedDev -and $unmergedMain) {
                throw "Worktree '$($wt.FolderName)' ($($wt.Branch)) has commits ahead of both dev ($($wt.AheadDev)) and main ($($wt.AheadMain)). Merge first or pass -Force."
            }
        }

        $rmArgs = @('-C', $mainRoot, '-c', 'core.longpaths=true', 'worktree', 'remove')
        if ($Force) { $rmArgs += '--force' }
        $rmArgs += $wt.Path
        & $gitExe @rmArgs
        if ($LASTEXITCODE -ne 0) {
            throw "git worktree remove failed for $($wt.FolderName) (exit code $LASTEXITCODE)"
        }
        & $gitExe -C $mainRoot worktree prune
        Write-Output "Removed worktree: $($wt.FolderName) ($($wt.Branch))"

        if ($DeleteBranch -and $wt.Branch -and ($wt.Branch -notin @('main', 'dev', '(detached)', '(none)'))) {
            $delFlag = if ($Force) { '-D' } else { '-d' }
            & $gitExe -C $mainRoot branch $delFlag $wt.Branch
            if ($LASTEXITCODE -ne 0) {
                throw "Worktree removed, but failed to delete branch '$($wt.Branch)' with $delFlag."
            }
            Write-Output "Deleted branch: $($wt.Branch)"
        }
    }

    'prune' {
        & $gitExe -C $mainRoot worktree prune -v
        $entries = Get-AllWorktrees -GitExe $gitExe -RepoRoot $mainRoot
        $candidates = @($entries | Where-Object {
            (-not $_.IsMain) -and $_.Exists -and ($_.DirtyCount -eq 0) -and $_.HasDevRef -and ($_.AheadDev -eq 0)
        })
        if ($candidates.Count -eq 0) {
            Write-Output 'No clean, already-merged secondary worktrees to remove.'
        } else {
            Write-Output 'Clean worktrees already merged into dev (safe to remove):'
            foreach ($c in $candidates) {
                Write-Output "  - $($c.FolderName) | $($c.Branch) @ $($c.Head)"
            }
        }
    }
}

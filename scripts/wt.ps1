# ============================================================================
# Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
# NON-COMMERCIAL ATTRIBUTION LICENSE - 100% FREE / NOT FOR SALE.
# Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
#                    https://pan.quark.cn/s/1815c6081126
# Free non-commercial sharing & derivative works are permitted ONLY if 100%
# free with full MoonKnight / Venompool888 attribution preserved. Commercial
# use, monetization, resale, paid bundling, or removing author attribution
# (manually or via automated/AI tools) is strictly prohibited.
# See LICENSE and NOTICE in the repository root.
# ============================================================================
# Parallel Git worktree helper for multi-chat development (PowerShell 5.1+).
# Usage:
#   .\scripts\wt.ps1 list
#   .\scripts\wt.ps1 new <name> [-Base dev] [-Branch <branch>]
#   .\scripts\wt.ps1 remove <name> [-Force] [-DeleteBranch]
#   .\scripts\wt.ps1 prune

param(
    [Parameter(Position = 0)]
    [ValidateSet("list", "new", "remove", "prune", "help")]
    [string]$Command = "list",
    [Parameter(Position = 1)]
    [string]$Name = "",
    [string]$Base = "dev",
    [string]$Branch = "",
    [switch]$Force,
    [switch]$DeleteBranch
)

$ErrorActionPreference = "Stop"

function Resolve-GitExe {
    $candidates = @()
    $cmd = Get-Command git -ErrorAction SilentlyContinue
    if ($cmd) { $candidates += $cmd.Source }
    if ($env:LOCALAPPDATA) { $candidates += (Join-Path $env:LOCALAPPDATA "Programs\Git\cmd\git.exe") }
    if ($env:ProgramFiles) { $candidates += (Join-Path $env:ProgramFiles "Git\cmd\git.exe") }
    $gitExe = $candidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    if (-not $gitExe) {
        throw "Git executable not found. Install Git or add git.exe to PATH."
    }
    return $gitExe
}

function Normalize-Path([string]$p) {
    if (-not $p) { return "" }
    return ([System.IO.Path]::GetFullPath($p)).TrimEnd('\', '/')
}

function Resolve-MainRepoRoot([string]$gitExe) {
    $top = (& $gitExe -C $PSScriptRoot rev-parse --show-toplevel | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or -not $top) {
        throw "Failed to resolve git repository root from $PSScriptRoot"
    }
    $commonDir = (& $gitExe -C $PSScriptRoot rev-parse --git-common-dir | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or -not $commonDir) {
        throw "Failed to resolve git common dir from $PSScriptRoot"
    }
    if (-not [System.IO.Path]::IsPathRooted($commonDir)) {
        $commonDir = Join-Path $PSScriptRoot $commonDir
    }
    $commonFull = Normalize-Path $commonDir
    if ((Split-Path -Leaf $commonFull) -eq ".git") {
        return Normalize-Path (Split-Path -Parent $commonFull)
    }
    return Normalize-Path $top
}

function Get-WorktreeEntries([string]$gitExe, [string]$mainRoot) {
    $raw = @(& $gitExe -C $mainRoot worktree list --porcelain)
    if ($LASTEXITCODE -ne 0) {
        throw "git worktree list failed."
    }
    $items = @()
    $cur = $null
    foreach ($line in ($raw + "")) {
        if ($line -match '^worktree (.+)$') {
            $cur = [ordered]@{
                Path     = Normalize-Path $Matches[1]
                Head     = ""
                Branch   = ""
                Detached = $false
                Bare     = $false
            }
        } elseif ($null -ne $cur) {
            if ($line -match '^HEAD ([0-9a-fA-F]+)$') {
                $cur.Head = $Matches[1]
            } elseif ($line -match '^branch refs/heads/(.+)$') {
                $cur.Branch = $Matches[1]
            } elseif ($line -match '^branch (.+)$') {
                $cur.Branch = $Matches[1]
            } elseif ($line -eq 'detached') {
                $cur.Detached = $true
            } elseif ($line -eq 'bare') {
                $cur.Bare = $true
            } elseif ($line -eq '') {
                $isMain = $cur.Path.Equals($mainRoot, [System.StringComparison]::OrdinalIgnoreCase)
                $exists = Test-Path -LiteralPath $cur.Path
                $dirty = 0
                $aheadDev = "-"
                $aheadMain = "-"
                if ($exists -and $cur.Head) {
                    $st = @(& $gitExe -C $cur.Path status --porcelain)
                    $dirty = ($st | Where-Object { $_ -and $_.Trim() -ne "" }).Count
                    & $gitExe -C $mainRoot rev-parse --verify --quiet "refs/heads/dev" > $null 2>&1
                    if ($LASTEXITCODE -eq 0) {
                        $aheadDev = (& $gitExe -C $mainRoot rev-list --count "dev..$($cur.Head)" | Out-String).Trim()
                    }
                    & $gitExe -C $mainRoot rev-parse --verify --quiet "refs/heads/main" > $null 2>&1
                    if ($LASTEXITCODE -eq 0) {
                        $aheadMain = (& $gitExe -C $mainRoot rev-list --count "main..$($cur.Head)" | Out-String).Trim()
                    }
                }
                $shortHead = if ($cur.Head.Length -ge 7) { $cur.Head.Substring(0, 7) } else { $cur.Head }
                $branchLabel = if ($cur.Branch) { $cur.Branch } elseif ($cur.Detached) { "(detached)" } else { "(none)" }
                $items += [PSCustomObject]@{
                    Role      = if ($isMain) { "Main" } else { "WT" }
                    Slug      = if ($isMain) { "(main)" } else { Split-Path -Leaf $cur.Path }
                    Branch    = $branchLabel
                    Head      = $shortHead
                    FullHead  = $cur.Head
                    Dirty     = if ($exists) { $dirty } else { "MISSING" }
                    AheadDev  = $aheadDev
                    AheadMain = $aheadMain
                    Exists    = $exists
                    IsMain    = $isMain
                    Path      = $cur.Path
                }
                $cur = $null
            }
        }
    }
    return $items
}

function Show-Help {
    Write-Host @"
Parallel Worktree Helper (NRFW Open Beta Trainer)

Usage:
  .\scripts\wt.ps1 list
      List all active worktrees with branch, dirty count, and ahead counts vs dev/main.

  .\scripts\wt.ps1 new <name> [-Base dev] [-Branch <branch>]
      Create a sibling worktree under ..\<repo>-wt\<slug>.
      Default branch: feat/<slug> (or fix/<slug> when -Base main). If <name> contains '/', it is used as branch name.

  .\scripts\wt.ps1 remove <name> [-Force] [-DeleteBranch]
      Safely remove a worktree matched by slug, branch name, or full path.
      Refuses to remove the main worktree, dirty worktrees, or unmerged commits unless -Force is passed.

  .\scripts\wt.ps1 prune
      Run 'git worktree prune -v' and list clean, already-merged worktrees safe to remove.
"@
}

$GitExe = Resolve-GitExe
$MainRepoRoot = Resolve-MainRepoRoot -gitExe $GitExe
$WtRoot = Join-Path (Split-Path -Parent $MainRepoRoot) ((Split-Path -Leaf $MainRepoRoot) + "-wt")

switch ($Command) {
    "help" {
        Show-Help
    }
    "list" {
        $entries = Get-WorktreeEntries -gitExe $GitExe -mainRoot $MainRepoRoot
        $entries | Select-Object Role, Slug, Branch, Head, Dirty, AheadDev, AheadMain, Path | Format-Table -AutoSize
        Write-Host ("Worktree root: {0}" -f $WtRoot)
    }
    "new" {
        if (-not $Name -or $Name.Trim() -eq "") {
            throw "Usage: .\scripts\wt.ps1 new <name> [-Base dev] [-Branch <branch>]"
        }
        $trimmed = $Name.Trim()
        if ($trimmed -match '\.\.' -or $trimmed -match '\s' -or $trimmed -notmatch '^[A-Za-z0-9._/\-]+$') {
            throw "Invalid worktree name '$Name'. Use only letters, digits, '.', '_', '-', '/' without spaces or '..'."
        }
        $slug = ($trimmed -replace '[/\\]+', '-').Trim('-')
        if (-not $slug) {
            throw "Could not derive a valid directory slug from '$Name'."
        }

        $targetBranch = $Branch.Trim()
        if (-not $targetBranch) {
            if ($trimmed -match '/') {
                $targetBranch = $trimmed
            } elseif ($Base -eq "main") {
                $targetBranch = "fix/$slug"
            } else {
                $targetBranch = "feat/$slug"
            }
        }

        & $GitExe -C $MainRepoRoot rev-parse --verify --quiet "$Base^{commit}" > $null 2>&1
        if ($LASTEXITCODE -ne 0) {
            throw "Base ref '$Base' does not exist."
        }

        $targetPath = Join-Path $WtRoot $slug
        if (Test-Path -LiteralPath $targetPath) {
            throw "Target worktree path already exists: $targetPath"
        }

        New-Item -ItemType Directory -Force -Path $WtRoot | Out-Null

        $existingEntries = Get-WorktreeEntries -gitExe $GitExe -mainRoot $MainRepoRoot
        $busy = $existingEntries | Where-Object { $_.Branch -eq $targetBranch }
        if ($busy) {
            throw "Branch '$targetBranch' is already checked out at: $($busy.Path)"
        }

        & $GitExe -C $MainRepoRoot rev-parse --verify --quiet "refs/heads/$targetBranch" > $null 2>&1
        $branchExists = ($LASTEXITCODE -eq 0)

        if ($branchExists) {
            & $GitExe -C $MainRepoRoot -c core.longpaths=true worktree add $targetPath $targetBranch
        } else {
            & $GitExe -C $MainRepoRoot -c core.longpaths=true worktree add -b $targetBranch $targetPath $Base
        }
        if ($LASTEXITCODE -ne 0) {
            throw "git worktree add failed with exit code $LASTEXITCODE"
        }

        Write-Host ""
        Write-Host "Worktree ready:" -ForegroundColor Green
        Write-Host "  Path   : $targetPath"
        Write-Host "  Branch : $targetBranch ($(if ($branchExists) { 'existing' } else { "branched from $Base" }))"
        Write-Host ""
        Write-Host "Next steps:"
        Write-Host "  cd `"$targetPath`""
        Write-Host "  powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\test-session.ps1"
        Write-Host "  powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Dev"
        Write-Host ""
        Write-Host "When merged back into ${Base}, clean up from the main repo with:"
        Write-Host "  powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\wt.ps1 remove $slug -DeleteBranch"
    }
    "remove" {
        if (-not $Name -or $Name.Trim() -eq "") {
            throw "Usage: .\scripts\wt.ps1 remove <name> [-Force] [-DeleteBranch]"
        }
        $entries = Get-WorktreeEntries -gitExe $GitExe -mainRoot $MainRepoRoot
        $query = $Name.Trim()
        $queryNorm = $null
        if ($query -match '[\\/:]') {
            try { $queryNorm = Normalize-Path $query } catch { $queryNorm = $null }
        }
        $matches = @($entries | Where-Object {
            $_.Slug.Equals($query, [System.StringComparison]::OrdinalIgnoreCase) -or
            $_.Branch.Equals($query, [System.StringComparison]::OrdinalIgnoreCase) -or
            ($queryNorm -and $_.Path.Equals($queryNorm, [System.StringComparison]::OrdinalIgnoreCase))
        })
        if ($matches.Count -eq 0) {
            throw "No worktree matched '$Name'. Run '.\scripts\wt.ps1 list' to inspect active worktrees."
        }
        if ($matches.Count -gt 1) {
            throw "Multiple worktrees matched '$Name'. Use an exact slug or full path."
        }
        $target = $matches[0]
        if ($target.IsMain) {
            throw "Refusing to remove the main repository worktree: $($target.Path)"
        }

        if (-not $Force) {
            if ($target.Exists -and [int]$target.Dirty -gt 0) {
                throw "Worktree '$($target.Slug)' has $($target.Dirty) uncommitted/untracked entries. Commit/clean first or pass -Force."
            }
            $unmergedDev = ($target.AheadDev -ne "-" -and [int]$target.AheadDev -gt 0)
            $unmergedMain = ($target.AheadMain -ne "-" -and [int]$target.AheadMain -gt 0)
            if ($unmergedDev -and $unmergedMain) {
                throw "Worktree '$($target.Slug)' ($($target.Branch)) has commits ahead of both dev ($($target.AheadDev)) and main ($($target.AheadMain)). Merge first or pass -Force."
            }
        }

        $rmArgs = @("-C", $MainRepoRoot, "-c", "core.longpaths=true", "worktree", "remove")
        if ($Force) { $rmArgs += "--force" }
        $rmArgs += $target.Path
        & $GitExe @rmArgs
        if ($LASTEXITCODE -ne 0) {
            throw "git worktree remove failed for $($target.Path) (exit code $LASTEXITCODE)"
        }
        & $GitExe -C $MainRepoRoot worktree prune
        Write-Host "Removed worktree: $($target.Path) ($($target.Branch))" -ForegroundColor Green

        if ($DeleteBranch -and $target.Branch -and ($target.Branch -notin @("main", "dev", "(detached)", "(none)"))) {
            $delFlag = if ($Force) { "-D" } else { "-d" }
            & $GitExe -C $MainRepoRoot branch $delFlag $target.Branch
            if ($LASTEXITCODE -ne 0) {
                throw "Worktree removed, but failed to delete branch '$($target.Branch)' with $delFlag."
            }
            Write-Host "Deleted branch: $($target.Branch)" -ForegroundColor Green
        }
    }
    "prune" {
        & $GitExe -C $MainRepoRoot worktree prune -v
        $entries = Get-WorktreeEntries -gitExe $GitExe -mainRoot $MainRepoRoot
        $candidates = @($entries | Where-Object {
            (-not $_.IsMain) -and $_.Exists -and ($_.Dirty -eq 0) -and ($_.AheadDev -ne "-" -and [int]$_.AheadDev -eq 0)
        })
        if ($candidates.Count -eq 0) {
            Write-Host "No clean, already-merged secondary worktrees to remove."
        } else {
            Write-Host "Clean worktrees already merged into dev (safe to remove):" -ForegroundColor Yellow
            $candidates | Select-Object Slug, Branch, Head, Path | Format-Table -AutoSize
        }
    }
}

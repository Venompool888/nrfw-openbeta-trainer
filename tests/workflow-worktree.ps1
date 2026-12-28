# ============================================================================
# Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
# NON-COMMERCIAL ATTRIBUTION LICENSE - 100% FREE / NOT FOR SALE.
# See LICENSE and NOTICE in the repository root.
# ============================================================================
# Offline test suite for scripts/wt.ps1 (no network, no real worktrees touched).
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

$gitExe = Resolve-TestGit
$repo = Split-Path -Parent $PSScriptRoot
$base = [IO.Path]::GetFullPath((Join-Path $repo '.tmp'))
$root = Join-Path $base ('wt-test-' + [guid]::NewGuid().ToString('N'))
$primary = Join-Path $root 'fixture repo'
$oldLocal = $env:LOCALAPPDATA
$oldPath = $env:PATH
$env:PATH = "$(Split-Path -Parent $gitExe);$env:PATH"
$wt = Join-Path $primary 'scripts/wt.ps1'
$board = Join-Path $primary 'scripts/issues.ps1'
$results = @{ checks = 0 }

function Assert-Result($Ok, [string]$Description) {
    if (-not $Ok) { throw "FAILED $Description" }
    $results.checks++
    Write-Host "PASS $Description"
}
function Assert-Blocked([scriptblock]$Call, [string]$Expected) {
    try { $null = & $Call } catch {
        if ($_.Exception.Message -notmatch $Expected) { throw }
        Assert-Result $true "blocked $Expected"
        return
    }
    throw "Expected error $Expected"
}
function Invoke-TestGit {
    & $gitExe -C $primary @args
    if ($LASTEXITCODE -ne 0) { throw "Fixture Git failed: $args" }
}
function gh { throw 'Unexpected GitHub call' }

try {
    $env:LOCALAPPDATA = Join-Path $root 'local'
    $temporary = Join-Path $env:LOCALAPPDATA 'NRFW/nrfw-openbeta-trainer-wt/sandbox'
    $hotfixWt = Join-Path $env:LOCALAPPDATA 'NRFW/nrfw-openbeta-trainer-wt/hotfix'
    New-Item -ItemType Directory -Path "$primary/scripts", "$primary/src", $env:LOCALAPPDATA -Force | Out-Null

    foreach ($name in 'wt.ps1', 'issue-lib.ps1', 'issues.ps1', 'deploy-local.ps1') {
        Copy-Item -LiteralPath "$repo/scripts/$name" -Destination "$primary/scripts"
    }
    Set-Content -LiteralPath "$primary/.gitignore" -Value 'dist/', 'obj/', 'backups/', '.tmp/' -Encoding ASCII
    Set-Content -LiteralPath "$primary/src/ui_main.cpp" -Value '// Build: placeholder kBuildStampUtf8' -Encoding ASCII
    Set-Content -LiteralPath "$primary/src/app.rc" -Value '// NRFW_RC_PRODUCT_VERSION' -Encoding ASCII

    Invoke-TestGit init -q --initial-branch=main
    Invoke-TestGit config user.name WorkflowFixture
    Invoke-TestGit config user.email 'fixture@users.noreply.github.com'
    Invoke-TestGit config commit.gpgSign false
    Invoke-TestGit config core.autocrlf false
    Invoke-TestGit add .
    Invoke-TestGit commit -qm 'fixture base'
    Invoke-TestGit checkout -q -b dev

    $startOut = (& $wt start -Kind fix -Name sandbox) -join "`n"
    Assert-Result ($startOut -match '%LOCALAPPDATA%\\NRFW\\nrfw-openbeta-trainer-wt\\sandbox') 'start reports %LOCALAPPDATA% path without leaking user profile'
    Assert-Result (Test-Path -LiteralPath $temporary -PathType Container) 'worktree created under %LOCALAPPDATA%\NRFW\nrfw-openbeta-trainer-wt'
    Assert-Result (-not (& $gitExe -C $temporary status --porcelain)) 'new worktree is clean'
    Assert-Result ((& $gitExe -C $temporary branch --show-current) -eq 'fix/sandbox') 'new worktree branched as fix/sandbox'

    Assert-Blocked { & "$temporary/scripts/issues.ps1" start 1 } '主工作树'
    $unrelated = Join-Path $root 'other'
    & $gitExe init -q --initial-branch=dev $unrelated
    Assert-Blocked { & $board start 1 -Worktree $unrelated } '同一仓库'

    Set-Content -LiteralPath "$primary/revision.txt" -Value 'dev' -Encoding ASCII
    Invoke-TestGit add revision.txt
    Invoke-TestGit commit -qm 'dev changed'
    Assert-Result (((& $wt list) -join "`n") -match 'behind 1 vs dev') 'list detects drift vs dev'
    Assert-Blocked { & $wt finish -Name sandbox } 'sync'

    Set-Content -LiteralPath "$temporary/notes.txt" -Value 'local' -Encoding ASCII
    Assert-Blocked { & $wt sync -Name sandbox } 'uncommitted'

    & $gitExe -C $temporary add notes.txt
    & $gitExe -C $temporary commit -qm 'fixture change'
    & $wt sync -Name sandbox
    Assert-Result (((& $wt list) -join "`n") -match 'ahead 1 / behind 0 vs dev') 'sync catches up with dev'

    & $wt finish -Name fix/sandbox
    Assert-Result ((Test-Path -LiteralPath "$primary/notes.txt") -and -not (Test-Path -LiteralPath $temporary)) 'finish fast-forward merges and cleans worktree'

    & $wt start -Name hotfix -Base main
    Assert-Result ((Test-Path -LiteralPath $hotfixWt) -and ((& $gitExe -C $hotfixWt branch --show-current) -eq 'fix/hotfix')) 'start -Base main defaults Kind to fix and branches from main'
    & $wt remove -Name hotfix -DeleteBranch
    Assert-Result (-not (Test-Path -LiteralPath $hotfixWt)) 'remove cleans up hotfix worktree'

    Write-Host "PASS all $($results.checks) worktree checks"
} finally {
    $env:LOCALAPPDATA = $oldLocal
    $env:PATH = $oldPath
    $full = [IO.Path]::GetFullPath($root)
    if ((Split-Path -Parent $full) -eq $base -and (Split-Path -Leaf $full) -match '^wt-test-[0-9a-f]{32}$' -and (Test-Path -LiteralPath $full)) {
        Remove-Item -LiteralPath $full -Recurse -Force
    }
}

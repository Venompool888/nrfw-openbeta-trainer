# Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
# Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.
$ErrorActionPreference = 'Stop'
$zig = $env:ZIG_EXE
if (!$zig) { $zig = (Get-Command zig -ErrorAction SilentlyContinue).Source }
if (!$zig) {
    $zig = Get-ChildItem "$env:LOCALAPPDATA\Programs\zig" -Filter zig.exe -Recurse -Depth 2 |
        Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (!$zig) { throw 'Set ZIG_EXE or install Zig.' }

$root = Split-Path -Parent $PSScriptRoot
$fixture = Join-Path $root 'obj\updater_restart.exe'
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $fixture) | Out-Null
& $zig c++ -std=c++20 -O0 -Wall -Wextra -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DNOMINMAX -municode -static `
    '-Wl,--subsystem,windows' "$PSScriptRoot\updater_restart.cpp" -o $fixture `
    -luser32 -ladvapi32 -lwinhttp -lbcrypt -lshell32 -lws2_32 -liphlpapi -lole32
if ($LASTEXITCODE -ne 0) { throw 'Updater fixture build failed.' }

function Test-TrainerRestart([string]$OldName, [string]$NewName, [switch]$Blocked, [switch]$Locked) {
    # Exercise Unicode, spaces and a literal apostrophe in both install and temp paths.
    $dir = Join-Path $root ("obj\trainer's " + [char]0x66F4 + [char]0x65B0 + '-' + [guid]::NewGuid())
    $download = Join-Path $dir 'download'
    $src = Join-Path $download 'staged.exe'
    $old = Join-Path $dir $OldName
    $new = Join-Path $dir $NewName
    $lock = $null
    [IO.Directory]::CreateDirectory($download) | Out-Null
    try {
        [IO.File]::Copy($fixture, $old)
        [IO.File]::AppendAllText($old, 'old version')
        [IO.File]::Copy($fixture, $src)
        if ($Blocked) { [IO.Directory]::CreateDirectory($new) | Out-Null }
        if ($Locked) { $lock = [IO.File]::Create($new) }
        $proc = Start-Process -FilePath $old -ArgumentList '--apply' -PassThru -WindowStyle Hidden
        if (!$proc.WaitForExit(20000)) { throw 'Update handoff timed out.' }
        if ($Blocked -or $Locked) {
            if ($proc.ExitCode -ne 2 -or ![IO.File]::Exists($old)) { throw 'Failed handoff requested shutdown.' }
            Write-Host "PASS: unusable destination keeps the old trainer (locked file: $Locked)."
            return
        }
        if ($proc.ExitCode -ne 0) { throw "Update handoff failed ($($proc.ExitCode))." }
        $timer = [Diagnostics.Stopwatch]::StartNew()
        while (![IO.File]::Exists("$new.started") -or ($old -ne $new -and [IO.File]::Exists($old))) {
            if ($timer.ElapsedMilliseconds -gt 10000) { throw "Missing visible restart or old file left behind: $NewName" }
            Start-Sleep -Milliseconds 50
        }
        if ([IO.File]::Exists($src)) { throw 'Staged download was not installed.' }
        if ((Get-FileHash -LiteralPath $new).Hash -ne (Get-FileHash -LiteralPath $fixture).Hash) {
            throw 'Restarted the wrong build.'
        }
        Write-Host "PASS: $OldName -> $NewName"
    } finally {
        if ($lock) { $lock.Dispose() }
        # The replacement writes its marker immediately before exiting.
        if ((Resolve-Path -LiteralPath $dir).Path -ne $dir) { throw 'Unexpected test directory.' }
        for ($i = 0; $i -lt 40; $i++) {
            try { Remove-Item -LiteralPath $dir -Recurse -Force; break }
            catch { if ($i -eq 39) { throw }; Start-Sleep -Milliseconds 50 }
        }
    }
}

Test-TrainerRestart 'NRFW_OpenBeta_Trainer_v1.0.0.exe' 'NRFW_OpenBeta_Trainer_v2.0.0.exe'
Test-TrainerRestart 'NRFW_OpenBeta_Trainer_DEV.exe' 'NRFW_OpenBeta_Trainer_DEV.exe'
Test-TrainerRestart 'NRFW_OpenBeta_Trainer_v1.0.0.exe' 'NRFW_OpenBeta_Trainer_v2.0.0.exe' -Blocked
Test-TrainerRestart 'NRFW_OpenBeta_Trainer_v1.0.0.exe' 'NRFW_OpenBeta_Trainer_v2.0.0.exe' -Locked

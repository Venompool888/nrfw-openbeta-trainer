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
    [switch]$Debug,
    [switch]$Dev,
    [switch]$Release,
    [switch]$CoopDiagnostics,
    [switch]$CoopSyncProto,
    [switch]$RebuildAssets,
    [switch]$RebuildWeb,
    [switch]$TestUpgradeCosts,
    [string]$OutputPath = "",
    [switch]$TestToggles,
    [switch]$TestShortcuts,
    [switch]$TestClassGrid,
    [switch]$TestCoopSyncProto,
    [string]$BuildNote = ""
)

$ErrorActionPreference = "Stop"

$RootDir    = $PSScriptRoot
$SrcDir     = Join-Path $RootDir "src"
$ScriptsDir = Join-Path $RootDir "scripts"
$ObjDir     = Join-Path $RootDir "obj"
$DistDir    = Join-Path $RootDir "dist"

$TrainerVersion = "0.3.9"
$UpdaterApiPath = Join-Path $SrcDir "updater_api.hpp"
if (Test-Path $UpdaterApiPath) {
    $apiText = Get-Content -LiteralPath $UpdaterApiPath -Raw -Encoding UTF8
    if ($apiText -match 'kTrainerVersion\s*=\s*L"([^"]+)"') {
        $TrainerVersion = $Matches[1]
    }
}

if ($Release -and ($TrainerVersion -match '-dev')) {
    throw "Cannot run -Release build on dev version '$TrainerVersion'. Run 'node scripts/bump_version.mjs X.Y.Z' first."
}
$IsDevBuild = $Dev -or ((-not $Release) -and ($TrainerVersion -match '-dev'))

function Resolve-GitShortSha {
    $candidates = @()
    $cmd = Get-Command git -ErrorAction SilentlyContinue
    if ($cmd) { $candidates += $cmd.Source }
    if ($env:LOCALAPPDATA) { $candidates += (Join-Path $env:LOCALAPPDATA "Programs\Git\cmd\git.exe") }
    if ($env:ProgramFiles) { $candidates += (Join-Path $env:ProgramFiles "Git\cmd\git.exe") }
    $gitExe = $candidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    if (-not $gitExe) { return "" }
    try {
        $sha = (& $gitExe rev-parse --short HEAD 2>$null | Out-String).Trim()
        if (-not $sha -or $LASTEXITCODE -ne 0) { return "" }
        $dirty = (& $gitExe status --porcelain 2>$null | Out-String).Trim()
        if ($dirty) { $sha = "$sha+dirty" }
        return $sha
    } catch {
        return ""
    }
}
$GitSha = Resolve-GitShortSha

function Resolve-GitBranch {
    $candidates = @()
    $cmd = Get-Command git -ErrorAction SilentlyContinue
    if ($cmd) { $candidates += $cmd.Source }
    if ($env:LOCALAPPDATA) { $candidates += (Join-Path $env:LOCALAPPDATA "Programs\Git\cmd\git.exe") }
    if ($env:ProgramFiles) { $candidates += (Join-Path $env:ProgramFiles "Git\cmd\git.exe") }
    $gitExe = $candidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    if (-not $gitExe) { return "unknown" }
    try {
        $br = (& $gitExe rev-parse --abbrev-ref HEAD 2>$null | Out-String).Trim()
        if (-not $br -or $LASTEXITCODE -ne 0) { return "unknown" }
        return $br
    } catch {
        return "unknown"
    }
}
$GitBranch = Resolve-GitBranch
$IsDirty = $GitSha.EndsWith('+dirty')
$DirtyLabel = if ($IsDirty) { 'dirty' } else { 'clean' }
$BuiltAt = (Get-Date).ToString('yyyy-MM-dd HH:mm')
$SafeBuildNote = ($BuildNote -replace '[\r\n";\\]+', ' ').Trim()
$StampSha = if ($GitSha -ne "") { $GitSha } else { "unknown" }
$SafeBranch = ($GitBranch -replace '[\r\n";\\]+', ' ').Trim()
$BuildStamp = "$TrainerVersion | $StampSha ($SafeBranch, $DirtyLabel) | $BuiltAt"
if ($SafeBuildNote -ne "") {
    $BuildStamp = "$BuildStamp | note: $SafeBuildNote"
}

if ($IsDevBuild) {
    $ExeName = "NRFW_OpenBeta_Trainer_DEV.exe"
    if ($CoopSyncProto) {
        $ExeName = "NRFW_OpenBeta_Trainer_DEV_coop_proto.exe"
    } elseif ($CoopDiagnostics) {
        $ExeName = "NRFW_OpenBeta_Trainer_DEV_coop_trace.exe"
    }
    $OutExe = if ($OutputPath -ne "") { $OutputPath } else { Join-Path (Join-Path $DistDir "dev") $ExeName }
} else {
    $ExeName = "NRFW_OpenBeta_Trainer_v$TrainerVersion.exe"
    if ($CoopSyncProto) {
        $ExeName = "NRFW_OpenBeta_Trainer_v${TrainerVersion}_coop_proto.exe"
    } elseif ($CoopDiagnostics) {
        $ExeName = "NRFW_OpenBeta_Trainer_v${TrainerVersion}_coop_trace.exe"
    }
    $OutExe = if ($OutputPath -ne "") { $OutputPath } else { Join-Path $DistDir $ExeName }
}
$StageExe   = Join-Path $ObjDir "NRFW_OpenBeta_Trainer.stage.exe"

function Resolve-ZigCompiler {
    if ($env:ZIG_EXE -and (Test-Path $env:ZIG_EXE)) {
        return $env:ZIG_EXE
    }
    $cmd = Get-Command zig -ErrorAction SilentlyContinue
    if ($cmd) {
        return $cmd.Source
    }
    if ($env:LOCALAPPDATA) {
        $zigRoot = Join-Path $env:LOCALAPPDATA "Programs\zig"
        if (Test-Path $zigRoot) {
            $found = Get-ChildItem -Path $zigRoot -Filter "zig.exe" -Recurse -Depth 2 -ErrorAction SilentlyContinue |
                     Sort-Object FullName -Descending |
                     Select-Object -First 1
            if ($found) {
                return $found.FullName
            }
        }
    }
    throw "Zig compiler not found. Install Zig (0.17+) on PATH or set ZIG_EXE."
}

function Resolve-NodeExe {
    if ($env:NODE_EXE -and (Test-Path $env:NODE_EXE)) {
        return $env:NODE_EXE
    }
    $cmd = Get-Command node -ErrorAction SilentlyContinue
    if ($cmd) {
        return $cmd.Source
    }
    $candidates = @()
    if ($env:LOCALAPPDATA) {
        $candidates += (Join-Path $env:LOCALAPPDATA "Programs\nodejs\node.exe")
    }
    if ($env:ProgramFiles) {
        $candidates += (Join-Path $env:ProgramFiles "nodejs\node.exe")
    }
    foreach ($p in $candidates) {
        if (Test-Path $p) {
            return $p
        }
    }
    return ""
}

$ZigExe  = Resolve-ZigCompiler
$NodeExe = Resolve-NodeExe

New-Item -ItemType Directory -Force -Path $ObjDir  | Out-Null
New-Item -ItemType Directory -Force -Path $DistDir | Out-Null

# All fixtures include memory_engine.cpp and operate only on test memory.
function Invoke-TrainerFixture([string]$FixtureName) {
    $TestExe = Join-Path $ObjDir "$FixtureName.exe"
    $TestSources = @(
        (Join-Path $RootDir "tests\$FixtureName.cpp"),
        (Join-Path $SrcDir "toggle_update.S"),
        (Join-Path $SrcDir "shortcut_check.S"),
        (Join-Path $SrcDir "il2cpp_resolver.cpp"),
        (Join-Path $SrcDir "item_catalog.cpp"),
        (Join-Path $SrcDir "shortcut_catalog.cpp")
    )
    foreach ($optCat in @("finley_catalog.cpp", "whisper_catalog.cpp")) {
        $optPath = Join-Path $SrcDir $optCat
        if (Test-Path $optPath) {
            $TestSources += $optPath
        }
    }
    $isUiFixture = $FixtureName -in @("shortcut_ui", "class_grid_ui")
    if ($isUiFixture) {
        # Test with the same packaged artwork as the desktop app.
        if (!$NodeExe) { throw "Node.js is required to package the UI fixture resources" }
        & $NodeExe (Join-Path $ScriptsDir "pack_web.mjs") --skip-icons --if-stale
        if ($LASTEXITCODE -ne 0) { throw "$FixtureName resource packing failed ($LASTEXITCODE)" }
        $UiRes = Join-Path $ObjDir "$FixtureName.res"
        & $ZigExe rc "/I$SrcDir" "/fo" $UiRes (Join-Path $SrcDir "app.rc")
        if ($LASTEXITCODE -ne 0) { throw "$FixtureName resource compilation failed ($LASTEXITCODE)" }
        $TestSources += @($UiRes, (Join-Path $SrcDir "remote_server.cpp"), (Join-Path $SrcDir "asset_loader.cpp"),
                          "-lgdi32", "-lcomctl32", "-ldwmapi", "-luxtheme", "-lmsimg32", "-lwindowscodecs")
    }
    if ($isUiFixture -or $FixtureName -eq "shortcuts") {
        $TestSources += @((Join-Path $SrcDir "updater.cpp"), (Join-Path $SrcDir "asset_manifest.cpp"),
                          "-lwinhttp", "-lshell32", "-lws2_32", "-liphlpapi", "-lbcrypt", "-lole32")
    }
    & $ZigExe c++ -target x86_64-windows-gnu -std=c++20 -O2 -s -static -Wall -Wextra `
        -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DNOMINMAX -fno-access-control `
        "-I$SrcDir" @TestSources -o $TestExe -luser32 -ladvapi32
    if ($LASTEXITCODE -ne 0) { throw "$FixtureName failed to build ($LASTEXITCODE)" }
    & $TestExe
    if ($LASTEXITCODE -ne 0) { throw "$FixtureName failed ($LASTEXITCODE)" }
}

if ($TestUpgradeCosts -or $TestToggles -or $TestShortcuts -or $TestClassGrid -or $TestCoopSyncProto) {
    if ($TestCoopSyncProto) {
        $TestExe = Join-Path $ObjDir "coop_sync_proto.exe"
        $TestSources = @(
            (Join-Path $RootDir "tests\coop_sync_proto.cpp"),
            (Join-Path $SrcDir "coop_sync_proto.S"),
            (Join-Path $SrcDir "toggle_update.S"),
            (Join-Path $SrcDir "shortcut_check.S"),
            (Join-Path $SrcDir "il2cpp_resolver.cpp"),
            (Join-Path $SrcDir "item_catalog.cpp"),
            (Join-Path $SrcDir "shortcut_catalog.cpp"),
            (Join-Path $SrcDir "finley_catalog.cpp"),
            (Join-Path $SrcDir "whisper_catalog.cpp")
        )
        & $ZigExe c++ -target x86_64-windows-gnu -std=c++20 -O2 -UNDEBUG -s -static -Wall -Wextra `
            -DNRFW_COOP_SYNC_PROTO -DNRFW_COOP_DIAGNOSTICS `
            -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DNOMINMAX -fno-access-control `
            "-I$SrcDir" @TestSources -o $TestExe -luser32 -ladvapi32
        if ($LASTEXITCODE -ne 0) { throw "coop_sync_proto failed to build ($LASTEXITCODE)" }
        & $TestExe
        if ($LASTEXITCODE -ne 0) { throw "coop_sync_proto failed ($LASTEXITCODE)" }
    }
    if ($TestClassGrid) { Invoke-TrainerFixture "class_grid_ui" }
    if ($TestUpgradeCosts) { Invoke-TrainerFixture "upgrade_costs" }
    if ($TestToggles) { Invoke-TrainerFixture "toggle_lifetime" }
    if ($TestShortcuts) {
        Invoke-TrainerFixture "shortcuts"
        Invoke-TrainerFixture "shortcut_ui"
        if (!$NodeExe) { throw "Node.js is required to test the shortcut client" }
        & $NodeExe (Join-Path $RootDir "tests\shortcut_api.mjs")
        if ($LASTEXITCODE -ne 0) { throw "Shortcut client tests failed ($LASTEXITCODE)" }
    }
    return
}

# Clean up any previously parked old running binaries that have since exited
Get-ChildItem -Path $ObjDir -Filter "NRFW_OpenBeta_Trainer.*.bak" -ErrorAction SilentlyContinue | ForEach-Object {
    Remove-Item -Force -Path $_.FullName -ErrorAction SilentlyContinue
}

# 0. Ensure embedded Open Beta UI-kit / icon asset pack exists when pack_assets.mjs is present
$PackScript  = Join-Path $ScriptsDir "pack_assets.mjs"
$AssetPak    = Join-Path $SrcDir "nrfw_assets.pak"
$AssetHeader = Join-Path $SrcDir "asset_manifest.hpp"
if ((Test-Path $PackScript) -and ($RebuildAssets -or -not (Test-Path $AssetPak) -or -not (Test-Path $AssetHeader))) {
    if ($NodeExe -eq "") {
        throw "Node.js not found to run $PackScript"
    }
    Write-Host "[0/3] Packing Open Beta UI-kit & icon assets..."
    & $NodeExe $PackScript
    if ($LASTEXITCODE -ne 0) {
        throw "Asset packing failed with exit code $LASTEXITCODE"
    }
}

# 0b. Ensure embedded LAN Web companion asset pack exists and is up to date
$PackWebScript = Join-Path $ScriptsDir "pack_web.mjs"
$WebAssetPak   = Join-Path $SrcDir "web_assets.pak"
$AppIcoFile    = Join-Path $SrcDir "app.ico"
if (Test-Path $PackWebScript) {
    if ($NodeExe -eq "") {
        throw "Node.js not found to run $PackWebScript"
    }
    if ($RebuildWeb -or $RebuildAssets -or -not (Test-Path $AppIcoFile)) {
        Write-Host "[0b/3] Packing LAN Web companion assets (web_assets.pak)..."
        & $NodeExe $PackWebScript
    } else {
        Write-Host "[0b/3] Checking LAN Web companion assets (web_assets.pak)..."
        & $NodeExe $PackWebScript --skip-icons --if-stale
    }
    if ($LASTEXITCODE -ne 0) {
        throw "Web asset packing failed with exit code $LASTEXITCODE"
    }
}

# 1. Generate build_stamp.h and compile Win32 resources (manifest + version info + embedded nrfw_assets.pak)
$StampHeader = Join-Path $ObjDir "build_stamp.h"
$StampEscaped = $BuildStamp.Replace('\', '\\').Replace('"', '\"')
$StampLines = @(
    "#pragma once",
    "#define NRFW_BUILD_STAMP_STR `"$StampEscaped`""
)
if ($IsDevBuild -or ($SafeBuildNote -ne "")) {
    $StampLines += "#define NRFW_RC_PRODUCT_VERSION `"$StampEscaped`""
}
[System.IO.File]::WriteAllText($StampHeader, ($StampLines -join "`r`n") + "`r`n", [System.Text.UTF8Encoding]::new($false))

$RcFile  = Join-Path $SrcDir "app.rc"
$ResFile = Join-Path $ObjDir "app.res"
$LinkInputs = @()

if (Test-Path $RcFile) {
    Write-Host "[1/3] Compiling resources (app.rc)..."
    & $ZigExe rc "/I$SrcDir" "/I$ObjDir" "/d" "NRFW_HAS_BUILD_STAMP_H" "/fo" $ResFile $RcFile
    if ($LASTEXITCODE -ne 0) {
        throw "Resource compilation failed with exit code $LASTEXITCODE"
    }
    $LinkInputs += $ResFile
}

# 2. Collect C++ sources
$Sources = @()
foreach ($optional in @(
    "il2cpp_resolver.cpp",
    "memory_engine.cpp",
    "toggle_update.S",
    "shortcut_check.S",
    "updater.cpp",
    "item_catalog.cpp",
    "shortcut_catalog.cpp",
    "finley_catalog.cpp",
    "whisper_catalog.cpp",
    "asset_manifest.cpp",
    "asset_loader.cpp",
    "remote_server.cpp",
    "ui_main.cpp"
)) {
    $full = Join-Path $SrcDir $optional
    if (Test-Path $full) {
        $Sources += $full
    } elseif ($optional -in @("memory_engine.cpp", "toggle_update.S", "shortcut_check.S", "ui_main.cpp")) {
        throw "Missing required source file: $full"
    }
}

$OptFlags = if ($Debug) { @("-O0", "-g") } else { @("-O2", "-s") }
$OptFlags += "-I$ObjDir"
$OptFlags += "-DNRFW_HAS_BUILD_STAMP_H"
$OptFlags += "-DNRFW_BUILD_IS_DEV=$(if ($IsDevBuild) { 1 } else { 0 })"
if ($GitSha -ne "") {
    $OptFlags += "-DNRFW_BUILD_GIT_SHA=\`"$GitSha\`""
}
if ($CoopSyncProto) {
    $Sources += (Join-Path $SrcDir "coop_sync_proto.S")
    $OptFlags += @("-DNRFW_COOP_SYNC_PROTO", "-DNRFW_COOP_DIAGNOSTICS")
} elseif ($CoopDiagnostics) {
    $OptFlags += "-DNRFW_COOP_DIAGNOSTICS"
}

$CompileArgs = @(
    "c++",
    "-target", "x86_64-windows-gnu",
    "-std=c++20",
    "-Wall", "-Wextra",
    "-DUNICODE", "-D_UNICODE",
    "-DWIN32_LEAN_AND_MEAN", "-DNOMINMAX",
    "-municode",
    "-static",
    "-Wl,--subsystem,windows",
    "-I$SrcDir"
) + $OptFlags + $Sources + $LinkInputs + @(
    "-o", $StageExe,
    "-luser32",
    "-lgdi32",
    "-lcomctl32",
    "-ldwmapi",
    "-luxtheme",
    "-lmsimg32",
    "-lshell32",
    "-lole32",
    "-ladvapi32",
    "-lwinhttp",
    "-lbcrypt",
    "-lwindowscodecs",
    "-lws2_32",
    "-liphlpapi"
)

Write-Host "[2/3] Building $(Split-Path -Leaf $OutExe)..."
& $ZigExe @CompileArgs
if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE"
}

# 3. Verify PE import table has ZERO non-system DLL dependencies
Write-Host "[3/4] Auditing PE import table..."
$bytes = [System.IO.File]::ReadAllBytes($StageExe)
$peOff = [BitConverter]::ToInt32($bytes, 0x3C)
$peSig = [BitConverter]::ToUInt32($bytes, $peOff)
if ($peSig -ne 0x00004550) {
    throw "Invalid PE signature: 0x$($peSig.ToString('X8'))"
}
$numSec = [BitConverter]::ToUInt16($bytes, $peOff + 6)
$optSize = [BitConverter]::ToUInt16($bytes, $peOff + 20)
$peMagic = [BitConverter]::ToUInt16($bytes, $peOff + 24)
if ($peMagic -ne 0x020B) {
    throw "Expected PE32+ (0x020B) binary, got 0x$($peMagic.ToString('X4'))"
}
$subsystem = [BitConverter]::ToUInt16($bytes, $peOff + 24 + 68)
if ($subsystem -ne 2) {
    throw "Expected GUI subsystem (2), got Subsystem=$subsystem"
}
$impRva = [BitConverter]::ToUInt32($bytes, $peOff + 24 + 120)

$secOff = $peOff + 24 + $optSize
$secs = @()
for ($i = 0; $i -lt $numSec; $i++) {
    $o = $secOff + $i * 40
    $secs += [PSCustomObject]@{
        VA  = [BitConverter]::ToUInt32($bytes, $o + 12)
        VS  = [BitConverter]::ToUInt32($bytes, $o + 8)
        Raw = [BitConverter]::ToUInt32($bytes, $o + 20)
        RS  = [BitConverter]::ToUInt32($bytes, $o + 16)
    }
}

function Convert-RvaToOffset([uint32]$rva) {
    foreach ($s in $secs) {
        $sz = [Math]::Max($s.VS, $s.RS)
        if ($rva -ge $s.VA -and $rva -lt ($s.VA + $sz)) {
            return [int]($rva - $s.VA + $s.Raw)
        }
    }
    return -1
}

$imports = @()
$off = Convert-RvaToOffset $impRva
while ($off -ge 0) {
    $nameRva = [BitConverter]::ToUInt32($bytes, $off + 12)
    if ($nameRva -eq 0) { break }
    $nOff = Convert-RvaToOffset $nameRva
    if ($nOff -lt 0) { break }
    $end = $nOff
    while ($bytes[$end] -ne 0) { $end++ }
    $imports += [System.Text.Encoding]::ASCII.GetString($bytes, $nOff, $end - $nOff)
    $off += 20
}

$forbidden = $imports | Where-Object {
    $_ -match "libstdc\+\+|libgcc|winpthread|vcruntime|msvcp"
}
if ($forbidden) {
    throw "Non-system DLL dependencies detected: $($forbidden -join ', ')"
}

# 4. Verify MoonKnight / Venompool888 copyright, freeware notices, and PE VERSIONINFO
Write-Host "[4/4] Auditing MoonKnight / Venompool888 copyright & freeware attribution..."
function Test-BinaryContainsUtf16([byte[]]$Haystack, [string]$Needle) {
    $pat = [System.Text.Encoding]::Unicode.GetBytes($Needle)
    if ($pat.Length -eq 0 -or $pat.Length -gt $Haystack.Length) { return $false }
    $limit = $Haystack.Length - $pat.Length
    $first = $pat[0]
    for ($i = 0; $i -le $limit; $i++) {
        if ($Haystack[$i] -ne $first) { continue }
        $matched = $true
        for ($j = 1; $j -lt $pat.Length; $j++) {
            if ($Haystack[$i + $j] -ne $pat[$j]) {
                $matched = $false
                break
            }
        }
        if ($matched) { return $true }
    }
    return $false
}

$zhAntiResale = -join ([char]0x4E25, [char]0x7981, [char]0x5012, [char]0x5356)
$zhFreeware   = -join ([char]0x514D, [char]0x8D39, [char]0x65E0, [char]0x507F)
foreach ($probe in @(
    @{ Name = 'MoonKnight';   Text = 'MoonKnight' },
    @{ Name = 'Venompool888'; Text = 'Venompool888' },
    @{ Name = 'NOT FOR SALE'; Text = 'NOT FOR SALE' },
    @{ Name = 'zh-anti-resale'; Text = $zhAntiResale },
    @{ Name = 'zh-freeware';    Text = $zhFreeware }
)) {
    if (-not (Test-BinaryContainsUtf16 -Haystack $bytes -Needle $probe.Text)) {
        throw "Copyright provenance audit failed: missing UTF-16LE marker '$($probe.Name)' in binary."
    }
}

$fvi = [System.Diagnostics.FileVersionInfo]::GetVersionInfo($StageExe)
foreach ($field in @(
    @{ Name = 'CompanyName';     Value = [string]$fvi.CompanyName },
    @{ Name = 'LegalCopyright';  Value = [string]$fvi.LegalCopyright },
    @{ Name = 'FileDescription'; Value = [string]$fvi.FileDescription },
    @{ Name = 'ProductName';     Value = [string]$fvi.ProductName }
)) {
    if (($field.Value -notmatch 'MoonKnight') -or ($field.Value -notmatch 'Venompool888')) {
        throw "PE VERSIONINFO audit failed: $($field.Name)='$($field.Value)' must contain MoonKnight and Venompool888."
    }
}
if ([string]$fvi.LegalCopyright -notmatch 'All Rights Reserved') {
    throw "PE VERSIONINFO audit failed: LegalCopyright must contain 'All Rights Reserved'."
}
Write-Host "Attribution audit OK: $($fvi.LegalCopyright)"

# Deploy staged exe into $OutExe (safely parks a locked running instance into obj\ without killing it)
$outParent = Split-Path -Parent $OutExe
if ($outParent) {
    New-Item -ItemType Directory -Force -Path $outParent | Out-Null
}
if (Test-Path $OutExe) {
    try {
        Remove-Item -Force -Path $OutExe -ErrorAction Stop
    } catch {
        $parkPath = Join-Path $ObjDir ("NRFW_OpenBeta_Trainer." + (Get-Date -Format "yyyyMMddHHmmss") + ".bak")
        Move-Item -Force -Path $OutExe -Destination $parkPath
        Write-Host "Note: Parked currently running binary to $parkPath"
    }
}
Move-Item -Force -Path $StageExe -Destination $OutExe

$sizeKb = [Math]::Round((Get-Item $OutExe).Length / 1024.0, 1)
Write-Host "Build succeeded: $OutExe ($sizeKb KB, Subsystem=$subsystem)"
Write-Host "Imported DLLs ($($imports.Count)): $($imports -join ', ')"

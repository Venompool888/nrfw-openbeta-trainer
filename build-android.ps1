# ============================================================================
# Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
# NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
# Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
#                    https://pan.quark.cn/s/f2975fac53da
# Free non-commercial sharing & derivative works are permitted ONLY if 100%
# free with full MoonKnight / Venompool888 attribution preserved. Commercial
# use, monetization, resale, paid bundling, or removing author attribution
# (manually or via automated/AI tools) is strictly prohibited.
# See LICENSE and NOTICE in the repository root.
# ============================================================================

param(
    [switch]$IconsOnly,
    [switch]$SkipIcons,
    [switch]$Dev,
    [switch]$Release,
    [string]$OutputApk = ""
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$RepoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$AndroidDir = Join-Path $RepoRoot "android"
$AssetsDir = Join-Path $AndroidDir "app\src\main\assets"
$ResDir = Join-Path $AndroidDir "app\src\main\res"
$PakPath = Join-Path $RepoRoot "src\nrfw_assets.pak"
$WebDir = Join-Path $RepoRoot "web"
$DistDir = Join-Path $RepoRoot "dist"
$TrainerVersion = "0.3.9"
$UpdaterApiPath = Join-Path $RepoRoot "src\updater_api.hpp"
if (Test-Path $UpdaterApiPath) {
    $apiText = Get-Content -LiteralPath $UpdaterApiPath -Raw -Encoding UTF8
    if ($apiText -match 'kTrainerVersion\s*=\s*L"([^"]+)"') {
        $TrainerVersion = $Matches[1]
    }
}
if ($Release -and ($TrainerVersion -match '-dev')) {
    throw "Cannot run -Release APK build on dev version '$TrainerVersion'. Run 'node scripts/bump_version.mjs X.Y.Z' first."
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

if (-not $OutputApk) {
    if ($IsDevBuild) {
        $OutputApk = Join-Path $DistDir "dev\NRFW_OpenBeta_Companion_DEV.apk"
    } else {
        $OutputApk = Join-Path $DistDir "NRFW_OpenBeta_Companion_v$TrainerVersion.apk"
    }
}

function Write-Step([string]$msg) {
    Write-Host "==> $msg" -ForegroundColor Yellow
}

function Extract-NpakEntry([string]$pakFile, [int]$entryIndex) {
    $fs = [System.IO.File]::OpenRead($pakFile)
    try {
        $br = New-Object System.IO.BinaryReader($fs)
        $magic = [System.Text.Encoding]::ASCII.GetString($br.ReadBytes(4))
        $version = $br.ReadUInt32()
        $count = $br.ReadUInt32()
        $null = $br.ReadUInt32() # reserved
        if ($magic -ne "NPAK" -or $version -ne 1) {
            throw "Invalid NPAK header: magic=$magic version=$version"
        }
        if ($entryIndex -lt 0 -or $entryIndex -ge $count) {
            throw "NPAK entry index out of range: $entryIndex (count=$count)"
        }
        $fs.Seek(16 + ($entryIndex * 12), [System.IO.SeekOrigin]::Begin) | Out-Null
        $offset = $br.ReadUInt32()
        $size = $br.ReadUInt32()
        $null = $br.ReadUInt16() # width
        $null = $br.ReadUInt16() # height
        $fs.Seek($offset, [System.IO.SeekOrigin]::Begin) | Out-Null
        return $br.ReadBytes($size)
    } finally {
        $fs.Dispose()
    }
}

function New-RoundedRectPath([float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $r * 2
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    return $path
}

function Generate-LauncherIcons([string]$pakFile, [string]$resRoot) {
    Write-Step "Generating Cerim Whisper adaptive & legacy launcher icons via scripts/pack_web.mjs..."
    $packWeb = Join-Path $PSScriptRoot "scripts\pack_web.mjs"
    $nodeExe = (Get-Command node -ErrorAction SilentlyContinue).Source
    if (-not $nodeExe) {
        $cand = Join-Path $env:LOCALAPPDATA "Programs\nodejs\node.exe"
        if (Test-Path $cand) { $nodeExe = $cand }
    }
    if (-not $nodeExe -or -not (Test-Path $packWeb)) {
        throw "Node.js or scripts/pack_web.mjs not found for Whisper icon generation."
    }
    & $nodeExe $packWeb
    if ($LASTEXITCODE -ne 0) {
        throw "pack_web.mjs failed with exit code $LASTEXITCODE"
    }

    $fgDir = Join-Path $resRoot "drawable-nodpi"
    New-Item -ItemType Directory -Force -Path $fgDir | Out-Null
    # Extract additional official painterly UI PNGs for native Android Connection Hub
    $extraSprites = @{
        "img_logo_horizontal.png"    = 42
        "img_divider_wicked.png"     = 36
        "img_ornament_top.png"       = 38
        "img_header_banner_gold.png" = 35
    }
    foreach ($name in $extraSprites.Keys) {
        $idx = $extraSprites[$name]
        $raw = Extract-NpakEntry -pakFile $pakFile -entryIndex $idx
        [System.IO.File]::WriteAllBytes((Join-Path $fgDir $name), $raw)
    }
}

function Ensure-Jdk21 {
    $jdk21 = Join-Path $env:LOCALAPPDATA "Programs\jdk-21"
    if (Test-Path (Join-Path $jdk21 "bin\java.exe")) {
        return $jdk21
    }
    Write-Step "Downloading portable Temurin JDK 21..."
    $tmp = Join-Path $env:TEMP "nrfw-jdk21"
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $zip = Join-Path $tmp "jdk21.zip"
    Invoke-WebRequest -Uri "https://api.adoptium.net/v3/binary/latest/21/ga/windows/x64/jdk/hotspot/normal/eclipse" -OutFile $zip -UseBasicParsing
    $ext = Join-Path $tmp "extract"
    if (Test-Path $ext) { Remove-Item -Recurse -Force $ext }
    Expand-Archive -Path $zip -DestinationPath $ext -Force
    $inner = Get-ChildItem -Path $ext -Directory | Select-Object -First 1
    New-Item -ItemType Directory -Force -Path (Split-Path $jdk21) | Out-Null
    Move-Item -Path $inner.FullName -Destination $jdk21
    Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
    return $jdk21
}

function Ensure-Gradle {
    $gradleDir = Join-Path $env:LOCALAPPDATA "Programs\gradle-8.11.1"
    $gradleBat = Join-Path $gradleDir "bin\gradle.bat"
    if (Test-Path $gradleBat) {
        return $gradleBat
    }
    $onPath = Get-Command gradle.bat -ErrorAction SilentlyContinue
    if ($onPath) { return $onPath.Source }

    Write-Step "Downloading Gradle 8.11.1..."
    $tmp = Join-Path $env:TEMP "nrfw-gradle"
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $zip = Join-Path $tmp "gradle-8.11.1-bin.zip"
    Invoke-WebRequest -Uri "https://services.gradle.org/distributions/gradle-8.11.1-bin.zip" -OutFile $zip -UseBasicParsing
    $ext = Join-Path $tmp "extract"
    if (Test-Path $ext) { Remove-Item -Recurse -Force $ext }
    Expand-Archive -Path $zip -DestinationPath $ext -Force
    $inner = Get-ChildItem -Path $ext -Directory | Select-Object -First 1
    Move-Item -Path $inner.FullName -Destination $gradleDir
    Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
    return $gradleBat
}

function Ensure-AndroidSdk([string]$javaHome) {
    $sdk = Join-Path $env:LOCALAPPDATA "Android\Sdk"
    if ($env:ANDROID_HOME -and (Test-Path (Join-Path $env:ANDROID_HOME "platforms\android-35\android.jar"))) {
        return $env:ANDROID_HOME
    }
    $sdkManager = Join-Path $sdk "cmdline-tools\latest\bin\sdkmanager.bat"
    if (-not (Test-Path $sdkManager)) {
        Write-Step "Downloading Android SDK command-line tools..."
        $tmp = Join-Path $env:TEMP "nrfw-cmdline-tools"
        New-Item -ItemType Directory -Force -Path $tmp | Out-Null
        $zip = Join-Path $tmp "cmdline-tools.zip"
        Invoke-WebRequest -Uri "https://dl.google.com/android/repository/commandlinetools-win-13114758_latest.zip" -OutFile $zip -UseBasicParsing
        $ext = Join-Path $tmp "extract"
        if (Test-Path $ext) { Remove-Item -Recurse -Force $ext }
        Expand-Archive -Path $zip -DestinationPath $ext -Force
        New-Item -ItemType Directory -Force -Path (Join-Path $sdk "cmdline-tools") | Out-Null
        Move-Item -Path (Join-Path $ext "cmdline-tools") -Destination (Join-Path $sdk "cmdline-tools\latest")
        Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
    }
    if (-not (Test-Path (Join-Path $sdk "platforms\android-35\android.jar")) -or
        -not (Test-Path (Join-Path $sdk "build-tools\35.0.0\apksigner.bat"))) {
        Write-Step "Installing Android SDK platform-tools, android-35, build-tools 35.0.0..."
        $env:JAVA_HOME = $javaHome
        $env:PATH = "$javaHome\bin;$env:PATH"
        ("y`n" * 30) | & $sdkManager "--sdk_root=$sdk" --licenses | Out-Null
        & $sdkManager "--sdk_root=$sdk" "platform-tools" "platforms;android-35" "build-tools;35.0.0"
        if ($LASTEXITCODE -ne 0) {
            throw "sdkmanager failed with exit code $LASTEXITCODE"
        }
    }
    return $sdk
}

# 1. Verify source NPAK exists
if (-not (Test-Path $PakPath)) {
    throw "Missing source asset archive: $PakPath"
}

# 2. Generate launcher icons
if (-not $SkipIcons) {
    Generate-LauncherIcons -pakFile $PakPath -resRoot $ResDir
}
if ($IconsOnly) {
    Write-Step "Icons generated successfully."
    exit 0
}

# 3. Sync bundled assets (nrfw_assets.pak + web/mobile + web/shared + web/manifest.json)
Write-Step "Syncing bundled assets into android/app/src/main/assets/..."
$mobileSrc = Join-Path $WebDir "mobile"
$sharedSrc = Join-Path $WebDir "shared"
$manifestSrc = Join-Path $WebDir "manifest.json"
if (-not (Test-Path (Join-Path $mobileSrc "index.html"))) {
    throw "Missing web/mobile/index.html — wait for mobile web UI before running full APK build."
}
if (-not (Test-Path (Join-Path $sharedSrc "api.js"))) {
    throw "Missing web/shared/api.js."
}
$sfxSrc = Join-Path $sharedSrc "sfx"
if (-not (Test-Path $sfxSrc)) {
    throw "Missing web/shared/sfx directory — official game UI audio clips are required."
}
$expectedSfxRoles = @("tap", "tab", "primary", "toggleOn", "toggleOff", "coin", "sheetOpen", "sheetClose", "success", "error")
$sfxClips = @()
foreach ($role in $expectedSfxRoles) {
    $mp3File = Join-Path $sfxSrc "$role.mp3"
    $wavFile = Join-Path $sfxSrc "$role.wav"
    if (Test-Path $mp3File) {
        $sfxClips += [PSCustomObject]@{ Role = $role; FileName = "$role.mp3"; FullPath = $mp3File }
    } elseif (Test-Path $wavFile) {
        $sfxClips += [PSCustomObject]@{ Role = $role; FileName = "$role.wav"; FullPath = $wavFile }
    } else {
        throw "Missing official SFX clip for role '$role' in $sfxSrc (.mp3 or .wav)"
    }
}

$webDst = Join-Path $AssetsDir "web"
if (Test-Path $webDst) {
    Remove-Item -Recurse -Force $webDst
}
New-Item -ItemType Directory -Force -Path $AssetsDir | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $webDst "mobile") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $webDst "shared") | Out-Null

Copy-Item -Force $PakPath (Join-Path $AssetsDir "nrfw_assets.pak")
Copy-Item -Recurse -Force (Join-Path $mobileSrc "*") (Join-Path $webDst "mobile")
Copy-Item -Recurse -Force (Join-Path $sharedSrc "*") (Join-Path $webDst "shared")
$sfxDst = Join-Path $webDst "shared\sfx"
foreach ($clip in $sfxClips) {
    $dstClip = Join-Path $sfxDst $clip.FileName
    if (-not (Test-Path $dstClip)) {
        throw "Failed to sync official SFX clip to assets: $dstClip"
    }
}
Write-Host ("  OK  Synced {0} official game UI audio clips into assets/web/shared/sfx/" -f $sfxClips.Count)
$iconsSrc = Join-Path $WebDir "icons"
if (Test-Path $iconsSrc) {
    New-Item -ItemType Directory -Force -Path (Join-Path $webDst "icons") | Out-Null
    Copy-Item -Recurse -Force (Join-Path $iconsSrc "*") (Join-Path $webDst "icons")
}
if (Test-Path $manifestSrc) {
    Copy-Item -Force $manifestSrc (Join-Path $webDst "manifest.json")
}

# 4. Prepare toolchain
$javaHome = Ensure-Jdk21
$gradleBat = Ensure-Gradle
$sdkRoot = Ensure-AndroidSdk -javaHome $javaHome

$env:JAVA_HOME = $javaHome
$env:ANDROID_HOME = $sdkRoot
$env:ANDROID_SDK_ROOT = $sdkRoot
$env:PATH = "$javaHome\bin;$sdkRoot\platform-tools;$env:PATH"

$escapedSdk = $sdkRoot.Replace("\", "\\").Replace(":", "\:")
Set-Content -Path (Join-Path $AndroidDir "local.properties") -Value "sdk.dir=$escapedSdk" -Encoding ASCII

# 5. Build Debug APK with Gradle
Write-Step "Running Gradle assembleDebug (JAVA_HOME=$javaHome)..."
Push-Location $AndroidDir
try {
    $gradleArgs = @("assembleDebug", "--no-daemon")
    if ($IsDevBuild) {
        $gradleArgs += "-PnrfwDev=true"
        if ($GitSha -ne "") {
            $gradleArgs += "-PnrfwGitSha=$GitSha"
        }
        Write-Step "Building side-by-side DEV APK (applicationIdSuffix=.dev, label='NRFW 伴侣 Dev')..."
    }
    & $gradleBat @gradleArgs
    if ($LASTEXITCODE -ne 0) {
        throw "Gradle assembleDebug failed with exit code $LASTEXITCODE"
    }
} finally {
    Pop-Location
}

$builtApk = Join-Path $AndroidDir "app\build\outputs\apk\debug\app-debug.apk"
if (-not (Test-Path $builtApk)) {
    throw "Expected APK not found: $builtApk"
}

New-Item -ItemType Directory -Force -Path (Split-Path $OutputApk) | Out-Null
Copy-Item -Force $builtApk $OutputApk

# 6. Verify APK contents and signature
Write-Step "Verifying APK contents and signature..."
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::OpenRead($OutputApk)
try {
    $required = @(
        "AndroidManifest.xml",
        "classes.dex",
        "assets/nrfw_assets.pak",
        "assets/web/mobile/index.html",
        "assets/web/shared/api.js",
        "assets/web/shared/sfx.js"
    )
    foreach ($entryName in $required) {
        $e = $zip.GetEntry($entryName)
        if ($null -eq $e) {
            throw "APK verification failed: missing entry '$entryName'"
        }
        Write-Host ("  OK  {0} ({1:N0} bytes)" -f $entryName, $e.Length)
    }

    $expectedPakSize = (Get-Item $PakPath).Length
    $apkPakEntry = $zip.GetEntry("assets/nrfw_assets.pak")
    if ($apkPakEntry.Length -ne $expectedPakSize) {
        throw "APK nrfw_assets.pak size mismatch: apk=$($apkPakEntry.Length) src=$expectedPakSize"
    }
    if ($apkPakEntry.CompressedLength -ne $apkPakEntry.Length) {
        Write-Warning "assets/nrfw_assets.pak appears compressed (mmap fallback will be used)."
    } else {
        Write-Host "  OK  assets/nrfw_assets.pak is stored uncompressed (zero-copy mmap enabled)"
    }

    $sfxTotalBytes = 0L
    foreach ($clip in $sfxClips) {
        $sfxEntryName = "assets/web/shared/sfx/$($clip.FileName)"
        $sfxEntry = $zip.GetEntry($sfxEntryName)
        if ($null -eq $sfxEntry) {
            throw "APK verification failed: missing official audio entry '$sfxEntryName'"
        }
        $srcLen = (Get-Item $clip.FullPath).Length
        if ($sfxEntry.Length -ne $srcLen -or $sfxEntry.Length -le 0) {
            throw "APK audio size mismatch for '$sfxEntryName': apk=$($sfxEntry.Length) src=$srcLen"
        }
        if ($sfxEntry.CompressedLength -ne $sfxEntry.Length) {
            throw "APK audio entry '$sfxEntryName' is compressed ($($sfxEntry.CompressedLength) != $($sfxEntry.Length)); noCompress is required for SoundPool openFd()"
        }
        $sfxTotalBytes += $sfxEntry.Length
    }
    Write-Host ("  OK  assets/web/shared/sfx/* ({0} official clips, {1:N0} bytes total, all stored uncompressed for zero-copy SoundPool)" -f $sfxClips.Count, $sfxTotalBytes)
} finally {
    $zip.Dispose()
}

$apksigner = Join-Path $sdkRoot "build-tools\35.0.0\apksigner.bat"
if (Test-Path $apksigner) {
    & $apksigner verify --print-certs $OutputApk
    if ($LASTEXITCODE -ne 0) {
        throw "apksigner verification failed with exit code $LASTEXITCODE"
    }
}

$apkSizeMb = [Math]::Round((Get-Item $OutputApk).Length / 1MB, 2)
Write-Step "SUCCESS! APK built at $OutputApk ($apkSizeMb MB)"

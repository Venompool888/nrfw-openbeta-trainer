# ============================================================================
# Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
# NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
# Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
#                    https://pan.quark.cn/s/1815c6081126
# Free non-commercial sharing & derivative works are permitted ONLY if 100%
# free with full MoonKnight / Venompool888 attribution preserved. Commercial
# use, monetization, resale, paid bundling, or removing author attribution
# (manually or via automated/AI tools) is strictly prohibited.
# See LICENSE and NOTICE in the repository root.
# ============================================================================

param(
    [switch]$IconsOnly,
    [switch]$SkipIcons,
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
if (-not $OutputApk) {
    $OutputApk = Join-Path $DistDir "NRFW_OpenBeta_Companion_v0.3.6.apk"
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
    Write-Step "Generating launcher icons from NPAK entry 59 (IconIchor)..."
    Add-Type -AssemblyName System.Drawing

    $pngBytes = Extract-NpakEntry -pakFile $pakFile -entryIndex 59
    $ms = New-Object System.IO.MemoryStream(,$pngBytes)
    $srcImg = [System.Drawing.Image]::FromStream($ms)

    try {
        $bgColor = [System.Drawing.Color]::FromArgb(255, 18, 16, 14)       # #12100E
        $surfaceColor = [System.Drawing.Color]::FromArgb(255, 34, 28, 22)  # warm obsidian center
        $goldColor = [System.Drawing.Color]::FromArgb(255, 222, 190, 120)  # #DEBE78
        $goldDim = [System.Drawing.Color]::FromArgb(140, 150, 122, 72)

        $densities = @{
            "mipmap-mdpi"    = 48
            "mipmap-hdpi"    = 72
            "mipmap-xhdpi"   = 96
            "mipmap-xxhdpi"  = 144
            "mipmap-xxxhdpi" = 192
        }

        foreach ($folder in $densities.Keys) {
            $sz = $densities[$folder]
            $outDir = Join-Path $resRoot $folder
            New-Item -ItemType Directory -Force -Path $outDir | Out-Null

            foreach ($round in @($false, $true)) {
                $bmp = New-Object System.Drawing.Bitmap($sz, $sz, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
                $g = [System.Drawing.Graphics]::FromImage($bmp)
                try {
                    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
                    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
                    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
                    $g.Clear([System.Drawing.Color]::Transparent)

                    $pad = [float]([Math]::Max(1, [Math]::Round($sz * 0.04)))
                    $box = $sz - ($pad * 2)
                    $borderW = [float]([Math]::Max(1.5, $sz * 0.042))

                    if ($round) {
                        $clipPath = New-Object System.Drawing.Drawing2D.GraphicsPath
                        $clipPath.AddEllipse($pad, $pad, $box, $box)
                    } else {
                        $clipPath = New-RoundedRectPath -x $pad -y $pad -w $box -h $box -r ($sz * 0.22)
                    }

                    $g.SetClip($clipPath)
                    $g.Clear($bgColor)

                    $glowPath = New-Object System.Drawing.Drawing2D.GraphicsPath
                    $glowPath.AddEllipse([float](-$sz * 0.1), [float](-$sz * 0.1), [float]($sz * 1.2), [float]($sz * 1.2))
                    $pgb = New-Object System.Drawing.Drawing2D.PathGradientBrush($glowPath)
                    $pgb.CenterColor = $surfaceColor
                    $pgb.SurroundColors = @($bgColor)
                    $g.FillPath($pgb, $glowPath)
                    $pgb.Dispose()
                    $glowPath.Dispose()

                    # Draw IconIchor centered with generous breathing room
                    $maxH = $box * 0.68
                    $maxW = $box * 0.68
                    $scale = [Math]::Min($maxW / $srcImg.Width, $maxH / $srcImg.Height)
                    $dw = [float]($srcImg.Width * $scale)
                    $dh = [float]($srcImg.Height * $scale)
                    $dx = [float](($sz - $dw) / 2.0)
                    $dy = [float](($sz - $dh) / 2.0)
                    $g.DrawImage($srcImg, $dx, $dy, $dw, $dh)
                    $g.ResetClip()

                    $pen = New-Object System.Drawing.Pen($goldColor, $borderW)
                    $g.DrawPath($pen, $clipPath)
                    $pen.Dispose()

                    $clipPath.Dispose()

                    $fileName = if ($round) { "ic_launcher_round.png" } else { "ic_launcher.png" }
                    $bmp.Save((Join-Path $outDir $fileName), [System.Drawing.Imaging.ImageFormat]::Png)
                } finally {
                    $g.Dispose()
                    $bmp.Dispose()
                }
            }
        }

        # Adaptive icon foreground (432x432, safe zone inner 66%)
        $fgDir = Join-Path $resRoot "drawable-nodpi"
        New-Item -ItemType Directory -Force -Path $fgDir | Out-Null
        $fgSize = 432
        $fgBmp = New-Object System.Drawing.Bitmap($fgSize, $fgSize, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $fg = [System.Drawing.Graphics]::FromImage($fgBmp)
        try {
            $fg.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
            $fg.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
            $fg.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
            $fg.Clear([System.Drawing.Color]::Transparent)

            # Subtle antique gold ring inside adaptive safe zone
            $ringR = 236.0
            $ringX = ($fgSize - $ringR) / 2.0
            $ringPen = New-Object System.Drawing.Pen($goldColor, 8.0)
            $fg.DrawEllipse($ringPen, [float]$ringX, [float]$ringX, [float]$ringR, [float]$ringR)
            $ringPen.Dispose()

            $innerPen = New-Object System.Drawing.Pen($goldDim, 2.5)
            $fg.DrawEllipse($innerPen, [float]($ringX + 12), [float]($ringX + 12), [float]($ringR - 24), [float]($ringR - 24))
            $innerPen.Dispose()

            $maxH = 166.0
            $maxW = 166.0
            $scale = [Math]::Min($maxW / $srcImg.Width, $maxH / $srcImg.Height)
            $dw = [float]($srcImg.Width * $scale)
            $dh = [float]($srcImg.Height * $scale)
            $dx = [float](($fgSize - $dw) / 2.0)
            $dy = [float](($fgSize - $dh) / 2.0)
            $fg.DrawImage($srcImg, $dx, $dy, $dw, $dh)

            $fgBmp.Save((Join-Path $fgDir "ic_launcher_foreground.png"), [System.Drawing.Imaging.ImageFormat]::Png)
        } finally {
            $fg.Dispose()
            $fgBmp.Dispose()
        }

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
    } finally {
        $srcImg.Dispose()
        $ms.Dispose()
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
    & $gradleBat assembleDebug --no-daemon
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
        "assets/web/shared/api.js"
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

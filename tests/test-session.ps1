# Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
# Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $node = $env:NODE_EXE
    if (!$node) { $node = (Get-Command node -ErrorAction SilentlyContinue).Source }
    if (!$node -and $env:LOCALAPPDATA) {
        $candidate = Join-Path $env:LOCALAPPDATA 'Programs\nodejs\node.exe'
        if (Test-Path $candidate) { $node = $candidate }
    }
    if (!$node) { throw 'Set NODE_EXE or install Node.js.' }
    & $node --test tests/session_log.mjs tests/session_replay.mjs
    if ($LASTEXITCODE -ne 0) { throw 'Stock log summary or offline replay tests failed.' }
    & $node tests/test-forge-rules.mjs
    if ($LASTEXITCODE -ne 0) { throw 'Forge rules tests failed.' }
    Write-Host 'Local fixtures only. Peer visibility, real rollback and shared saves remain unverified.'
    & $node scripts/pack_web.mjs --skip-icons --if-stale
    if ($LASTEXITCODE -ne 0) { throw 'Web asset packing failed.' }
    $zig = $env:ZIG_EXE
    if (!$zig) { $zig = (Get-Command zig -ErrorAction SilentlyContinue).Source }
    if (!$zig) {
        $zig = Get-ChildItem "$env:LOCALAPPDATA\Programs\zig" -Filter zig.exe -Recurse -Depth 2 |
            Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
    }
    if (!$zig) { throw 'Set ZIG_EXE or install Zig.' }
    New-Item -ItemType Directory -Path obj -Force | Out-Null
    & $zig c++ -std=c++20 -Wall -Wextra -DUNICODE -D_UNICODE -Isrc -O0 tests/presets.cpp -o obj/presets.exe -lole32
    if ($LASTEXITCODE -ne 0) { throw 'Preset test build failed.' }
    & .\obj\presets.exe
    if ($LASTEXITCODE -ne 0) { throw 'Preset storage tests failed.' }
    $sources = @('tests/session_engine.cpp', 'tests/session_http.cpp', 'src/il2cpp_resolver.cpp',
                 'src/item_catalog.cpp', 'src/shortcut_catalog.cpp', 'src/finley_catalog.cpp',
                 'src/whisper_catalog.cpp', 'src/updater.cpp',
                 'src/asset_manifest.cpp', 'src/asset_loader.cpp')
    if (Test-Path src/toggle_update.S) { $sources += 'src/toggle_update.S' }
    $sources += 'src/shortcut_check.S'
    # Access worker internals from fixtures only, without changing production headers.
    & $zig c++ -std=c++20 -fno-access-control -Wall -Wextra -DNRFW_COOP_DIAGNOSTICS -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DNOMINMAX -Isrc -O0 @sources -o obj/nrfw_session_tests.exe -luser32 -ladvapi32 -lws2_32 -liphlpapi -lwinhttp -lbcrypt -lole32 -lshell32 -lgdi32 -lmsimg32 -lwindowscodecs
    if ($LASTEXITCODE -ne 0) { throw 'Session test build failed.' }
    & .\obj\nrfw_session_tests.exe
    if ($LASTEXITCODE -ne 0) { throw 'Engine or HTTP session tests failed.' }
    & $node tests/session_companion.mjs
    if ($LASTEXITCODE -ne 0) { throw 'Companion session tests failed.' }
    if (Test-Path -LiteralPath 'obj/dom/node_modules/jsdom/package.json') {
        & $node tests/forge_sockets.mjs
        if ($LASTEXITCODE -ne 0) { throw 'Forge socket tests failed.' }
        foreach ($view in 'pc', 'mobile') {
            & $node tests/session_views.mjs $view
            if ($LASTEXITCODE -ne 0) { throw "$view UI event tests failed." }
        }
    } else {
        Write-Host 'Optional UI tests skipped. Install jsdom@26.1.0 under obj/dom to run them.'
    }
} finally {
    Pop-Location
}

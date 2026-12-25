// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.
#include "../src/updater.cpp"

// Run only copies of this fixture. The first process hands off a local download
// and exits. The replacement must start normally in its install directory.
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    const auto exe = nrfw::GetCurrentExePath();
    const auto dir = nrfw::DirectoryOfPath(exe);
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const bool apply = argv && argc == 2 && wcscmp(argv[1], L"--apply") == 0;
    LocalFree(argv);
    if (apply) {
        nrfw::SharedState state;
        state.RestartWithVerifiedTrainer(dir + L"\\download\\staged.exe", L"2.0.0");
        const auto& trainer = state.snapshot.trainer;
        if (trainer.phase == nrfw::UpdatePhase::Error && !trainer.selfUpdateRestartPending) return 2;
        return trainer.phase == nrfw::UpdatePhase::Restarting && trainer.selfUpdateRestartPending ? 0 : 1;
    }

    wchar_t cwd[MAX_PATH]{};
    if (!GetCurrentDirectoryW(MAX_PATH, cwd) || _wcsicmp(cwd, dir.c_str()) != 0) return 3;
    HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"Update test",
                                  WS_POPUP, -20000, -20000, 1, 1, nullptr, nullptr, instance, nullptr);
    if (!window) return 4;
    ShowWindow(window, show);
    const bool visible = IsWindowVisible(window);
    DestroyWindow(window);
    if (!visible || !nrfw::WriteUtf8FileAtomic(exe + L".started", "ok")) return 5;
    return 0;
}

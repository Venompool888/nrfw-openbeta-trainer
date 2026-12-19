// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
#pragma once

#include "moonknight_venompool_provenance.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <string>
#include <vector>

namespace nrfw {

inline constexpr const wchar_t* kFwRuleTcpName  = L"NRFW Open Beta Trainer (LAN/VPN)";
inline constexpr const wchar_t* kFwRuleMdnsName = L"NRFW Open Beta Trainer (mDNS)";

struct FirewallStatus {
    bool tcpRuleAllowed = false;
    bool mdnsRuleAllowed = false;
    bool isAdmin = false;
    std::wstring exePath;
};

namespace fw_detail {

inline std::wstring GetCurrentExePath() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (len == 0) {
            return {};
        }
        if (len < buf.size() - 1) {
            buf.resize(len);
            return buf;
        }
        if (buf.size() >= 32768) {
            return {};
        }
        buf.resize(buf.size() * 2);
    }
}

inline bool IsProcessElevated() noexcept {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return false;
    }
    TOKEN_ELEVATION elev{};
    DWORD retLen = 0;
    const BOOL ok = GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &retLen);
    CloseHandle(token);
    return ok != FALSE && elev.TokenIsElevated != 0;
}

inline std::wstring ToLowerWide(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    for (wchar_t ch : s) {
        out.push_back(static_cast<wchar_t>(std::towlower(static_cast<wint_t>(ch))));
    }
    return out;
}

inline bool IsSafeExePath(const std::wstring& path) noexcept {
    if (path.empty() || path.size() > 32000) {
        return false;
    }
    for (wchar_t ch : path) {
        if (ch < 0x20 || ch == L'"' || ch == L'&' || ch == L'|' ||
            ch == L'<' || ch == L'>' || ch == L'^' || ch == L'%' || ch == L'!') {
            return false;
        }
    }
    return true;
}

inline std::wstring BytesToWideCodePage(const std::string& bytes, UINT cp) {
    if (bytes.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(
        cp, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(
        cp, 0, bytes.data(), static_cast<int>(bytes.size()), out.data(), needed);
    return out;
}

inline bool RunHiddenCaptureOutput(const std::wstring& cmdLine, DWORD& exitCode, std::string& output) {
    exitCode = 1;
    output.clear();

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE hRead = nullptr;
    HANDLE hWrite = nullptr;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) {
        return false;
    }
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;
    si.hStdInput = nullptr;

    PROCESS_INFORMATION pi{};
    std::wstring mutableCmd = cmdLine;
    const BOOL created = CreateProcessW(
        nullptr,
        mutableCmd.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &si,
        &pi);

    // Close write end in parent so ReadFile hits EOF when child exits.
    CloseHandle(hWrite);

    if (!created) {
        CloseHandle(hRead);
        return false;
    }

    char buf[2048];
    DWORD bytesRead = 0;
    while (ReadFile(hRead, buf, sizeof(buf), &bytesRead, nullptr) && bytesRead > 0) {
        if (output.size() < 65536) {
            output.append(buf, bytesRead);
        }
    }
    CloseHandle(hRead);

    WaitForSingleObject(pi.hProcess, 5000);
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

inline bool RunHiddenDirect(const std::wstring& cmdLine, DWORD& exitCode) {
    std::string ignored;
    return RunHiddenCaptureOutput(cmdLine, exitCode, ignored);
}

inline std::wstring GetSystemNetshPath() {
    wchar_t sysDir[MAX_PATH]{};
    const UINT n = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (n > 0 && n < MAX_PATH - 12) {
        return std::wstring(sysDir, n) + L"\\netsh.exe";
    }
    return L"netsh.exe";
}

inline std::wstring GetSystemCmdPath() {
    wchar_t sysDir[MAX_PATH]{};
    const UINT n = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (n > 0 && n < MAX_PATH - 10) {
        return std::wstring(sysDir, n) + L"\\cmd.exe";
    }
    return L"cmd.exe";
}

inline bool CheckRuleTextMatches(const std::wstring& textLower,
                                 const std::wstring& exeLower,
                                 bool checkUdp5353) {
    if (textLower.find(exeLower) == std::wstring::npos) {
        return false;
    }
    const bool enabled =
        (textLower.find(L"enabled:") != std::wstring::npos && textLower.find(L"yes") != std::wstring::npos) ||
        (textLower.find(L"已启用:") != std::wstring::npos && textLower.find(L"是") != std::wstring::npos);
    const bool allowed =
        (textLower.find(L"action:") != std::wstring::npos && textLower.find(L"allow") != std::wstring::npos) ||
        (textLower.find(L"操作:") != std::wstring::npos && textLower.find(L"允许") != std::wstring::npos);
    if (!enabled || !allowed) {
        return false;
    }
    if (checkUdp5353) {
        const bool isUdp = (textLower.find(L"udp") != std::wstring::npos);
        const bool has5353 = (textLower.find(L"5353") != std::wstring::npos);
        return isUdp && has5353;
    }
    return (textLower.find(L"tcp") != std::wstring::npos);
}

inline bool QueryRuleAllowsExe(const wchar_t* ruleName,
                               const std::wstring& exePath,
                               bool checkUdp5353) {
    if (!ruleName || exePath.empty() || !IsSafeExePath(exePath)) {
        return false;
    }
    const std::wstring cmd =
        L"\"" + GetSystemNetshPath() + L"\" advfirewall firewall show rule name=\"" +
        ruleName + L"\" verbose";
    DWORD exitCode = 1;
    std::string raw;
    if (!RunHiddenCaptureOutput(cmd, exitCode, raw) || exitCode != 0 || raw.empty()) {
        return false;
    }
    const std::wstring exeLower = ToLowerWide(exePath);

    // Try OEM code page (typical for netsh.exe stdout), then ACP and UTF-8.
    const std::wstring wOem = ToLowerWide(BytesToWideCodePage(raw, GetOEMCP()));
    if (CheckRuleTextMatches(wOem, exeLower, checkUdp5353)) {
        return true;
    }
    if (GetACP() != GetOEMCP()) {
        const std::wstring wAcp = ToLowerWide(BytesToWideCodePage(raw, GetACP()));
        if (CheckRuleTextMatches(wAcp, exeLower, checkUdp5353)) {
            return true;
        }
    }
    const std::wstring wUtf8 = ToLowerWide(BytesToWideCodePage(raw, CP_UTF8));
    return CheckRuleTextMatches(wUtf8, exeLower, checkUdp5353);
}

inline std::vector<std::wstring> BuildAllowCommands(const std::wstring& netsh,
                                                    const std::wstring& exePath) {
    return {
        L"\"" + netsh + L"\" advfirewall firewall delete rule name=\"" + kFwRuleTcpName + L"\"",
        L"\"" + netsh + L"\" advfirewall firewall delete rule name=\"" + kFwRuleMdnsName + L"\"",
        L"\"" + netsh + L"\" advfirewall firewall add rule name=\"" + kFwRuleTcpName +
            L"\" dir=in action=allow program=\"" + exePath +
            L"\" protocol=TCP profile=private,domain,public enable=yes",
        L"\"" + netsh + L"\" advfirewall firewall add rule name=\"" + kFwRuleMdnsName +
            L"\" dir=in action=allow program=\"" + exePath +
            L"\" protocol=UDP localport=5353 profile=private,domain,public enable=yes",
    };
}

inline std::vector<std::wstring> BuildRemoveCommands(const std::wstring& netsh) {
    return {
        L"\"" + netsh + L"\" advfirewall firewall delete rule name=\"" + kFwRuleTcpName + L"\"",
        L"\"" + netsh + L"\" advfirewall firewall delete rule name=\"" + kFwRuleMdnsName + L"\"",
    };
}

inline bool RunCommandsElevated(HWND ownerHwnd,
                                const std::vector<std::wstring>& cmds,
                                bool& outCancelled) {
    outCancelled = false;
    std::wstring joined;
    for (size_t i = 0; i < cmds.size(); ++i) {
        if (i > 0) joined += L" & ";
        joined += cmds[i];
    }
    const std::wstring params = L"/d /s /c \"" + joined + L"\"";
    const std::wstring cmdExe = GetSystemCmdPath();

    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd = ownerHwnd;
    sei.lpVerb = L"runas";
    sei.lpFile = cmdExe.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_HIDE;

    if (!ShellExecuteExW(&sei)) {
        if (GetLastError() == ERROR_CANCELLED) {
            outCancelled = true;
        }
        return false;
    }
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 30000);
        CloseHandle(sei.hProcess);
    }
    return true;
}

} // namespace fw_detail

inline FirewallStatus QueryTrainerFirewallStatus() {
    FirewallStatus st{};
    st.isAdmin = fw_detail::IsProcessElevated();
    st.exePath = fw_detail::GetCurrentExePath();
    if (!st.exePath.empty()) {
        st.tcpRuleAllowed = fw_detail::QueryRuleAllowsExe(kFwRuleTcpName, st.exePath, false);
        st.mdnsRuleAllowed = fw_detail::QueryRuleAllowsExe(kFwRuleMdnsName, st.exePath, true);
    }
    return st;
}

inline bool RequestAllowTrainerFirewall(HWND ownerHwnd, std::wstring* outMessage) {
    const std::wstring exePath = fw_detail::GetCurrentExePath();
    if (!fw_detail::IsSafeExePath(exePath)) {
        if (outMessage) *outMessage = L"Invalid executable path for firewall rule.";
        return false;
    }

    const std::wstring netsh = fw_detail::GetSystemNetshPath();
    const auto cmds = fw_detail::BuildAllowCommands(netsh, exePath);

    if (fw_detail::IsProcessElevated()) {
        for (const auto& cmd : cmds) {
            DWORD ec = 0;
            fw_detail::RunHiddenDirect(cmd, ec);
        }
    } else {
        bool cancelled = false;
        if (!fw_detail::RunCommandsElevated(ownerHwnd, cmds, cancelled)) {
            if (outMessage) {
                *outMessage = cancelled
                    ? L"已取消 UAC 授权 / UAC elevation cancelled"
                    : L"无法启动提权命令 / Failed to launch elevated netsh";
            }
            return false;
        }
    }

    const FirewallStatus after = QueryTrainerFirewallStatus();
    if (after.tcpRuleAllowed && after.mdnsRuleAllowed) {
        if (outMessage) *outMessage = L"防火墙已放行 (TCP + mDNS) / Firewall allowed (TCP + mDNS)";
        return true;
    }
    if (outMessage) *outMessage = L"防火墙规则未能生效 / Firewall rules not verified active";
    return false;
}

inline bool RequestRemoveTrainerFirewall(HWND ownerHwnd, std::wstring* outMessage) {
    const std::wstring netsh = fw_detail::GetSystemNetshPath();
    const auto cmds = fw_detail::BuildRemoveCommands(netsh);

    if (fw_detail::IsProcessElevated()) {
        for (const auto& cmd : cmds) {
            DWORD ec = 0;
            fw_detail::RunHiddenDirect(cmd, ec);
        }
    } else {
        bool cancelled = false;
        if (!fw_detail::RunCommandsElevated(ownerHwnd, cmds, cancelled)) {
            if (outMessage) {
                *outMessage = cancelled
                    ? L"已取消 UAC 授权 / UAC elevation cancelled"
                    : L"无法启动提权命令 / Failed to launch elevated netsh";
            }
            return false;
        }
    }

    const FirewallStatus after = QueryTrainerFirewallStatus();
    if (!after.tcpRuleAllowed && !after.mdnsRuleAllowed) {
        if (outMessage) *outMessage = L"已移除防火墙放行规则 / Firewall rules removed";
        return true;
    }
    if (outMessage) *outMessage = L"部分防火墙规则仍存在 / Some firewall rules still present";
    return false;
}

} // namespace nrfw

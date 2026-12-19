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

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace nrfw {

class TrainerEngine;
class UpdateManager;

// Zero-dependency WinSock2 LAN HTTP/1.1 + SSE + UDP discovery (27589) server
// backing the NRFW Open Beta Trainer Web & Android Companion.
class RemoteServer {
public:
    static constexpr uint16_t kDefaultPort = 27588;
    static constexpr uint16_t kDiscoveryPort = 27589;

    RemoteServer(TrainerEngine* engine, UpdateManager* updater);
    ~RemoteServer();

    RemoteServer(const RemoteServer&) = delete;
    RemoteServer& operator=(const RemoteServer&) = delete;
    RemoteServer(RemoteServer&&) = delete;
    RemoteServer& operator=(RemoteServer&&) = delete;

    static bool IsValidPort(int p) noexcept { return p >= 1 && p <= 65535; }

    bool Start(uint16_t port = kDefaultPort, const std::string& pin = "");
    void Stop();

    bool IsRunning() const noexcept;
    uint16_t GetPort() const noexcept;

    std::string GetPin() const;
    void SetPin(const std::string& pin);

    std::vector<std::string> GetLanIps() const;
    std::string GetBestLanIp() const;
    std::string GetConnectUrl() const; // http://<bestLanIp>:<port>/?pin=<pin> (omit ?pin= if empty)

    bool IsRemoteShortcutsActive() const noexcept; // true while within 15s of last /api/shortcuts/scan enabled=true
    int GetActiveClientCount() const noexcept;

    void SetEnglishUi(bool english);
    void SetLangCallback(std::function<void(bool english)> cb);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace nrfw

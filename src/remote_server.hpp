// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/f2975fac53da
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

struct NetworkEndpoint {
    std::string ip;
    std::string adapterName;
    std::string kind; // "lan" | "vpn" | "other"
    int priority = 0;
};

// Zero-dependency WinSock2 LAN/VPN HTTP/1.1 + SSE + mDNS/DNS-SD (UDP 5353) server
// backing the NRFW Open Beta Trainer Web & Android Companion.
class RemoteServer {
public:
    static constexpr uint16_t kDefaultPort = 0; // 0 = OS-assigned dynamic ephemeral port
    static constexpr uint16_t kMdnsPort = 5353;
    static constexpr const char* kMdnsServiceType = "_nrfw-trainer._tcp.local.";

    RemoteServer(TrainerEngine* engine, UpdateManager* updater);
    ~RemoteServer();

    RemoteServer(const RemoteServer&) = delete;
    RemoteServer& operator=(const RemoteServer&) = delete;
    RemoteServer(RemoteServer&&) = delete;
    RemoteServer& operator=(RemoteServer&&) = delete;

    static bool IsValidPort(int p) noexcept { return p == 0 || (p >= 1 && p <= 65535); }

    bool Start(uint16_t port = kDefaultPort, const std::string& pin = "");
    void Stop();

    bool IsRunning() const noexcept;
    bool IsMdnsRunning() const noexcept;
    uint16_t GetPort() const noexcept;

    std::string GetPin() const;
    void SetPin(const std::string& pin);

    std::vector<NetworkEndpoint> GetNetworkEndpoints() const;
    std::vector<std::string> GetLanIps() const;
    std::string GetBestLanIp() const;
    void SetPreferredIp(const std::string& ip);
    std::string GetPreferredIp() const;
    std::string GetConnectUrl() const; // http://<selectedIp>:<port>/?pin=<pin>&ips=<alt1,alt2>

    void AnnounceMdnsNow();

    bool IsRemoteShortcutsActive() const noexcept; // true while within 15s of last /api/shortcuts/scan enabled=true
    int GetActiveClientCount() const noexcept;

    void SetEnglishUi(bool english);
    void SetLangCallback(std::function<void(bool english)> cb);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace nrfw

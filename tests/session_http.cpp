// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.

#include "../src/remote_server.cpp"
#include <cassert>
#include <fstream>

namespace nrfw {
// Exercise the actual serializer and POST dispatcher over loopback. Do not
// start the LAN service, mDNS, the game, an updater or an engine thread.
void CheckHttp(TrainerEngine& engine) {
    const auto snap = engine.GetSnapshot();
    assert(snap.inWorld);
    WSADATA data{};
    assert(WSAStartup(MAKEWORD(2, 2), &data) == 0);
    RemoteServer::Impl server(&engine, nullptr);
    auto loopback = []() {
        SOCKET listener = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        int length = sizeof(addr);
        auto* address = reinterpret_cast<sockaddr*>(&addr);
        assert(bind(listener, address, length) == 0 && listen(listener, 1) == 0);
        assert(getsockname(listener, address, &length) == 0);
        SOCKET client = socket(AF_INET, SOCK_STREAM, 0);
        assert(connect(client, address, length) == 0);
        SOCKET peer = accept(listener, nullptr, nullptr);
        closesocket(listener);
        assert(peer != INVALID_SOCKET);
        return std::pair{client, peer};
    };
    {
        // Stop must unblock reading but leave exactly one close to the worker.
        auto [client, peer] = loopback();
        server.RegisterClientSocket(peer);
        server.ShutdownClientSockets();
        char c;
        assert(recv(peer, &c, 1, 0) <= 0);
        server.UnregisterClientSocket(peer);
        assert(closesocket(peer) == 0);
        closesocket(client);
    }
    auto post = [&](const char* path, std::string body, int status) {
        auto [client, peer] = loopback();
        HttpRequest req{};
        req.path = path;
        req.body = std::move(body);
        server.HandleApiPost(peer, req);
        shutdown(peer, SD_SEND);
        std::string response;
        char buf[512]{};
        for (int n; (n = recv(client, buf, sizeof(buf), 0)) > 0;) response.append(buf, n);
        closesocket(peer);
        closesocket(client);
        if (!response.starts_with("HTTP/1.1 " + std::to_string(status) + " ")) {
            std::fprintf(stderr, "%s %s expected %d, got %s\n", path, req.body.c_str(), status, response.c_str());
            assert(false);
        }
        if (std::string_view(path) == "/api/toggles" && status == 200)
            assert(response.find("\"toggleRevision\":" + std::to_string(engine.GetSnapshot().toggleRevision) + "}") != std::string::npos);
        assert(response.find(status == 200 ? "\"ok\":true" : "\"ok\":false") != std::string::npos);
    };
    for (bool full : {false, true}) {
        const auto json = SerializeSnapshot(snap, full);
        assert(json.find("\"worldRevision\":") == json.rfind("\"worldRevision\":"));
        assert(json.find("\"worldRevision\":" + std::to_string(snap.worldRevision)) != std::string::npos);
        assert(json.find(snap.coopAvailable ? "\"coopAvailable\":true" : "\"coopAvailable\":false") != std::string::npos);
        assert(json.find(snap.isSoloRealm ? "\"isSoloRealm\":true" : "\"isSoloRealm\":false") != std::string::npos);
        assert(json.find(snap.writeAllowed ? "\"writeAllowed\":true" : "\"writeAllowed\":false") != std::string::npos);
    }
    if (!snap.writeAllowed) {
        // The LAN URL can be reused after a desktop update. Pages and their
        // unversioned modules must ask the running server for the same build.
        std::ifstream pack("src/web_assets.pak", std::ios::binary);
        const std::vector<uint8_t> bytes(std::istreambuf_iterator<char>{pack}, {});
        assert(server.webAssets.InitializeFromMemory(bytes.data(), bytes.size()));
        for (const char* path : {"/pc/", "/mobile/mobile.js", "/pc/pc.css", "/shared/api.js"}) {
            auto [client, peer] = loopback();
            HttpRequest req{};
            req.path = path;
            std::thread send([&] {
                server.HandleStatic(peer, req);
                shutdown(peer, SD_SEND);
            });
            std::string response;
            char buf[8192];
            for (int n; (n = recv(client, buf, sizeof(buf), 0)) > 0;) response.append(buf, n);
            send.join();
            closesocket(peer);
            closesocket(client);
            assert(response.starts_with("HTTP/1.1 200 "));
            assert(response.substr(0, response.find("\r\n\r\n")).find("Cache-Control: no-cache") != std::string::npos);
        }
        server.webAssets.Reset();
        // Local templates and refreshes are independent of character write access.
        post("/api/presets/save", "{}", 400);
        post("/api/presets/delete", R"({"id":"builtin_crit_greatsword"})", 409);
        post("/api/presets/delete", "{}", 400);
        // Simulate a PC import over a known-good local preset in an isolated directory.
        wchar_t saved[32768]{};
        const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", saved, 32768);
        assert(len < 32768);
        const auto temp = L"obj\\http-presets-" + std::to_wstring(GetCurrentProcessId()) +
                          L"-" + std::to_wstring(GetTickCount64());
        assert(CreateDirectoryW(temp.c_str(), nullptr));
        assert(SetEnvironmentVariableW(L"LOCALAPPDATA", temp.c_str()));
        const std::string prefix = R"({"id":"p","nameEn":"Test",)";
        post("/api/presets/save", prefix + R"("itemGuid":"1803458902118588703","itemLevel":22,"rarity":0})", 200);
        for (const auto* invalid : {R"("itemGuid":"123junk"})", R"("itemLevel":"bad"})", R"("affixes":null})",
                R"("hasHeroMeta":"no"})", R"("gold":null})", R"("affixes":[{"guid":"1","exalt":"bad"}]})",
                R"("affixes":[{"guid":"1","exalt":2,"exaltStacks":3}]})", R"("itemLevel":99})"})
            post("/api/presets/save", prefix + invalid, 400);
        BuildPreset stored;
        assert(PresetsStore::LoadPreset("p", stored));
        assert(stored.itemGuid == 1803458902118588703LL && stored.itemLevel == 22 && !stored.rarity);
        post("/api/presets/delete", R"({"id":"p"})", 200);
        assert(RemoveDirectoryW(PresetsStore::GetPresetsDirectory().c_str()));
        assert(RemoveDirectoryW((temp + L"\\NRFWOpenBetaTrainer").c_str()));
        assert(RemoveDirectoryW(temp.c_str()));
        assert(SetEnvironmentVariableW(L"LOCALAPPDATA", len ? saved : nullptr));
        for (auto path : {"/api/toggles", "/api/level", "/api/cerim-core", "/api/classes/insight",
                          "/api/currency/gold", "/api/currency/crucible", "/api/recipes/unlock-all",
                          "/api/inventory/give", "/api/inventory/transform", "/api/inventory/edit-stats",
                          "/api/inventory/edit-affixes", "/api/shortcuts/trigger", "/api/shortcuts/close"}) {
            post(path, R"({"lockHp":true,"level":42,"instanceGuid":1,"worldRevision":)" +
                       std::to_string(snap.worldRevision) + "}", 409);
        }
        for (auto path : {"/api/inventory/refresh", "/api/shortcuts/scan", "/api/shortcuts/refresh", "/api/whispers/refresh"})
            post(path, "{}", 200);
    } else if (snap.coopAvailable) {
        const std::string rev = std::to_string(snap.worldRevision);
        auto request = [&](const std::string& fields, int code) {
            post("/api/toggles", "{\"worldRevision\":" + rev + fields + "}", code);
        };
        const std::string target = "{\"worldRevision\":" + rev +
            R"(,"refIndex":5,"refVersion":1,"expectedGuid":"4447920109930538643")";
        for (const auto* invalid : {"}", R"(,"setLevel":true})", R"(,"count":4,"level":null})",
                R"(,"count":4,"count":9})", R"(,"repairDurability":"yes","count":4})"})
            post("/api/inventory/edit-stats", target + invalid, 400);
        for (const auto* invalid : {R"(,"mode":"set","classId":0,"points":99})",
                R"(,"mode":"add","classId":999,"delta":99})"})
            post("/api/classes/insight", "{\"worldRevision\":" + rev + invalid, 400);
        post("/api/currency/gold", "{\"worldRevision\":" + rev + R"(,"gold":null,"silver":1})", 400);
        post("/api/level", "{\"worldRevision\":" + rev + R"(,"level":12,"worldRevision":0})", 400);
        post("/api/inventory/edit-stats", "{\"worldRevision\":" + rev +
            R"(,"refIndex":5,"refVersion":1,"expectedGuid":"100","count":4})", 409);
        for (const auto* invalid : {"}", R"(,"affixes":null})", R"(,"affixes":[{"guid":"bad"}]})",
                 R"(,"affixes":[],"setFacet":true})", R"(,"affixes":[{},{},{},{},{},{},{}]})"})
            post("/api/inventory/edit-affixes", target + invalid, 400);
        post("/api/inventory/edit-stats", "{\"worldRevision\":" + rev +
            R"(,"refIndex":5,"refVersion":1,"count":4})", 409);
        post("/api/inventory/forge", "{\"worldRevision\":" + rev +
            R"(,"refIndex":5,"refVersion":1})", 409);
        post("/api/inventory/forge", "{\"worldRevision\":" + rev +
            R"(,"refIndex":5,"refVersion":1,"expectedGuid":"100"})", 409);
        post("/api/inventory/forge", target + R"(,"affixes":null})", 400);
        post("/api/inventory/forge", target + R"(,"affixes":[{"guid":"bad"}]})", 400);
        post("/api/inventory/forge", target + R"(,"affixes":[{"guid":"1","level":null}]})", 400);
        post("/api/inventory/forge", target + R"(,"level":"bad"})", 400);
        post("/api/presets/apply", "{\"worldRevision\":" + rev +
            R"(,"id":"builtin_crit_greatsword","refIndex":5})", 400);
        post("/api/presets/apply", "{\"worldRevision\":" + rev +
            R"(,"id":"builtin_crit_greatsword","refIndex":5,"refVersion":1,"expectedGuid":"100","applyHeroMeta":true})", 409);
        post("/api/inventory/edit-stats", target + R"(,"count":4})", 200);
        request("", 400);
        request(R"(,"lockHp":true,"bogus":false)", 400);
        request(R"(,"lockHp":true,"invincible":"on")", 400);
        request(R"(,"lockHp":true,"lockHp":false)", 400);
        request(R"(,"lockHp":true,"freeUpgrades":false)", 409);
        request(R"(,"lockHp":true,"freeUpgrades":true)", 409);
        request(R"(,"lockHp":true,"infinitePoise":false)", 409);
        request(R"(,"lockHp":true,"losslessFishing":true)", 409);
        assert(!engine.GetSnapshot().lockHp && engine.GetSnapshot().toggleRevision == snap.toggleRevision);
        for (auto route : {"/api/shortcuts/trigger", "/api/shortcuts/close", "/api/finley/restock",
                "/api/whispers/unlock-all", "/api/whispers/teleport", "/api/world/time", "/api/world/weather",
                "/api/world/restock-vendors", "/api/world/danos-finish", "/api/qol"})
            post(route, R"({"instanceGuid":3,"worldRevision":)" + rev + "}", 409);
        request(R"(,"lockHp":true,"lockStamina":true,"infiniteFocus":true,"invincible":true,"invisible":true,"infiniteDurability":true)", 200);
        const auto waiting = engine.GetSnapshot();
        assert(waiting.toggleRevision == snap.toggleRevision + 1 && waiting.pendingToggleMask == 63);
        for (bool full : {false, true}) {
            const auto value = SerializeSnapshot(waiting, full);
            assert(value.find("\"pendingToggleMask\":63,") != std::string::npos);
            assert(value.find("\"toggleRevision\":" + std::to_string(waiting.toggleRevision) + ",") != std::string::npos);
        }
        request(R"(,"lockHp":true)", 200);
        assert(engine.GetSnapshot().toggleRevision == waiting.toggleRevision);
        request(R"(,"lockHp":false,"lockStamina":false,"infiniteFocus":false,"invincible":false,"invisible":false,"infiniteDurability":false)", 200);
        const auto cancelled = engine.GetSnapshot();
        assert(cancelled.toggleRevision == waiting.toggleRevision + 1 && !cancelled.pendingToggleMask);
        assert(!cancelled.lockHp && !cancelled.invincible && !cancelled.infiniteDurability);
        post("/api/level", R"({"level":12,"worldRevision":0})", 409);
    } else {
        const auto rev = std::to_string(snap.worldRevision);
        post("/api/qol", R"({"worldRevision":)" + rev + "}", 400);
        post("/api/qol", R"({"lockHp":true,"worldRevision":)" + rev + "}", 400);
        post("/api/qol", R"({"typo":true,"worldRevision":)" + rev + "}", 400);
        post("/api/toggles", R"({"lockHp":true,"infinitePoise":"yes","worldRevision":)" + rev + "}", 400);
        assert(!engine.GetSnapshot().lockHp && engine.GetSnapshot().toggleRevision == snap.toggleRevision);
        post("/api/qol", R"({"infinitePoise":false,"worldRevision":)" + rev + "}", 200);
        post("/api/qol", R"({"infinitePoise":false,"infinitePoise":true,"worldRevision":)" + rev + "}", 400);
        post("/api/toggles", R"({"lockHp":true,"weightless":true,"worldRevision":)" + rev + "}", 409);
        assert(!engine.GetSnapshot().lockHp);
        post("/api/level", R"({"level":42})", 409);
        post("/api/level", R"({"level":42,"worldRevision":0})", 409);
        post("/api/level", R"({"level":42,"worldRevision":"bad"})", 409);
        post("/api/level", R"({"level":12,"worldRevision":)" + std::to_string(snap.worldRevision) + "}", 200);
    }
    WSACleanup();
}
}

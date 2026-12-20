// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.

#include "../src/remote_server.cpp"
#include <cassert>

namespace nrfw {
// Exercise the actual serializer and POST dispatcher over loopback. Do not
// start the LAN service, mDNS, the game, an updater or an engine thread.
void CheckHttp(TrainerEngine& engine) {
    const auto snap = engine.GetSnapshot();
    assert(snap.inWorld);
    WSADATA data{};
    assert(WSAStartup(MAKEWORD(2, 2), &data) == 0);
    RemoteServer::Impl server(&engine, nullptr);
    auto post = [&](const char* path, std::string body, int status) {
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
        assert(response.starts_with("HTTP/1.1 " + std::to_string(status) + " "));
        if (std::string_view(path) == "/api/toggles" && status == 200)
            assert(response.find("\"toggleRevision\":" + std::to_string(engine.GetSnapshot().toggleRevision) + "}") != std::string::npos);
        assert(response.find(status == 200 ? "\"ok\":true" : "\"ok\":false") != std::string::npos);
    };
    for (bool full : {false, true}) {
        const auto json = SerializeSnapshot(snap, full);
        assert(json.find("\"worldRevision\":" + std::to_string(snap.worldRevision)) != std::string::npos);
        assert(json.find(snap.coopAvailable ? "\"coopAvailable\":true" : "\"coopAvailable\":false") != std::string::npos);
        assert(json.find(snap.isSoloRealm ? "\"isSoloRealm\":true" : "\"isSoloRealm\":false") != std::string::npos);
        assert(json.find("\"predictionLead\":" + (snap.predictionLead ? std::to_string(*snap.predictionLead) : "null")) != std::string::npos);
        assert(json.find(snap.writeAllowed ? "\"writeAllowed\":true" : "\"writeAllowed\":false") != std::string::npos);
    }
    if (!snap.writeAllowed) {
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

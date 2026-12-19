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
        assert(response.find(status == 200 ? "\"ok\":true" : "\"ok\":false") != std::string::npos);
    };
    for (bool full : {false, true}) {
        const auto json = SerializeSnapshot(snap, full);
        assert(json.find("\"worldRevision\":" + std::to_string(snap.worldRevision)) != std::string::npos);
        assert(json.find(snap.coopAvailable ? "\"coopAvailable\":true" : "\"coopAvailable\":false") != std::string::npos);
        assert(json.find(snap.writeAllowed ? "\"writeAllowed\":true" : "\"writeAllowed\":false") != std::string::npos);
    }
    const auto rev = std::to_string(snap.worldRevision);
    post("/api/coop/assist", R"({"action":0,"enabled":true,"worldRevision":)" + rev + "}",
         snap.coopAvailable ? 200 : 409);
    post("/api/coop/interact", R"({"instanceGuid":12,"entityIndex":23,"entityVersion":-42,"worldRevision":)" + rev + "}", 409);
    if (snap.coopAvailable) {
        post("/api/coop/assist", R"({"action":2,"enabled":true,"worldRevision":0})", 409);
        post("/api/coop/assist", R"({"action":6,"enabled":true,"worldRevision":)" + rev + "}", 400);
        post("/api/coop/assist", R"({"action":0,"enabled":false,"worldRevision":)" + rev + "}", 200);
    }
    if (!snap.writeAllowed) {
        for (auto path : {"/api/toggles", "/api/level", "/api/cerim-core", "/api/classes/insight",
                          "/api/currency/gold", "/api/currency/crucible", "/api/recipes/unlock-all",
                          "/api/inventory/give", "/api/inventory/transform", "/api/inventory/edit-stats",
                          "/api/inventory/edit-affixes", "/api/shortcuts/trigger"}) {
            post(path, R"({"lockHp":true,"level":42,"instanceGuid":1,"worldRevision":)" +
                       std::to_string(snap.worldRevision) + "}", 409);
        }
        for (auto path : {"/api/inventory/refresh", "/api/shortcuts/scan", "/api/shortcuts/refresh"})
            post(path, "{}", 200);
    } else {
        post("/api/level", R"({"level":42})", 409);
        post("/api/level", R"({"level":42,"worldRevision":0})", 409);
        post("/api/level", R"({"level":42,"worldRevision":"bad"})", 409);
        post("/api/level", R"({"level":12,"worldRevision":)" + std::to_string(snap.worldRevision) + "}", 200);
    }
    WSACleanup();
}
}

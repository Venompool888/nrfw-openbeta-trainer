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
    wchar_t tmpDir[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH, tmpDir) > 0);
    const std::wstring sharedTempLoadouts = std::wstring(tmpDir) + L"nrfw_http_test_loadouts_" +
        std::to_wstring(GetCurrentProcessId()) + L".json";
    DeleteFileW(sharedTempLoadouts.c_str());
    server.SetLoadoutsPath(sharedTempLoadouts);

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
    auto postOn = [&](RemoteServer::Impl& srv, const char* path, std::string body, int status) -> std::string {
        auto [client, peer] = loopback();
        HttpRequest req{};
        req.path = path;
        req.body = std::move(body);
        srv.HandleApiPost(peer, req);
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
        if (std::string_view(path) == "/api/toggles" && status == 200 && srv.engine)
            assert(response.find("\"toggleRevision\":" + std::to_string(srv.engine->GetSnapshot().toggleRevision) + "}") != std::string::npos);
        assert(response.find(status == 200 ? "\"ok\":true" : "\"ok\":false") != std::string::npos);
        const size_t sep = response.find("\r\n\r\n");
        return sep != std::string::npos ? response.substr(sep + 4) : std::string{};
    };
    auto post = [&](const char* path, std::string body, int status) -> std::string {
        return postOn(server, path, std::move(body), status);
    };
    auto getOn = [&](RemoteServer::Impl& srv, const char* path, int status) -> std::string {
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
        std::string rawReq = "GET ";
        rawReq += path;
        rawReq += " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
        assert(SendAll(client, rawReq));
        shutdown(client, SD_SEND);
        srv.activeClients.fetch_add(1, std::memory_order_acq_rel);
        srv.HandleClient(peer);
        std::string response;
        char buf[1024]{};
        for (int n; (n = recv(client, buf, sizeof(buf), 0)) > 0;) response.append(buf, n);
        closesocket(client);
        assert(response.starts_with("HTTP/1.1 " + std::to_string(status) + " "));
        const size_t sep = response.find("\r\n\r\n");
        return sep != std::string::npos ? response.substr(sep + 4) : std::string{};
    };
    auto staticCheck = [&](const char* path, int status) {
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
        server.HandleStatic(peer, req);
        shutdown(peer, SD_SEND);
        std::string response;
        char buf[512]{};
        for (int n; (n = recv(client, buf, sizeof(buf), 0)) > 0;) response.append(buf, n);
        closesocket(peer);
        closesocket(client);
        assert(response.starts_with("HTTP/1.1 " + std::to_string(status) + " "));
    };
    // Empty/malformed static paths must fail safely without throwing std::out_of_range.
    staticCheck("", 404);
    staticCheck("/..nonexistent_path", 404);
    staticCheck("/missing_asset.js", 404);
    for (bool full : {false, true}) {
        const auto json = SerializeSnapshot(snap, full);
        assert(json.find("\"worldRevision\":") == json.rfind("\"worldRevision\":"));
        assert(json.find("\"worldRevision\":" + std::to_string(snap.worldRevision)) != std::string::npos);
        assert(json.find(snap.coopAvailable ? "\"coopAvailable\":true" : "\"coopAvailable\":false") != std::string::npos);
        assert(json.find(snap.isSoloRealm ? "\"isSoloRealm\":true" : "\"isSoloRealm\":false") != std::string::npos);
        assert(json.find("\"predictionLead\":" + (snap.predictionLead ? std::to_string(*snap.predictionLead) : "null")) != std::string::npos);
        assert(json.find(snap.writeAllowed ? "\"writeAllowed\":true" : "\"writeAllowed\":false") != std::string::npos);
        assert(json.find("\"parryWindowMultiplier\":") != std::string::npos);
        assert(json.find("\"parryWindowAvailable\":") != std::string::npos);
        assert(json.find("\"weightless\":") != std::string::npos);
        assert(json.find("\"weightlessAvailable\":") != std::string::npos);
        assert(json.find("\"loadoutsAvailable\":") != std::string::npos);
        assert(json.find("\"inCombat\":") != std::string::npos);
        assert(json.find("\"activeHandIndex\":") != std::string::npos);
        assert(json.find("\"equippedCores\":[") != std::string::npos);
        assert(json.find("\"utilityRunes\":[") != std::string::npos);
        assert(json.find("\"classTraits\":[") != std::string::npos);
    }
    {
        LiveSnapshot custom = snap;
        custom.loadoutsAvailable = true;
        custom.inCombat = true;
        custom.activeHandIndex = 2;
        custom.equippedCores = {310001000000000001LL, 0LL, 310001000000000003LL, 0LL, 0LL, 0LL};
        custom.utilityRunes = {744077238790708544LL, 0LL, 0LL, 0LL, 0LL, 0LL, 0LL, 744077238790708599LL};
        custom.classTraits = {6976721160919060LL, 0LL, 0LL, 0LL, 0LL, 6976721160919099LL};
        for (bool full : {false, true}) {
            const auto sj = SerializeSnapshot(custom, full);
            JsonValue parsed{};
            assert(ParseJson(sj, parsed) && parsed.type == JsonValue::Type::Object);
            bool bVal = false;
            int32_t iVal = -1;
            assert(TryGetBool(parsed, "loadoutsAvailable", bVal) && bVal);
            assert(TryGetBool(parsed, "inCombat", bVal) && bVal);
            assert(TryGetInt32(parsed, "activeHandIndex", iVal) && iVal == 2);
            const JsonValue* cores = parsed.Find("equippedCores");
            const JsonValue* runes = parsed.Find("utilityRunes");
            const JsonValue* traits = parsed.Find("classTraits");
            assert(cores && cores->type == JsonValue::Type::Array && cores->arrVal.size() == kMaxLoadoutCores);
            assert(cores->arrVal[0].type == JsonValue::Type::String && cores->arrVal[0].strVal == "310001000000000001");
            assert(cores->arrVal[1].type == JsonValue::Type::String && cores->arrVal[1].strVal == "0");
            assert(cores->arrVal[2].type == JsonValue::Type::String && cores->arrVal[2].strVal == "310001000000000003");
            assert(runes && runes->type == JsonValue::Type::Array && runes->arrVal.size() == kMaxLoadoutUtilityRunes);
            assert(runes->arrVal[0].type == JsonValue::Type::String && runes->arrVal[0].strVal == "744077238790708544");
            assert(runes->arrVal[1].type == JsonValue::Type::String && runes->arrVal[1].strVal == "0");
            assert(runes->arrVal[7].type == JsonValue::Type::String && runes->arrVal[7].strVal == "744077238790708599");
            assert(traits && traits->type == JsonValue::Type::Array && traits->arrVal.size() == kMaxLoadoutClassTraits);
            assert(traits->arrVal[0].type == JsonValue::Type::String && traits->arrVal[0].strVal == "6976721160919060");
            assert(traits->arrVal[1].type == JsonValue::Type::String && traits->arrVal[1].strVal == "0");
            assert(traits->arrVal[5].type == JsonValue::Type::String && traits->arrVal[5].strVal == "6976721160919099");
        }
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
        for (auto path : {"/api/toggles", "/api/level", "/api/cerim-core", "/api/action/unlock-all-cores",
                          "/api/classes/insight", "/api/currency/gold", "/api/currency/crucible", "/api/recipes/unlock-all",
                          "/api/inventory/give", "/api/inventory/transform", "/api/inventory/edit-stats",
                          "/api/inventory/edit-affixes", "/api/shortcuts/trigger", "/api/shortcuts/close",
                          "/api/loadouts/apply"}) {
            post(path, R"({"lockHp":true,"level":42,"instanceGuid":1,"id":"p1","revision":)" +
                       std::to_string(snap.worldRevision) + R"(,"worldRevision":)" +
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
        request(R"(,"lockHp":true,"parryWindowMultiplier":2.5)", 409);
        post("/api/action/unlock-all-cores", R"({"worldRevision":0})", 409);
        assert(!engine.GetSnapshot().lockHp && engine.GetSnapshot().toggleRevision == snap.toggleRevision);
        for (auto route : {"/api/shortcuts/trigger", "/api/shortcuts/close", "/api/finley/restock",
                "/api/whispers/unlock-all", "/api/whispers/teleport", "/api/world/time", "/api/world/weather",
                "/api/world/restock-vendors", "/api/world/danos-finish", "/api/qol", "/api/loadouts/apply"})
            post(route, R"({"instanceGuid":3,"id":"coop_test","revision":)" + rev + R"(,"worldRevision":)" + rev + "}", 409);
        // Viewing/saving/deleting loadouts remains available in co-op (local file only, no game mutation).
        post("/api/loadouts/save", R"({"name":"Coop Snap","id":"coop_snap"})", 200);
        post("/api/loadouts/delete", R"({"id":"coop_snap"})", 200);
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
        post("/api/qol", R"({"parryWindowMultiplier":"not_a_number","worldRevision":)" + rev + "}", 400);
        post("/api/action/unlock-all-cores", R"({"worldRevision":)" + rev + "}", 200);
        post("/api/action/unlock-all-cores", R"({"worldRevision":0})", 409);
        {
            QolPatch parsed{};
            JsonValue num{};
            num.type = JsonValue::Type::Number;
            num.strVal = "2.5";
            assert(RemoteServer::Impl::ParseQolField("parryWindowMultiplier", num, parsed));
            assert(parsed.parryWindowMultiplier && std::fabs(*parsed.parryWindowMultiplier - 2.5f) < 0.001f);
            QolPatch clampedHi{};
            num.strVal = "9.0";
            assert(RemoteServer::Impl::ParseQolField("parryWindowMultiplier", num, clampedHi));
            assert(clampedHi.parryWindowMultiplier && std::fabs(*clampedHi.parryWindowMultiplier - 3.0f) < 0.001f);
            QolPatch rates{};
            num.strVal = "1.03";
            assert(RemoteServer::Impl::ParseQolField("expMultiplier", num, rates));
            assert(*rates.expMultiplier == 1.05f);
            assert(!RemoteServer::Impl::ParseQolField("expMultiplier", num, rates));
            num.strVal = "2.37";
            assert(!RemoteServer::Impl::ParseQolField("gatherDropMultiplier", num, rates));
            assert(RemoteServer::Impl::ParseQolField("insightMultiplier", num, rates));
            assert(*rates.insightMultiplier == 2.35f);
            LiveSnapshot precise{};
            precise.qol.expMultiplier = *rates.expMultiplier;
            precise.qol.insightMultiplier = *rates.insightMultiplier;
            precise.activeOffhandIndex = 2;
            for (bool full : {false, true}) {
                const auto json = SerializeSnapshot(precise, full);
                assert(json.find("\"expMultiplier\":1.05") != std::string::npos);
                assert(json.find("\"insightMultiplier\":2.35") != std::string::npos);
                assert(json.find("\"activeOffhandIndex\":2") != std::string::npos);
            }
            QolPatch wlPatch{};
            JsonValue bv{};
            bv.type = JsonValue::Type::Bool;
            bv.boolVal = true;
            assert(RemoteServer::Impl::ParseQolField("weightless", bv, wlPatch));
            assert(wlPatch.weightless && *wlPatch.weightless == true);
            assert(!RemoteServer::Impl::ParseQolField("weightless", bv, wlPatch)); // duplicate rejected
            LiveSnapshot custom = snap;
            custom.qol.parryWindowMultiplier = 2.5f;
            custom.qol.parryWindowAvailable = true;
            custom.qol.weightless = true;
            custom.qol.weightlessAvailable = true;
            const auto sj = SerializeSnapshot(custom, true);
            assert(sj.find("\"parryWindowMultiplier\":2.5") != std::string::npos);
            assert(sj.find("\"parryWindowAvailable\":true") != std::string::npos);
            assert(sj.find("\"weightless\":true") != std::string::npos);
            assert(sj.find("\"weightlessAvailable\":true") != std::string::npos);
        }
        post("/api/toggles", R"({"lockHp":true,"weightless":true,"worldRevision":)" + rev + "}", 409);
        assert(!engine.GetSnapshot().lockHp);
        post("/api/level", R"({"level":42})", 409);
        post("/api/level", R"({"level":42,"worldRevision":0})", 409);
        post("/api/level", R"({"level":42,"worldRevision":"bad"})", 409);
        post("/api/level", R"({"level":12,"worldRevision":)" + std::to_string(snap.worldRevision) + "}", 200);

        // Solo fixture without SimBridge loadouts must reject apply with 409 loadouts_unavailable.
        post("/api/loadouts/save", R"({"name":"Solo Unready","id":"solo_unready"})", 200);
        const std::string unreadyResp = post("/api/loadouts/apply",
            R"({"revision":)" + rev + R"(,"id":"solo_unready"})", 409);
        assert(unreadyResp.find("loadouts_unavailable") != std::string::npos);
        post("/api/loadouts/delete", R"({"id":"solo_unready"})", 200);

        // Full end-to-end Loadouts HTTP API & Capabilities verification using Demo mode engine.
        static bool demoLoadoutHttpChecked = false;
        if (!demoLoadoutHttpChecked) {
            demoLoadoutHttpChecked = true;
            HWND dummyWnd = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
            assert(dummyWnd != nullptr);
            TrainerEngine demoEngine;
            demoEngine.SetDemoMode(true);
            assert(demoEngine.Start(reinterpret_cast<uintptr_t>(dummyWnd)));
            uint64_t seq = demoEngine.GetSnapshotSeq();
            for (int tries = 0; tries < 20; ++tries) {
                if (demoEngine.GetSnapshot().inWorld && demoEngine.GetSnapshot().loadoutsAvailable) break;
                seq = demoEngine.WaitForSnapshotSeq(seq, 100);
            }
            const LiveSnapshot demoSnap = demoEngine.GetSnapshot();
            assert(demoSnap.demoMode && demoSnap.inWorld && demoSnap.loadoutsAvailable && !demoSnap.inCombat);
            assert(demoSnap.worldRevision > 0);
            const std::string demoRev = std::to_string(demoSnap.worldRevision);

            RemoteServer::Impl demoServer(&demoEngine, nullptr);
            const std::wstring demoLoadoutsFile = std::wstring(tmpDir) + L"nrfw_http_demo_loadouts_" +
                std::to_wstring(GetCurrentProcessId()) + L".json";
            DeleteFileW(demoLoadoutsFile.c_str());
            demoServer.SetLoadoutsPath(demoLoadoutsFile);

            // Weather presets round trip through the real API and the demo worker.
            {
                const auto setWeather = [&](const char* preset, int status) {
                    postOn(demoServer, "/api/world/weather",
                        R"({"worldRevision":)" + demoRev + R"(,"preset":)" + preset + "}", status);
                };
                for (const char* invalid : {"-1", "8", "6.5", R"("unknown")"})
                    setWeather(invalid, 400);
                const auto checkWeather = [&](const char* preset, int id, const char* label, bool automatic = false) {
                    setWeather(preset, 200);
                    for (int tries = 0; tries < 20; ++tries) {
                        const auto w = demoEngine.GetSnapshot().weather;
                        if (w.dynamicEnabled == automatic && w.presetId == id) break;
                        seq = demoEngine.WaitForSnapshotSeq(seq, 100);
                    }
                    JsonValue response{};
                    assert(ParseJson(getOn(demoServer, "/api/snapshot", 200), response));
                    const auto* weather = response.Find("weather");
                    int32_t actualId{};
                    std::string actualLabel;
                    bool dynamic{};
                    assert(weather && TryGetInt32(*weather, "presetId", actualId) && actualId == id);
                    assert(TryGetString(*weather, "presetNameEn", actualLabel) && actualLabel == label);
                    assert(TryGetBool(*weather, "dynamicEnabled", dynamic) && dynamic == automatic);
                };
                checkWeather("6", 6, "Snow");
                checkWeather("7", 7, "Heavy Rain");
                checkWeather(R"("Snow")", 6, "Snow");
                checkWeather(R"("heavy_rain")", 7, "Heavy Rain");
                checkWeather(R"("storm")", 3, "Storm");
                checkWeather(R"("HeavyRain")", 7, "Heavy Rain");
                checkWeather("0", 7, "Heavy Rain", true);
                std::puts("PASS HTTP weather numeric IDs, names, readback, invalid values and auto");
            }

            // Both catalogs drive desktop web and Android. Pin UVs must agree with
            // the live hero projection, including at the far edge of the mosaic.
            auto checkMapCatalog = [&](const char* path, const char* key, size_t count) {
                JsonValue catalog{};
                assert(ParseJson(getOn(demoServer, path, 200), catalog));
                const auto* proj = catalog.Find("projection");
                const auto* pins = catalog.Find(key);
                assert(proj && pins && pins->arrVal.size() == count);
                int32_t width{}, height{};
                assert(TryGetInt32(*proj, "mapWidth", width) && width == 2048);
                assert(TryGetInt32(*proj, "mapHeight", height) && height == 2048);
                float scale{}, ou{}, ov{};
                assert(TryGetFloat(*proj, "scale", scale) && TryGetFloat(*proj, "offsetU", ou));
                assert(TryGetFloat(*proj, "offsetV", ov));
                assert(std::fabs(scale * 866 - 1) < 1e-6f);
                assert(std::fabs(ou - 227.f / 866) < 1e-6f && std::fabs(ov - 614.f / 866) < 1e-6f);
                if (std::string(key) == "spots") {
                    size_t roaming = 0, trapped = 0;
                    for (const auto& pin : pins->arrVal) {
                        const auto* kind = pin.Find("kind");
                        assert(kind && kind->type == JsonValue::Type::String);
                        if (kind->strVal == "roaming") ++roaming;
                        else if (kind->strVal == "trapped") ++trapped;
                        else assert(false && "unexpected Finley marker");
                    }
                    assert(roaming == 7 && trapped == 1);
                }
                for (const auto& pin : pins->arrVal) {
                    float x{}, z{}, u{}, v{};
                    assert(TryGetFloat(pin, "x", x) && TryGetFloat(pin, "z", z));
                    assert(TryGetFloat(pin, "mapU", u) && TryGetFloat(pin, "mapV", v));
                    assert(std::fabs(u - (ou + x * scale)) < 2e-6f);
                    assert(std::fabs(v - (ov - z * scale)) < 2e-6f);
                }
            };
            checkMapCatalog("/api/catalog/finley", "spots", 8);
            checkMapCatalog("/api/catalog/whispers", "whispers", 31);

            // 1) /api/info and /api/capabilities report loadouts & weightless capabilities.
            {
                const std::string infoBody = getOn(demoServer, "/api/info", 200);
                JsonValue infoJson{};
                assert(ParseJson(infoBody, infoJson));
                const JsonValue* caps = infoJson.Find("capabilities");
                assert(caps && caps->type == JsonValue::Type::Object);
                bool bVal = false;
                assert(TryGetBool(*caps, "loadouts", bVal) && bVal);
                assert(TryGetBool(*caps, "loadoutsAvailable", bVal) && bVal);
                const JsonValue* qolCaps = caps->Find("qol");
                assert(qolCaps && TryGetBool(*qolCaps, "weightless", bVal) && bVal);

                const std::string capBody = getOn(demoServer, "/api/capabilities", 200);
                JsonValue capJson{};
                assert(ParseJson(capBody, capJson));
                assert(TryGetBool(capJson, "ok", bVal) && bVal);
                assert(TryGetBool(capJson, "loadouts", bVal) && bVal);
                assert(TryGetBool(capJson, "diagnosticsLog", bVal) && bVal);
                const JsonValue* capObj = capJson.Find("capabilities");
                assert(capObj && TryGetBool(*capObj, "loadouts", bVal) && bVal);
                assert(capObj && TryGetBool(*capObj, "diagnosticsLog", bVal) && bVal);
            }

            // 1b) Authenticated GET /api/diagnostics/log requires PIN when set and never leaks the PIN.
            {
                auto getRawOn = [&](RemoteServer::Impl& srv, const char* path, const char* pinHdr, int status) -> std::string {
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
                    std::string rawReq = "GET ";
                    rawReq += path;
                    rawReq += " HTTP/1.1\r\nHost: 127.0.0.1\r\n";
                    if (pinHdr && pinHdr[0] != '\0') {
                        rawReq += "X-NRFW-Pin: ";
                        rawReq += pinHdr;
                        rawReq += "\r\n";
                    }
                    rawReq += "Connection: close\r\n\r\n";
                    assert(SendAll(client, rawReq));
                    shutdown(client, SD_SEND);
                    srv.activeClients.fetch_add(1, std::memory_order_acq_rel);
                    srv.HandleClient(peer);
                    std::string response;
                    char buf[2048]{};
                    for (int n; (n = recv(client, buf, sizeof(buf), 0)) > 0;) response.append(buf, n);
                    closesocket(client);
                    assert(response.starts_with("HTTP/1.1 " + std::to_string(status) + " "));
                    return response;
                };

                constexpr const char* kTestPin = "739152";
                demoServer.SetPinValue(kTestPin);
                getRawOn(demoServer, "/api/diagnostics/log", nullptr, 401);
                getRawOn(demoServer, "/api/diagnostics/log", "000000", 401);
                const std::string okResp = getRawOn(demoServer, "/api/diagnostics/log", kTestPin, 200);
                const size_t sep = okResp.find("\r\n\r\n");
                assert(sep != std::string::npos);
                const std::string hdrs = okResp.substr(0, sep);
                const std::string body = okResp.substr(sep + 4);
                assert(hdrs.find("Content-Type: text/plain; charset=utf-8") != std::string::npos);
                assert(hdrs.find("Content-Disposition: attachment; filename=\"nrfw_diag_") != std::string::npos);
                assert(hdrs.find("Cache-Control: no-store") != std::string::npos);
                assert(hdrs.find("X-Content-Type-Options: nosniff") != std::string::npos);
                assert(body.find("NRFW Open Beta Trainer \xe2\x80\x94 Diagnostic Report") != std::string::npos);
                assert(body.find("Author: MoonKnight (Venompool888 / venompool)") != std::string::npos);
                assert(body.find("LAN.pinEnabled: yes") != std::string::npos);
                assert(body.find(kTestPin) == std::string::npos);
                demoServer.SetPinValue("");
            }

            // 1c) Strict mobile <-> PC trainer version enforcement (HTTP 426 Upgrade Required).
            {
                auto sendRawOn = [&](RemoteServer::Impl& srv, const char* method, const char* path,
                                     const char* extraHeaders, const char* bodyStr, int status) -> std::string {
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
                    std::string rawReq = method;
                    rawReq += " ";
                    rawReq += path;
                    rawReq += " HTTP/1.1\r\nHost: 127.0.0.1\r\n";
                    if (extraHeaders && extraHeaders[0] != '\0') {
                        rawReq += extraHeaders;
                    }
                    const size_t bodyLen = bodyStr ? std::strlen(bodyStr) : 0;
                    if (bodyLen > 0) {
                        rawReq += "Content-Type: application/json\r\n";
                        rawReq += "Content-Length: " + std::to_string(bodyLen) + "\r\n";
                    }
                    rawReq += "Connection: close\r\n\r\n";
                    if (bodyLen > 0) rawReq.append(bodyStr, bodyLen);
                    assert(SendAll(client, rawReq));
                    shutdown(client, SD_SEND);
                    srv.activeClients.fetch_add(1, std::memory_order_acq_rel);
                    srv.HandleClient(peer);
                    std::string response;
                    char buf[2048]{};
                    for (int n; (n = recv(client, buf, sizeof(buf), 0)) > 0;) response.append(buf, n);
                    closesocket(client);
                    assert(response.starts_with("HTTP/1.1 " + std::to_string(status) + " "));
                    return response;
                };

                const std::string serverVer = WidePtrToUtf8(kTrainerVersion);
                const std::string optResp = sendRawOn(demoServer, "OPTIONS", "/api/snapshot", "", nullptr, 204);
                assert(optResp.find("X-NRFW-Client-Version") != std::string::npos);
                assert(optResp.find("X-NRFW-Client-Kind") != std::string::npos);

                // /api/info remains readable without version headers for legacy clients.
                const std::string infoLegacy = sendRawOn(
                    demoServer, "GET", "/api/info", "Origin: https://nrfw.local\r\n", nullptr, 200);
                assert(infoLegacy.find("\"requireVersionMatch\":true") != std::string::npos);

                // Legacy Android companion APK (<= 0.3.9) omits X-NRFW-Client-Version -> 426 outdatedSide=mobile.
                for (const char* path : {"/api/snapshot", "/api/catalog/items"}) {
                    const std::string resp = sendRawOn(
                        demoServer, "GET", path, "Origin: https://nrfw.local\r\n", nullptr, 426);
                    assert(resp.find("\"error\":\"version_mismatch\"") != std::string::npos);
                    assert(resp.find("\"outdatedSide\":\"mobile\"") != std::string::npos);
                }
                const std::string postLegacy = sendRawOn(
                    demoServer, "POST", "/api/toggles", "Origin: https://nrfw.local\r\n", R"({"lockHp":true})", 426);
                assert(postLegacy.find("\"outdatedSide\":\"mobile\"") != std::string::npos);

                // Older client version -> 426 outdatedSide=mobile.
                const std::string oldResp = sendRawOn(
                    demoServer, "GET", "/api/snapshot", "X-NRFW-Client-Version: 0.3.9\r\n", nullptr, 426);
                assert(oldResp.find("\"outdatedSide\":\"mobile\"") != std::string::npos);

                // Newer client version -> 426 outdatedSide=trainer.
                const std::string newResp = sendRawOn(
                    demoServer, "GET", "/api/snapshot", "X-NRFW-Client-Version: 9.9.9\r\n", nullptr, 426);
                assert(newResp.find("\"outdatedSide\":\"trainer\"") != std::string::npos);

                // Exact version and +build metadata match -> 200 OK.
                const std::string exactHdr = "X-NRFW-Client-Version: " + serverVer + "\r\n";
                const std::string buildHdr = "X-NRFW-Client-Version: " + serverVer + "+deadbeef+dirty\r\n";
                sendRawOn(demoServer, "GET", "/api/snapshot", exactHdr.c_str(), nullptr, 200);
                sendRawOn(demoServer, "GET", "/api/snapshot", buildHdr.c_str(), nullptr, 200);

                // SSE query parameter check.
                const std::string sseOld = sendRawOn(
                    demoServer, "GET", "/api/events?clientVersion=0.3.9", "", nullptr, 426);
                assert(sseOld.find("\"outdatedSide\":\"mobile\"") != std::string::npos);

                // Version mismatch is checked BEFORE PIN auth.
                demoServer.SetPinValue("654321");
                const std::string pinMismatch = sendRawOn(
                    demoServer, "GET", "/api/snapshot", "X-NRFW-Client-Version: 0.3.9\r\n", nullptr, 426);
                assert(pinMismatch.find("\"error\":\"version_mismatch\"") != std::string::npos);
                demoServer.SetPinValue("");
            }

            // 2) Initial GET /api/loadouts is empty.
            {
                const std::string listBody = getOn(demoServer, "/api/loadouts", 200);
                JsonValue listJson{};
                assert(ParseJson(listBody, listJson));
                bool ok = false;
                assert(TryGetBool(listJson, "ok", ok) && ok);
                const JsonValue* arr = listJson.Find("loadouts");
                assert(arr && arr->type == JsonValue::Type::Array && arr->arrVal.empty());
            }

            // 3) POST /api/loadouts/save validation errors.
            postOn(demoServer, "/api/loadouts/save", R"({})", 400);
            postOn(demoServer, "/api/loadouts/save", R"({"name":"   "})", 400);
            postOn(demoServer, "/api/loadouts/save", R"({"name":"BadId","id":"../evil!"})", 400);
            postOn(demoServer, "/api/loadouts/save", R"({"name":"BadType","id":123})", 400);

            // 4) POST /api/loadouts/save create (auto-generated id).
            std::string autoId;
            {
                const std::string saveBody = postOn(demoServer, "/api/loadouts/save",
                    R"({"name":"Paladin Main"})", 200);
                JsonValue saveJson{};
                assert(ParseJson(saveBody, saveJson));
                std::string msg;
                assert(TryGetString(saveJson, "id", autoId) && !autoId.empty());
                assert(TryGetString(saveJson, "message", msg) && !msg.empty());
                const JsonValue* arr = saveJson.Find("loadouts");
                assert(arr && arr->type == JsonValue::Type::Array && arr->arrVal.size() == 1);
                const JsonValue& item = arr->arrVal[0];
                std::string itemName;
                int32_t eqCnt = 0, coreCnt = 0, runeCnt = 0, traitCnt = 0, handIdx = -1, clsId = -1;
                int64_t updatedAt = 0;
                assert(TryGetString(item, "name", itemName) && itemName == "Paladin Main");
                assert(TryGetInt32(item, "boundClassId", clsId) && clsId == demoSnap.activeClassId);
                assert(TryGetInt32(item, "activeHandIndex", handIdx) && handIdx == demoSnap.activeHandIndex);
                assert(TryGetInt32(item, "equipmentCount", eqCnt) && eqCnt > 0);
                assert(TryGetInt32(item, "coreCount", coreCnt) && coreCnt > 0);
                assert(TryGetInt32(item, "runeCount", runeCnt) && runeCnt > 0);
                assert(TryGetInt32(item, "traitCount", traitCnt) && traitCnt > 0);
                assert(TryGetInt64(item, "updatedAt", updatedAt) && updatedAt > 0);
                const JsonValue* cores = item.Find("cores");
                const JsonValue* runes = item.Find("utilityRunes");
                const JsonValue* traits = item.Find("classTraits");
                assert(cores && cores->type == JsonValue::Type::Array && cores->arrVal.size() == kMaxLoadoutCores);
                assert(runes && runes->type == JsonValue::Type::Array && runes->arrVal.size() == kMaxLoadoutUtilityRunes);
                assert(traits && traits->type == JsonValue::Type::Array && traits->arrVal.size() == kMaxLoadoutClassTraits);
            }

            // 5) POST /api/loadouts/save create with explicit id, then overwrite same id.
            postOn(demoServer, "/api/loadouts/save", R"({"name":"Shadow Alt","id":"shadow_alt"})", 200);
            {
                const std::string owBody = postOn(demoServer, "/api/loadouts/save",
                    R"({"name":"Shadow Alt v2","id":"shadow_alt"})", 200);
                JsonValue owJson{};
                assert(ParseJson(owBody, owJson));
                std::string owId;
                assert(TryGetString(owJson, "id", owId) && owId == "shadow_alt");
                const JsonValue* arr = owJson.Find("loadouts");
                assert(arr && arr->type == JsonValue::Type::Array && arr->arrVal.size() == 2);
            }

            // 6) GET /api/loadouts lists both presets with updated name.
            {
                const std::string listBody = getOn(demoServer, "/api/loadouts", 200);
                JsonValue listJson{};
                assert(ParseJson(listBody, listJson));
                const JsonValue* arr = listJson.Find("loadouts");
                assert(arr && arr->type == JsonValue::Type::Array && arr->arrVal.size() == 2);
                assert(listBody.find("Shadow Alt v2") != std::string::npos);
            }

            // 7) Mutate shadow_alt on disk to a distinct build so apply produces observable demo state changes.
            {
                LoadoutPreset alt = CaptureLoadoutFromSnapshot(demoSnap, L"Shadow Alt v2", "shadow_alt", true);
                alt.boundClassId = 15;
                alt.activeHandIndex = 2;
                alt.cores = {990001LL, 990002LL, 0LL, 0LL, 0LL, 0LL};
                alt.utilityRunes = {880001LL, 0LL, 0LL, 0LL, 0LL, 0LL, 0LL, 0LL};
                alt.classTraits = {770001LL, 770002LL, 0LL, 0LL, 0LL, 0LL};
                assert(SaveLoadout(alt, nullptr, demoLoadoutsFile));
            }

            // 8) POST /api/loadouts/apply validation & error status codes.
            postOn(demoServer, "/api/loadouts/apply", R"({"id":"shadow_alt"})", 409); // missing revision
            postOn(demoServer, "/api/loadouts/apply", R"({"revision":0,"id":"shadow_alt"})", 409);
            postOn(demoServer, "/api/loadouts/apply", R"({"revision":"bad","id":"shadow_alt"})", 409);
            postOn(demoServer, "/api/loadouts/apply", R"({"revision":999999,"id":"shadow_alt"})", 409);
            postOn(demoServer, "/api/loadouts/apply",
                R"({"revision":999,"worldRevision":)" + demoRev + R"(,"id":"shadow_alt"})", 409);
            postOn(demoServer, "/api/loadouts/apply", R"({"revision":)" + demoRev + R"(})", 400);
            postOn(demoServer, "/api/loadouts/apply", R"({"revision":)" + demoRev + R"(,"id":""})", 400);
            postOn(demoServer, "/api/loadouts/apply", R"({"revision":)" + demoRev + R"(,"id":"../evil"})", 400);
            postOn(demoServer, "/api/loadouts/apply", R"({"revision":)" + demoRev + R"(,"id":"no_such_preset"})", 404);

            // 9) POST /api/loadouts/apply succeeds with { revision, id } and with { revision, worldRevision, id }.
            {
                const uint64_t beforeSeq = demoEngine.GetSnapshotSeq();
                const std::string applyBody = postOn(demoServer, "/api/loadouts/apply",
                    R"({"revision":)" + demoRev + R"(,"id":"shadow_alt"})", 200);
                JsonValue applyJson{};
                assert(ParseJson(applyBody, applyJson));
                std::string msg;
                assert(TryGetString(applyJson, "message", msg) && !msg.empty());

                uint64_t curSeq = beforeSeq;
                for (int tries = 0; tries < 25; ++tries) {
                    const auto cur = demoEngine.GetSnapshot();
                    if (cur.activeClassId == 15 && cur.activeHandIndex == 2) break;
                    curSeq = demoEngine.WaitForSnapshotSeq(curSeq, 100);
                }
                const LiveSnapshot afterApply = demoEngine.GetSnapshot();
                assert(afterApply.activeClassId == 15);
                assert(afterApply.activeHandIndex == 2);
                assert(afterApply.equippedCores[0] == 990001LL && afterApply.equippedCores[1] == 990002LL);
                assert(afterApply.utilityRunes[0] == 880001LL);
                assert(afterApply.classTraits[0] == 770001LL && afterApply.classTraits[1] == 770002LL);

                // Also verify exact web/shared/api.js wire payload with both revision and worldRevision.
                postOn(demoServer, "/api/loadouts/apply",
                    R"({"revision":)" + std::to_string(afterApply.worldRevision) +
                    R"(,"worldRevision":)" + std::to_string(afterApply.worldRevision) +
                    R"(,"id":"shadow_alt"})", 200);
            }

            // 10) POST /api/loadouts/delete validation & deletion lifecycle.
            postOn(demoServer, "/api/loadouts/delete", R"({})", 400);
            postOn(demoServer, "/api/loadouts/delete", R"({"id":"../bad"})", 400);
            postOn(demoServer, "/api/loadouts/delete", R"({"id":"not_found_id"})", 404);
            {
                const std::string delBody = postOn(demoServer, "/api/loadouts/delete",
                    R"({"id":"shadow_alt"})", 200);
                JsonValue delJson{};
                assert(ParseJson(delBody, delJson));
                const JsonValue* arr = delJson.Find("loadouts");
                assert(arr && arr->type == JsonValue::Type::Array && arr->arrVal.size() == 1);
            }
            postOn(demoServer, "/api/loadouts/delete", R"({"id":"shadow_alt"})", 404);
            {
                const std::string delBody2 = postOn(demoServer, "/api/loadouts/delete",
                    "{\"id\":\"" + autoId + "\"}", 200);
                JsonValue delJson2{};
                assert(ParseJson(delBody2, delJson2));
                const JsonValue* arr = delJson2.Find("loadouts");
                assert(arr && arr->type == JsonValue::Type::Array && arr->arrVal.empty());
            }

            // Web Forge grants a Unique pair through extraGemSlots alone. Poll
            // the simulated inventory, then check what a client actually reads.
            {
                const auto initialCount = demoEngine.GetSnapshot().bagItems.size();
                postOn(demoServer, "/api/inventory/customize-gear", "{\"worldRevision\":" + demoRev +
                    R"(,"mode":"grant_and_forge","targetGuid":"3220022798894100568","rarity":3,"extraGemSlots":1,)"
                    R"("affixes":[{"guid":"1758728209324592189"},{"guid":"678290240872653236"},{"guid":"691658876148210236"},)"
                    R"({"guid":"2322257165694503480"},{"guid":"1497191308546585326"},{"guid":"1454564697787309264"}],)"
                    R"("gems":[{"gemGuid":"2248649211323206320","enchGuid":"1792526894503115817"},)"
                    R"({"gemGuid":"4477757756196945340","enchGuid":"677874019925330239"}]})", 200);
                for (int tries = 0; tries < 20; ++tries) {
                    if (demoEngine.GetSnapshot().bagItems.size() > initialCount) break;
                    seq = demoEngine.WaitForSnapshotSeq(seq, 100);
                }
                JsonValue snap{};
                assert(ParseJson(getOn(demoServer, "/api/snapshot", 200), snap));
                const auto* items = snap.Find("bagItems");
                assert(items && items->arrVal.size() == initialCount + 1);
                const auto& blade = items->arrVal.back();
                int64_t guid = 0;
                int32_t value = 0;
                assert(TryGetInt64(blade, "itemGuid", guid) && guid == 3220022798894100568LL);
                assert(TryGetInt32(blade, "rarity", value) && value == 3);
                const auto* affixes = blade.Find("affixes");
                assert(affixes && affixes->arrVal.size() == 6);
                assert(TryGetInt64(affixes->arrVal.front(), "guid", guid) && guid == 1758728209324592189LL);
                assert(TryGetInt64(affixes->arrVal.back(), "guid", guid) && guid == 1454564697787309264LL);
                assert(TryGetInt32(blade, "extraGemSlots", value) && value == 1);
                assert(TryGetInt32(blade, "fusionLinks", value) && value == 1);
                assert(blade.Find("gems") && blade.Find("gems")->arrVal.size() == 2);
                std::puts("PASS HTTP Unique gem pair grant and effective fusion snapshot");
            }

            // 10b) POST /api/access-mode works even while read-only, enforces acknowledgeRisk for "risk",
            // and exposes accessMode / riskModeActive / readOnlyForced in GET /api/snapshot.
            {
                postOn(demoServer, "/api/access-mode", R"({"mode":"bogus"})", 400);
                postOn(demoServer, "/api/access-mode", R"({"mode":"risk"})", 400);
                postOn(demoServer, "/api/access-mode", R"({"mode":"risk","acknowledgeRisk":false})", 400);

                const std::string roBody = postOn(demoServer, "/api/access-mode", R"({"mode":"readonly"})", 200);
                JsonValue roJson{};
                assert(ParseJson(roBody, roJson));
                bool bVal = false;
                std::string sVal;
                assert(TryGetString(roJson, "accessMode", sVal) && sVal == "readonly");
                assert(TryGetBool(roJson, "readOnlyForced", bVal) && bVal);
                assert(TryGetBool(roJson, "riskModeActive", bVal) && !bVal);

                // Switching again while already read-only must return 200 (never 409).
                const std::string riskBody = postOn(demoServer, "/api/access-mode",
                    R"({"mode":"risk","acknowledgeRisk":true})", 200);
                JsonValue riskJson{};
                assert(ParseJson(riskBody, riskJson));
                assert(TryGetString(riskJson, "accessMode", sVal) && sVal == "risk");
                assert(TryGetBool(riskJson, "riskModeActive", bVal) && bVal);
                assert(TryGetBool(riskJson, "readOnlyForced", bVal) && !bVal);

                const std::string snapBody = getOn(demoServer, "/api/snapshot", 200);
                JsonValue snapJson{};
                assert(ParseJson(snapBody, snapJson));
                assert(TryGetString(snapJson, "accessMode", sVal) && sVal == "risk");
                assert(TryGetBool(snapJson, "riskModeActive", bVal) && bVal);

                postOn(demoServer, "/api/access-mode", R"({"mode":"default"})", 200);
            }

            demoEngine.Stop();
            DestroyWindow(dummyWnd);
            DeleteFileW(demoLoadoutsFile.c_str());
        }
    }
    DeleteFileW(sharedTempLoadouts.c_str());
    WSACleanup();
}
}

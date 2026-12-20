// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.
#pragma once

#include "trainer_api.hpp"
#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>

namespace nrfw {

// Only consumes the trainer's published snapshots. No network connection or
// additional game access. A sample is an observation, not a simulation event.
class CoopTrace {
    struct State {
        float hp, maxHp;
        int32_t player, count;
        bool f1, f4;
        uint32_t pending;
        uint64_t bagRevision, requests;
        uint64_t resolveRetries, resolveFailures;
#ifdef NRFW_COOP_SYNC_PROTO
        int32_t syncSelfTest;
        uint32_t syncTx, syncRx, syncLastRxOp;
        int32_t syncLastRxTick, syncLastRxSender, syncLastRxRes;
#endif
        bool operator==(const State&) const = default;
    };
    State prev_{};
    bool inWorld_ = false;
    uint64_t world_ = 0, lastMs_ = 0;
    unsigned session_ = 0;
    std::atomic<bool> stop_{false};
    std::thread reader_;

    static const char* Flag(bool on, bool pending) {
        return !on ? "off" : pending ? "pending" : "local";
    }

public:
    std::string Sample(const LiveSnapshot& s, uint64_t now) {
        if (!s.connected || !s.inWorld || !s.coopAvailable || s.demoMode) {
            if (!inWorld_) return {};
            inWorld_ = false;
            char line[256]{};
#ifdef NRFW_COOP_SYNC_PROTO
            std::snprintf(line, sizeof(line), "leave,%u,,,,,,,,,,,,,%llu,%llu,%s,%d,%u,%u,%d,%d,%u,%d",
                session_,
                static_cast<unsigned long long>(s.traceResolveRetries),
                static_cast<unsigned long long>(s.traceResolveFailures),
                s.traceLastResolveFailure ? s.traceLastResolveFailure : "",
                s.coopSyncSelfTest, s.coopSyncTxCount, s.coopSyncRxCount,
                s.coopSyncLastRxTick, s.coopSyncLastRxSender, s.coopSyncLastRxOp, s.coopSyncLastRxResult);
#else
            std::snprintf(line, sizeof(line), "leave,%u,,,,,,,,,,,,,%llu,%llu,%s",
                session_,
                static_cast<unsigned long long>(s.traceResolveRetries),
                static_cast<unsigned long long>(s.traceResolveFailures),
                s.traceLastResolveFailure ? s.traceLastResolveFailure : "");
#endif
            return line;
        }
        const bool first = !inWorld_ || world_ != s.worldRevision;
        State current{s.hp, s.maxHp, s.localPlayer, s.rosterPending ? -1 : s.playerCount,
            s.lockHp, s.invincible, s.pendingToggleMask & 9u, s.bagRevision, s.traceGiveRequests,
            s.traceResolveRetries, s.traceResolveFailures
#ifdef NRFW_COOP_SYNC_PROTO
            , s.coopSyncSelfTest, s.coopSyncTxCount, s.coopSyncRxCount, s.coopSyncLastRxOp,
            s.coopSyncLastRxTick, s.coopSyncLastRxSender, s.coopSyncLastRxResult
#endif
        };
        if (!first && current == prev_ && now - lastMs_ < 1000) return {};
        if (first) ++session_;
        inWorld_ = true;
        world_ = s.worldRevision;
        lastMs_ = now;
        prev_ = current;
        char health[64] = ",";
        if (std::isfinite(s.hp) && std::isfinite(s.maxHp) && s.maxHp > 0)
            std::snprintf(health, sizeof(health), "%.2f,%.2f", s.hp, s.maxHp);
        char line[512]{};
#ifdef NRFW_COOP_SYNC_PROTO
        std::snprintf(line, sizeof(line), "%s,%u,%d,%d,%d,%s,%s,%s,%d,%llu,%zu,%llu,%d,%llu,%llu,%s,%d,%u,%u,%d,%d,%u,%d",
            first ? "world" : "sample", session_, current.player, current.count, s.combat.simTick, health,
            Flag(s.lockHp, current.pending & 1u), Flag(s.invincible, current.pending & 8u),
            s.predictionLead.value_or(-1), static_cast<unsigned long long>(s.bagRevision),
            s.bagItems.size(), static_cast<unsigned long long>(current.requests), s.traceLastQuantity,
            static_cast<unsigned long long>(current.resolveRetries),
            static_cast<unsigned long long>(current.resolveFailures),
            s.traceLastResolveFailure ? s.traceLastResolveFailure : "",
            current.syncSelfTest, current.syncTx, current.syncRx,
            current.syncLastRxTick, current.syncLastRxSender, current.syncLastRxOp, current.syncLastRxRes);
#else
        std::snprintf(line, sizeof(line), "%s,%u,%d,%d,%d,%s,%s,%s,%d,%llu,%zu,%llu,%d,%llu,%llu,%s",
            first ? "world" : "sample", session_, current.player, current.count, s.combat.simTick, health,
            Flag(s.lockHp, current.pending & 1u), Flag(s.invincible, current.pending & 8u),
            s.predictionLead.value_or(-1), static_cast<unsigned long long>(s.bagRevision),
            s.bagItems.size(), static_cast<unsigned long long>(current.requests), s.traceLastQuantity,
            static_cast<unsigned long long>(current.resolveRetries),
            static_cast<unsigned long long>(current.resolveFailures),
            s.traceLastResolveFailure ? s.traceLastResolveFailure : "");
#endif
        return line;
    }

    bool Start(const TrainerEngine& engine) {
        wchar_t local[MAX_PATH]{};
        const auto len = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        if (!len || len >= MAX_PATH || reader_.joinable()) return false;
        const auto dir = std::wstring(local) + L"\\NRFWOpenBetaTrainer";
        if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
        SYSTEMTIME utc{};
        GetSystemTime(&utc);
        wchar_t suffix[80]{};
        std::swprintf(suffix, 80, L"\\coop-%04u%02u%02u-%02u%02u%02u-%03u.csv",
            utc.wYear, utc.wMonth, utc.wDay, utc.wHour, utc.wMinute, utc.wSecond, utc.wMilliseconds);
        FILE* file = _wfopen((dir + suffix).c_str(), L"wbx");
        if (!file) return false;
#ifdef NRFW_COOP_SYNC_PROTO
        std::fputs("utc,event,session,localPlayer,players,tick,hp,maxHp,f1,f4,lead,bagRevision,bagSlots,giveRequests,lastRequestedQuantity,resolveRetries,resolveFailures,lastResolveFailure,syncSelfTest,syncTx,syncRx,syncLastRxTick,syncLastRxSender,syncLastRxOp,syncLastRxResult\n", file);
#else
        std::fputs("utc,event,session,localPlayer,players,tick,hp,maxHp,f1,f4,lead,bagRevision,bagSlots,giveRequests,lastRequestedQuantity,resolveRetries,resolveFailures,lastResolveFailure\n", file);
#endif
        std::fflush(file);
        reader_ = std::thread([this, &engine, file] {
            uint64_t seq = 0;
            while (!stop_.load()) {
                auto next = engine.WaitForSnapshotSeq(seq, 100);
                if (next == seq) continue;
                seq = next;
                auto row = Sample(engine.GetSnapshot(), GetTickCount64());
                if (row.empty()) continue;
                SYSTEMTIME t{};
                GetSystemTime(&t);
                if (std::fprintf(file, "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ,%s\n",
                    t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, row.c_str()) < 0 ||
                    std::fflush(file) != 0) break;
            }
            std::fclose(file);
        });
        return true;
    }

    void Stop() {
        stop_.store(true);
        if (reader_.joinable()) reader_.join();
    }
    ~CoopTrace() { Stop(); }
};
} // namespace nrfw

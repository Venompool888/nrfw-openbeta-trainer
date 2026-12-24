// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.
//
// Isolated unit tests for -CoopSyncProto (Photon 0x17 same-tick dual-trainer prototype).
// Operates strictly on in-process mock memory. Zero game attachment or network I/O.
#ifndef NRFW_COOP_SYNC_PROTO
#define NRFW_COOP_SYNC_PROTO 1
#endif
#ifndef NRFW_COOP_DIAGNOSTICS
#define NRFW_COOP_DIAGNOSTICS 1
#endif

#include "../src/memory_engine.cpp"
#ifdef NDEBUG
#error coop_sync_proto tests require assertions
#endif
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

using Proto = nrfw::SimBridgeMailbox::CoopSyncProto;

constexpr uint64_t kMagic   = 0x504F4F435746524EULL;
constexpr uint16_t kInnerId = 0x0017;
constexpr uint32_t kCheatSz = 0x7B0;
constexpr uint32_t kOffMagic  = 0x70C;
constexpr uint32_t kOffParam1 = 0x714;
constexpr uint32_t kOffParam2 = 0x75C;
constexpr uint32_t kOffPacked = 0x788;

struct MockByteArray {
    void* klass = nullptr;
    void* monitor = nullptr;
    void* bounds = nullptr;
    uint64_t maxLength = 8192;
    uint8_t bytes[8192]{};
};

struct MockBitStream {
    void* klass = nullptr;
    void* monitor = nullptr;
    int32_t ptr = 0;       // +0x10 bits
    int32_t length = 0;    // +0x14 bits
    int32_t offset = 0;    // +0x18 bytes
    int32_t pad1C = 0;
    MockByteArray* data = nullptr; // +0x20
    uint8_t writing = 0;   // +0x28 (1=write, 0=read)
    uint8_t pad29[7]{};
};
static_assert(offsetof(MockBitStream, ptr) == 0x10);
static_assert(offsetof(MockBitStream, length) == 0x14);
static_assert(offsetof(MockBitStream, offset) == 0x18);
static_assert(offsetof(MockBitStream, data) == 0x20);
static_assert(offsetof(MockBitStream, writing) == 0x28);

struct MockMoonCmd {
    uintptr_t klass = 0;   // +0x00
    void* monitor = nullptr;
    uint8_t pad10[0x18]{};
    MockBitStream* stream = nullptr; // +0x28
    void* serializer = nullptr;      // +0x30
};
static_assert(offsetof(MockMoonCmd, stream) == 0x28);

struct MockGame {
    uint8_t pad00[0xC0]{};
    void* session = nullptr;
};
struct MockSession {
    uint8_t pad00[0x88]{};
    void* cmdSerializer = nullptr;
};
struct MockSerializer {
    uint8_t pad00[0x28]{};
    void* config = nullptr;
};
struct MockSerConfig {
    uint8_t pad00[0x1C]{};
    int32_t maxSize = 4096;
};

struct MockClass {
    uint8_t pad00[0xC8]{};
    MockClass** hierarchy = nullptr; // +0xC8
    uint8_t padD0[0x60]{};
    uint8_t depth = 1;               // +0x130
};
static_assert(offsetof(MockClass, hierarchy) == 0xC8);
static_assert(offsetof(MockClass, depth) == 0x130);

struct MockAsset {
    MockClass* klass = nullptr; // +0x00
    void* monitor = nullptr;
    void* pad10 = nullptr;
    int64_t guid = 0;           // +0x18
    uint8_t pad20[0x60]{};
    int32_t maxStack = 10;      // +0x80
};
static_assert(offsetof(MockAsset, guid) == 0x18);
static_assert(offsetof(MockAsset, maxStack) == 0x80);

struct GiveCallRecord {
    uintptr_t frame = 0;
    uint64_t hero = 0;
    uintptr_t itemData = 0;
    int64_t count = 0;
    int64_t source = 0;
    int64_t fallback = 0;
    int64_t flags = 0;
    uint8_t createParamsHasVal = 0;
};

struct TestEnv {
    static inline TestEnv* current = nullptr;
    uintptr_t moonClass = 0x1111222233334444ULL;
    uintptr_t otherClass = 0x5555666677778888ULL;
    MockClass heroItemClass{};
    MockClass* heroHierarchy[1]{&heroItemClass};
    MockAsset testAsset{};

    MockGame game{};
    MockSession session{};
    MockSerializer serializer{};
    MockSerConfig serConfig{};

    std::vector<MockMoonCmd*> poolCmds;
    std::vector<MockBitStream*> poolStreams;
    std::vector<MockByteArray*> poolArrays;

    // TX capture
    int sendCalls = 0;
    int lastSendSlot = -1;
    MockMoonCmd* lastSentCmd = nullptr;
    int sendReturn = 0;

    // Fault injection
    bool flipReadBit = false;
    bool corruptReadId = false;

    // RX queue per player (1..4)
    std::vector<MockMoonCmd*> rxQueue[5];
    std::vector<uint32_t> rxOrder;

    // CreateInto log
    std::vector<GiveCallRecord> giveCalls;

    TestEnv() {
        current = this;
        heroItemClass.depth = 1;
        heroItemClass.hierarchy = heroHierarchy;
        testAsset.klass = &heroItemClass;
        testAsset.guid = 0x0102030405060708LL;
        testAsset.maxStack = 20;
        game.session = &session;
        session.cmdSerializer = &serializer;
        serializer.config = &serConfig;
        serConfig.maxSize = 4096;
    }
    ~TestEnv() {
        for (auto* p : poolCmds) delete p;
        for (auto* p : poolStreams) delete p;
        for (auto* p : poolArrays) delete p;
        if (current == this) current = nullptr;
    }

    MockMoonCmd* NewCmd(bool writing) {
        auto* c = new MockMoonCmd();
        c->klass = moonClass;
        auto* s = new MockBitStream();
        auto* a = new MockByteArray();
        s->data = a;
        s->offset = 0;
        s->ptr = 0;
        s->length = static_cast<int32_t>(sizeof(a->bytes) * 8);
        s->writing = writing ? 1 : 0;
        c->stream = s;
        poolCmds.push_back(c);
        poolStreams.push_back(s);
        poolArrays.push_back(a);
        return c;
    }

    static void* MockObjectNew(uintptr_t cls) {
        assert(cls == current->moonClass);
        return current->NewCmd(false);
    }
    static void MockMoonCmdCtor(void* cmd, uint8_t isWriting, void*) {
        auto* c = static_cast<MockMoonCmd*>(cmd);
        c->stream->writing = isWriting;
        c->stream->ptr = c->stream->offset * 8;
        c->stream->length = static_cast<int32_t>(sizeof(c->stream->data->bytes) * 8);
    }
    static uint16_t MockReadUShort(MockBitStream* s, void*) {
        if (current->corruptReadId) return 0x0054;
        const int bytePos = s->ptr >> 3;
        uint16_t v = 0;
        std::memcpy(&v, s->data->bytes + bytePos, 2);
        s->ptr += 16;
        return v;
    }
    // Flat fixed-size mock matching Build 36880 CheatPlayerCommand.Serialize (0x7B0 B).
    static void MockCheatSerialize(uint8_t* buf, MockBitStream* s, void*) {
        const int bytePos = s->ptr >> 3;
        if (s->writing) {
            std::memcpy(s->data->bytes + bytePos, buf, kCheatSz);
        } else {
            std::memcpy(buf, s->data->bytes + bytePos, kCheatSz);
            if (current->flipReadBit) buf[kOffParam1] ^= 0x01;
        }
        s->ptr += static_cast<int32_t>(kCheatSz * 8);
    }
    static int32_t MockSendCommand(void* g, int32_t slot, MockMoonCmd* cmd, void*) {
        assert(g == &current->game);
        ++current->sendCalls;
        current->lastSendSlot = slot;
        current->lastSentCmd = cmd;
        return current->sendReturn;
    }
    static int32_t MockGetCommandCount(void*, int32_t playerRef, void*) {
        if (playerRef < 1 || playerRef > 4) return 0;
        return static_cast<int32_t>(current->rxQueue[playerRef].size());
    }
    static void* MockGetCommand(void*, int32_t playerRef, int32_t idx, void*) {
        if (playerRef < 1 || playerRef > 4) return nullptr;
        auto& q = current->rxQueue[playerRef];
        if (idx < 0 || static_cast<size_t>(idx) >= q.size()) return nullptr;
        current->rxOrder.push_back(static_cast<uint32_t>(playerRef));
        return q[static_cast<size_t>(idx)];
    }
    static void* MockFindAsset(void*, int64_t guid, void*) {
        return (guid == current->testAsset.guid) ? &current->testAsset : nullptr;
    }
    static void MockCreateInto(uint8_t* outStatus, void* frame, uint64_t hero, void* itemData,
                               int64_t count, int64_t source, int64_t fallback, int64_t flags,
                               const uint8_t* createParams, void* mi) {
        assert(mi == nullptr);
        // Assert 24-byte TransferResult sret does NOT alias createParams[0x40].
        const auto sretAddr = reinterpret_cast<uintptr_t>(outStatus);
        const auto cpAddr   = reinterpret_cast<uintptr_t>(createParams);
        assert(sretAddr + 0x18 <= cpAddr || cpAddr + 0x40 <= sretAddr);
        // Write full 24-byte TransferResult (matching Build 36880 InventoryAPI::CreateInto).
        uint8_t xfer[0x18]{};
        xfer[0] = 2; // Complete
        const int32_t moved = static_cast<int32_t>(count);
        std::memcpy(xfer + 0x04, &moved, 4);
        std::memset(xfer + 0x08, 0xAA, 0x10);
        std::memcpy(outStatus, xfer, sizeof(xfer));
        // Assert createParams remained completely intact after writing sret.
        for (size_t i = 0; i < 0x40; ++i) assert(createParams[i] == 0);
        current->giveCalls.push_back({
            reinterpret_cast<uintptr_t>(frame), hero,
            reinterpret_cast<uintptr_t>(itemData),
            count, source, fallback, flags, createParams[0]
        });
    }

    Proto MakeProto(int32_t localPlayerRef = 1) {
        Proto p{};
        p.enabled = 1;
        p.game = reinterpret_cast<uintptr_t>(&game);
        p.moonCmdClass = moonClass;
        p.fnObjectNew = reinterpret_cast<uintptr_t>(&MockObjectNew);
        p.fnMoonCmdCtor = reinterpret_cast<uintptr_t>(&MockMoonCmdCtor);
        p.fnBitStreamReadUShort = reinterpret_cast<uintptr_t>(&MockReadUShort);
        p.fnCheatCmdSerialize = reinterpret_cast<uintptr_t>(&MockCheatSerialize);
        p.fnSendCommand = reinterpret_cast<uintptr_t>(&MockSendCommand);
        p.fnGetCommandCount = reinterpret_cast<uintptr_t>(&MockGetCommandCount);
        p.fnGetCommand = reinterpret_cast<uintptr_t>(&MockGetCommand);
        p.fnFindAsset = reinterpret_cast<uintptr_t>(&MockFindAsset);
        p.findAssetSlot = 0xCAFE;
        p.fnCreateInto = reinterpret_cast<uintptr_t>(&MockCreateInto);
        p.heroItemDataClass = reinterpret_cast<uintptr_t>(&heroItemClass);
        p.compPlayerController = 1;
        p.compHealth = 2;
        p.compStamina = 3;
        p.compFocus = 4;
        p.compSpecialState = 5;
        p.compAiTargetable = 6;
        p.localPlayerRef = localPlayerRef;
        return p;
    }

    MockMoonCmd* BuildPacket(uint16_t innerId, uint64_t magic, uint32_t op, uint32_t target,
                             uint32_t mask, uint64_t param1, uint32_t param2, bool validClass = true) {
        auto* cmd = NewCmd(false);
        cmd->klass = validClass ? moonClass : otherClass;
        auto* s = cmd->stream;
        std::memcpy(s->data->bytes, &innerId, 2);
        std::vector<uint8_t> buf(kCheatSz, 0);
        std::memcpy(buf.data() + kOffMagic, &magic, 8);
        std::memcpy(buf.data() + kOffParam1, &param1, 8);
        std::memcpy(buf.data() + kOffParam2, &param2, 4);
        const uint32_t packed = (op & 0xFFu) | ((target & 0xFFu) << 8) | ((mask & 0xFFFFu) << 16);
        std::memcpy(buf.data() + kOffPacked, &packed, 4);
        std::memcpy(s->data->bytes + 2, buf.data(), kCheatSz);
        s->length = static_cast<int32_t>((2 + kCheatSz) * 8);
        // Simulate origUpdate having already consumed the live stream:
        s->ptr = s->length;
        return cmd;
    }
};

struct FrameMock {
    static constexpr nrfw::EntityRef kHero1{1, -2147483647};
    static constexpr nrfw::EntityRef kHero2{2, -2147483647};

    uint8_t frame[0x200]{};
    uint8_t info[0x200]{};
    uint64_t masks[64]{};
    nrfw::SparseSetRaw sets[8]{};
    uint16_t lookup[8][16]{};
    uint64_t blockPtrs[8][2]{};
    uint8_t changed[8][2]{};

    uint8_t ctrlData[0x1000]{};
    uint8_t hpData[0x1000]{};
    uint8_t stamData[0x1000]{};
    uint8_t focusData[0x1000]{};
    uint8_t specData[0x1000]{};
    uint8_t aiData[0x1000]{};

    FrameMock(bool verified = true, int32_t tick = 420) {
        frame[0x18] = verified ? 1 : 0;
        std::memcpy(frame + 0x28, &tick, 4);
        const int32_t cap = 8;
        std::memcpy(frame + 0x94, &cap, 4);
        const uintptr_t infoPtr = reinterpret_cast<uintptr_t>(info);
        std::memcpy(frame + 0xA0, &infoPtr, 8);
        const uintptr_t maskPtr = reinterpret_cast<uintptr_t>(masks);
        std::memcpy(frame + 0xB0, &maskPtr, 8);
        const uint32_t shift = 0; // 1 mask word (64 bits) per entity
        std::memcpy(frame + 0xBC, &shift, 4);
        const uintptr_t setPtr = reinterpret_cast<uintptr_t>(sets);
        std::memcpy(frame + 0xC8, &setPtr, 8);
        const int32_t ssLen = 8;
        std::memcpy(frame + 0xD0, &ssLen, 4);

        std::memcpy(info + kHero1.index * 0x10, &kHero1, 8);
        std::memcpy(info + kHero2.index * 0x10, &kHero2, 8);
        masks[kHero1.index] = 0x7Eu; // comps 1..6
        masks[kHero2.index] = 0x7Eu;

        auto setupSet = [&](int id, uint8_t* storage, int32_t stride) {
            std::memset(lookup[id], 0xFF, sizeof(lookup[id]));
            lookup[id][kHero1.index] = 0;
            lookup[id][kHero2.index] = 1;
            blockPtrs[id][0] = reinterpret_cast<uintptr_t>(storage);
            auto& ss = sets[id];
            ss.componentId = id;
            ss.componentStride = stride;
            ss.componentFlags = 0;
            ss.denseBlockCapacity = 4;
            ss.denseBlockOffset = 32;
            ss.denseBlockSize = 32 + 4 * stride;
            ss.lookupPtr = reinterpret_cast<uintptr_t>(lookup[id]);
            ss.denseBlockArray = reinterpret_cast<uintptr_t>(blockPtrs[id]);
            ss.denseBlockArrayCount = 1;
            ss.denseBlockChanged = reinterpret_cast<uintptr_t>(changed[id]);
            ss.count = 2;
            ss.trackChanges = 1;
            std::memcpy(storage + 0, &kHero1, 8);
            std::memcpy(storage + 8, &kHero2, 8);
        };
        setupSet(1, ctrlData, 0x260);
        setupSet(2, hpData, 0x60);
        setupSet(3, stamData, 0x60);
        setupSet(4, focusData, 0x60);
        setupSet(5, specData, 0x20);
        setupSet(6, aiData, 0xC0);

        auto slot = [](uint8_t* base, int idx, int stride) { return base + 32 + idx * stride; };
        // P1 controller -> kHero1, P2 controller -> kHero2
        int32_t p1 = 1, p2 = 2;
        std::memcpy(slot(ctrlData, 0, 0x260) + 0x1E8, &kHero1, 8);
        std::memcpy(slot(ctrlData, 0, 0x260) + 0x248, &p1, 4);
        std::memcpy(slot(ctrlData, 1, 0x260) + 0x1E8, &kHero2, 8);
        std::memcpy(slot(ctrlData, 1, 0x260) + 0x248, &p2, 4);

        // Initial resources + pre-existing unrelated flags (must survive toggle OFF!)
        int64_t hpCur = 20 * nrfw::kFpOne, hpCap = 80 * nrfw::kFpOne, hpMax = 100 * nrfw::kFpOne;
        int64_t stCur = 10 * nrfw::kFpOne, stCap = 0, stMax = 90 * nrfw::kFpOne;
        int64_t foCur = 5 * nrfw::kFpOne, foCap = 0, foMax = 60 * nrfw::kFpOne;
        uint32_t prevDeath = 0x04u;
        uint64_t specFlags = 0x02u;
        uint16_t aiReasons = 0x01u;
        for (int i = 0; i < 2; ++i) {
            uint8_t* h = slot(hpData, i, 0x60);
            std::memcpy(h + 0x00, &hpCur, 8);
            std::memcpy(h + 0x08, &hpCap, 8);
            std::memcpy(h + 0x28, &hpMax, 8);
            std::memcpy(h + 0x40, &prevDeath, 4);
            uint8_t* st = slot(stamData, i, 0x60);
            std::memcpy(st + 0x00, &stCur, 8);
            std::memcpy(st + 0x10, &stCap, 8);
            std::memcpy(st + 0x20, &stMax, 8);
            uint8_t* fo = slot(focusData, i, 0x60);
            std::memcpy(fo + 0x00, &foCur, 8);
            std::memcpy(fo + 0x08, &foCap, 8);
            std::memcpy(fo + 0x10, &foMax, 8);
            std::memcpy(slot(specData, i, 0x20) + 0x00, &specFlags, 8);
            std::memcpy(slot(aiData, i, 0xC0) + 0xB0, &aiReasons, 2);
        }
    }

    uint8_t* Hp(int i)    { return hpData + 32 + i * 0x60; }
    uint8_t* Stam(int i)  { return stamData + 32 + i * 0x60; }
    uint8_t* Focus(int i) { return focusData + 32 + i * 0x60; }
    uint8_t* Spec(int i)  { return specData + 32 + i * 0x20; }
    uint8_t* Ai(int i)    { return aiData + 32 + i * 0xC0; }
};

using FnProto = int32_t(*)(Proto*, void*);
int32_t CallProto(const uint8_t* fn, Proto* p, void* frame) {
    return reinterpret_cast<FnProto>(reinterpret_cast<uintptr_t>(fn))(p, frame);
}

void TestStubSize() {
    const auto stub = nrfw::BuildSimBridgeStub();
    assert(!stub.empty());
    assert(stub.size() <= nrfw::kSimBridgeCodeSz);
    const auto stubWithRec = nrfw::BuildSimBridgeStub(nrfw::UpgradeRecovery{1, 1, 1, &nrfw::upgrade_costs::kBuild36880});
    assert(!stubWithRec.empty());
    assert(stubWithRec.size() <= nrfw::kSimBridgeCodeSz);
    assert(stubWithRec.size() > stub.size());
    assert(sizeof(nrfw::SimBridgeMailbox) <= nrfw::kSimBridgeDataSz);
    std::printf("PASS BuildSimBridgeStub (TGLC) empty=%zu / %zu B, withUpgradeRecovery=%zu / %zu B, mailbox=%zu / %zu B\n",
                stub.size(), nrfw::kSimBridgeCodeSz,
                stubWithRec.size(), nrfw::kSimBridgeCodeSz,
                sizeof(nrfw::SimBridgeMailbox), nrfw::kSimBridgeDataSz);
}

void TestSelfTest() {
    TestEnv env;
    FrameMock f;
    // 1. PASS
    Proto p = env.MakeProto(1);
    assert(CallProto(nrfw::NrfwCoopSyncSelfTest, &p, f.frame) == 1);
    assert(p.selfTestState == 1);
    assert(p.measuredWireBytes == 2 + kCheatSz);
    assert(p.maxCommandBytes == 4094);

    // 2. Wire bytes exceeded
    env.serConfig.maxSize = 10; // maxCommandBytes = 8
    p = env.MakeProto(1);
    assert(CallProto(nrfw::NrfwCoopSyncSelfTest, &p, f.frame) == -15);
    env.serConfig.maxSize = 4096;

    // 3. Round-trip mismatch
    env.flipReadBit = true;
    p = env.MakeProto(1);
    assert(CallProto(nrfw::NrfwCoopSyncSelfTest, &p, f.frame) == -14);
    env.flipReadBit = false;

    // 4. Wrong inner ID
    env.corruptReadId = true;
    p = env.MakeProto(1);
    assert(CallProto(nrfw::NrfwCoopSyncSelfTest, &p, f.frame) == -13);
    env.corruptReadId = false;

    std::puts("PASS self-test: ok, wire-size limit (-15), round-trip mismatch (-14), bad inner ID (-13)");
}

void TestSend() {
    TestEnv env;
    FrameMock f;
    Proto p = env.MakeProto(1);
    assert(CallProto(nrfw::NrfwCoopSyncSelfTest, &p, f.frame) == 1);

    p.txOp = 1;
    p.txTargetPlayer = 1;
    p.txMask = 0x1F1F;
    p.txParam1 = 0x1122334455667788ULL;
    p.txParam2 = 77;
    assert(CallProto(nrfw::NrfwCoopSyncSend, &p, f.frame) == 1);
    assert(env.sendCalls == 1 && env.lastSendSlot == 0); // 0-based!
    assert(p.txCount == 1);
    uint16_t id = 0;
    std::memcpy(&id, env.lastSentCmd->stream->data->bytes, 2);
    assert(id == kInnerId);
    uint64_t magic = 0, p1 = 0; uint32_t p2 = 0, packed = 0;
    std::memcpy(&magic,  env.lastSentCmd->stream->data->bytes + 2 + kOffMagic, 8);
    std::memcpy(&p1,     env.lastSentCmd->stream->data->bytes + 2 + kOffParam1, 8);
    std::memcpy(&p2,     env.lastSentCmd->stream->data->bytes + 2 + kOffParam2, 4);
    std::memcpy(&packed, env.lastSentCmd->stream->data->bytes + 2 + kOffPacked, 4);
    assert(magic == kMagic && p1 == 0x1122334455667788ULL && p2 == 77);
    assert(packed == ((1u) | (1u << 8) | (0x1F1Fu << 16)));

    // P4 -> slot 3
    p.localPlayerRef = 4;
    assert(CallProto(nrfw::NrfwCoopSyncSend, &p, f.frame) == 1);
    assert(env.lastSendSlot == 3 && p.txCount == 2);

    // SendCommand non-zero return -> negative error
    env.sendReturn = 5;
    assert(CallProto(nrfw::NrfwCoopSyncSend, &p, f.frame) == -105);
    assert(p.txCount == 2);
    env.sendReturn = 0;

    // Invalid player ref
    p.localPlayerRef = 5;
    assert(CallProto(nrfw::NrfwCoopSyncSend, &p, f.frame) == -21);
    // Self-test not passed
    p.localPlayerRef = 1;
    p.selfTestState = 0;
    assert(CallProto(nrfw::NrfwCoopSyncSend, &p, f.frame) == -20);

    std::puts("PASS TX: 0-based playerSlot, 0x0017 wire header, payload encoding and error guards");
}

void TestRxGuardsAndDualFrameDeterminism() {
    TestEnv env;
    FrameMock fA(true, 500), fB(true, 500);
    FrameMock fPred(false, 500);

    Proto pA = env.MakeProto(1);
    Proto pB = env.MakeProto(2);
    pA.selfTestState = 1;
    pB.selfTestState = 1;

    // 1. Predicted frame ignored
    auto* ping = env.BuildPacket(kInnerId, kMagic, 1, 1, 0, 999, 0);
    const int32_t savedPtr = ping->stream->ptr;
    env.rxQueue[1].push_back(ping);
    assert(CallProto(nrfw::NrfwCoopSyncRx, &pA, fPred.frame) == 0);
    assert(pA.rxCount == 0 && ping->stream->ptr == savedPtr);

    // 2. Non-MoonQuantumCommand, wrong inner ID, wrong magic all ignored; stream._ptr untouched
    env.rxQueue[1].clear();
    auto* wrongCls = env.BuildPacket(kInnerId, kMagic, 1, 1, 0, 1, 0, false);
    auto* wrongId  = env.BuildPacket(0x0054,   kMagic, 1, 1, 0, 2, 0);
    auto* wrongMag = env.BuildPacket(kInnerId, 0xDEADBEEFULL, 1, 1, 0, 3, 0);
    env.rxQueue[1] = {wrongCls, wrongId, wrongMag};
    assert(CallProto(nrfw::NrfwCoopSyncRx, &pA, fA.frame) == 0);
    assert(pA.rxCount == 0);
    assert(wrongCls->stream->ptr == static_cast<int32_t>((2 + kCheatSz) * 8));
    assert(wrongId->stream->ptr  == static_cast<int32_t>((2 + kCheatSz) * 8));
    assert(wrongMag->stream->ptr == static_cast<int32_t>((2 + kCheatSz) * 8));

    // 3. Multi-player ascending order (P1 before P2 even though P2 queued first)
    env.rxQueue[1].clear();
    env.rxQueue[2].clear();
    env.rxOrder.clear();
    auto* p2Ping = env.BuildPacket(kInnerId, kMagic, 1, 2, 0, 222, 0);
    auto* p1On   = env.BuildPacket(kInnerId, kMagic, 2, 1, 0x1F1F, 111, 0); // F1-F5 ON for P1
    auto* p2Give = env.BuildPacket(kInnerId, kMagic, 3, 2, 0, env.testAsset.guid, 5); // Give x5 to P2
    env.rxQueue[2].push_back(p2Ping);
    env.rxQueue[2].push_back(p2Give);
    env.rxQueue[1].push_back(p1On);

    assert(CallProto(nrfw::NrfwCoopSyncRx, &pA, fA.frame) == 3);
    assert(env.rxOrder == (std::vector<uint32_t>{1, 2, 2}));
    assert(p1On->stream->ptr == static_cast<int32_t>((2 + kCheatSz) * 8)); // non-mutating!
    const size_t callsA = env.giveCalls.size();
    assert(callsA == 1);

    env.rxOrder.clear();
    assert(CallProto(nrfw::NrfwCoopSyncRx, &pB, fB.frame) == 3);
    assert(env.rxOrder == (std::vector<uint32_t>{1, 2, 2}));
    assert(env.giveCalls.size() == 2);

    // Verify dual-frame bit-for-bit equality & P1/P2 isolation
    assert(std::memcmp(fA.hpData, fB.hpData, sizeof(fA.hpData)) == 0);
    assert(std::memcmp(fA.stamData, fB.stamData, sizeof(fA.stamData)) == 0);
    assert(std::memcmp(fA.focusData, fB.focusData, sizeof(fA.focusData)) == 0);
    assert(std::memcmp(fA.specData, fB.specData, sizeof(fA.specData)) == 0);
    assert(std::memcmp(fA.aiData, fB.aiData, sizeof(fA.aiData)) == 0);

    // Check F1..F5 ON applied to P1, untouched on P2
    assert(fA.Hp(0)[0x48] == 1 && fA.Hp(1)[0x48] == 0);
    int64_t hpVal = 0; std::memcpy(&hpVal, fA.Hp(0) + 0x00, 8);
    assert(hpVal == 80 * nrfw::kFpOne); // respects cap (80 < 100)!
    assert(fA.Stam(0)[0x3C] == 1 && fA.Stam(1)[0x3C] == 0);
    assert(fA.Focus(0)[0x28] == 1 && fA.Focus(1)[0x28] == 0);
    uint64_t sp = 0; std::memcpy(&sp, fA.Spec(0) + 0x00, 8);
    assert(sp == (0x02u | 0x10u));
    uint32_t pd = 0; std::memcpy(&pd, fA.Hp(0) + 0x40, 4);
    assert(pd == (0x04u | 0x08u));
    uint16_t ai = 0; std::memcpy(&ai, fA.Ai(0) + 0xB0, 2);
    assert(ai == (0x01u | 0x08u));

    // Check CreateInto args identical between Frame A and Frame B
    const auto& cA = env.giveCalls[0];
    const auto& cB = env.giveCalls[1];
    assert(cA.hero == cB.hero && cA.itemData == cB.itemData && cA.count == 5 && cB.count == 5);
    assert(cA.source == 3 && cA.fallback == 3 && cA.flags == 2 && cA.createParamsHasVal == 0);
    assert(cB.source == 3 && cB.fallback == 3 && cB.flags == 2 && cB.createParamsHasVal == 0);

    // 4. Independent toggle OFF preserves unrelated flags on both frames
    env.rxQueue[1].clear();
    env.rxQueue[2].clear();
    auto* p1Off = env.BuildPacket(kInnerId, kMagic, 2, 1, 0x001F, 444, 0); // change 0x1F, state 0x00
    env.rxQueue[1].push_back(p1Off);
    assert(CallProto(nrfw::NrfwCoopSyncRx, &pA, fA.frame) == 1);
    assert(CallProto(nrfw::NrfwCoopSyncRx, &pB, fB.frame) == 1);
    assert(fA.Hp(0)[0x48] == 0 && fA.Stam(0)[0x3C] == 0 && fA.Focus(0)[0x28] == 0);
    std::memcpy(&sp, fA.Spec(0) + 0x00, 8); assert(sp == 0x02u);
    std::memcpy(&pd, fA.Hp(0) + 0x40, 4);   assert(pd == 0x04u);
    std::memcpy(&ai, fA.Ai(0) + 0xB0, 2);   assert(ai == 0x01u);
    assert(std::memcmp(fA.hpData, fB.hpData, sizeof(fA.hpData)) == 0);
    assert(std::memcmp(fA.specData, fB.specData, sizeof(fA.specData)) == 0);
    assert(std::memcmp(fA.aiData, fB.aiData, sizeof(fA.aiData)) == 0);
    assert(pA.lastRxTransferStatus == 2 && pA.lastRxTransferMoved == 5);
    assert(pB.lastRxTransferStatus == 2 && pB.lastRxTransferMoved == 5);

    // 5. .Lfind_comp failure branches must return 0 safely (no bogus pointer AV).
    {
        FrameMock fBad(true, 501);
        Proto pBad = env.MakeProto(1);
        pBad.selfTestState = 1;
        uint8_t hpBefore[sizeof(fBad.hpData)];
        std::memcpy(hpBefore, fBad.hpData, sizeof(hpBefore));

        // 5a: Stale entity version in Frame._info
        nrfw::EntityRef stale{FrameMock::kHero1.index, -2147483646};
        std::memcpy(fBad.info + FrameMock::kHero1.index * 0x10, &stale, 8);
        env.rxQueue[1] = {env.BuildPacket(kInnerId, kMagic, 2, 1, 0x1F1F, 501, 0)};
        env.rxQueue[2].clear();
        assert(CallProto(nrfw::NrfwCoopSyncRx, &pBad, fBad.frame) == 1);
        assert(std::memcmp(fBad.hpData, hpBefore, sizeof(hpBefore)) == 0);
        std::memcpy(fBad.info + FrameMock::kHero1.index * 0x10, &FrameMock::kHero1, 8);

        // 5b: compId >= sparseLen
        pBad.compHealth = 99;
        env.rxQueue[1] = {env.BuildPacket(kInnerId, kMagic, 2, 1, 0x0101, 502, 0)};
        assert(CallProto(nrfw::NrfwCoopSyncRx, &pBad, fBad.frame) == 1);
        assert(std::memcmp(fBad.hpData, hpBefore, sizeof(hpBefore)) == 0);
        pBad.compHealth = 2;

        // 5c: maskShift > 16
        const uint32_t badShift = 17;
        std::memcpy(fBad.frame + 0xBC, &badShift, 4);
        env.rxQueue[1] = {env.BuildPacket(kInnerId, kMagic, 2, 1, 0x1F1F, 503, 0)};
        assert(CallProto(nrfw::NrfwCoopSyncRx, &pBad, fBad.frame) == 1);
        assert(std::memcmp(fBad.hpData, hpBefore, sizeof(hpBefore)) == 0);
    }

    std::puts("PASS RX: guards, non-mutating clone, ascending p=1..4 order, disjoint 24B sret, .Lfind_comp fail-safe, dual-frame determinism (F1-F5 + GiveItem)");
}

} // namespace

int main() {
    TestStubSize();
    TestSelfTest();
    TestSend();
    TestRxGuardsAndDualFrameDeterminism();
    std::puts("coop_sync_proto tests passed");
    return 0;
}

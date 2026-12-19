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

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace nrfw {

enum class QrEcc : uint8_t {
    Low = 0,    // ~7% recovery
    Medium = 1, // ~15% recovery
};

struct QrMatrix {
    int size = 0;
    std::vector<uint8_t> modules; // size * size, 1 = dark, 0 = light

    bool get(int x, int y) const noexcept {
        if (x < 0 || y < 0 || x >= size || y >= size) {
            return false;
        }
        return modules[static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)] != 0;
    }

    bool empty() const noexcept { return size <= 0 || modules.empty(); }
};

namespace qr_detail {

struct VersionSpec {
    uint8_t ecCodewordsPerBlock;
    uint8_t g1Blocks;
    uint8_t g1DataCodewords;
    uint8_t g2Blocks;
    uint8_t g2DataCodewords;
};

// ISO/IEC 18004 Table 9 — Versions 1..10 for ECC Low (0) and Medium (1).
inline constexpr VersionSpec kVersionSpecs[2][10] = {
    // Low (L)
    {
        {  7, 1,  19, 0,  0 }, // V1  (26 total)
        { 10, 1,  34, 0,  0 }, // V2  (44 total)
        { 15, 1,  55, 0,  0 }, // V3  (70 total)
        { 20, 1,  80, 0,  0 }, // V4  (100 total)
        { 26, 1, 108, 0,  0 }, // V5  (134 total)
        { 18, 2,  68, 0,  0 }, // V6  (172 total)
        { 20, 2,  78, 0,  0 }, // V7  (196 total)
        { 24, 2,  97, 0,  0 }, // V8  (242 total)
        { 30, 2, 116, 0,  0 }, // V9  (292 total)
        { 18, 2,  68, 2, 69 }, // V10 (346 total)
    },
    // Medium (M)
    {
        { 10, 1,  16, 0,  0 }, // V1  (26 total)
        { 16, 1,  28, 0,  0 }, // V2  (44 total)
        { 26, 1,  44, 0,  0 }, // V3  (70 total)
        { 18, 2,  32, 0,  0 }, // V4  (100 total)
        { 24, 2,  43, 0,  0 }, // V5  (134 total)
        { 16, 4,  27, 0,  0 }, // V6  (172 total)
        { 18, 4,  31, 0,  0 }, // V7  (196 total)
        { 22, 2,  38, 2, 39 }, // V8  (242 total)
        { 22, 3,  36, 2, 37 }, // V9  (292 total)
        { 26, 4,  43, 1, 44 }, // V10 (346 total)
    },
};

inline constexpr uint8_t kAlignCenters[10][3] = {
    { 0,  0,  0 }, // V1
    { 6, 18,  0 }, // V2
    { 6, 22,  0 }, // V3
    { 6, 26,  0 }, // V4
    { 6, 30,  0 }, // V5
    { 6, 34,  0 }, // V6
    { 6, 22, 38 }, // V7
    { 6, 24, 42 }, // V8
    { 6, 26, 46 }, // V9
    { 6, 28, 50 }, // V10
};

inline uint8_t GfMul(uint8_t a, uint8_t b) noexcept {
    // GF(256) multiplication modulo x^8 + x^4 + x^3 + x^2 + 1 (0x11D).
    uint8_t res = 0;
    for (int i = 7; i >= 0; --i) {
        res = static_cast<uint8_t>((res << 1) ^ ((res >> 7) * 0x11Du));
        res ^= static_cast<uint8_t>(((b >> i) & 1u) * a);
    }
    return res;
}

inline std::vector<uint8_t> ComputeRsDivisor(int degree) {
    // Monic polynomial (x - 2^0)(x - 2^1)...(x - 2^(degree-1)), without leading x^degree term.
    std::vector<uint8_t> result(static_cast<size_t>(degree), 0);
    result.back() = 1;
    uint8_t root = 1;
    for (int i = 0; i < degree; ++i) {
        for (size_t j = 0; j < result.size(); ++j) {
            result[j] = GfMul(result[j], root);
            if (j + 1 < result.size()) {
                result[j] ^= result[j + 1];
            }
        }
        root = GfMul(root, 0x02u);
    }
    return result;
}

inline std::vector<uint8_t> ComputeRsRemainder(const std::vector<uint8_t>& data,
                                               const std::vector<uint8_t>& divisor) {
    std::vector<uint8_t> rem(divisor.size(), 0);
    for (uint8_t byte : data) {
        const uint8_t factor = static_cast<uint8_t>(byte ^ rem[0]);
        rem.erase(rem.begin());
        rem.push_back(0);
        for (size_t i = 0; i < divisor.size(); ++i) {
            rem[i] ^= GfMul(divisor[i], factor);
        }
    }
    return rem;
}

inline void AppendBits(std::vector<uint8_t>& bits, uint32_t value, int len) {
    for (int i = len - 1; i >= 0; --i) {
        bits.push_back(static_cast<uint8_t>((value >> i) & 1u));
    }
}

inline bool ApplyMaskBit(int mask, int x, int y) noexcept {
    switch (mask) {
        case 0: return ((x + y) % 2) == 0;
        case 1: return (y % 2) == 0;
        case 2: return (x % 3) == 0;
        case 3: return ((x + y) % 3) == 0;
        case 4: return ((y / 2 + x / 3) % 2) == 0;
        case 5: return ((x * y) % 2 + (x * y) % 3) == 0;
        case 6: return (((x * y) % 2 + (x * y) % 3) % 2) == 0;
        case 7: return (((x + y) % 2 + (x * y) % 3) % 2) == 0;
        default: return false;
    }
}

inline int CountFinderPenalty(const std::array<int, 7>& runHistory, int size) noexcept {
    // Pattern 1:1:3:1:1 with >=4 light modules on either side (N3 = 40).
    const int n = runHistory[1];
    if (n <= 0 ||
        runHistory[2] != n ||
        runHistory[3] != n * 3 ||
        runHistory[4] != n ||
        runHistory[5] != n) {
        return 0;
    }
    (void)size;
    return ((runHistory[0] >= n * 4) ? 1 : 0) + ((runHistory[6] >= n * 4) ? 1 : 0);
}

inline void PushRun(std::array<int, 7>& hist, int val) noexcept {
    if (hist[0] == 0) {
        val += hist[6];
    }
    for (int i = 6; i > 0; --i) {
        hist[i] = hist[i - 1];
    }
    hist[0] = val;
}

inline int ScorePenalty(const QrMatrix& m) noexcept {
    const int size = m.size;
    int score = 0;

    auto evalLine = [&](bool isRow) {
        for (int i = 0; i < size; ++i) {
            bool runColor = false;
            int runX = 0;
            std::array<int, 7> runHistory{};
            for (int j = 0; j < size; ++j) {
                const bool dark = isRow ? m.get(j, i) : m.get(i, j);
                if (dark == runColor) {
                    ++runX;
                    if (runX == 5) {
                        score += 3;
                    } else if (runX > 5) {
                        score += 1;
                    }
                } else {
                    PushRun(runHistory, runX);
                    if (!runColor) {
                        score += CountFinderPenalty(runHistory, size) * 40;
                    }
                    runColor = dark;
                    runX = 1;
                }
            }
            if (runColor) {
                PushRun(runHistory, runX);
                runX = 0;
            }
            PushRun(runHistory, runX + size);
            score += CountFinderPenalty(runHistory, size) * 40;
        }
    };

    // N1 + N3 on rows and columns.
    evalLine(true);
    evalLine(false);

    // N2: 2x2 blocks of identical color.
    for (int y = 0; y < size - 1; ++y) {
        for (int x = 0; x < size - 1; ++x) {
            const int c = (m.get(x, y) ? 1 : 0) + (m.get(x + 1, y) ? 1 : 0) +
                          (m.get(x, y + 1) ? 1 : 0) + (m.get(x + 1, y + 1) ? 1 : 0);
            if (c == 0 || c == 4) {
                score += 3;
            }
        }
    }

    // N4: dark module balance relative to 50%.
    int dark = 0;
    for (uint8_t v : m.modules) {
        dark += (v != 0) ? 1 : 0;
    }
    const int total = size * size;
    const int k = (std::abs(dark * 20 - total * 10) + total - 1) / total - 1;
    if (k > 0) {
        score += k * 10;
    }
    return score;
}

inline void SetModule(QrMatrix& m, std::vector<uint8_t>& isFunc, int x, int y, bool dark) noexcept {
    const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(m.size) + static_cast<size_t>(x);
    m.modules[idx] = dark ? 1u : 0u;
    isFunc[idx] = 1u;
}

inline void DrawFinderPattern(QrMatrix& m, std::vector<uint8_t>& isFunc, int cx, int cy) noexcept {
    for (int dy = -4; dy <= 4; ++dy) {
        for (int dx = -4; dx <= 4; ++dx) {
            const int x = cx + dx;
            const int y = cy + dy;
            if (x < 0 || y < 0 || x >= m.size || y >= m.size) {
                continue;
            }
            const int dist = std::max(std::abs(dx), std::abs(dy));
            const bool dark = (dist != 2 && dist != 4);
            SetModule(m, isFunc, x, y, dark);
        }
    }
}

inline void DrawAlignmentPattern(QrMatrix& m, std::vector<uint8_t>& isFunc, int cx, int cy) noexcept {
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            const int dist = std::max(std::abs(dx), std::abs(dy));
            SetModule(m, isFunc, cx + dx, cy + dy, dist != 1);
        }
    }
}

inline void DrawFormatBits(QrMatrix& m, std::vector<uint8_t>& isFunc, QrEcc ecc, int mask) noexcept {
    // ISO 18004 format info: L = 01, M = 00
    const uint32_t eccBits = (ecc == QrEcc::Low) ? 1u : 0u;
    const uint32_t data = (eccBits << 3) | static_cast<uint32_t>(mask & 7);
    uint32_t rem = data;
    for (int i = 0; i < 10; ++i) {
        rem = (rem << 1) ^ ((rem >> 9) * 0x537u);
    }
    const uint32_t bits = ((data << 10) | rem) ^ 0x5412u;
    auto bitAt = [bits](int i) noexcept { return ((bits >> i) & 1u) != 0; };

    const int size = m.size;
    // Copy 1 (around top-left finder)
    for (int i = 0; i <= 5; ++i) SetModule(m, isFunc, 8, i, bitAt(i));
    SetModule(m, isFunc, 8, 7, bitAt(6));
    SetModule(m, isFunc, 8, 8, bitAt(7));
    SetModule(m, isFunc, 7, 8, bitAt(8));
    for (int i = 9; i < 15; ++i) SetModule(m, isFunc, 14 - i, 8, bitAt(i));

    // Copy 2 (top-right and bottom-left)
    for (int i = 0; i < 8; ++i) SetModule(m, isFunc, size - 1 - i, 8, bitAt(i));
    for (int i = 8; i < 15; ++i) SetModule(m, isFunc, 8, size - 15 + i, bitAt(i));
    // Dark module (always 1)
    SetModule(m, isFunc, 8, size - 8, true);
}

inline void DrawVersionBits(QrMatrix& m, std::vector<uint8_t>& isFunc, int version) noexcept {
    if (version < 7) {
        return;
    }
    uint32_t rem = static_cast<uint32_t>(version);
    for (int i = 0; i < 12; ++i) {
        rem = (rem << 1) ^ ((rem >> 11) * 0x1F25u);
    }
    const uint32_t bits = (static_cast<uint32_t>(version) << 12) | rem;
    const int size = m.size;
    for (int i = 0; i < 18; ++i) {
        const bool dark = ((bits >> i) & 1u) != 0;
        const int a = size - 11 + (i % 3);
        const int b = i / 3;
        SetModule(m, isFunc, a, b, dark); // top-right
        SetModule(m, isFunc, b, a, dark); // bottom-left
    }
}

} // namespace qr_detail

// Encodes UTF-8/byte payload into a QR Code matrix (Byte mode, Versions 1..10, ECC L or M).
// Returns an empty QrMatrix if the payload exceeds Version 10 capacity.
inline QrMatrix EncodeQrCode(std::string_view payload, QrEcc ecc = QrEcc::Medium) {
    const int eccIdx = (ecc == QrEcc::Low) ? 0 : 1;
    int version = 0;
    size_t totalDataCodewords = 0;

    for (int v = 1; v <= 10; ++v) {
        const auto& spec = qr_detail::kVersionSpecs[eccIdx][v - 1];
        const size_t dataCw = static_cast<size_t>(spec.g1Blocks) * spec.g1DataCodewords +
                              static_cast<size_t>(spec.g2Blocks) * spec.g2DataCodewords;
        const size_t countBits = (v <= 9) ? 8u : 16u;
        const size_t neededBits = 4u + countBits + payload.size() * 8u;
        if (neededBits <= dataCw * 8u) {
            version = v;
            totalDataCodewords = dataCw;
            break;
        }
    }
    if (version == 0) {
        return {};
    }

    const auto& spec = qr_detail::kVersionSpecs[eccIdx][version - 1];
    const size_t countBits = (version <= 9) ? 8u : 16u;

    // 1. Build bit stream: Byte mode (0100) + char count + bytes + terminator + pad bytes.
    std::vector<uint8_t> bits;
    bits.reserve(totalDataCodewords * 8u);
    qr_detail::AppendBits(bits, 0b0100u, 4);
    qr_detail::AppendBits(bits, static_cast<uint32_t>(payload.size()), static_cast<int>(countBits));
    for (unsigned char ch : payload) {
        qr_detail::AppendBits(bits, ch, 8);
    }

    const size_t totalDataBits = totalDataCodewords * 8u;
    const size_t termLen = std::min<size_t>(4u, totalDataBits - bits.size());
    qr_detail::AppendBits(bits, 0u, static_cast<int>(termLen));
    while ((bits.size() % 8u) != 0u) {
        bits.push_back(0u);
    }

    std::vector<uint8_t> dataCw;
    dataCw.reserve(totalDataCodewords);
    for (size_t i = 0; i < bits.size(); i += 8u) {
        uint8_t b = 0;
        for (size_t j = 0; j < 8u; ++j) {
            b = static_cast<uint8_t>((b << 1) | bits[i + j]);
        }
        dataCw.push_back(b);
    }
    for (uint8_t padByte = 0xECu; dataCw.size() < totalDataCodewords;
         padByte = (padByte == 0xECu) ? 0x11u : 0xECu) {
        dataCw.push_back(padByte);
    }

    // 2. Split into RS blocks, compute EC codewords, and interleave.
    const int numBlocks = spec.g1Blocks + spec.g2Blocks;
    const std::vector<uint8_t> divisor = qr_detail::ComputeRsDivisor(spec.ecCodewordsPerBlock);
    std::vector<std::vector<uint8_t>> dataBlocks;
    std::vector<std::vector<uint8_t>> ecBlocks;
    dataBlocks.reserve(static_cast<size_t>(numBlocks));
    ecBlocks.reserve(static_cast<size_t>(numBlocks));

    size_t offset = 0;
    for (int i = 0; i < numBlocks; ++i) {
        const size_t blockDataLen = (i < spec.g1Blocks) ? spec.g1DataCodewords : spec.g2DataCodewords;
        std::vector<uint8_t> block(dataCw.begin() + static_cast<ptrdiff_t>(offset),
                                   dataCw.begin() + static_cast<ptrdiff_t>(offset + blockDataLen));
        offset += blockDataLen;
        ecBlocks.push_back(qr_detail::ComputeRsRemainder(block, divisor));
        dataBlocks.push_back(std::move(block));
    }

    const size_t maxDataLen = std::max<size_t>(spec.g1DataCodewords, spec.g2DataCodewords);
    std::vector<uint8_t> allCw;
    allCw.reserve(totalDataCodewords + static_cast<size_t>(numBlocks) * spec.ecCodewordsPerBlock);
    for (size_t i = 0; i < maxDataLen; ++i) {
        for (const auto& blk : dataBlocks) {
            if (i < blk.size()) {
                allCw.push_back(blk[i]);
            }
        }
    }
    for (size_t i = 0; i < spec.ecCodewordsPerBlock; ++i) {
        for (const auto& ec : ecBlocks) {
            allCw.push_back(ec[i]);
        }
    }

    // 3. Draw function patterns onto base matrix.
    const int size = version * 4 + 17;
    QrMatrix base{};
    base.size = size;
    base.modules.assign(static_cast<size_t>(size) * static_cast<size_t>(size), 0u);
    std::vector<uint8_t> isFunc(base.modules.size(), 0u);

    // Timing patterns
    for (int i = 0; i < size; ++i) {
        qr_detail::SetModule(base, isFunc, 6, i, (i % 2) == 0);
        qr_detail::SetModule(base, isFunc, i, 6, (i % 2) == 0);
    }

    // Finder patterns + separators
    qr_detail::DrawFinderPattern(base, isFunc, 3, 3);
    qr_detail::DrawFinderPattern(base, isFunc, size - 4, 3);
    qr_detail::DrawFinderPattern(base, isFunc, 3, size - 4);

    // Alignment patterns
    const auto& centers = qr_detail::kAlignCenters[version - 1];
    size_t numCenters = 0;
    while (numCenters < 3 && centers[numCenters] != 0) {
        ++numCenters;
    }
    for (size_t i = 0; i < numCenters; ++i) {
        for (size_t j = 0; j < numCenters; ++j) {
            if ((i == 0 && j == 0) ||
                (i == 0 && j == numCenters - 1) ||
                (i == numCenters - 1 && j == 0)) {
                continue;
            }
            qr_detail::DrawAlignmentPattern(base, isFunc, centers[i], centers[j]);
        }
    }

    // Reserve format & version info modules
    qr_detail::DrawFormatBits(base, isFunc, ecc, 0);
    qr_detail::DrawVersionBits(base, isFunc, version);

    // 4. Zigzag place codeword bits into non-function modules.
    size_t bitIdx = 0;
    const size_t totalBits = allCw.size() * 8u;
    for (int right = size - 1; right >= 1; right -= 2) {
        if (right == 6) {
            right = 5;
        }
        for (int vert = 0; vert < size; ++vert) {
            for (int j = 0; j < 2; ++j) {
                const int x = right - j;
                const bool upward = (((right + 1) & 2) == 0);
                const int y = upward ? (size - 1 - vert) : vert;
                const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
                if (!isFunc[idx] && bitIdx < totalBits) {
                    const bool dark = ((allCw[bitIdx >> 3] >> (7u - (bitIdx & 7u))) & 1u) != 0;
                    base.modules[idx] = dark ? 1u : 0u;
                    ++bitIdx;
                }
            }
        }
    }

    // 5. Evaluate all 8 masks and choose lowest ISO penalty score.
    QrMatrix best{};
    int bestPenalty = 0x7FFFFFFF;
    for (int mask = 0; mask < 8; ++mask) {
        QrMatrix cand = base;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
                if (!isFunc[idx] && qr_detail::ApplyMaskBit(mask, x, y)) {
                    cand.modules[idx] ^= 1u;
                }
            }
        }
        qr_detail::DrawFormatBits(cand, isFunc, ecc, mask);
        const int pen = qr_detail::ScorePenalty(cand);
        if (pen < bestPenalty) {
            bestPenalty = pen;
            best = std::move(cand);
        }
    }

    return best;
}

} // namespace nrfw

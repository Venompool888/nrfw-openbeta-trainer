// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
#pragma once
#include "forge_model.hpp"

namespace nrfw::forge {

// Saved designs intentionally have no world or inventory handles. A matching
// live selection retains its identity, otherwise loading opens a new-item draft.
struct Design {
    std::wstring name;
    int64_t guid = 0;
    Gear gear;

    std::string Encode() const {
        using std::to_string;
        const auto& g = gear;
        auto roll = [](int64_t id, int tier, int exalt) {
            return "[\"" + to_string(id) + "\"," + to_string(tier) + "," + to_string(exalt) + "]";
        };
        std::string s = "{\"name\":\"" + detail_presets::JsonEscape(detail_presets::WideToUtf8(name)) +
            "\",\"guid\":\"" + to_string(guid) + "\",\"level\":" + to_string(g.level) +
            ",\"rarity\":" + to_string(g.rarity) + ",\"sockets\":" + to_string(g.sockets) +
            ",\"links\":" + to_string(g.links) + ",\"points\":" + to_string(g.points) +
            ",\"facet\":" + roll(g.facet.guid, g.facet.level, g.facet.exaltStacks) + ",\"affixes\":[";
        for (const auto& a : g.affixes) {
            if (s.back() != '[') s += ',';
            s += roll(a.guid, a.level, a.exaltStacks);
        }
        s += "],\"gems\":[";
        for (const auto& m : g.gems) {
            if (s.back() != '[') s += ',';
            s += roll(m.gemGuid, m.level, m.exaltStacks);
        }
        s += "],\"runes\":[";
        for (const auto& r : g.runes) {
            if (s.back() != '[') s += ',';
            s += "[\"" + to_string(r.runeGuid) + "\"," + (r.unlocked ? "true" : "false") + "]";
        }
        return s + "]}";
    }

    bool Decode(Cursor& c, const Catalog& rules) {
        auto readRoll = [&](int64_t& id, int16_t& tier, int16_t& exalt) {
            return c.Consume('[') && c.ParseInt64(id) && c.Consume(',') && c.ParseBounded(tier, 1, 10)
                && c.Consume(',') && c.ParseBounded(exalt, 0, 3) && c.Consume(']');
        };
        auto& g = gear;
        if (!Object(c, [&](const std::string& k) {
            if (k == "name") return Text(c, name);
            if (k == "guid") return c.ParseInt64(guid);
            if (k == "level") return c.ParseBounded(g.level, 1, kMaxItemLevel);
            if (k == "rarity") return c.ParseBounded(g.rarity, 0, 3);
            if (k == "points") return c.ParseBounded(g.points, 0, kMaxStoredPotential);
            if (k == "sockets") return c.ParseBounded(g.sockets, 0, kMaxItemGems);
            if (k == "links") return c.ParseBounded(g.links, 0, kMaxFusionLinks);
            if (k == "facet") return readRoll(g.facet.guid, g.facet.level, g.facet.exaltStacks);
            if (k == "affixes") return Array(c, [&](size_t) {
                if (g.affixes.size() >= kMaxItemAffixes) return false;
                auto& a = g.affixes.emplace_back();
                return readRoll(a.guid, a.level, a.exaltStacks);
            });
            if (k == "gems") return Array(c, [&](size_t) {
                if (g.gems.size() >= kMaxItemGems) return false;
                auto& m = g.gems.emplace_back();
                return readRoll(m.gemGuid, m.level, m.exaltStacks);
            });
            if (k == "runes") return Array(c, [&](size_t i) {
                if (i >= kMaxItemRunes) return false;
                auto& r = g.runes[i];
                r.slot = uint8_t(i);
                return c.Consume('[') && c.ParseInt64(r.runeGuid) && c.Consume(',')
                    && c.ParseBool(r.unlocked) && c.Consume(']');
            });
            return c.SkipValue();
        })) return false;
        auto p = rules.Item(guid);
        if (!p || name.empty()) return false;
        for (auto& m : g.gems) {
            auto gem = Lookup(rules.gems, m.gemGuid);
            if (!gem) return false;
            m.enchGuid = gem->affix[p->GemIndex()];
        }
        return !rules.Check(*p, g, false, false);
    }
};

class Designs {
    static std::wstring Path() { return PresetsStore::GetPresetsDirectory() + L"\\forge\\designs.json"; }
public:
    std::vector<Design> rows;
    bool Load(const Catalog& rules) {
        std::string json;
        auto path = Path();
        if (!detail_presets::ReadWholeFile(path, json)) {
            const auto error = GetLastError();
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) return false;
            rows.clear();
            return true;
        }
        Cursor c{json.data(), json.data() + json.size()};
        std::vector<Design> loaded;
        if (!Array(c, [&](size_t) { return loaded.emplace_back().Decode(c, rules); })) return false;
        c.SkipWs();
        if (c.p != c.end) return false;
        rows.swap(loaded);
        return true;
    }
    bool Save(std::vector<Design> updated, const Catalog& rules) {
        std::string json = "[";
        for (const auto& d : updated) {
            if (json.size() > 1) json += ",\n";
            // Reject invalid live rolls before replacing a readable preset file.
            const auto encoded = d.Encode();
            Cursor c{encoded.data(), encoded.data() + encoded.size()};
            Design check;
            if (!check.Decode(c, rules) || c.p != c.end) return false;
            json += encoded;
        }
        json += "]";
        if (!detail_presets::EnsureDirectoryRecursive(PresetsStore::GetPresetsDirectory() + L"\\forge") ||
            !detail_presets::WriteWholeFile(Path(), json)) return false;
        rows.swap(updated);
        return true;
    }
};
} // namespace nrfw::forge

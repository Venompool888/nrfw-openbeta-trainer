// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
#pragma once
#include "forge_model.hpp"

namespace nrfw::forge {

// Unified Gear Forge preset:
//   kind == "design"   : full item design bound to `guid` (keeps all stats/affixes/gems/runes)
//   kind == "template" : cross-item affix/facet/gem template (`guid == 0`, applies to ANY item)
// Stored at %LOCALAPPDATA%\NRFWOpenBetaTrainer\presets\forge\designs.json and synced via /api/forge/presets.
struct Design {
    std::wstring name;
    int64_t guid = 0;
    Gear gear;
    std::string id;
    std::string kind = "design"; // "design" | "template"
    bool freeMode = false;

    bool IsTemplate() const noexcept { return kind == "template" || guid == 0; }

    std::string Encode() const {
        using std::to_string;
        const auto& g = gear;
        auto roll = [](int64_t idVal, int tier, int exalt) {
            return "[\"" + to_string(idVal) + "\"," + to_string(tier) + "," + to_string(exalt) + "]";
        };
        std::string s = "{";
        if (!id.empty()) {
            s += "\"id\":\"" + detail_presets::JsonEscape(id) + "\",";
        }
        s += "\"kind\":\"" + detail_presets::JsonEscape(IsTemplate() ? "template" : "design") +
            "\",\"name\":\"" + detail_presets::JsonEscape(detail_presets::WideToUtf8(name)) +
            "\",\"guid\":\"" + to_string(IsTemplate() ? 0LL : guid) +
            "\",\"freeMode\":" + (freeMode ? "true" : "false") +
            ",\"level\":" + to_string(g.level) +
            ",\"creationLevel\":" + to_string(g.creationLevel) +
            ",\"seed\":" + to_string(g.seed) +
            ",\"durability\":" + to_string(g.durability) +
            ",\"count\":" + to_string(g.count) +
            ",\"rarity\":" + to_string(g.rarity) +
            ",\"sockets\":" + to_string(g.sockets) +
            ",\"links\":" + to_string(g.links) +
            ",\"points\":" + to_string(g.points) +
            ",\"facet\":" + roll(g.facet.guid, g.facet.level, g.facet.exaltStacks) +
            ",\"affixes\":[";
        for (const auto& a : g.affixes) {
            if (s.back() != '[') s += ',';
            s += roll(a.guid, a.level, a.exaltStacks);
        }
        s += "],\"gems\":[";
        for (const auto& m : g.gems) {
            if (s.back() != '[') s += ',';
            if (m.enchGuid != 0) {
                s += "[\"" + to_string(m.gemGuid) + "\"," + to_string(m.level) + "," +
                     to_string(m.exaltStacks) + ",\"" + to_string(m.enchGuid) + "\"]";
            } else {
                s += roll(m.gemGuid, m.level, m.exaltStacks);
            }
        }
        s += "],\"runes\":[";
        for (const auto& r : g.runes) {
            if (s.back() != '[') s += ',';
            s += "[\"" + to_string(r.runeGuid) + "\"," + (r.unlocked ? "true" : "false") + "]";
        }
        return s + "]}";
    }

    bool Decode(Cursor& c, const Catalog& rules) {
        return DecodeOpt(c, &rules);
    }

    bool DecodeOpt(Cursor& c, const Catalog* rules) {
        *this = {};
        auto readAffixRoll = [&](int64_t& idVal, int16_t& tier, int16_t& exalt) {
            return c.Consume('[') && c.ParseInt64(idVal) && c.Consume(',') &&
                c.ParseBounded(tier, kMinAffixTier, kMaxAffixTier) &&
                c.Consume(',') && c.ParseBounded(exalt, 0, kMaxAffixExalt) && c.Consume(']');
        };
        auto readGemRoll = [&](EditGemSpec& m) {
            if (!c.Consume('[') || !c.ParseInt64(m.gemGuid) || !c.Consume(',') ||
                !c.ParseBounded(m.level, kMinGemTier, kMaxAffixTier) ||
                !c.Consume(',') || !c.ParseBounded(m.exaltStacks, 0, kMaxAffixExalt)) {
                return false;
            }
            if (c.Consume(',')) {
                if (!c.ParseInt64(m.enchGuid)) return false;
            }
            return c.Consume(']');
        };
        auto& g = gear;
        bool hasCreationLevel = false;
        if (!Object(c, [&](const std::string& k) {
            if (k == "id") {
                if (!c.ParseString(id)) return false;
                id = detail_presets::SanitizePresetId(id);
                return true;
            }
            if (k == "kind") return c.ParseString(kind);
            if (k == "name") return Text(c, name);
            if (k == "guid") return c.ParseInt64(guid);
            if (k == "freeMode") return c.ParseBool(freeMode);
            if (k == "level") return c.ParseBounded(g.level, kMinItemLevel, kMaxItemLevel);
            if (k == "creationLevel") { hasCreationLevel = true; return c.ParseBounded(g.creationLevel, kMinItemLevel, kMaxItemLevel); }
            if (k == "seed") {
                int64_t s = 0;
                if (!c.ParseInt64(s)) return false;
                g.seed = static_cast<int32_t>(s);
                return true;
            }
            if (k == "durability") {
                if (!c.ParseBounded(g.durability, 0, 100000)) return false;
                g.maxDurability = std::max(100, g.durability);
                return true;
            }
            if (k == "count") return c.ParseBounded(g.count, 1, 9999);
            if (k == "rarity") return c.ParseBounded(g.rarity, 0, 3);
            if (k == "points") return c.ParseBounded(g.points, 0, kMaxStoredPotential);
            if (k == "sockets") return c.ParseBounded(g.sockets, 0, int(kMaxItemGems));
            if (k == "links") return c.ParseBounded(g.links, 0, kMaxFusionLinks);
            if (k == "facet") {
                if (!c.Consume('[')) return false;
                if (!c.ParseInt64(g.facet.guid) || !c.Consume(',') ||
                    !c.ParseBounded(g.facet.level, 0, kMaxAffixTier) || !c.Consume(',') ||
                    !c.ParseBounded(g.facet.exaltStacks, 0, kMaxAffixExalt) || !c.Consume(']')) return false;
                if (g.facet.level < kMinAffixTier) g.facet.level = kMinAffixTier;
                return true;
            }
            if (k == "affixes") return Array(c, [&](size_t) {
                if (g.affixes.size() >= kMaxItemAffixes) return false;
                auto& a = g.affixes.emplace_back();
                return readAffixRoll(a.guid, a.level, a.exaltStacks);
            });
            if (k == "gems") return Array(c, [&](size_t) {
                if (g.gems.size() >= kMaxItemGems) return false;
                auto& m = g.gems.emplace_back();
                return readGemRoll(m);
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
        if (!hasCreationLevel) g.creationLevel = g.level;
        if (name.empty()) return false;
        if (kind != "template" && kind != "design") kind = (guid == 0) ? "template" : "design";
        if (guid == 0) kind = "template";

        if (IsTemplate()) {
            // Cross-item affix/facet/gem template: check Tier 0 bounds without requiring a bound item profile.
            if (g.affixes.size() > kMaxItemAffixes || g.gems.size() > kMaxItemGems) return false;
            if (rules) {
                for (const auto& a : g.affixes) if (!a.guid || !Lookup(rules->affixes, a.guid)) return false;
                if (g.facet.guid && !Lookup(rules->affixes, g.facet.guid)) return false;
                for (auto& m : g.gems) {
                    auto gem = Lookup(rules->gems, m.gemGuid);
                    if (!gem) return false;
                    if (!m.enchGuid) m.enchGuid = gem->affix[0];
                    if (!Lookup(rules->affixes, m.enchGuid)) return false;
                }
            }
            return true;
        }

        if (!rules) return guid != 0;
        auto p = rules->Item(guid);
        if (!p) return false;
        for (auto& m : g.gems) {
            auto gem = Lookup(rules->gems, m.gemGuid);
            if (!gem) return false;
            if (!m.enchGuid) m.enchGuid = gem->affix[p->GemIndex()];
        }
        // Validate against Tier 0 hard limits so Free Mode designs always save and reload cleanly.
        return rules->CheckHardLimits(*p, g).empty();
    }
};

class Designs {
    static std::wstring Path() { return PresetsStore::GetPresetsDirectory() + L"\\forge\\designs.json"; }
public:
    std::vector<Design> rows;

    static std::string GenerateId() {
        const auto unique = detail_presets::NewFileId();
        if (unique.empty()) return "forge_design";
        return "forge_" + detail_presets::WideToUtf8(unique);
    }

    bool Load(const Catalog& rules) { return LoadOpt(&rules); }

    bool LoadOpt(const Catalog* rules) {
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
        if (!Array(c, [&](size_t) { return loaded.emplace_back().DecodeOpt(c, rules); })) return false;
        c.SkipWs();
        if (c.p != c.end) return false;
        // Backfill stable IDs for legacy designs.json rows that lacked an id field.
        for (size_t i = 0; i < loaded.size(); ++i) {
            if (loaded[i].id.empty()) {
                loaded[i].id = "legacy_" + std::to_string(i + 1);
            }
        }
        rows.swap(loaded);
        return true;
    }

    bool Save(std::vector<Design> updated, const Catalog& rules) {
        return SaveOpt(std::move(updated), &rules);
    }

    bool SaveOpt(std::vector<Design> updated, const Catalog* rules) {
        std::string json = "[";
        for (auto& d : updated) {
            if (d.id.empty()) d.id = GenerateId();
            if (json.size() > 1) json += ",\n";
            const auto encoded = d.Encode();
            Cursor c{encoded.data(), encoded.data() + encoded.size()};
            Design check;
            if (!check.DecodeOpt(c, rules) || c.p != c.end) return false;
            json += encoded;
        }
        json += "]";
        if (!detail_presets::EnsureDirectoryRecursive(PresetsStore::GetPresetsDirectory() + L"\\forge") ||
            !detail_presets::WriteWholeFile(Path(), json)) return false;
        rows.swap(updated);
        return true;
    }

    bool Upsert(Design d, const Catalog* rules, std::string* outId = nullptr) {
        if (!LoadOpt(rules)) return false;
        if (d.id.empty()) d.id = GenerateId();
        d.id = detail_presets::SanitizePresetId(d.id);
        if (d.id.empty()) d.id = GenerateId();
        auto updated = rows;
        bool replaced = false;
        for (auto& row : updated) {
            if (row.id == d.id) {
                row = d;
                replaced = true;
                break;
            }
        }
        if (!replaced) updated.push_back(d);
        if (!SaveOpt(std::move(updated), rules)) return false;
        if (outId) *outId = d.id;
        return true;
    }

    bool RemoveById(std::string_view id, const Catalog* rules) {
        if (!LoadOpt(rules)) return false;
        auto updated = rows;
        const size_t before = updated.size();
        updated.erase(std::remove_if(updated.begin(), updated.end(),
            [&](const Design& d) { return d.id == id; }), updated.end());
        if (updated.size() == before) return false;
        return SaveOpt(std::move(updated), rules);
    }

    std::string ExportAllJson() const {
        std::string json = "[";
        for (size_t i = 0; i < rows.size(); ++i) {
            if (i > 0) json += ",\n";
            json += rows[i].Encode();
        }
        json += "]";
        return json;
    }

    bool ImportJson(std::string_view json, const Catalog* rules, bool merge = true, size_t* outCount = nullptr) {
        Cursor c{json.data(), json.data() + json.size()};
        std::vector<Design> incoming;
        c.SkipWs();
        if (c.p < c.end && *c.p == '[') {
            if (!Array(c, [&](size_t) { return incoming.emplace_back().DecodeOpt(c, rules); })) return false;
        } else if (c.p < c.end && *c.p == '{') {
            if (!incoming.emplace_back().DecodeOpt(c, rules)) return false;
        } else {
            return false;
        }
        c.SkipWs();
        if (c.p != c.end) return false;
        if (!LoadOpt(rules)) return false;
        std::vector<Design> updated = merge ? rows : std::vector<Design>{};
        for (auto& d : incoming) {
            if (d.id.empty()) d.id = GenerateId();
            bool replaced = false;
            for (auto& row : updated) {
                if (row.id == d.id) { row = d; replaced = true; break; }
            }
            if (!replaced) updated.push_back(std::move(d));
        }
        if (!SaveOpt(std::move(updated), rules)) return false;
        if (outCount) *outCount = incoming.size();
        return true;
    }
};
} // namespace nrfw::forge

// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.

#include "../src/presets_store.hpp"
#include <cassert>
#include <set>

int main() {
    using namespace nrfw;
    // A separate process with its own fresh directory, never the user's presets.
    const auto root = L"obj\\presets-" + std::to_wstring(GetCurrentProcessId()) +
                      L"-" + std::to_wstring(GetTickCount64());
    assert(CreateDirectoryW(root.c_str(), nullptr));
    assert(SetEnvironmentVariableW(L"LOCALAPPDATA", root.c_str()));
    auto p = PresetsStore::GetBuiltinTemplates().front();
    p.id.clear();
    p.nameZh = L"测试 \"一\"";
    p.rarity = 0;
    p.potentialGemSlots = 0;
    std::set<std::string> ids;
    // Bulk imports often submit several presets in the same system clock tick.
    for (int i = 0; i < 32; ++i) {
        std::string id;
        p.nameEn = L"Item " + std::to_wstring(i);
        assert(PresetsStore::SavePreset(p, &id));
        assert(ids.insert(id).second);
    }
    assert(PresetsStore::ListPresets(false).size() == ids.size());
    p.id = *ids.begin();
    p.nameEn = L"Updated";
    assert(PresetsStore::SavePreset(p));
    BuildPreset loaded;
    assert(PresetsStore::LoadPreset(p.id, loaded));
    assert(loaded.nameZh == p.nameZh && loaded.nameEn == p.nameEn && !loaded.isBuiltin);
    assert(loaded.rarity == 0 && loaded.potentialGemSlots == 0);
    assert(loaded.itemGuid == 1803458902118588703LL && loaded.affixes.size() == 4);
    assert(loaded.affixes[0].guid == 2322257165694503480LL && loaded.affixes[0].exaltStacks == 3);
    // The native UI can see an incomplete item while a bag is reloading.
    // A successful save must always remain readable in the preset list.
    auto invalidItem = p;
    invalidItem.itemLevel = 0;
    assert(!PresetsStore::SavePreset(invalidItem));
    assert(PresetsStore::LoadPreset(p.id, loaded) && loaded.itemLevel == p.itemLevel);
    p.id += "?";
    assert(!PresetsStore::SavePreset(p));
    assert(!PresetsStore::LoadPreset(p.id, loaded));
    assert(!PresetsStore::DeletePreset(p.id));

    // Invalid imports must not silently change item identity or discard affixes.
    for (const auto* invalid : {
            R"({"id":"p","itemGuid":"123junk"})", R"({"id":"p","itemGuid":"999999999999999999999"})",
            R"({"id":"p","affixes":[{}]})", R"({"id":"p","affixes":[{"guid":"0"}]})",
            R"({"id":"p","affixes":[{"guid":"1","exalt":1,"exaltStacks":3}]})",
            R"({"id":"p","affixes":[{"guid":"1","level":11}]})", R"({"id":"p","itemLevel":99})",
            R"({"id":"p?","itemLevel":1})", R"({"id":"p","id":"q"})",
            R"({"id":"p","itemGuid":"123",)", R"({"id":"p"} trailing)"})
        assert(!PresetsStore::ImportPresetJson(invalid, loaded));
    assert(PresetsStore::ImportPresetJson(R"({"id":"p","affixes":[{"guid":"1","exaltStacks":3}]})", loaded));
    assert(loaded.affixes[0].exaltStacks == 3);
    for (const auto& id : ids) assert(PresetsStore::DeletePreset(id));
    assert(RemoveDirectoryW(PresetsStore::GetPresetsDirectory().c_str()));
    assert(RemoveDirectoryW((root + L"\\NRFWOpenBetaTrainer").c_str()));
    assert(RemoveDirectoryW(root.c_str()));
    std::puts("Preset storage and import tests passed.");
}

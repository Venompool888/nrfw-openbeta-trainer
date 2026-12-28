// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/f2975fac53da
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
// Pure ES module rules engine for No Rest for the Wicked (Open Beta) Gear Forge 2.0.
// Zero DOM dependencies — runs identically in browsers and Node.js.
// 3-Tier Architecture:
//   Tier 0 — Hard Engine Crash Guards (ALWAYS enforced in both Vanilla & Free Mode)
//   Tier 1 — Vanilla Open Beta Rules (enforced when strict = true)
//   Tier 2 — Deep Free Mode (strict = false; unlocks 100% of binary-verified safe capabilities)

const MOONKNIGHT_VENOMPOOL_AUTHOR = 'MoonKnight (Venompool888)';
void MOONKNIGHT_VENOMPOOL_AUTHOR;

export const HERO_MODIFIER_CAPACITY = 81;
export const HERO_PASSIVE_RUNE_CAPACITY = 16;
export const NORMAL_MAX_ITEM_LEVEL = 34;
export const TOOL_ENCHANTMENTS_MAX = 3;
export const UNIQUE_BASE_GEM_SLOTS = Object.freeze([2, 0, 0, 1]);

function clamp(n, lo, hi) {
  const v = Number(n);
  if (!Number.isFinite(v)) return lo;
  return v < lo ? lo : v > hi ? hi : v;
}

function evalCurveKeys(keys, x) {
  if (!Array.isArray(keys) || keys.length === 0) return 0;
  if (x <= keys[0][0]) return keys[0][1];
  const last = keys[keys.length - 1];
  if (x >= last[0]) return last[1];
  for (let i = 0; i < keys.length - 1; i++) {
    const [x0, y0] = keys[i];
    const [x1, y1] = keys[i + 1];
    if (x >= x0 && x <= x1) {
      if (x1 === x0) return y1;
      const t = (x - x0) / (x1 - x0);
      return y0 + (y1 - y0) * t;
    }
  }
  return last[1];
}

function formatNumber(val, digits = 1) {
  const f = 10 ** digits;
  const r = Math.round(val * f) / f;
  return Number.isInteger(r) ? String(r) : r.toFixed(digits).replace(/\.0+$/, '');
}

function getGemEnchantSlotIndex(item) {
  if (!item) return 0;
  if (item.cat === 'weapon') return 0;
  if (item.cat === 'shield') return 1;
  if (item.cat === 'offhand') return 2;
  if (item.cat === 'body') return 3;
  if (item.cat === 'helm') return 4;
  if (item.cat === 'pants') return 5;
  if (item.cat === 'gloves') return 6;
  if (item.cat === 'ring') return 7;
  return 0;
}

function isBowgunItem(item) {
  if (!item) return false;
  return item.subType === 'bowgun' || item.weaponType === 40 || item.weaponClass === 37;
}

function isPurpleEnchType(enchType) {
  return enchType === 1 || enchType === 2;
}

export function getGemNativeLevel(gem) {
  const dl = Number(gem?.dropLevel ?? 1);
  if (!Number.isFinite(dl)) return 0;
  return clamp(Math.floor((dl + 1) / 4), 0, 10);
}

export function getUniqueBaseGemSlots(isRing, rarity, baseTable = UNIQUE_BASE_GEM_SLOTS) {
  const r = clamp(Math.floor(Number(rarity) || 0), 0, 3);
  if (isRing) return r === 0 ? 1 : 0;
  return Number(baseTable[r] ?? (r === 0 ? 2 : r === 3 ? 1 : 0));
}

export function getUniqueEffectiveGemSlots(isRing, rarity, extraGemSlots = 0, baseTable = UNIQUE_BASE_GEM_SLOTS) {
  const r = clamp(Math.floor(Number(rarity) || 0), 0, 3);
  if (isRing) return r === 0 ? 1 : 0;
  const base = getUniqueBaseGemSlots(false, r, baseTable);
  const extra = clamp(Math.floor(Number(extraGemSlots) || 0), 0, 3);
  return clamp(base + extra, 0, 4);
}

function defaultCapabilities() {
  return {
    isEnchantable: false,
    isSimEnchantable: false,
    canHaveGems: false,
    hasStatsAndDurability: false,
    usesPotential: false,
    canHaveSockets: false,
    canAddFusionLinks: false,
    canHaveRunes: false,
    isPotentialOffhand: false,
    isUnique: false,
    maxSafeForcedRarity: -1,
    maxGemSlots: 0,
    maxFusionLinks: 0,
    maxAffixes: 0,
    maxNonPurple: 0,
  };
}

export function createRulesEngine(rulesData) {
  if (!rulesData || typeof rulesData !== 'object') {
    throw new Error('createRulesEngine requires valid forge_rules.json data');
  }

  const itemsMap = rulesData.items || {};
  const affixesMap = rulesData.affixes || {};
  const runesMap = rulesData.runes || {};
  const gemsMap = rulesData.gems || {};
  const fusionRecipes = Array.isArray(rulesData.fusionRecipes) ? rulesData.fusionRecipes : [];
  const itemSetsMap = rulesData.itemSets || {};
  const meta = rulesData.meta || {};
  const exaltBonusPct = Array.isArray(meta.exaltBonusPct) ? meta.exaltBonusPct : [0, 20, 50, 100];
  const uniqueBaseTable = Array.isArray(meta.uniqueBaseGemSlots) && meta.uniqueBaseGemSlots.length === 4
    ? meta.uniqueBaseGemSlots
    : UNIQUE_BASE_GEM_SLOTS;
  const heroModCapacity = Number(meta.heroModifierCapacity ?? HERO_MODIFIER_CAPACITY);
  const heroPassiveRuneCap = Number(meta.heroPassiveRuneCapacity ?? HERO_PASSIVE_RUNE_CAPACITY);
  const normalMaxItemLevel = Number(meta.normalMaxItemLevel ?? NORMAL_MAX_ITEM_LEVEL);
  const toolEnchantmentsMax = Number(meta.toolEnchantmentsMax ?? TOOL_ENCHANTMENTS_MAX);
  const itemLevelTierCaps = Array.isArray(meta.itemLevelTierCaps) ? meta.itemLevelTierCaps : [3, 7, 11, 15, 19, 34];
  const groupLabels = meta.groupLabels || {};
  const rarityLabels = meta.rarityLabels || {
    0: { zh: '普通', en: 'Common' },
    1: { zh: '魔法', en: 'Magic' },
    2: { zh: '瘟疫', en: 'Plagued' },
    3: { zh: '独特', en: 'Unique' },
  };
  const weaponClassLabels = meta.weaponClassLabels || {};

  const affixList = Object.values(affixesMap);
  const facetList = affixList.filter((a) => a.isFacet);
  const runeList = Object.values(runesMap);
  const gemList = Object.values(gemsMap);

  function getItemProfile(itemGuid) {
    if (itemGuid == null) return null;
    return itemsMap[String(itemGuid)] || null;
  }

  function isItemRing(item) {
    return Boolean(item && (item.cat === 'ring' || item.subType === 'ring'));
  }

  function isItemQuiver(item) {
    return Boolean(item && item.subType === 'quiver');
  }

  function isItemSimEnchantable(item) {
    if (!item) return false;
    const cap = item.capabilities || defaultCapabilities();
    return Boolean(cap.isSimEnchantable ?? cap.isEnchantable ?? (item.enchantableBit > 0));
  }

  function affixActivatesOn(affixOrGuid, itemOrGuid) {
    const affix = typeof affixOrGuid === 'object' && affixOrGuid ? affixOrGuid : affixesMap[String(affixOrGuid)];
    const item = typeof itemOrGuid === 'object' && itemOrGuid ? itemOrGuid : getItemProfile(itemOrGuid);
    if (!affix || !item) return false;
    if (affix.deadStub) return false;
    const cap = item.capabilities || defaultCapabilities();
    if (affix.isDamageOverride && !cap.canAttack) return false;
    const statMask = (affix.itemStatMask || 0) >>> 0;
    if (statMask !== 0 && cap.supportedItemStatMask !== undefined) {
      const supp = (cap.supportedItemStatMask >>> 0);
      if (((statMask & ~supp) >>> 0) !== 0) return false;
    }
    return true;
  }

  function getGemTierSibling(gemOrGuid, targetTier = 2) {
    const gem = typeof gemOrGuid === 'object' && gemOrGuid ? gemOrGuid : gemsMap[String(gemOrGuid)];
    if (!gem) return null;
    const tIdx = clamp(Math.floor(Number(targetTier) || 0), 0, 2);
    const targetGuid = tIdx === 0 ? gem.chippedGuid : tIdx === 1 ? gem.mottledGuid : gem.clearGuid;
    return (targetGuid && gemsMap[String(targetGuid)]) || gem;
  }

  function isToolItem(item) {
    return Boolean(item && (item.cat === 'tool' || item.rawCat === 'tool' || Number(item.cat) === 12));
  }

  function isItemUpgradeable(itemOrGuid) {
    const item = typeof itemOrGuid === 'object' && itemOrGuid ? itemOrGuid : getItemProfile(itemOrGuid);
    if (!item) return false;
    const cap = item.capabilities || defaultCapabilities();
    if (cap.normalMaxLevel !== undefined) return Number(cap.normalMaxLevel) > 1;
    const c = item.rawCat ?? item.cat;
    return Boolean(cap.hasUpgradeLevel || c === 'weapon' || c === 'shield' ||
      c === 'helm' || c === 'body' || c === 'gloves' || c === 'pants');
  }

  function getMaxLevelForMode(itemOrGuid, { strict = true } = {}) {
    const item = typeof itemOrGuid === 'object' && itemOrGuid ? itemOrGuid : getItemProfile(itemOrGuid);
    if (!strict) return 40;
    const cap = item?.capabilities || defaultCapabilities();
    if (cap.normalMaxLevel !== undefined) return clamp(Number(cap.normalMaxLevel), 1, 40);
    return isItemUpgradeable(item) ? normalMaxItemLevel : 1;
  }

  function showLevelDiamond(itemOrGuid) {
    const item = typeof itemOrGuid === 'object' && itemOrGuid ? itemOrGuid : getItemProfile(itemOrGuid);
    return Boolean(item?.capabilities?.hasUpgradeLevel);
  }

  function showRequiredLevel(itemOrGuid) {
    const item = typeof itemOrGuid === 'object' && itemOrGuid ? itemOrGuid : getItemProfile(itemOrGuid);
    return Boolean(item && (item.capabilities?.hasUpgradeLevel || isToolItem(item)));
  }

  function showWeight(itemOrGuid) {
    const item = typeof itemOrGuid === 'object' && itemOrGuid ? itemOrGuid : getItemProfile(itemOrGuid);
    return Boolean(item && !isToolItem(item));
  }

  function getRequiredLevel(itemOrGuid, draft = null) {
    const item = typeof itemOrGuid === 'object' && itemOrGuid ? itemOrGuid : getItemProfile(itemOrGuid);
    if (!item) return 0;
    if (item.capabilities?.hasUpgradeLevel) {
      const cLv = clamp(Math.floor(Number(draft?.creationLevel ?? draft?.level ?? 1) || 1), 1, 40);
      return Number(meta.requiredLevels?.[cLv - 1] ?? 0);
    }
    if (isToolItem(item)) {
      return Number(item.dropLevel || 1);
    }
    return 0;
  }

  function getTooltipAffixCap(itemOrGuid, draft = null, { strict = true } = {}) {
    const item = typeof itemOrGuid === 'object' && itemOrGuid ? itemOrGuid : getItemProfile(itemOrGuid);
    if (!item) return 0;
    const cap = item.capabilities || defaultCapabilities();
    if (cap.isUnique) return 0; // Unique displays plain "附魔" (no X/Y)
    if (!strict) return isItemSimEnchantable(item) ? 6 : 0;
    const rarity = clamp(draft?.rarity ?? 0, 0, 3);
    if (rarity === 0) return 0;
    if (isToolItem(item)) return rarity === 1 ? (cap.maxNonPurple ?? toolEnchantmentsMax) : 5;
    const budget = getSlotBudget(draft || { itemGuid: item.guid, rarity }, { strict: true });
    return Math.max(0, (rarity === 2 ? 6 : 4) - budget.gemSlots);
  }

  function maximizeDraft(draft) {
    const d = cloneDraft(draft);
    const item = getItemProfile(d.itemGuid);
    // Build 37081: only upgradeable items (Weapons/Armor/Shields) cap at Open Beta normalMaxLevel (34);
    // Rings, Tools, and Offhands are not upgradeable and keep their existing level untouched.
    if (item && isItemUpgradeable(item)) {
      d.level = clamp(Number(item.capabilities?.normalMaxLevel ?? normalMaxItemLevel), 1, 40);
    }
    for (const a of d.affixes) {
      if (!a) continue;
      a.level = 10;
      a.exaltStacks = 3;
    }
    if (d.facet) {
      d.facet.level = 10;
      d.facet.exaltStacks = 3;
    }
    for (const g of d.gems) {
      if (!g) continue;
      const oldGem = gemsMap[String(g.gemGuid)];
      const oldDefaultEnch = oldGem ? resolveGemEnchantment(oldGem, item) : null;
      const isCustomEnch = Boolean(g.enchGuid && g.enchGuid !== '0' && oldDefaultEnch && String(g.enchGuid) !== String(oldDefaultEnch.guid));
      const clearGem = getGemTierSibling(g.gemGuid, 2);
      if (clearGem) {
        g.gemGuid = String(clearGem.guid);
        g.level = getGemNativeLevel(clearGem);
        if (!isCustomEnch) {
          const newDefault = resolveGemEnchantment(clearGem, item);
          if (newDefault) g.enchGuid = String(newDefault.guid);
        }
      }
      g.exaltStacks = 3;
    }
    return d;
  }

  function canItemHaveGems(item) {
    if (!item) return false;
    const cap = item.capabilities || defaultCapabilities();
    return Boolean(cap.canHaveGems ?? cap.canHaveSockets);
  }

  function getGroupLabel(groupType, lang = 'zh') {
    const info = groupLabels[String(groupType)];
    if (!info) return lang === 'en' ? `Group ${groupType}` : `互斥组 ${groupType}`;
    return lang === 'en' ? info.en : info.zh;
  }

  function cloneDraft(draft) {
    const src = draft || {};
    const lv = clamp(src.level ?? 1, 1, 40);
    return {
      ...src,
      itemGuid: src.itemGuid != null ? String(src.itemGuid) : '',
      level: lv,
      creationLevel: clamp(src.creationLevel ?? lv, 1, 40),
      seed: Number.isFinite(Number(src.seed)) ? Math.trunc(Number(src.seed)) : 0,
      durability: src.durability != null ? clamp(Math.trunc(Number(src.durability) || 0), 0, 100000) : undefined,
      maxDurability: src.maxDurability != null ? clamp(Math.trunc(Number(src.maxDurability) || 0), 0, 100000) : undefined,
      count: clamp(Math.trunc(Number(src.count ?? 1) || 1), 1, 9999),
      rarity: clamp(src.rarity ?? 0, 0, 3),
      repairDurability: Boolean(src.repairDurability),
      clearIncompatibleRunes: src.clearIncompatibleRunes !== false,
      potentialGemSlots: src.potentialGemSlots != null ? Math.max(0, Math.floor(Number(src.potentialGemSlots) || 0)) : undefined,
      extraGemSlots: Math.max(0, Math.min(3, Math.floor(Number(src.extraGemSlots) || 0))),
      fusionLinks: Math.max(0, Math.min(2, Math.floor(Number(src.fusionLinks) || 0))),
      storedPotential: Math.max(0, Math.floor(Number(src.storedPotential) || 0)),
      facet: src.facet && src.facet.guid && String(src.facet.guid) !== '0'
        ? {
            guid: String(src.facet.guid),
            level: clamp(src.facet.level ?? 10, 0, 10),
            exaltStacks: clamp(src.facet.exaltStacks ?? 0, 0, 3),
          }
        : null,
      affixes: Array.isArray(src.affixes)
        ? src.affixes.map((a) =>
            a && a.guid && String(a.guid) !== '0'
              ? {
                  guid: String(a.guid),
                  level: clamp(a.level ?? 10, 0, 10),
                  exaltStacks: clamp(a.exaltStacks ?? 0, 0, 3),
                }
              : null
          )
        : [],
      gems: Array.isArray(src.gems)
        ? src.gems.map((g) => {
            if (!g || !(g.gemGuid || g.guid) || String(g.gemGuid || g.guid) === '0') return null;
            const gGuid = String(g.gemGuid || g.guid);
            const gDef = gemsMap[gGuid];
            const rawLv = g.level !== undefined && g.level !== null ? Number(g.level) : getGemNativeLevel(gDef);
            return {
              gemGuid: gGuid,
              enchGuid: g.enchGuid != null ? String(g.enchGuid) : '',
              level: clamp(Number.isFinite(rawLv) ? Math.trunc(rawLv) : getGemNativeLevel(gDef), 0, 10),
              exaltStacks: clamp(g.exaltStacks ?? 0, 0, 3),
            };
          })
        : [],
      runes: Array.isArray(src.runes)
        ? src.runes.map((r, i) => ({
            slot: Number.isInteger(r?.slot) ? r.slot : i,
            runeGuid: r && (r.runeGuid || r.guid) ? String(r.runeGuid || r.guid) : '0',
            unlocked: r?.unlocked !== false,
            isStatic: Boolean(r?.isStatic || ((Number(r?.flags) & 1) !== 0)),
            flags: Number(r?.flags ?? (r?.unlocked === false ? 0 : 2)),
          }))
        : [],
    };
  }

  // A fixed template can be Common, Magic or Plagued as well as gold. Its
  // innate effects can also be ordinary modifiers rather than type 3.
  function isInnateAffix(itemGuid, guid) {
    return affixesMap[String(guid)]?.enchType === 3 || !!getItemProfile(itemGuid)?.innateAffixes?.includes(String(guid));
  }

  function getAllowedRarities(itemGuid, liveRarity = null, { strict = true } = {}) {
    const item = getItemProfile(itemGuid);
    const cap = item?.capabilities || defaultCapabilities();
    const out = [];
    for (let r = 0; r <= 3; r++) {
      const lbl = rarityLabels[String(r)] || { zh: String(r), en: String(r) };
      let allowed = false;
      const reasonsZh = [];
      const reasonsEn = [];

      if (!item) {
        reasonsZh.push('未知装备');
        reasonsEn.push('Unknown item');
      } else if (!strict) {
        // Tier 2 Deep Free Mode: direct WPM bypasses RollPotential so 0..3 is engine-safe
        // for any enchantable or gem-capable equipment (non-unique Gold keeps CanUsePotential=true).
        if (isItemSimEnchantable(item) || canItemHaveGems(item)) {
          allowed = true;
          if (!cap.isUnique && r === 3) {
            reasonsZh.push('自由模式：非独特金装仍保留潜能孔位');
            reasonsEn.push('Free mode: non-Unique Gold retains Potential sockets');
          } else if (cap.isUnique && r !== (liveRarity ?? item.uniqueRarity ?? 3)) {
            const baseSock = getUniqueBaseGemSlots(isItemRing(item), r, uniqueBaseTable);
            reasonsZh.push(`自由模式：该品质基础孔为 ${baseSock}`);
            reasonsEn.push(`Free mode: base sockets at this rarity = ${baseSock}`);
          }
        } else if (r === 0) {
          allowed = true;
        } else {
          reasonsZh.push('该物品不支持品质词条/宝石');
          reasonsEn.push('Item does not support rarity modifiers');
        }
      } else if (cap.isUnique) {
        const uRar = liveRarity ?? item.uniqueRarity ?? 3;
        if (r === uRar) {
          allowed = true;
        } else {
          reasonsZh.push('原版规则：独特装备锁定固有稀有度');
          reasonsEn.push('Vanilla: Unique item keeps its fixed rarity');
        }
      } else if (r === 3) {
        reasonsZh.push('原版规则：非独特装备不可设为独特品质');
        reasonsEn.push('Vanilla: Non-unique item cannot be set to Unique');
      } else if (!cap.isEnchantable || cap.maxSafeForcedRarity < 0) {
        if (r === 0) {
          allowed = true;
        } else {
          reasonsZh.push('该副手/饰品不支持潜能稀有度');
          reasonsEn.push('Non-potential offhand does not support rarity tiers');
        }
      } else if (r <= cap.maxSafeForcedRarity) {
        allowed = true;
      } else if (item.subType === 'pipe') {
        reasonsZh.push('烟斗在原版无完整词条池，仅支持白装（自由模式可解锁）');
        reasonsEn.push('Pipes have no vanilla affix pool; Common only (Free mode unlocks)');
      } else if (item.cat === 'ring') {
        reasonsZh.push('戒指原版无瘟疫词条池，最高支持魔法品质（自由模式可解锁）');
        reasonsEn.push('Rings have no vanilla Plagued pool; Magic max (Free mode unlocks)');
      } else if (item.subType === 'quiver') {
        reasonsZh.push('箭袋原版无瘟疫词条池，最高支持魔法品质（自由模式可解锁）');
        reasonsEn.push('Quivers have no vanilla Plagued pool; Magic max (Free mode unlocks)');
      } else {
        reasonsZh.push('超出该装备原版安全稀有度上限');
        reasonsEn.push('Exceeds vanilla safe rarity cap for this item');
      }

      out.push({
        rarity: r,
        labelZh: lbl.zh,
        labelEn: lbl.en,
        allowed,
        reasonsZh,
        reasonsEn,
      });
    }
    return out;
  }

  function resolveGemEnchantment(gem, item) {
    if (!gem) return null;
    const slotIdx = getGemEnchantSlotIndex(item);
    const enchGuid = gem.slotEnchMap?.[String(slotIdx)] || gem.slotEnchMap?.['0'] || '0';
    return affixesMap[String(enchGuid)] || null;
  }

  function getActiveAffixEntries(draft) {
    return Array.isArray(draft?.affixes)
      ? draft.affixes
          .map((a, idx) => ({ a, idx, def: a && a.guid ? affixesMap[String(a.guid)] : null }))
          .filter((x) => x.def)
      : [];
  }

  function getActiveGemEntries(draft, item) {
    return Array.isArray(draft?.gems)
      ? draft.gems
          .map((g, idx) => {
            const gGuid = g?.gemGuid || g?.guid;
            const gem = gGuid ? gemsMap[String(gGuid)] : null;
            const defaultEnch = gem ? resolveGemEnchantment(gem, item) : null;
            const customEnch = g?.enchGuid && String(g.enchGuid) !== '0' ? affixesMap[String(g.enchGuid)] : null;
            const resolvedEnch = customEnch || defaultEnch;
            return { g, idx, gem, resolvedEnch, defaultEnch };
          })
          .filter((x) => x.gem)
      : [];
  }

  function getSlotBudget(draft, { strict = true } = {}) {
    const item = getItemProfile(draft?.itemGuid);
    const cap = item?.capabilities || defaultCapabilities();
    const rarity = clamp(draft?.rarity ?? 0, 0, 3);
    // Build 37081: CanUsePotential = !itemData.IsUnique && CanHaveGems.
    // Non-Unique items switched to Gold (3) in Free Mode STAY Potential!
    const isUnique = Boolean(cap.isUnique);
    const isRing = isItemRing(item);
    const isQuiver = isItemQuiver(item);
    const canHaveGems = canItemHaveGems(item);
    const usesPotential = Boolean(!isUnique && canHaveGems);

    const uniqueBaseSlots = isUnique ? getUniqueBaseGemSlots(isRing, rarity, uniqueBaseTable) : 0;
    const hardMaxSockets = !canHaveGems
      ? 0
      : isUnique
      ? getUniqueEffectiveGemSlots(isRing, rarity, 3, uniqueBaseTable)
      : 4;

    // Vanilla rules block sockets on non-Unique Rings & Quivers; Free Mode unlocks 1..4 sockets!
    const canHaveSockets = !canHaveGems
      ? false
      : isUnique
      ? hardMaxSockets > 0
      : strict
      ? (!isRing && !isQuiver)
      : true;

    const canAddFusionLinks = !canHaveSockets
      ? false
      : isUnique
      ? false
      : strict
      ? Boolean(cap.canAddFusionLinks && usesPotential && rarity === 0)
      : usesPotential;

    const activeAffixes = getActiveAffixEntries(draft);
    let usedNonPurple = 0;
    let usedPurple = 0;
    for (const { def } of activeAffixes) {
      if (isPurpleEnchType(def.enchType)) usedPurple++;
      else usedNonPurple++;
    }

    const activeGems = getActiveGemEntries(draft, item);
    const usedGems = activeGems.length;

    let maxAffixes = 0;
    let maxNonPurple = 0;
    let maxGemSlots = 0;
    let maxFusionLinks = 0;

    const isTool = item?.cat === 'tool';
    const toolRegularCap = Number(cap.maxNonPurple ?? toolEnchantmentsMax);
    if (!strict) {
      maxAffixes = item && isItemSimEnchantable(item) ? 6 : 0;
      maxNonPurple = maxAffixes;
      maxGemSlots = canHaveSockets ? hardMaxSockets : 0;
      maxFusionLinks = isUnique
        ? (!isRing && maxGemSlots >= 2 ? 1 : 0)
        : canAddFusionLinks
        ? (meta.fusionLinksMax ?? 2)
        : 0;
    } else if (isUnique) {
      maxAffixes = Math.max(activeAffixes.length, item.innateAffixes?.length ?? 0);
      maxNonPurple = maxAffixes;
      maxGemSlots = hardMaxSockets;
      maxFusionLinks = !isRing && hardMaxSockets >= 2 ? 1 : 0;
    } else if (!item || !cap.isEnchantable) {
      maxGemSlots = canHaveSockets ? (meta.whiteGemSlotsMax ?? 4) : 0;
      maxFusionLinks = canAddFusionLinks ? (meta.fusionLinksMax ?? 2) : 0;
    } else if (rarity === 0) {
      maxAffixes = 0;
      maxNonPurple = 0;
      maxGemSlots = canHaveSockets ? (meta.whiteGemSlotsMax ?? 4) : 0;
      maxFusionLinks = canAddFusionLinks ? (meta.fusionLinksMax ?? 2) : 0;
    } else if (rarity === 1) {
      maxAffixes = isTool ? toolRegularCap : (meta.enchantmentsMax ?? 4);
      maxNonPurple = maxAffixes;
      maxGemSlots = canHaveSockets ? (meta.enchantedGemSlotsMax ?? 3) : 0;
      maxFusionLinks = 0;
    } else {
      // Purple (2): Tool = 3 regular + 2 plagued = 5; Potential = 4 regular + 2 plagued = 6
      maxNonPurple = isTool ? toolRegularCap : (meta.enchantmentsMax ?? 4);
      maxAffixes = maxNonPurple + 2;
      maxGemSlots = canHaveSockets ? (meta.enchantedGemSlotsMax ?? 3) : 0;
      maxFusionLinks = 0;
    }

    const rawGemSlots = draft?.potentialGemSlots != null
      ? Math.max(0, Math.floor(Number(draft.potentialGemSlots) || 0))
      : usedGems;
    const gemSlots = !canHaveSockets
      ? 0
      : isUnique
      ? getUniqueEffectiveGemSlots(isRing, rarity, draft?.extraGemSlots ?? 0, uniqueBaseTable)
      : clamp(rawGemSlots, 0, maxGemSlots);

    // GetFusionLinkCount derives a single Unique link from the first two sockets.
    // Even four sockets do not enable a second pair on a Unique.
    const fusionLinks = isUnique
      ? Number(!isRing && gemSlots >= 2)
      : Math.floor(clamp(draft?.fusionLinks ?? 0, 0, Math.min(maxFusionLinks, Math.floor(gemSlots / 2))));

    const usedBudget = !strict
      ? activeAffixes.length
      : isUnique
      ? activeAffixes.length
      : rarity === 0
      ? gemSlots
      : usedNonPurple + gemSlots;
    const budgetCap = !strict
      ? maxAffixes
      : (rarity === 0 && !isUnique ? maxGemSlots : maxNonPurple);
    const remainingBudget = Math.max(0, budgetCap - usedBudget);

    return {
      maxAffixes,
      maxNonPurple,
      maxGemSlots,
      hardMaxSockets,
      uniqueBaseSlots,
      maxFusionLinks,
      fusionLinks,
      gemSlots,
      usedGems,
      usedNonPurple,
      usedPurple,
      usedBudget,
      remainingBudget,
      usesPotential,
      canAddFusionLinks,
      canHaveSockets,
      canHaveGems,
      isUnique,
      isRing,
    };
  }

  function formatAffixText(affixOrGuid, level = 10, exaltStacks = 0, lang = 'zh', itemGuid = null) {
    void itemGuid;
    const affix =
      typeof affixOrGuid === 'string' || typeof affixOrGuid === 'number'
        ? affixesMap[String(affixOrGuid)]
        : affixOrGuid;
    if (!affix) return '';

    const template = lang === 'en'
      ? (affix.templateEn || affix.nameEn || affix.internalName || '')
      : (affix.templateZh || affix.nameZh || affix.templateEn || affix.internalName || '');

    // Never display raw localization tokens when an effect has no numeric data.
    const tpl = template.replace(/\{[1-9]\d*\}/g, '—').replace(/(^|[^a-zA-Z])X(?![a-zA-Z])/g, '$1—');
    const curve = affix.valueCurve;
    if (!curve || !Array.isArray(curve.k) || curve.k.length === 0) {
      return tpl.replace(/\{0\}/g, '—');
    }

    const keys = curve.k;
    const maxX = keys[keys.length - 1][0];
    const minX = keys[0][0];
    const x = maxX >= 20 ? clamp(level, minX, maxX) : clamp(level, minX, Math.min(10, maxX));
    let val = evalCurveKeys(keys, x);

    const eIdx = clamp(Math.floor(Number(exaltStacks) || 0), 0, exaltBonusPct.length - 1);
    const bonusPct = Number(exaltBonusPct[eIdx] || 0);
    val *= 1 + bonusPct / 100;

    if (curve.magnitude) val = Math.abs(val);
    let numStr;
    const sign = val > 0 && !curve.chance && !curve.magnitude &&
      !/增加|提高|降低|减少|increased|reduced|decreased/i.test(tpl) ? '+' : '';
    if (curve.u === '%') {
      const pct = val * 100;
      numStr = `${sign}${formatNumber(pct, Math.abs(pct) < 10 ? 1 : 0)}%`;
    } else {
      numStr = `${sign}${formatNumber(val, 1)}`;
    }

    if (tpl.includes('{0}')) {
      return tpl.replace(/\{0\}/g, numStr);
    }
    // Localized class trait descriptions often already contain their fixed amount.
    return affix.isClassTrait ? tpl : `${tpl} (${numStr})`;
  }

  // Collect all active GroupType owners from affixes, facet, and gems
  function collectGroupOwners(draft, item, { skipAffixIdx = -1, skipGemIdx = -1, skipFacet = false } = {}) {
    const owners = new Map();
    if (Array.isArray(draft?.affixes)) {
      draft.affixes.forEach((a, idx) => {
        if (idx === skipAffixIdx || !a || !a.guid) return;
        const def = affixesMap[String(a.guid)];
        if (def && def.groupType > 0 && !owners.has(def.groupType)) {
          owners.set(def.groupType, {
            kind: 'affix',
            nameZh: def.nameZh,
            nameEn: def.nameEn,
            guid: def.guid,
          });
        }
      });
    }
    if (!skipFacet && draft?.facet && draft.facet.guid) {
      const def = affixesMap[String(draft.facet.guid)];
      if (def && def.groupType > 0 && !owners.has(def.groupType)) {
        owners.set(def.groupType, {
          kind: 'facet',
          nameZh: def.nameZh,
          nameEn: def.nameEn,
          guid: def.guid,
        });
      }
    }
    if (Array.isArray(draft?.gems)) {
      draft.gems.forEach((g, idx) => {
        if (idx === skipGemIdx || !g) return;
        const gGuid = g.gemGuid || g.guid;
        const gem = gGuid ? gemsMap[String(gGuid)] : null;
        const ench = (g.enchGuid && affixesMap[String(g.enchGuid)]) || (gem ? resolveGemEnchantment(gem, item) : null);
        if (ench && ench.groupType > 0 && !owners.has(ench.groupType)) {
          owners.set(ench.groupType, {
            kind: 'gem',
            nameZh: gem ? gem.nameZh : ench.nameZh,
            nameEn: gem ? gem.nameEn : ench.nameEn,
            guid: gem ? gem.guid : ench.guid,
          });
        }
      });
    }
    return owners;
  }

  function countItemPassiveRunes(draft) {
    let n = 0;
    if (!Array.isArray(draft?.runes)) return 0;
    for (const r of draft.runes) {
      const rg = r?.runeGuid || r?.guid;
      if (!rg || String(rg) === '0') continue;
      if (runesMap[String(rg)]?.hasEquippedModifier) n++;
    }
    return n;
  }

  function countItemModifiers(draft, item = null) {
    if (!draft) return 0;
    const prof = item || getItemProfile(draft.itemGuid);
    let total = 0;
    if (Array.isArray(draft.affixes)) {
      for (const a of draft.affixes) {
        if (a && a.guid && String(a.guid) !== '0') total++;
      }
    }
    if (draft.facet && draft.facet.guid && String(draft.facet.guid) !== '0') total++;
    if (Array.isArray(draft.gems)) {
      for (const g of draft.gems) {
        if (g && (g.gemGuid || g.guid) && String(g.gemGuid || g.guid) !== '0') total++;
      }
    }
    if (prof) {
      total += getActiveFusionBonuses(draft, { strict: false }).length;
    }
    total += countItemPassiveRunes(draft);
    return total;
  }

  function calculateHeroModifierBudget(snapshot, draft = null, originalDraft = null) {
    const baseHero = Number(snapshot?.heroActiveModifierCount ?? 0);
    const capacity = Number(snapshot?.heroModifierCapacity ?? heroModCapacity);
    const live = Boolean(snapshot?.heroActiveModifierCountLive);
    const passiveBase = Number(snapshot?.heroPassiveRuneModCount ?? 0);
    const passiveCap = Number(snapshot?.heroPassiveRuneCapacity ?? heroPassiveRuneCap);

    const draftMods = draft ? countItemModifiers(draft) : 0;
    const origMods = originalDraft ? countItemModifiers(originalDraft) : 0;
    const isEquipped = Boolean(draft?.mode === 'edit' && originalDraft?._equipped);
    const delta = isEquipped ? (draftMods - origMods) : draftMods;
    const projected = Math.max(0, baseHero + (isEquipped ? delta : 0));

    const draftPassive = draft ? countItemPassiveRunes(draft) : 0;
    const origPassive = originalDraft ? countItemPassiveRunes(originalDraft) : 0;
    const passiveDelta = isEquipped ? (draftPassive - origPassive) : draftPassive;
    const projectedPassive = Math.max(0, passiveBase + (isEquipped ? passiveDelta : 0));

    const severity = projected >= capacity ? 'danger' : projected >= 78 ? 'high' : projected >= 68 ? 'warn' : 'ok';
    const passiveSeverity = projectedPassive > passiveCap ? 'danger' : projectedPassive >= passiveCap ? 'high' : projectedPassive >= 13 ? 'warn' : 'ok';

    return {
      current: baseHero,
      projected,
      delta,
      draftMods,
      capacity,
      live,
      severity,
      passiveCurrent: passiveBase,
      passiveProjected: projectedPassive,
      passiveDelta,
      draftPassive,
      passiveCapacity: passiveCap,
      passiveSeverity,
    };
  }

  function getEligibleRunes(itemGuid, draft = null, slotIndex = -1, { strict = true } = {}) {
    const item = getItemProfile(itemGuid);
    const cap = item?.capabilities || defaultCapabilities();
    const isBowgun = isBowgunItem(item);

    const usedBySlot = new Map();
    if (Array.isArray(draft?.runes)) {
      draft.runes.forEach((r, idx) => {
        const slot = Number.isInteger(r?.slot) ? r.slot : idx;
        if (slot === slotIndex) return;
        const rg = r?.runeGuid || r?.guid;
        if (rg && String(rg) !== '0') {
          usedBySlot.set(String(rg), slot);
        }
      });
    }

    const wc = item?.weaponClass ?? 0;
    const wcLbl = weaponClassLabels[String(wc)] || { zh: String(wc), en: String(wc) };

    return runeList.map((rune) => {
      const reasonsZh = [];
      const reasonsEn = [];
      let hardBlocked = false;

      if (!item) {
        hardBlocked = true;
        reasonsZh.push('请先选择装备');
        reasonsEn.push('Select an item first');
      } else if (!cap.canHaveRunes) {
        hardBlocked = true;
        reasonsZh.push('该部位不可镶嵌符文');
        reasonsEn.push('This item type cannot hold runes');
      } else if (isBowgun) {
        if (strict) hardBlocked = true;
        reasonsZh.push('弩机在当前版本无兼容符文（强行镶嵌可能导致动作异常）');
        reasonsEn.push('Bowgun has no compatible runes (forcing may glitch animations)');
      } else {
        const compatClasses = Array.isArray(rune.compatibleClasses) ? rune.compatibleClasses : [];
        if (compatClasses.length > 0 && !compatClasses.includes(wc)) {
          const sample = compatClasses
            .slice(0, 3)
            .map((c) => weaponClassLabels[String(c)]?.zh || String(c))
            .join('/');
          const suffix = compatClasses.length > 3 ? ` 等${compatClasses.length}类` : '';
          reasonsZh.push(`武器类型不兼容（当前${wcLbl.zh}，需 ${sample}${suffix}；跨类可能动作异常 #23）`);
          reasonsEn.push(`Incompatible weapon class (need ${compatClasses.join('/')}; cross-class may glitch anims #23)`);
        }
      }

      if (usedBySlot.has(rune.guid)) {
        const s = usedBySlot.get(rune.guid) + 1;
        reasonsZh.push(`已装备于符文槽 ${s}（原版不可重复）`);
        reasonsEn.push(`Already socketed in slot ${s} (no duplicates in Vanilla)`);
      }

      const compatible = strict ? (!hardBlocked && reasonsZh.length === 0) : !hardBlocked;
      return {
        rune,
        compatible,
        vanillaCompatible: !hardBlocked && reasonsZh.length === 0,
        blocked: hardBlocked,
        reasonsZh,
        reasonsEn,
      };
    });
  }

  function getEligibleAffixes(itemGuid, draft = null, slotIndex = -1, { adjustOnAdd = false, strict = true, includeRetired = false } = {}) {
    const item = getItemProfile(itemGuid);
    const cap = item?.capabilities || defaultCapabilities();
    const d = draft || { itemGuid, rarity: 1, level: 10, affixes: [], gems: [] };
    const rarity = clamp(d.rarity ?? 1, 0, 3);
    const budget = getSlotBudget(d, { strict });
    const groupOwners = collectGroupOwners(d, item, { skipAffixIdx: slotIndex });
    const simEnch = isItemSimEnchantable(item);

    const existingGuidSet = new Set();
    const existingExclGroups = new Set();
    let replacingDef = null;
    if (Array.isArray(d.affixes)) {
      d.affixes.forEach((a, idx) => {
        if (!a || !a.guid) return;
        const def = affixesMap[String(a.guid)] || null;
        if (idx === slotIndex) {
          replacingDef = def;
        } else {
          existingGuidSet.add(String(a.guid));
          if (def?.exclusiveGroup > 0) existingExclGroups.add(def.exclusiveGroup);
        }
      });
    }
    if (d.facet && d.facet.guid) {
      const fDef = affixesMap[String(d.facet.guid)];
      if (fDef?.exclusiveGroup > 0) existingExclGroups.add(fDef.exclusiveGroup);
    }

    const level = clamp(d.level ?? 10, 1, 40);
    const itemBit = item?.enchantableBit ?? 0;
    const adding = slotIndex < 0;
    const adjust = strict && adjustOnAdd && adding && cap.isEnchantable && !cap.isUnique && !d.fusionLinks;
    const occupied = Array.isArray(d.gems) ? d.gems.filter(Boolean).length : 0;
    const regularLimit = item?.cat === 'tool' ? Number(cap.maxNonPurple ?? toolEnchantmentsMax) : (meta.enchantmentsMax ?? 4);
    const replacingPurple = isPurpleEnchType(replacingDef?.enchType);
    const regular = budget.usedNonPurple - Number(replacingDef && !replacingPurple);
    const plagued = budget.usedPurple - Number(replacingPurple);

    return affixList.map((affix) => {
      const reasonsZh = [];
      const reasonsEn = [];
      const purple = isPurpleEnchType(affix.enchType);
      const dispLv = Math.min(10, Math.max(1, level));
      const isDead = Boolean(affix.deadStub);
      const activatesHere = !item || affixActivatesOn(affix, item);
      const exclConflict = Boolean(affix.exclusiveGroup > 0 && existingExclGroups.has(affix.exclusiveGroup));
      const dupHeroNoStack = existingGuidSet.has(affix.guid) && affix.hasHeroModifier !== false;

      if (!strict) {
        // Tier 2 Deep Free Mode: unlock all truly activating affixes while enforcing Tier 0 vanilla-activation guards
        const atHardCap = adding && (d.affixes?.length ?? 0) >= 6;
        const hardBlocked = !item || !simEnch || atHardCap || isDead || !activatesHere || exclConflict || dupHeroNoStack || (affix.retired && !includeRetired);
        if (!item || !simEnch) {
          reasonsZh.push('该装备引擎不可附魔（写入不会生效）');
          reasonsEn.push('Item is not enchantable in simulation');
        } else if (isDead) {
          reasonsZh.push('无效空词条（无任何引擎修饰器，原版永远不生效）');
          reasonsEn.push('Dead empty stub affix (no modifiers; never activates in vanilla)');
        } else if (!activatesHere) {
          reasonsZh.push('原版该部位不生效（此词条依赖武器/防具/耐久等部位属性）');
          reasonsEn.push('No-op on this item slot in unmodded vanilla');
        } else if (exclConflict) {
          reasonsZh.push('同件互斥组覆盖（会覆盖同装备已有词条导致失效）');
          reasonsEn.push('Same-item ExclusiveGroup overwrites existing modifier');
        } else if (dupHeroNoStack) {
          reasonsZh.push('同件重复不叠加（原版引擎同件重复角色词条不生效）');
          reasonsEn.push('Duplicate Hero modifiers on same item do not stack in vanilla');
        } else if (atHardCap) {
          reasonsZh.push('词条已达引擎硬上限 6 条（点选已有词条可替换）');
          reasonsEn.push('At engine hard cap of 6 affixes (select an affix to replace)');
        }
        if (affix.retired) {
          reasonsZh.push(includeRetired ? '提示：已退役职业词条' : '已退役职业词条（可勾选显示/启用）');
          reasonsEn.push(includeRetired ? 'Note: retired class trait' : 'Retired class trait');
        }
        if (existingGuidSet.has(affix.guid) && affix.hasHeroModifier === false) {
          reasonsZh.push('自由模式重复部位面板词条：被动面板数值可叠加');
          reasonsEn.push('Free mode duplicate item-stat affix: passive sheet stats sum');
        }
        if (activatesHere && (affix.allowedItemMask & itemBit) === 0 && itemBit > 0) {
          reasonsZh.push('跨部位角色词条（自由模式允许且原版生效）');
          reasonsEn.push('Cross-slot Hero modifier (allowed & activates in vanilla)');
        }
        if (affix.groupType > 0 && groupOwners.has(affix.groupType)) {
          const owner = groupOwners.get(affix.groupType);
          reasonsZh.push(`同组（${getGroupLabel(affix.groupType, 'zh')}）与「${owner.nameZh}」（自由模式允许）`);
          reasonsEn.push(`Same group (${getGroupLabel(affix.groupType, 'en')}) as "${owner.nameEn}" (allowed in Free mode)`);
        }

        return {
          affix,
          compatible: !hardBlocked,
          vanillaCompatible: !hardBlocked && reasonsZh.length === 0,
          blocked: hardBlocked,
          adjustment: null,
          reasonsZh,
          reasonsEn,
          formattedZh: formatAffixText(affix, dispLv, 0, 'zh', itemGuid),
          formattedEn: formatAffixText(affix, dispLv, 0, 'en', itemGuid),
        };
      }

      // Tier 1 Vanilla Rules
      const required = purple ? 2 : 1;
      const nextRarity = adjust && required <= cap.maxSafeForcedRarity ? Math.max(rarity, required) : rarity;
      const nextRegular = regular + Number(!purple);
      const socketLimit = Math.max(0, Math.min(meta.enchantedGemSlotsMax ?? 3, regularLimit - nextRegular));
      const nextSlots = adjust ? Math.min(budget.gemSlots, socketLimit) : budget.gemSlots;
      const overBudget = nextRegular + nextSlots > regularLimit;
      const overPurple = plagued + Number(purple) > 2;
      const unavailable = !cap.isEnchantable || isDead || !activatesHere || exclConflict || (adding && (d.affixes?.length ?? 0) >= 6) ||
        existingGuidSet.has(affix.guid) || affix.retired || affix.isFacet || affix.isGemOnly ||
        isInnateAffix(itemGuid, affix.guid);
      const blocked = unavailable || (cap.isUnique
        ? true
        : nextRarity < required || nextRarity > cap.maxSafeForcedRarity || overBudget || overPurple || nextSlots < occupied);

      if (!item || !cap.isEnchantable) {
        reasonsZh.push('该装备不可附魔');
        reasonsEn.push('Item cannot be enchanted');
      } else if (isDead) {
        reasonsZh.push('无效空词条（无任何引擎修饰器）');
        reasonsEn.push('Dead empty stub affix (no-op in engine)');
      } else if (!activatesHere) {
        reasonsZh.push('原版该部位不生效');
        reasonsEn.push('No-op on this item slot in unmodded vanilla');
      } else if (cap.isUnique) {
        reasonsZh.push('固有词条已锁定，切换到深度自由模式可编辑/添加词条');
        reasonsEn.push('Innate affixes are locked. Switch to Deep Free mode to edit or add affixes.');
      } else {
        if (affix.retired) {
          reasonsZh.push('该职业词条已退役');
          reasonsEn.push('Retired class trait');
        }
        if (affix.isFacet) {
          reasonsZh.push('切面特质请前往切面栏配置');
          reasonsEn.push('Facets belong in the Facet slot');
        }
        if (affix.isGemOnly) {
          reasonsZh.push('宝石专属词条，请通过宝石镶嵌获得（自由模式可直接添加）');
          reasonsEn.push('Gem-only modifier; socket a gem instead (direct add in Free mode)');
        }
        if ((affix.allowedItemMask & itemBit) === 0) {
          reasonsZh.push(`不适用于当前部位（${item.nameZh}）`);
          reasonsEn.push(`Not allowed on ${item.subType || item.cat}`);
        }
        if (nextRarity === 0) {
          reasonsZh.push(d.fusionLinks ? '已有融合链接，请先手动调整品质' : '普通装备需先提升品质才能添加词条');
          reasonsEn.push(d.fusionLinks ? 'Fusion links present. Change rarity manually first.' : 'Raise rarity before adding affixes');
        } else if (nextRarity === 1 && purple) {
          reasonsZh.push('魔法(蓝装)不可携带瘟疫增益/诅咒词条');
          reasonsEn.push('Magic gear cannot hold Plagued buff/curse affixes');
        } else if (affix.enchType === 3) {
          reasonsZh.push('独特词条在原版仅限独特装备');
          reasonsEn.push('Unique affixes are restricted to Unique gear in Vanilla');
        }

        if (existingGuidSet.has(affix.guid)) {
          reasonsZh.push('已存在相同词条（原版不可重复）');
          reasonsEn.push('Duplicate affix already present');
        }

        if (affix.groupType > 0 && groupOwners.has(affix.groupType)) {
          const owner = groupOwners.get(affix.groupType);
          const gLabelZh = getGroupLabel(affix.groupType, 'zh');
          const gLabelEn = getGroupLabel(affix.groupType, 'en');
          const srcZh = owner.kind === 'facet' ? '切面' : owner.kind === 'gem' ? '宝石' : '词条';
          const srcEn = owner.kind === 'facet' ? 'facet' : owner.kind === 'gem' ? 'gem' : 'affix';
          reasonsZh.push(`与${srcZh}「${owner.nameZh}」同组（${gLabelZh}）互斥`);
          reasonsEn.push(`Conflicts with ${srcEn} "${owner.nameEn}" (${gLabelEn})`);
        }

        if (nextRarity && overBudget) {
          reasonsZh.push(`常规词条+宝石槽已满（${budget.usedNonPurple}+${budget.gemSlots}/4）`);
          reasonsEn.push(`Regular affix + gem slots full (${budget.usedNonPurple}+${budget.gemSlots}/4)`);
        }
        if (nextRarity === 2 && overPurple) {
          reasonsZh.push('瘟疫增益/诅咒词条已满（2/2）');
          reasonsEn.push('Plagued buff/curse slots full (2/2)');
        }
        if (nextRarity && nextSlots < occupied) {
          reasonsZh.push('请先卸下多余宝石');
          reasonsEn.push('Remove excess gems first');
        }
      }

      return {
        affix,
        compatible: !blocked && reasonsZh.length === 0,
        vanillaCompatible: !blocked && reasonsZh.length === 0,
        blocked,
        adjustment: !blocked && (rarity !== nextRarity || budget.gemSlots !== nextSlots)
          ? { rarity: nextRarity, slots: nextSlots } : null,
        reasonsZh,
        reasonsEn,
        formattedZh: formatAffixText(affix, dispLv, 0, 'zh', itemGuid),
        formattedEn: formatAffixText(affix, dispLv, 0, 'en', itemGuid),
      };
    });
  }

  function getEligibleFacets(itemGuid, draft = null, { strict = true } = {}) {
    const item = getItemProfile(itemGuid);
    const cap = item?.capabilities || defaultCapabilities();
    const d = draft || { itemGuid, rarity: 1, level: 10, affixes: [], gems: [] };
    const groupOwners = collectGroupOwners(d, item, { skipFacet: true });
    const itemBit = item?.enchantableBit ?? 0;
    const dispLv = Math.min(10, Math.max(1, clamp(d.level ?? 10, 1, 40)));
    const simEnch = isItemSimEnchantable(item);

    return facetList.map((affix) => {
      const reasonsZh = [];
      const reasonsEn = [];
      let hardBlocked = false;

      if (!item || !simEnch || item.cat === 'tool') {
        hardBlocked = true;
        reasonsZh.push('该装备不可设置切面');
        reasonsEn.push('Item cannot have a facet');
      } else if (affix.deadStub) {
        hardBlocked = true;
        reasonsZh.push('无效空词条');
        reasonsEn.push('Dead empty stub');
      } else if (!affixActivatesOn(affix, item)) {
        hardBlocked = true;
        reasonsZh.push('原版该部位不生效（此切面仅适用于特定武器/防具/盾牌）');
        reasonsEn.push('No-op on this item slot in unmodded vanilla');
      } else if (strict && cap.isUnique) {
        hardBlocked = true;
        reasonsZh.push('原版规则：独特装备不支持自定义切面（深度自由模式可解锁）');
        reasonsEn.push('Vanilla: Unique items do not accept custom facets (Free mode unlocks)');
      } else {
        if ((affix.allowedItemMask & itemBit) === 0) {
          reasonsZh.push(`不适用于当前部位（${item.nameZh}）`);
          reasonsEn.push(`Not allowed on ${item.subType || item.cat}`);
        }
        if (affix.groupType > 0 && groupOwners.has(affix.groupType)) {
          const owner = groupOwners.get(affix.groupType);
          const gLabelZh = getGroupLabel(affix.groupType, 'zh');
          const gLabelEn = getGroupLabel(affix.groupType, 'en');
          const srcZh = owner.kind === 'gem' ? '宝石' : '词条';
          const srcEn = owner.kind === 'gem' ? 'gem' : 'affix';
          reasonsZh.push(`与${srcZh}「${owner.nameZh}」同组（${gLabelZh}）互斥`);
          reasonsEn.push(`Conflicts with ${srcEn} "${owner.nameEn}" (${gLabelEn})`);
        }
      }

      return {
        affix,
        compatible: strict ? (!hardBlocked && reasonsZh.length === 0) : !hardBlocked,
        vanillaCompatible: !hardBlocked && reasonsZh.length === 0,
        blocked: hardBlocked,
        reasonsZh,
        reasonsEn,
        formattedZh: formatAffixText(affix, dispLv, 0, 'zh', itemGuid),
        formattedEn: formatAffixText(affix, dispLv, 0, 'en', itemGuid),
      };
    });
  }

  function getEligibleGems(itemGuid, draft = null, socketIndex = -1, { strict = true } = {}) {
    const item = getItemProfile(itemGuid);
    const d = draft || { itemGuid, rarity: 0, gems: [] };
    const budget = getSlotBudget(d, { strict });
    const groupOwners = collectGroupOwners(d, item, { skipGemIdx: socketIndex });

    const existingGemGuids = new Set();
    let existingFamilyMask = 0;
    let replacingExisting = false;
    if (Array.isArray(d.gems)) {
      d.gems.forEach((g, idx) => {
        if (!g) return;
        const gg = g.gemGuid || g.guid;
        if (!gg || String(gg) === '0') return;
        if (idx === socketIndex) {
          replacingExisting = true;
          return;
        }
        const def = gemsMap[String(gg)];
        if (def) {
          existingGemGuids.add(def.guid);
          existingFamilyMask |= def.familyFlags || 0;
        }
      });
    }

    return gemList.map((gem) => {
      const resolvedEnch = resolveGemEnchantment(gem, item);
      const reasonsZh = [];
      const reasonsEn = [];
      let hardBlocked = false;

      if (!item || !budget.canHaveSockets) {
        hardBlocked = true;
        reasonsZh.push(
          item?.cat === 'ring'
            ? (item.isUnique ? '独特戒指在非白品质不支持宝石槽（0孔）' : '原版戒指不支持宝石槽（切换深度自由模式可开 1–4 孔）')
            : item?.subType === 'quiver'
            ? '原版箭袋不支持宝石槽（切换深度自由模式可开 1–4 孔）'
            : '该装备不支持宝石镶嵌'
        );
        reasonsEn.push(
          item?.cat === 'ring'
            ? (item.isUnique ? 'Unique rings have 0 gem sockets at non-Common rarity' : 'Rings have 0 sockets in Vanilla (Free mode unlocks 1–4)')
            : item?.subType === 'quiver'
            ? 'Quivers have 0 sockets in Vanilla (Free mode unlocks 1–4)'
            : 'Item cannot hold gems'
        );
      } else {
        if (socketIndex >= 0 && socketIndex >= budget.gemSlots) {
          hardBlocked = true;
          reasonsZh.push(`槽位 ${socketIndex + 1} 未解锁（当前宝石槽 ${budget.gemSlots}）`);
          reasonsEn.push(`Socket ${socketIndex + 1} is locked (${budget.gemSlots} unlocked)`);
        } else if (socketIndex < 0 && !replacingExisting && budget.usedGems >= budget.gemSlots) {
          hardBlocked = true;
          reasonsZh.push(`宝石槽已满（${budget.usedGems}/${budget.gemSlots}）`);
          reasonsEn.push(`All unlocked gem sockets are full (${budget.usedGems}/${budget.gemSlots})`);
        }

        if (existingGemGuids.has(gem.guid)) {
          reasonsZh.push('已镶嵌相同宝石（原版不可重复）');
          reasonsEn.push('Duplicate gem already socketed');
        } else if ((existingFamilyMask & (gem.familyFlags || 0)) !== 0) {
          reasonsZh.push(`与已镶嵌的同系宝石（${gem.familyName}）冲突`);
          reasonsEn.push(`Overlaps gem family (${gem.familyName}) with another socketed gem`);
        }

        const gt = resolvedEnch?.groupType || gem.groupType || 0;
        if (gt > 0 && groupOwners.has(gt)) {
          const owner = groupOwners.get(gt);
          const gLabelZh = getGroupLabel(gt, 'zh');
          const gLabelEn = getGroupLabel(gt, 'en');
          const srcZh = owner.kind === 'facet' ? '切面' : owner.kind === 'gem' ? '宝石' : '词条';
          const srcEn = owner.kind === 'facet' ? 'facet' : owner.kind === 'gem' ? 'gem' : 'affix';
          reasonsZh.push(`与${srcZh}「${owner.nameZh}」同组（${gLabelZh}）互斥`);
          reasonsEn.push(`Conflicts with ${srcEn} "${owner.nameEn}" (${gLabelEn})`);
        }
      }

      return {
        gem,
        resolvedEnch,
        nativeLevel: getGemNativeLevel(gem),
        compatible: strict ? (!hardBlocked && reasonsZh.length === 0) : !hardBlocked,
        vanillaCompatible: !hardBlocked && reasonsZh.length === 0,
        blocked: hardBlocked,
        reasonsZh,
        reasonsEn,
      };
    });
  }

  function getActiveFusionBonuses(draft, { strict = true } = {}) {
    const budget = getSlotBudget(draft, { strict });
    const links = budget.fusionLinks;
    if (links === 0) return [];

    const gems = Array.isArray(draft?.gems) ? draft.gems : [];
    const results = [];

    for (let linkIdx = 0; linkIdx < links; linkIdx++) {
      const slotA = linkIdx * 2;
      const slotB = slotA + 1;
      if (slotB >= budget.gemSlots) break;

      const gA = gems[slotA] ? gemsMap[String(gems[slotA].gemGuid || gems[slotA].guid)] : null;
      const gB = gems[slotB] ? gemsMap[String(gems[slotB].gemGuid || gems[slotB].guid)] : null;
      if (!gA || !gB) continue;

      const fA = gA.familyFlags || 0;
      const fB = gB.familyFlags || 0;

      for (const recipe of fusionRecipes) {
        const hitDirect = (fA & recipe.familyMaskA) !== 0 && (fB & recipe.familyMaskB) !== 0;
        const hitSwap = (fA & recipe.familyMaskB) !== 0 && (fB & recipe.familyMaskA) !== 0;
        if (hitDirect || hitSwap) {
          // Build 37081 GetGemFusionInfo @ 0x0840DF0: exact FP mean of paired gems'
          // DropLevel-derived EnchantmentLevel ((DropLevel + 1) / 4: Chipped=0, Mottled=5, Clear=10),
          // independent of per-gem Enchantment.Level edits.
          const meanLv = (getGemNativeLevel(gA) + getGemNativeLevel(gB)) * 0.5;
          const prefix = recipe.valueCurve?.k?.length ? '≈ ' : '';
          const fakeAffix = {
            templateZh: recipe.templateZh,
            templateEn: recipe.templateEn,
            valueCurve: recipe.valueCurve,
            isFacet: true,
            twoHandedDoubleScaling: false,
          };
          results.push({
            linkIndex: linkIdx,
            slotA,
            slotB,
            gemA: gA,
            gemB: gB,
            fusionLevel: meanLv,
            recipe,
            formattedZh: prefix + formatAffixText(fakeAffix, meanLv, 0, 'zh'),
            formattedEn: prefix + formatAffixText(fakeAffix, meanLv, 0, 'en'),
          });
          break;
        }
      }
    }
    return results;
  }

  function validateDraft(
    draft,
    {
      strict = true,
      original = null,
      heroActiveMods = 0,
      heroPassiveRunes = 0,
      isEquippedWeaponTransform = false,
    } = {}
  ) {
    const rawLevelInput = draft?.level != null ? Number(draft.level) : null;
    const rawCreationLevelInput = draft?.creationLevel != null ? Number(draft.creationLevel) : null;
    const rawRarityInput = draft?.rarity != null ? Number(draft.rarity) : null;
    const rawGemSlotsInput = draft?.potentialGemSlots != null ? Math.floor(Number(draft.potentialGemSlots)) : null;
    const rawExtraSlotsInput = draft?.extraGemSlots != null ? Math.floor(Number(draft.extraGemSlots)) : null;
    const rawFusionInput = draft?.fusionLinks != null ? Math.floor(Number(draft.fusionLinks)) : null;
    const d = cloneDraft(draft);
    const item = getItemProfile(d.itemGuid);
    const budget = getSlotBudget(d, { strict });
    const hardErrors = [];
    const ruleWarnings = [];

    const addHard = (zh, en, code = 'hard') => {
      hardErrors.push({ code, zh, en, tier: 0 });
    };
    const addVanilla = (zh, en, code = 'vanilla') => {
      if (strict) hardErrors.push({ code, zh, en, tier: 1 });
    };
    const addWarn = (zh, en, code = 'warn') => {
      ruleWarnings.push({ code, zh, en, tier: 2 });
    };

    if (!item) {
      addHard('未找到对应装备 GUID', 'Unknown item GUID', 'unknown_item');
      return { valid: false, hardErrors, ruleWarnings, budget };
    }

    const cap = item.capabilities || defaultCapabilities();
    const simEnch = isItemSimEnchantable(item);

    // ===== TIER 0: HARD ENGINE CRASH GUARDS (ALWAYS ENFORCED) =====
    if (
      (rawLevelInput != null && (!Number.isFinite(rawLevelInput) || rawLevelInput < 1 || rawLevelInput > 40)) ||
      (rawCreationLevelInput != null && (!Number.isFinite(rawCreationLevelInput) || rawCreationLevelInput < 1 || rawCreationLevelInput > 40)) ||
      (rawRarityInput != null && (!Number.isFinite(rawRarityInput) || rawRarityInput < 0 || rawRarityInput > 3)) ||
      (rawExtraSlotsInput != null && (!Number.isFinite(rawExtraSlotsInput) || rawExtraSlotsInput < 0 || rawExtraSlotsInput > 3))
    ) {
      addHard('等级、品质或额外槽位超出引擎范围', 'Level, rarity, or extra sockets out of engine bounds', 'invalid_base_range');
    }

    if (isEquippedWeaponTransform) {
      addHard(
        '不可原地替换当前已装备武器（请先卸下至背包，防止动作与模型异常 #23）',
        'Cannot transform a currently equipped weapon in-place (unequip first to prevent #23 animation/view crash)',
        'equipped_weapon_transform'
      );
    }

    // Affix span bound <= 6, valid GUIDs, & Tier 0 Unmodded Vanilla Activation Guards (#29)
    const rawAffixes = Array.isArray(draft?.affixes) ? draft.affixes.filter((a) => a && a.guid && String(a.guid) !== '0') : [];
    if (rawAffixes.length > 6) {
      addHard('词条总数不能超过引擎硬上限 6 条', 'Maximum of 6 affixes (engine hard cap)', 'affix_limit');
    }
    if (!simEnch && rawAffixes.length > 0) {
      addHard('该装备在引擎中不可附魔（写入词条不会生效）', 'Item is not enchantable in simulation', 'not_enchantable');
    }
    const hardSeenExclGroups = new Set();
    const hardSeenHeroGuids = new Set();
    if (d.facet) {
      const fDef = affixesMap[d.facet.guid];
      if (!fDef) {
        addHard('无效的切面 GUID', 'Invalid facet GUID', 'facet_invalid');
      } else {
        if (fDef.deadStub) {
          addHard(`无效空词条：「${fDef.nameZh}」`, `Dead empty stub: "${fDef.nameEn}"`, 'vanilla_dead_stub');
        } else if (!affixActivatesOn(fDef, item)) {
          addHard(`原版无Mod下切面「${fDef.nameZh}」在该部位不生效`, `Facet "${fDef.nameEn}" is a no-op on this item slot in unmodded vanilla`, 'vanilla_slot_noop');
        }
        if (fDef.exclusiveGroup > 0) hardSeenExclGroups.add(fDef.exclusiveGroup);
      }
    }
    for (const a of rawAffixes) {
      const def = affixesMap[String(a.guid)];
      if (!def) {
        addHard(`无效词条 GUID: ${a.guid}`, `Invalid affix GUID: ${a.guid}`, 'invalid_affix_guid');
        break;
      }
      if (def.deadStub) {
        addHard(`无效空词条：「${def.nameZh}」（无修饰器，原版永不生效）`, `Dead empty stub: "${def.nameEn}" (no-op in vanilla)`, 'vanilla_dead_stub');
      } else if (!affixActivatesOn(def, item)) {
        addHard(`原版无Mod下词条「${def.nameZh}」在该部位不生效`, `Affix "${def.nameEn}" is a no-op on this item slot in unmodded vanilla`, 'vanilla_slot_noop');
      }
      if (def.exclusiveGroup > 0) {
        if (hardSeenExclGroups.has(def.exclusiveGroup)) {
          addHard(`同件互斥组覆盖：「${def.nameZh}」会覆盖已有词条导致失效`, `Same-item ExclusiveGroup collision: "${def.nameEn}" overwrites existing modifier`, 'vanilla_exclusive_group');
        }
        hardSeenExclGroups.add(def.exclusiveGroup);
      }
      if (def.hasHeroModifier !== false) {
        if (hardSeenHeroGuids.has(def.guid)) {
          addHard(`原版引擎同件重复角色词条不叠加：「${def.nameZh}」`, `Duplicate Hero modifier on same item does not stack in vanilla: "${def.nameEn}"`, 'vanilla_dup_no_stack');
        }
        hardSeenHeroGuids.add(def.guid);
      }
    }

    // Socket & gem span bounds (0..4) & valid GUIDs
    const hardMaxSock = budget.hardMaxSockets;
    if ((d.gems.some(Boolean) || (rawGemSlotsInput != null && rawGemSlotsInput > 0)) && !budget.canHaveGems) {
      addHard('该装备在引擎中不支持宝石镶嵌', 'Item cannot hold gems in engine', 'gem_unsupported');
    } else if (!budget.isUnique && rawGemSlotsInput != null && (rawGemSlotsInput < 0 || rawGemSlotsInput > 4)) {
      addHard('宝石槽位超出引擎硬上限 4', 'Gem sockets exceed engine hard cap (4)', 'socket_limit');
    } else if (budget.isUnique && budget.isRing && d.rarity !== 0 && d.gems.some(Boolean)) {
      addHard('独特戒指在非普通品质下引擎孔位为 0', 'Unique rings have 0 engine sockets at non-Common rarity', 'gem_unsupported');
    }

    const rawGems = Array.isArray(draft?.gems) ? draft.gems.filter((g) => g && (g.gemGuid || g.guid) && String(g.gemGuid || g.guid) !== '0') : [];
    for (const g of rawGems) {
      const gg = String(g.gemGuid || g.guid);
      const gm = gemsMap[gg];
      if (!gm) {
        addHard(`无效宝石 GUID: ${gg}`, `Invalid gem GUID: ${gg}`, 'invalid_gem_guid');
        break;
      }
      if (g.enchGuid && String(g.enchGuid) !== '0' && !affixesMap[String(g.enchGuid)]) {
        addHard(`无效宝石词条 GUID: ${g.enchGuid}`, `Invalid gem enchantment GUID: ${g.enchGuid}`, 'invalid_gem_guid');
        break;
      }
      const nativeLv = getGemNativeLevel(gm);
      if (g.level !== undefined && g.level !== null) {
        const glv = Number(g.level);
        if (!Number.isFinite(glv) || glv < 0 || glv > 10) {
          addHard('宝石等级须在 0..10 之间', 'Gem level must be 0..10', 'invalid_gem_tier');
          break;
        }
        if (Math.trunc(glv) !== nativeLv) {
          addHard(
            `宝石「${gm.nameZh}」原生等级为 T${nativeLv}（重读档会重置非原生等级，请直接切换宝石品阶：碎裂T0/斑驳T5/纯净T10）`,
            `Gem "${gm.nameEn}" native level is T${nativeLv} (non-native levels reset on save reload; switch gem tier instead)`,
            'gem_level_not_persistent'
          );
          break;
        }
      }
      if (g.exaltStacks !== undefined && g.exaltStacks !== null) {
        const gex = Number(g.exaltStacks);
        if (!Number.isFinite(gex) || gex < 0 || gex > 3) {
          addHard('宝石升华阶数须在 0..3 之间', 'Gem exalt stacks must be 0..3', 'invalid_gem_tier');
          break;
        }
      }
    }

    const activeGems = getActiveGemEntries(d, item);
    if (activeGems.length > hardMaxSock) {
      addHard(
        `已镶嵌宝石数（${activeGems.length}）超过引擎硬上限（${hardMaxSock}）`,
        `Socketed gems (${activeGems.length}) exceed engine limit (${hardMaxSock})`,
        'gem_over_slots'
      );
    } else if (budget.canHaveSockets && activeGems.length > budget.gemSlots) {
      addHard(
        `已镶嵌宝石数（${activeGems.length}）超过解锁孔数（${budget.gemSlots}）`,
        `Socketed gems (${activeGems.length}) exceed unlocked sockets (${budget.gemSlots})`,
        'gem_over_slots'
      );
    }

    // Fusion link hard bounds (0..2 and gemSlots >= links*2)
    const effectiveLinks = rawFusionInput != null && Number.isFinite(rawFusionInput) ? rawFusionInput : d.fusionLinks;
    if (!cap.isUnique && effectiveLinks > 0) {
      if (effectiveLinks > 2) {
        addHard('融合链接上限为 2', 'Maximum Fusion Links is 2', 'fusion_max');
      } else if (!budget.usesPotential) {
        addHard('该装备不支持融合链接', 'Item cannot have Fusion Links', 'fusion_unsupported');
      } else {
        const effectiveSlots = rawGemSlotsInput != null ? clamp(rawGemSlotsInput, 0, 4) : budget.gemSlots;
        if (effectiveSlots < effectiveLinks * 2) {
          addHard(
            `融合链接需要至少 ${effectiveLinks * 2} 个宝石槽（当前 ${effectiveSlots}）`,
            `Fusion Links require at least ${effectiveLinks * 2} gem sockets (current ${effectiveSlots})`,
            'fusion_sockets'
          );
        }
      }
    }

    // Rune valid GUIDs, slot bounds 0..7, and <= 16 passive-modifier rune hard cap (#23)
    let itemPassiveRunes = 0;
    for (const r of d.runes) {
      if (r.slot < 0 || r.slot > 7) {
        addHard(`符文槽位索引越界: ${r.slot}`, `Rune slot index out of range (0..7): ${r.slot}`, 'rune_slot_bounds');
        continue;
      }
      if (!r.runeGuid || r.runeGuid === '0') continue;
      const rn = runesMap[r.runeGuid];
      if (!rn) {
        addHard(`未知符文 GUID: ${r.runeGuid}`, `Unknown rune GUID: ${r.runeGuid}`, 'rune_unknown');
        continue;
      }
      if (!cap.canHaveRunes) {
        addHard('该部位不可镶嵌符文', 'Item cannot hold runes', 'rune_unsupported');
        continue;
      }
      if (rn.hasEquippedModifier) itemPassiveRunes++;
    }
    const origPassive = original ? countItemPassiveRunes(original) : 0;
    const totalPassiveRunes = Math.max(itemPassiveRunes, heroPassiveRunes + Math.max(0, itemPassiveRunes - origPassive));
    if (totalPassiveRunes > heroPassiveRuneCap) {
      addHard(
        `被动修饰符文总数（${totalPassiveRunes}）超过引擎硬上限 ${heroPassiveRuneCap}（超出将崩溃 #23）`,
        `Passive-modifier runes (${totalPassiveRunes}) exceed engine hard cap ${heroPassiveRuneCap} (crashes game #23)`,
        'passive_rune_cap'
      );
    }

    // ===== TIER 1: VANILLA OPEN BETA RULES (strict = true ONLY) =====
    if (strict && isItemUpgradeable(item)) {
      const normalCap = Number(cap.normalMaxLevel ?? normalMaxItemLevel);
      if (d.level > normalCap) {
        addVanilla(
          `原版 Open Beta 最高强化等级为 ${normalCap}（当前 Lv.${d.level}；切换深度自由可设 35–40）`,
          `Vanilla Open Beta max upgrade level is ${normalCap} (current Lv.${d.level}; Free mode allows 35–40)`,
          'vanilla_level_cap'
        );
      }
    }
    const allowedRars = getAllowedRarities(d.itemGuid, d.mode === 'edit' ? original?.rarity ?? d.rarity : null, { strict });
    const rEntry = allowedRars[d.rarity];
    if (!rEntry || !rEntry.allowed) {
      addVanilla(rEntry?.reasonsZh[0] || '非法稀有度', rEntry?.reasonsEn[0] || 'Invalid rarity', 'rarity_cap');
    }

    if (!cap.isUnique && effectiveLinks > 0 && strict) {
      if (d.rarity !== 0) {
        addVanilla('原版仅普通(白装)可手动添加融合链接', 'Vanilla: Only Common (White) items can add Fusion Links manually', 'fusion_non_white');
      } else if (!cap.canAddFusionLinks) {
        addVanilla('该装备原版不支持融合链接', 'Item cannot have Fusion Links in Vanilla', 'fusion_unsupported');
      }
    }

    if (strict && !budget.canHaveSockets && (rawGems.length > 0 || (rawGemSlotsInput != null && rawGemSlotsInput > 0))) {
      addVanilla('原版规则下该装备不支持宝石槽（深度自由模式可解锁）', 'Item has 0 sockets in Vanilla (Free mode unlocks)', 'gem_unsupported');
    }

    const expected = original?.affixes || [];
    const sameFixedIds = cap.isUnique && expected.length === d.affixes.length &&
      expected.every((a, i) => a.guid === d.affixes[i]?.guid);
    if (strict && cap.isUnique && !sameFixedIds) {
      const missingInnate = (from, to) => from.some((a) => a && isInnateAffix(d.itemGuid, a.guid) && !to.some((b) => b?.guid === a.guid));
      if (missingInnate(expected, d.affixes)) {
        addVanilla('原版规则不可删除或替换固有词条', 'Vanilla: Cannot remove or replace innate affixes', 'innate_missing');
      } else if (original && missingInnate(d.affixes, expected)) {
        addVanilla('原版规则不可添加固有词条', 'Vanilla: Cannot add innate affixes', 'innate_added');
      } else if (original || d.affixes.some((a) => a && !isInnateAffix(d.itemGuid, a.guid))) {
        addVanilla('原版规则下请切到深度自由模式编辑独特词条', 'Switch to Deep Free mode to edit Unique affixes', 'fixed_affix');
      }
    }

    if (!cap.isUnique && (d.rarity === 1 || d.rarity === 2)) {
      const vanillaRegularCap = item.cat === 'tool' ? Number(cap.maxNonPurple ?? toolEnchantmentsMax) : 4;
      if (budget.gemSlots > 3 || (rawGemSlotsInput != null && rawGemSlotsInput > 3)) {
        addVanilla('原版魔法/瘟疫装备宝石槽上限为 3', 'Vanilla Magic/Plagued items allow at most 3 gem sockets', 'gem_max_enchanted');
      }
      if (budget.usedNonPurple + budget.gemSlots > vanillaRegularCap) {
        addVanilla(
          item.cat === 'tool'
            ? `原版采集工具常规词条上限为 ${vanillaRegularCap}（当前 ${budget.usedNonPurple}）`
            : `原版常规词条(${budget.usedNonPurple}) + 宝石槽(${budget.gemSlots}) 超出上限 ${vanillaRegularCap}`,
          item.cat === 'tool'
            ? `Vanilla gathering tools allow at most ${vanillaRegularCap} regular affixes (current ${budget.usedNonPurple})`
            : `Vanilla regular affixes (${budget.usedNonPurple}) + gem slots (${budget.gemSlots}) exceed max ${vanillaRegularCap}`,
          'budget_over_4'
        );
      }
      if (d.rarity === 1 && budget.usedPurple > 0) {
        addVanilla('原版魔法(蓝装)不可包含瘟疫增益/诅咒词条', 'Vanilla Magic items cannot have Plagued buff/curse affixes', 'blue_purple_affix');
      }
      if (d.rarity === 2 && budget.usedPurple > 2) {
        addVanilla(`原版瘟疫增益/诅咒词条超出上限 2（当前 ${budget.usedPurple}）`, `Vanilla Plagued affixes exceed max 2 (${budget.usedPurple})`, 'purple_over_2');
      }
    }
    if (!cap.isUnique && d.rarity === 0 && d.affixes.some(Boolean)) {
      addVanilla('原版普通(白装)不可附加常规词条', 'Vanilla Common items cannot hold regular affixes', 'white_affixes');
    }

    const seenGroups = new Map();
    if (d.facet) {
      const fDef = affixesMap[d.facet.guid];
      if (fDef) {
        if (!fDef.isFacet) {
          addVanilla('所选刻面并非标准切面词条', 'Selected facet is not a standard facet', 'facet_invalid');
        }
        if (cap.isUnique) {
          addVanilla('原版规则：独特装备不支持自定义切面', 'Vanilla: Unique items do not accept custom facets', 'facet_unique');
        }
        if ((fDef.allowedItemMask & item.enchantableBit) === 0) {
          addVanilla(`切面「${fDef.nameZh}」不适用于该部位`, `Facet "${fDef.nameEn}" is not allowed on this slot`, 'facet_mask');
        }
        if (fDef.groupType > 0) {
          seenGroups.set(fDef.groupType, { kind: 'facet', labelZh: fDef.nameZh, labelEn: fDef.nameEn });
        }
      }
    }

    const seenAffixGuids = new Set();
    const seenExclGroups = new Set();
    let hasDupAffix = false;
    let hasExclGroupDup = false;
    for (const { def } of getActiveAffixEntries(d)) {
      if (def.retired) {
        addVanilla('该装备包含已退役职业词条', 'Gear contains a retired class trait', 'affix_retired');
      }
      if (seenAffixGuids.has(def.guid)) {
        hasDupAffix = true;
        addVanilla(`词条重复：「${def.nameZh}」`, `Duplicate affix: "${def.nameEn}"`, 'affix_dup');
      }
      seenAffixGuids.add(def.guid);
      if (def.exclusiveGroup > 0) {
        if (seenExclGroups.has(def.exclusiveGroup)) hasExclGroupDup = true;
        seenExclGroups.add(def.exclusiveGroup);
      }
      if (!sameFixedIds && !(cap.isUnique && isInnateAffix(item.guid, def.guid)) && (def.allowedItemMask & item.enchantableBit) === 0) {
        addVanilla(`词条「${def.nameZh}」不适用于该部位`, `Affix "${def.nameEn}" is not allowed on this slot`, 'affix_mask');
      }
      if (def.groupType > 0) {
        if (!sameFixedIds && seenGroups.has(def.groupType)) {
          const prev = seenGroups.get(def.groupType);
          addVanilla(
            `互斥组冲突（${getGroupLabel(def.groupType, 'zh')}）：「${def.nameZh}」与「${prev.labelZh}」`,
            `Group conflict (${getGroupLabel(def.groupType, 'en')}): "${def.nameEn}" vs "${prev.labelEn}"`,
            'group_conflict'
          );
        } else {
          seenGroups.set(def.groupType, { kind: 'affix', labelZh: def.nameZh, labelEn: def.nameEn });
        }
      }
    }

    const seenGemGuids = new Set();
    let seenFamMask = 0;
    for (const { g, gem, resolvedEnch, defaultEnch } of activeGems) {
      if (g.enchGuid && String(g.enchGuid) !== '0' && defaultEnch && String(g.enchGuid) !== String(defaultEnch.guid)) {
        addVanilla('原版规则不允许替换宝石默认词条', 'Vanilla does not allow custom gem enchantments', 'gem_custom_ench');
      }
      if (seenGemGuids.has(gem.guid)) {
        addVanilla(`宝石重复：「${gem.nameZh}」`, `Duplicate gem: "${gem.nameEn}"`, 'gem_dup');
      }
      seenGemGuids.add(gem.guid);
      if ((seenFamMask & gem.familyFlags) !== 0) {
        addVanilla(`同系宝石冲突：「${gem.nameZh}」（${gem.familyName}）`, `Overlapping gem family: ${gem.familyName}`, 'gem_family');
      }
      seenFamMask |= gem.familyFlags;
      const gt = resolvedEnch?.groupType || gem.groupType || 0;
      if (gt > 0) {
        if (seenGroups.has(gt)) {
          const prev = seenGroups.get(gt);
          addVanilla(
            `宝石与已有词条互斥（${getGroupLabel(gt, 'zh')}）：「${gem.nameZh}」vs「${prev.labelZh}」`,
            `Gem group conflict (${getGroupLabel(gt, 'en')}): "${gem.nameEn}" vs "${prev.labelEn}"`,
            'gem_group_conflict'
          );
        } else {
          seenGroups.set(gt, { kind: 'gem', labelZh: gem.nameZh, labelEn: gem.nameEn });
        }
      }
    }

    const seenRunes = new Set();
    const isBowgun = isBowgunItem(item);
    let hasCrossClassRune = false;
    let hasHigh1hRune = false;
    const is1H = item.maxRuneSlots === 4 || item.handedness === '1H' || item.handType === 1;
    for (const r of d.runes) {
      if (!r.runeGuid || r.runeGuid === '0') continue;
      const rn = runesMap[r.runeGuid];
      if (!rn) continue;
      if (isBowgun) {
        hasCrossClassRune = true;
        addVanilla(`弩机原版不可镶嵌符文「${rn.nameZh}」`, `Bowgun cannot hold rune "${rn.nameEn}" in Vanilla`, 'rune_bowgun');
      }
      if (seenRunes.has(rn.guid)) {
        addVanilla(`符文重复：「${rn.nameZh}」`, `Duplicate rune: "${rn.nameEn}"`, 'rune_dup');
      }
      seenRunes.add(rn.guid);
      if (rn.compatibleClasses.length > 0 && !rn.compatibleClasses.includes(item.weaponClass)) {
        hasCrossClassRune = true;
        addVanilla(
          `符文「${rn.nameZh}」与当前武器类型不兼容`,
          `Rune "${rn.nameEn}" is incompatible with this weapon class`,
          'rune_class'
        );
      }
      if (is1H && r.slot >= 4) hasHigh1hRune = true;
    }

    // ===== NON-BLOCKING HAZARD & MECHANIC WARNINGS (BOTH MODES) =====
    if (!cap.isUnique && budget.usedNonPurple + budget.gemSlots > 4) {
      addWarn(
        '注意：普通词条 + 宝石孔 > 4（#19）。请勿在游戏内 NPC / 余烬处降回白装（会触发游戏断言崩溃），如需还原请用修改器操作。',
        'Warning (#19): regular affixes + sockets > 4. Do NOT convert back to White at an in-game NPC/Ember (assert crash); revert via Trainer.',
        'npc_white_downgrade_trap'
      );
    }
    if (!strict && !cap.isUnique && d.rarity === 3) {
      addWarn(
        '提示：非独特装备设为金色品质后，在引擎中仍按潜能装备（CanUsePotential=true）计算 0–4 宝石孔。',
        'Note: non-Unique gear set to Gold keeps CanUsePotential=true (0–4 potential gem sockets).',
        'non_unique_gold_note'
      );
    }
    if (!strict && (hasDupAffix || hasExclGroupDup)) {
      addWarn(
        '提示：同装备重复词条或同 ExclusiveGroup 可正常写入（被动面板数值叠加，触发类效果受 MaxStacks=1 限制）。',
        'Note: duplicate affixes / ExclusiveGroup are safe (passive sheet stats sum; combat triggers cap at MaxStacks=1).',
        'duplicate_affix_note'
      );
    }
    if (!strict && hasCrossClassRune) {
      addWarn(
        '警告（#23）：跨武器职业符文可能导致挥砍/施法动作异常，请实机测试动作表现。',
        'Warning (#23): cross-WeaponClass rune may cause broken animations or attacks.',
        'rune_anim_risk'
      );
    }
    if (hasHigh1hRune) {
      addWarn(
        '提示：单手武器槽位 5–8 已写入，但游戏内单手技能 HUD 可能仅显示前 4 槽。',
        'Note: slots 5–8 on 1H weapons are saved, but in-game 1H HUD may only display slots 1–4.',
        '1h_rune_hud_hint'
      );
    }
    if (heroActiveMods >= heroModCapacity) {
      addWarn(
        `警告（#24）：角色全身活跃效果已达 ${heroActiveMods} / ${heroModCapacity} 上限，第 ${heroModCapacity + 1} 条起将被引擎静默忽略！`,
        `Alert (#24): hero active modifiers at ${heroActiveMods} / ${heroModCapacity} cap; ${heroModCapacity + 1}+ will be dropped!`,
        'hero_mod_cap_reached'
      );
    } else if (heroActiveMods >= 68) {
      addWarn(
        `提示（#24）：角色全身活跃效果已达 ${heroActiveMods} / ${heroModCapacity}，接近引擎上限。`,
        `Notice (#24): hero active modifiers at ${heroActiveMods} / ${heroModCapacity}, approaching engine cap.`,
        'hero_mod_budget_high'
      );
    }
    if (totalPassiveRunes === heroPassiveRuneCap) {
      addWarn(
        `提示（#23）：全身被动修饰符文已达 ${heroPassiveRuneCap} / ${heroPassiveRuneCap} 硬上限，再新增将触发崩溃保护。`,
        `Notice (#23): hero passive-modifier runes at ${heroPassiveRuneCap} / ${heroPassiveRuneCap} hard cap.`,
        'passive_rune_cap_high'
      );
    }

    return {
      valid: hardErrors.length === 0,
      hardErrors,
      ruleWarnings,
      budget,
    };
  }

  function autoNormalizeDraft(draft, { strict = true } = {}) {
    const d = cloneDraft(draft);
    const changesZh = [];
    const changesEn = [];
    const item = getItemProfile(d.itemGuid);
    if (!item) {
      return { draft: d, changesZh, changesEn };
    }
    const cap = item.capabilities || defaultCapabilities();
    const isRing = isItemRing(item);

    if (!strict) {
      // Tier 0-only normalization for Deep Free Mode (enforces unmodded vanilla effectiveness & gem persistence)
      const keptExcl = new Set();
      const keptHeroGuids = new Set();
      if (d.facet) {
        const fDef = affixesMap[d.facet.guid];
        if (!fDef || !affixActivatesOn(fDef, item)) {
          changesZh.push(`已移除该部位不生效的切面「${fDef?.nameZh || d.facet.guid}」`);
          changesEn.push(`Removed non-activating facet "${fDef?.nameEn || d.facet.guid}"`);
          d.facet = null;
        } else if (fDef.exclusiveGroup > 0) {
          keptExcl.add(fDef.exclusiveGroup);
        }
      }
      if (!isItemSimEnchantable(item) && d.affixes.some(Boolean)) {
        d.affixes = [];
        changesZh.push('该装备引擎不可附魔，已清空词条');
        changesEn.push('Cleared affixes (item not enchantable in simulation)');
      } else {
        const filtered = [];
        for (const a of d.affixes) {
          if (!a || filtered.length >= 6) continue;
          const def = affixesMap[a.guid];
          if (!def || !affixActivatesOn(def, item)) {
            changesZh.push(`已移除原版不生效词条「${def?.nameZh || a.guid}」`);
            changesEn.push(`Removed non-activating affix "${def?.nameEn || a.guid}"`);
            continue;
          }
          if (def.exclusiveGroup > 0 && keptExcl.has(def.exclusiveGroup)) continue;
          if (def.hasHeroModifier !== false && keptHeroGuids.has(def.guid)) continue;
          if (def.exclusiveGroup > 0) keptExcl.add(def.exclusiveGroup);
          if (def.hasHeroModifier !== false) keptHeroGuids.add(def.guid);
          filtered.push(a);
        }
        d.affixes = filtered;
      }
      const hardMax = canItemHaveGems(item)
        ? (cap.isUnique ? getUniqueEffectiveGemSlots(isRing, d.rarity, 3, uniqueBaseTable) : 4)
        : 0;
      if (hardMax === 0) {
        d.potentialGemSlots = 0;
        d.extraGemSlots = 0;
        d.gems = [];
        d.fusionLinks = 0;
      } else {
        const curSlots = cap.isUnique
          ? getUniqueEffectiveGemSlots(isRing, d.rarity, d.extraGemSlots, uniqueBaseTable)
          : clamp(d.potentialGemSlots ?? d.gems.filter(Boolean).length, 0, hardMax);
        if (!cap.isUnique) d.potentialGemSlots = curSlots;
        d.gems = d.gems
          .filter((g) => g && gemsMap[g.gemGuid])
          .slice(0, curSlots)
          .map((g) => {
            const def = gemsMap[g.gemGuid];
            const resolved = (g.enchGuid && affixesMap[g.enchGuid]) ? affixesMap[g.enchGuid] : resolveGemEnchantment(def, item);
            return { ...g, level: getGemNativeLevel(def), enchGuid: resolved ? resolved.guid : g.enchGuid };
          });
        const maxLinks = cap.isUnique ? Number(!isRing && curSlots >= 2) : Math.min(2, Math.floor(curSlots / 2));
        d.fusionLinks = cap.isUnique ? maxLinks : clamp(d.fusionLinks, 0, maxLinks);
      }
      d.runes = d.runes.map((r) => (r.runeGuid && r.runeGuid !== '0' && !runesMap[r.runeGuid] ? { ...r, runeGuid: '0' } : r));
      return { draft: d, changesZh, changesEn };
    }

    // 1. Level & Rarity normalization (Vanilla)
    if (isItemUpgradeable(item)) {
      const normalCap = Number(cap.normalMaxLevel ?? normalMaxItemLevel);
      if (d.level > normalCap) {
        changesZh.push(`原版 Open Beta 最高强化等级为 ${normalCap}，已调整等级 ${d.level} → ${normalCap}`);
        changesEn.push(`Clamped level ${d.level} -> ${normalCap} (Open Beta cap)`);
        d.level = normalCap;
      }
    }
    if (cap.isUnique) {
      const target = d.mode === 'edit' ? d.rarity : item.uniqueRarity ?? 3;
      if (d.rarity !== target) {
        changesZh.push(`独特装备稀有度已锁定为 ${rarityLabels[String(target)]?.zh || target}`);
        changesEn.push(`Unique rarity locked to ${rarityLabels[String(target)]?.en || target}`);
        d.rarity = target;
      }
    } else if (!cap.isEnchantable || cap.maxSafeForcedRarity < 0) {
      if (d.rarity !== 0) {
        changesZh.push('该非潜能装备已重置为普通(白装)');
        changesEn.push('Reset non-potential item to Common (White)');
        d.rarity = 0;
      }
    } else if (d.rarity > cap.maxSafeForcedRarity) {
      const oldZh = rarityLabels[String(d.rarity)]?.zh || String(d.rarity);
      const newZh = rarityLabels[String(cap.maxSafeForcedRarity)]?.zh || String(cap.maxSafeForcedRarity);
      const oldEn = rarityLabels[String(d.rarity)]?.en || String(d.rarity);
      const newEn = rarityLabels[String(cap.maxSafeForcedRarity)]?.en || String(cap.maxSafeForcedRarity);
      changesZh.push(`稀有度超出上限：${oldZh} → ${newZh}（${item.nameZh}）`);
      changesEn.push(`Clamped rarity: ${oldEn} -> ${newEn} (${item.nameEn})`);
      d.rarity = cap.maxSafeForcedRarity;
    }

    // 2. Facet check
    if (d.facet) {
      const fDef = affixesMap[d.facet.guid];
      if (!fDef || !fDef.isFacet || cap.isUnique || !cap.isEnchantable || (fDef.allowedItemMask & item.enchantableBit) === 0) {
        changesZh.push(`已移除不兼容切面「${fDef?.nameZh || d.facet.guid}」`);
        changesEn.push(`Removed incompatible facet "${fDef?.nameEn || d.facet.guid}"`);
        d.facet = null;
      }
    }

    // 3. Affixes cleanup
    const seenGroups = new Map();
    if (d.facet) {
      const fd = affixesMap[d.facet.guid];
      if (fd && fd.groupType > 0) seenGroups.set(fd.groupType, fd.nameZh);
    }

    const keptAffixes = [];
    const seenAffixGuids = new Set();
    let nonPurpleCount = 0;
    let purpleCount = 0;

    if (cap.isUnique) {
      for (const a of d.affixes) {
        if (!a) continue;
        keptAffixes.push(a);
        const def = affixesMap[a.guid];
        if (def?.groupType > 0) seenGroups.set(def.groupType, def.nameZh);
      }
    } else if (d.rarity === 0) {
      const removedCnt = d.affixes.filter(Boolean).length;
      if (removedCnt > 0) {
        changesZh.push(`切换为白装，已清空 ${removedCnt} 条常规词条`);
        changesEn.push(`Cleared ${removedCnt} regular affix(es) for Common gear`);
      }
    } else {
      for (const a of d.affixes) {
        if (!a) continue;
        const def = affixesMap[a.guid];
        if (!def) continue;
        if (def.retired || def.isFacet || def.isGemOnly || def.enchType === 3) {
          changesZh.push(`已移除不可用词条「${def.nameZh}」`);
          changesEn.push(`Removed disallowed affix "${def.nameEn}"`);
          continue;
        }
        if ((def.allowedItemMask & item.enchantableBit) === 0) {
          changesZh.push(`已移除不适用于「${item.nameZh}」的词条「${def.nameZh}」`);
          changesEn.push(`Removed incompatible affix "${def.nameEn}"`);
          continue;
        }
        if (d.rarity === 1 && isPurpleEnchType(def.enchType)) {
          changesZh.push(`蓝装不支持瘟疫词条，已移除「${def.nameZh}」`);
          changesEn.push(`Removed Plagued affix "${def.nameEn}" for Magic rarity`);
          continue;
        }
        if (seenAffixGuids.has(def.guid)) {
          changesZh.push(`已移除重复词条「${def.nameZh}」`);
          changesEn.push(`Removed duplicate affix "${def.nameEn}"`);
          continue;
        }
        if (def.groupType > 0 && seenGroups.has(def.groupType)) {
          changesZh.push(`已移除同组互斥词条「${def.nameZh}」`);
          changesEn.push(`Removed conflicting group affix "${def.nameEn}"`);
          continue;
        }
        const isPurple = isPurpleEnchType(def.enchType);
        if (isPurple && purpleCount >= 2) {
          changesZh.push(`瘟疫词条已达上限 2，已移除「${def.nameZh}」`);
          changesEn.push(`Removed excess Plagued affix "${def.nameEn}"`);
          continue;
        }
        const regularCap = item.cat === 'tool' ? Number(cap.maxNonPurple ?? toolEnchantmentsMax) : 4;
        if (!isPurple && nonPurpleCount >= regularCap) {
          changesZh.push(`常规词条已达上限 ${regularCap}，已移除「${def.nameZh}」`);
          changesEn.push(`Removed excess regular affix "${def.nameEn}"`);
          continue;
        }
        seenAffixGuids.add(def.guid);
        if (def.groupType > 0) seenGroups.set(def.groupType, def.nameZh);
        if (isPurple) purpleCount++;
        else nonPurpleCount++;
        keptAffixes.push(a);
      }
    }
    d.affixes = keptAffixes;

    // 4. Sockets & gems cleanup (Vanilla: non-Unique Rings & Quivers stay 0 sockets)
    const vanillaCanHaveSockets = canItemHaveGems(item) && (cap.isUnique ? getUniqueEffectiveGemSlots(isRing, d.rarity, 3, uniqueBaseTable) > 0 : (!isRing && !isItemQuiver(item)));
    const maxAllowedSockets = !vanillaCanHaveSockets
      ? 0
      : cap.isUnique
      ? getUniqueEffectiveGemSlots(isRing, d.rarity, d.extraGemSlots, uniqueBaseTable)
      : d.rarity === 0
      ? 4
      : Math.min(3, Math.max(0, 4 - nonPurpleCount));

    let curSlots = cap.isUnique ? maxAllowedSockets : (d.potentialGemSlots ?? d.gems.filter(Boolean).length);
    if (!vanillaCanHaveSockets) {
      if (curSlots > 0 || d.gems.some(Boolean)) {
        changesZh.push('该装备在原版不支持宝石槽，已清空宝石与孔位');
        changesEn.push('Cleared gems and sockets (unsupported in Vanilla)');
      }
      d.potentialGemSlots = 0;
      d.extraGemSlots = 0;
      d.gems = [];
    } else {
      if (curSlots > maxAllowedSockets) {
        changesZh.push(`宝石槽已从 ${curSlots} 调整为 ${maxAllowedSockets}（受词条/稀有度上限约束）`);
        changesEn.push(`Clamped gem sockets from ${curSlots} to ${maxAllowedSockets}`);
        curSlots = maxAllowedSockets;
      }
      d.potentialGemSlots = cap.isUnique ? 0 : curSlots;

      const keptGems = [];
      const seenGemGuids = new Set();
      let seenFam = 0;
      for (const g of d.gems) {
        if (!g) continue;
        const def = gemsMap[g.gemGuid];
        if (!def) continue;
        if (keptGems.length >= curSlots) {
          changesZh.push(`宝石超出孔数上限，已移除「${def.nameZh}」`);
          changesEn.push(`Removed excess gem "${def.nameEn}"`);
          continue;
        }
        if (seenGemGuids.has(def.guid)) {
          changesZh.push(`已移除重复宝石「${def.nameZh}」`);
          changesEn.push(`Removed duplicate gem "${def.nameEn}"`);
          continue;
        }
        if ((seenFam & def.familyFlags) !== 0) {
          changesZh.push(`已移除同系冲突宝石「${def.nameZh}」`);
          changesEn.push(`Removed overlapping family gem "${def.nameEn}"`);
          continue;
        }
        const resolved = resolveGemEnchantment(def, item);
        const gt = resolved?.groupType || def.groupType || 0;
        if (gt > 0 && seenGroups.has(gt)) {
          changesZh.push(`已移除与词条互斥的宝石「${def.nameZh}」`);
          changesEn.push(`Removed group-conflicting gem "${def.nameEn}"`);
          continue;
        }
        seenGemGuids.add(def.guid);
        seenFam |= def.familyFlags;
        if (gt > 0) seenGroups.set(gt, def.nameZh);
        keptGems.push({ ...g, level: getGemNativeLevel(def), enchGuid: resolved ? resolved.guid : g.enchGuid });
      }
      d.gems = keptGems;
    }

    // 5. Recompute links after socket cleanup, including automatic Unique links.
    const { fusionLinks } = getSlotBudget(d, { strict: true });
    if (d.fusionLinks !== fusionLinks) {
      changesZh.push(`按装备类型和孔位将融合链接调整为 ${fusionLinks}`);
      changesEn.push(`Adjusted Fusion Links to ${fusionLinks} for this item and its sockets`);
      d.fusionLinks = fusionLinks;
    }

    // 6. Runes cleanup
    const isBowgun = isBowgunItem(item);
    const seenRunes = new Set();
    const cleanedRunes = [];
    for (const r of d.runes) {
      if (!r.runeGuid || r.runeGuid === '0') {
        cleanedRunes.push({ ...r, runeGuid: '0' });
        continue;
      }
      const rn = runesMap[r.runeGuid];
      if (!rn) {
        cleanedRunes.push({ ...r, runeGuid: '0' });
        continue;
      }
      if (!cap.canHaveRunes || isBowgun) {
        changesZh.push(`已移除不兼容符文「${rn.nameZh}」（${isBowgun ? '弩机无兼容符文' : '该部位不支持符文'}）`);
        changesEn.push(`Removed incompatible rune "${rn.nameEn}"`);
        cleanedRunes.push({ ...r, runeGuid: '0' });
        continue;
      }
      if (seenRunes.has(rn.guid)) {
        changesZh.push(`已移除重复符文「${rn.nameZh}」`);
        changesEn.push(`Removed duplicate rune "${rn.nameEn}"`);
        cleanedRunes.push({ ...r, runeGuid: '0' });
        continue;
      }
      if (rn.compatibleClasses.length > 0 && !rn.compatibleClasses.includes(item.weaponClass)) {
        changesZh.push(`已移除不兼容符文「${rn.nameZh}」（不适用于${weaponClassLabels[String(item.weaponClass)]?.zh || item.nameZh}）`);
        changesEn.push(`Removed incompatible rune "${rn.nameEn}" (wrong weapon class)`);
        cleanedRunes.push({ ...r, runeGuid: '0' });
        continue;
      }
      seenRunes.add(rn.guid);
      cleanedRunes.push(r);
    }
    d.runes = cleanedRunes;

    return { draft: d, changesZh, changesEn };
  }

  function getWeaponDamageAtLevel(itemOrGuid, level = 1) {
    const item = typeof itemOrGuid === 'object' && itemOrGuid ? itemOrGuid : getItemProfile(itemOrGuid);
    if (!item) return 0;
    const base = Number(item.damageBase || 0);
    if (base > 0) {
      const curve = rulesData.meta?.weaponDamageCurve || [];
      const growth = curve.length > 0 ? evalCurveKeys(curve, clamp(Number(level) || 1, 1, 40)) : 0;
      return Math.round(base * (1 + growth));
    }
    return Math.round(Number(item.baseDamage || 0));
  }

  return {
    getItemProfile,
    isInnateAffix,
    getAllowedRarities,
    getSlotBudget,
    getEligibleRunes,
    getEligibleAffixes,
    getEligibleGems,
    getEligibleFacets,
    getActiveFusionBonuses,
    validateDraft,
    autoNormalizeDraft,
    formatAffixText,
    getWeaponDamageAtLevel,
    getGemNativeLevel,
    affixActivatesOn,
    getGemTierSibling,
    maximizeDraft,
    isItemUpgradeable,
    getMaxLevelForMode,
    showLevelDiamond,
    showRequiredLevel,
    showWeight,
    getRequiredLevel,
    getTooltipAffixCap,
    itemLevelTierCaps,
    getUniqueBaseGemSlots: (itemOrGuid, rarity) => {
      const item = typeof itemOrGuid === 'object' && itemOrGuid ? itemOrGuid : getItemProfile(itemOrGuid);
      return getUniqueBaseGemSlots(isItemRing(item), rarity, uniqueBaseTable);
    },
    getUniqueEffectiveGemSlots: (itemOrGuid, rarity, extraGemSlots = 0) => {
      const item = typeof itemOrGuid === 'object' && itemOrGuid ? itemOrGuid : getItemProfile(itemOrGuid);
      return getUniqueEffectiveGemSlots(isItemRing(item), rarity, extraGemSlots, uniqueBaseTable);
    },
    countItemPassiveRunes,
    countItemModifiers,
    calculateHeroModifierBudget,
    getItemSets: (itemGuid) => {
      const item = getItemProfile(itemGuid);
      if (!item || !Array.isArray(item.itemSet)) return [];
      return item.itemSet.map((g) => itemSetsMap[String(g)]).filter(Boolean);
    },
    resolveGemEnchantment: (gemGuid, itemGuid) => {
      const gem = gemsMap[String(gemGuid)];
      const item = getItemProfile(itemGuid);
      return resolveGemEnchantment(gem, item);
    },
    meta,
  };
}

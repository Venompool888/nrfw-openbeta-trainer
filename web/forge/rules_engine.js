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
// Pure ES module rules engine for No Rest for the Wicked (Open Beta) Gear Forge.
// Zero DOM dependencies — runs identically in browsers and Node.js.
// See docs/gear-forge-rules-spec.md and the build stamp in forge_rules.json.

const MOONKNIGHT_VENOMPOOL_AUTHOR = 'MoonKnight (Venompool888)';
void MOONKNIGHT_VENOMPOOL_AUTHOR;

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

function cloneDraft(draft) {
  const src = draft || {};
  return {
    ...src,
    itemGuid: src.itemGuid != null ? String(src.itemGuid) : '',
    level: clamp(src.level ?? 1, 1, 40),
    rarity: clamp(src.rarity ?? 0, 0, 3),
    repairDurability: Boolean(src.repairDurability),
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
      ? src.gems.map((g) =>
          g && (g.gemGuid || g.guid) && String(g.gemGuid || g.guid) !== '0'
            ? {
                gemGuid: String(g.gemGuid || g.guid),
                enchGuid: g.enchGuid != null ? String(g.enchGuid) : '',
                level: clamp(g.level ?? src.level ?? 10, 1, 10),
                exaltStacks: clamp(g.exaltStacks ?? 0, 0, 3),
              }
            : null
        )
      : [],
    runes: Array.isArray(src.runes)
      ? src.runes.map((r, i) => ({
          slot: Number.isInteger(r?.slot) ? r.slot : i,
          runeGuid: r && (r.runeGuid || r.guid) ? String(r.runeGuid || r.guid) : '0',
          unlocked: r?.unlocked !== false,
          flags: Number(r?.flags ?? (r?.unlocked === false ? 0 : 2)),
        }))
      : [],
  };
}

function defaultCapabilities() {
  return {
    isEnchantable: false,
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

  function getGroupLabel(groupType, lang = 'zh') {
    const info = groupLabels[String(groupType)];
    if (!info) return lang === 'en' ? `Group ${groupType}` : `互斥组 ${groupType}`;
    return lang === 'en' ? info.en : info.zh;
  }

  // A fixed template can be Common, Magic or Plagued as well as gold. Its
  // innate effects can also be ordinary modifiers rather than type 3.
  function isInnateAffix(itemGuid, guid) {
    return affixesMap[guid]?.enchType === 3 || !!getItemProfile(itemGuid)?.innateAffixes?.includes(String(guid));
  }

  function getAllowedRarities(itemGuid, liveRarity = null) {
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
      } else if (cap.isUnique) {
        const uRar = liveRarity ?? item.uniqueRarity ?? 3;
        if (r === uRar) {
          allowed = true;
        } else {
          reasonsZh.push('独特装备锁定固有稀有度');
          reasonsEn.push('Unique item keeps its fixed rarity');
        }
      } else if (r === 3) {
        reasonsZh.push('非独特装备不可设为独特品质');
        reasonsEn.push('Non-unique item cannot be set to Unique');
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
        reasonsZh.push('烟斗在当前版本无完整词条池，仅支持白装');
        reasonsEn.push('Pipes have an incomplete affix pool; Common only');
      } else if (item.cat === 'ring') {
        reasonsZh.push('戒指无瘟疫词条池，最高支持魔法品质');
        reasonsEn.push('Rings have no Plagued pool; Magic max');
      } else if (item.subType === 'quiver') {
        reasonsZh.push('箭袋无瘟疫词条池，最高支持魔法品质');
        reasonsEn.push('Quivers have no Plagued pool; Magic max');
      } else {
        reasonsZh.push('超出该装备安全稀有度上限');
        reasonsEn.push('Exceeds safe rarity cap for this item');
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
            const resolvedEnch = gem ? resolveGemEnchantment(gem, item) : null;
            return { g, idx, gem, resolvedEnch };
          })
          .filter((x) => x.gem)
      : [];
  }

  function getSlotBudget(draft, { strict = true } = {}) {
    const item = getItemProfile(draft?.itemGuid);
    const cap = item?.capabilities || defaultCapabilities();
    const rarity = clamp(draft?.rarity ?? 0, 0, 3);
    const isUnique = Boolean(cap.isUnique);
    const usesPotential = Boolean(cap.usesPotential && !isUnique);
    const canHaveSockets = Boolean(cap.canHaveSockets);
    const canAddFusionLinks = Boolean(cap.canAddFusionLinks && usesPotential && rarity === 0);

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

    if (isUnique) {
      maxAffixes = !strict && item.enchantableBit ? 6 : Math.max(activeAffixes.length, item.innateAffixes?.length ?? 0);
      maxNonPurple = maxAffixes;
      maxGemSlots = canHaveSockets ? 4 : 0;
      maxFusionLinks = canHaveSockets ? 1 : 0;
    } else if (!item || !cap.isEnchantable) {
      // No available slots.
    } else if (rarity === 0) {
      maxAffixes = 0;
      maxNonPurple = 0;
      maxGemSlots = canHaveSockets ? (meta.whiteGemSlotsMax ?? 4) : 0;
      maxFusionLinks = canAddFusionLinks ? (meta.fusionLinksMax ?? 2) : 0;
    } else if (rarity === 1) {
      maxAffixes = meta.enchantmentsMax ?? 4;
      maxNonPurple = meta.enchantmentsMax ?? 4;
      maxGemSlots = canHaveSockets ? (meta.enchantedGemSlotsMax ?? 3) : 0;
      maxFusionLinks = 0;
    } else {
      // Purple (2): up to 4 non-purple + 2 plagued buff/curse = 6 total
      maxAffixes = 6;
      maxNonPurple = meta.enchantmentsMax ?? 4;
      maxGemSlots = canHaveSockets ? (meta.enchantedGemSlotsMax ?? 3) : 0;
      maxFusionLinks = 0;
    }

    const rawGemSlots = draft?.potentialGemSlots != null
      ? Math.max(0, Math.floor(Number(draft.potentialGemSlots) || 0))
      : usedGems;
    const gemSlots = !canHaveSockets
      ? 0
      : isUnique
      ? clamp(1 + Math.floor(Number(draft?.extraGemSlots) || 0), 1, 4)
      : clamp(rawGemSlots, 0, maxGemSlots);

    // GetFusionLinkCount derives a single Unique link from the first two sockets.
    // Even four sockets do not enable a second pair on a Unique.
    const fusionLinks = isUnique
      ? Number(gemSlots >= 2)
      : Math.floor(clamp(draft?.fusionLinks ?? 0, 0, Math.min(maxFusionLinks, Math.floor(gemSlots / 2))));

    const usedBudget = isUnique ? activeAffixes.length : rarity === 0 ? gemSlots : usedNonPurple + gemSlots;
    const remainingBudget = Math.max(0, (rarity === 0 && !isUnique ? maxGemSlots : maxNonPurple) - usedBudget);

    return {
      maxAffixes,
      maxNonPurple,
      maxGemSlots,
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
      isUnique,
    };
  }

  function formatAffixText(affixOrGuid, level = 10, exaltStacks = 0, lang = 'zh', itemGuid = null) {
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

    if (itemGuid && affix.twoHandedDoubleScaling && !affix.isFacet && !affix.isGemOnly) {
      const item = getItemProfile(itemGuid);
      if (item && item.handedness === '2H') {
        val *= 2;
      }
    }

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
    const owners = new Map(); // groupType -> { kind, nameZh, nameEn, guid }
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
        const ench = gem ? resolveGemEnchantment(gem, item) : null;
        if (ench && ench.groupType > 0 && !owners.has(ench.groupType)) {
          owners.set(ench.groupType, {
            kind: 'gem',
            nameZh: gem.nameZh,
            nameEn: gem.nameEn,
            guid: gem.guid,
          });
        }
      });
    }
    return owners;
  }

  function getEligibleRunes(itemGuid, draft = null, slotIndex = -1) {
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

      if (!item) {
        reasonsZh.push('请先选择装备');
        reasonsEn.push('Select an item first');
      } else if (!cap.canHaveRunes) {
        reasonsZh.push('该部位不可镶嵌符文');
        reasonsEn.push('This item type cannot hold runes');
      } else if (isBowgun) {
        reasonsZh.push('弩机在当前版本无兼容符文');
        reasonsEn.push('Bowgun has no compatible runes in Open Beta');
      } else {
        const compatClasses = Array.isArray(rune.compatibleClasses) ? rune.compatibleClasses : [];
        if (compatClasses.length > 0 && !compatClasses.includes(wc)) {
          const sample = compatClasses
            .slice(0, 3)
            .map((c) => weaponClassLabels[String(c)]?.zh || String(c))
            .join('/');
          const suffix = compatClasses.length > 3 ? ` 等${compatClasses.length}类` : '';
          reasonsZh.push(`武器类型不兼容（当前${wcLbl.zh}，需 ${sample}${suffix}）`);
          reasonsEn.push(`Incompatible weapon class (need ${compatClasses.join('/')})`);
        }
      }

      if (usedBySlot.has(rune.guid)) {
        const s = usedBySlot.get(rune.guid) + 1;
        reasonsZh.push(`已装备于符文槽 ${s}（不可重复）`);
        reasonsEn.push(`Already socketed in slot ${s} (no duplicates)`);
      }

      return {
        rune,
        compatible: reasonsZh.length === 0,
        reasonsZh,
        reasonsEn,
      };
    });
  }

  function getEligibleAffixes(itemGuid, draft = null, slotIndex = -1, { adjustOnAdd = false, strict = true } = {}) {
    const item = getItemProfile(itemGuid);
    const cap = item?.capabilities || defaultCapabilities();
    const d = draft || { itemGuid, rarity: 1, level: 10, affixes: [], gems: [] };
    const rarity = clamp(d.rarity ?? 1, 0, 3);
    const budget = getSlotBudget(d, { strict });
    const groupOwners = collectGroupOwners(d, item, { skipAffixIdx: slotIndex });

    const existingGuidSet = new Set();
    let replacingDef = null;
    if (Array.isArray(d.affixes)) {
      d.affixes.forEach((a, idx) => {
        if (!a || !a.guid) return;
        if (idx === slotIndex) {
          replacingDef = affixesMap[String(a.guid)] || null;
        } else {
          existingGuidSet.add(String(a.guid));
        }
      });
    }

    const level = clamp(d.level ?? 10, 1, 40);
    const itemBit = item?.enchantableBit ?? 0;
    // Preview the smallest change needed for an addition. Replacing an existing
    // affix must never change rarity, sockets or any other part of the draft.
    const adding = slotIndex < 0;
    const adjust = adjustOnAdd && adding && cap.isEnchantable && !cap.isUnique && !d.fusionLinks;
    const occupied = Array.isArray(d.gems) ? d.gems.filter(Boolean).length : 0;
    const regularLimit = meta.enchantmentsMax ?? 4;
    const replacingPurple = isPurpleEnchType(replacingDef?.enchType);
    const regular = budget.usedNonPurple - Number(replacingDef && !replacingPurple);
    const plagued = budget.usedPurple - Number(replacingPurple);

    return affixList.map((affix) => {
      const reasonsZh = [];
      const reasonsEn = [];
      const purple = isPurpleEnchType(affix.enchType);
      const required = purple ? 2 : 1;
      const nextRarity = adjust && required <= cap.maxSafeForcedRarity ? Math.max(rarity, required) : rarity;
      const nextRegular = regular + Number(!purple);
      const socketLimit = Math.max(0, Math.min(meta.enchantedGemSlotsMax ?? 3, regularLimit - nextRegular));
      const nextSlots = adjust ? Math.min(budget.gemSlots, socketLimit) : budget.gemSlots;
      const overBudget = nextRegular + nextSlots > regularLimit;
      const overPurple = plagued + Number(purple) > 2;
      const unavailable = !cap.isEnchantable || (adding && d.affixes?.length >= 6) ||
        existingGuidSet.has(affix.guid) || affix.retired || affix.isFacet || affix.isGemOnly ||
        isInnateAffix(itemGuid, affix.guid);
      const blocked = unavailable || (cap.isUnique
        ? strict || !itemBit || isInnateAffix(itemGuid, replacingDef?.guid)
        : nextRarity < required || nextRarity > cap.maxSafeForcedRarity || overBudget || overPurple || nextSlots < occupied);

      if (!item || !cap.isEnchantable) {
        reasonsZh.push('该装备不可附魔');
        reasonsEn.push('Item cannot be enchanted');
      } else if (cap.isUnique) {
        if (strict) {
          reasonsZh.push('固有词条已锁定，切换到自由模式可添加额外词条');
          reasonsEn.push('Innate affixes are locked. Switch to Free mode to add extra affixes.');
        } else if (blocked) {
          reasonsZh.push('仅能编辑额外词条，含固有词条最多 6 条');
          reasonsEn.push('Only extra affixes are editable. Limit of 6 including innate affixes.');
        }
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
          reasonsZh.push('宝石专属词条，请通过宝石镶嵌获得');
          reasonsEn.push('Gem-only modifier; socket a gem instead');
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
          reasonsZh.push('独特词条仅限独特装备');
          reasonsEn.push('Unique affixes are restricted to Unique gear');
        }

        if (existingGuidSet.has(affix.guid)) {
          reasonsZh.push('已存在相同词条（不可重复）');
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

      const dispLv = Math.min(10, Math.max(1, level));
      return {
        affix,
        compatible: !blocked && reasonsZh.length === 0,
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

  function getEligibleFacets(itemGuid, draft = null) {
    const item = getItemProfile(itemGuid);
    const cap = item?.capabilities || defaultCapabilities();
    const d = draft || { itemGuid, rarity: 1, level: 10, affixes: [], gems: [] };
    const groupOwners = collectGroupOwners(d, item, { skipFacet: true });
    const itemBit = item?.enchantableBit ?? 0;
    const dispLv = Math.min(10, Math.max(1, clamp(d.level ?? 10, 1, 40)));

    return facetList.map((affix) => {
      const reasonsZh = [];
      const reasonsEn = [];

      if (!item || !cap.isEnchantable) {
        reasonsZh.push('该装备不可设置切面');
        reasonsEn.push('Item cannot have a facet');
      } else if (cap.isUnique) {
        reasonsZh.push('独特装备不支持自定义切面');
        reasonsEn.push('Unique items do not accept custom facets');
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
        compatible: reasonsZh.length === 0,
        reasonsZh,
        reasonsEn,
        formattedZh: formatAffixText(affix, dispLv, 0, 'zh', itemGuid),
        formattedEn: formatAffixText(affix, dispLv, 0, 'en', itemGuid),
      };
    });
  }

  function getEligibleGems(itemGuid, draft = null, socketIndex = -1) {
    const item = getItemProfile(itemGuid);
    const cap = item?.capabilities || defaultCapabilities();
    const d = draft || { itemGuid, rarity: 0, gems: [] };
    const budget = getSlotBudget(d);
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

      if (!item || !cap.canHaveSockets) {
        reasonsZh.push(
          item?.cat === 'ring'
            ? '戒指不支持宝石槽（0孔）'
            : item?.subType === 'quiver'
            ? '箭袋不支持宝石槽'
            : '该装备不支持宝石镶嵌'
        );
        reasonsEn.push(
          item?.cat === 'ring'
            ? 'Rings have 0 gem sockets'
            : item?.subType === 'quiver'
            ? 'Quivers cannot hold gems'
            : 'Item cannot hold gems'
        );
      } else {
        if (socketIndex >= 0 && socketIndex >= budget.gemSlots) {
          reasonsZh.push(`槽位 ${socketIndex + 1} 未解锁（当前宝石槽 ${budget.gemSlots}）`);
          reasonsEn.push(`Socket ${socketIndex + 1} is locked (${budget.gemSlots} unlocked)`);
        } else if (socketIndex < 0 && !replacingExisting && budget.usedGems >= budget.gemSlots) {
          reasonsZh.push(`宝石槽已满（${budget.usedGems}/${budget.gemSlots}）`);
          reasonsEn.push(`All unlocked gem sockets are full (${budget.usedGems}/${budget.gemSlots})`);
        }

        if (existingGemGuids.has(gem.guid)) {
          reasonsZh.push('已镶嵌相同宝石（不可重复）');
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
        compatible: reasonsZh.length === 0,
        reasonsZh,
        reasonsEn,
      };
    });
  }

  function getActiveFusionBonuses(draft) {
    const budget = getSlotBudget(draft);
    const links = budget.fusionLinks;
    if (links === 0) return [];

    const gems = Array.isArray(draft?.gems) ? draft.gems : [];
    const results = [];
    // Estimate from socket rolls, matching the native editor. Drop level is
    // an item property and can exceed the entire 0..10 curve domain.
    const tier = slot => clamp(gems[slot]?.level ?? draft?.level ?? 10, 1, 10);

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
          const avgLv = Math.trunc((tier(slotA) + tier(slotB)) / 2);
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
            recipe,
            formattedZh: prefix + formatAffixText(fakeAffix, avgLv, 0, 'zh'),
            formattedEn: prefix + formatAffixText(fakeAffix, avgLv, 0, 'en'),
          });
          break;
        }
      }
    }
    return results;
  }

  function validateDraft(draft, { strict = true, original = null } = {}) {
    const rawGemSlotsInput = draft?.potentialGemSlots != null ? Math.floor(Number(draft.potentialGemSlots)) : null;
    const rawFusionInput = draft?.fusionLinks != null ? Math.floor(Number(draft.fusionLinks)) : null;
    const d = cloneDraft(draft);
    const item = getItemProfile(d.itemGuid);
    const budget = getSlotBudget(d, { strict });
    const hardErrors = [];
    const ruleWarnings = [];

    const addIssue = (isHard, zh, en, code = 'rule') => {
      const entry = { code, zh, en };
      if (isHard) hardErrors.push(entry);
      else ruleWarnings.push(entry);
    };

    if (!item) {
      addIssue(true, '未找到对应装备 GUID', 'Unknown item GUID', 'unknown_item');
      return { valid: false, hardErrors, ruleWarnings, budget };
    }

    const cap = item.capabilities || defaultCapabilities();
    const allowedRars = getAllowedRarities(d.itemGuid, d.mode === 'edit' ? original?.rarity ?? d.rarity : null);
    const rEntry = allowedRars[d.rarity];
    if (!rEntry || !rEntry.allowed) {
      addIssue(true, rEntry?.reasonsZh[0] || '非法稀有度', rEntry?.reasonsEn[0] || 'Invalid rarity', 'rarity_cap');
    }

    // Only potential-based links are configurable. Unique links ignore this field.
    const effectiveLinks = rawFusionInput != null && Number.isFinite(rawFusionInput) ? rawFusionInput : d.fusionLinks;
    if (!cap.isUnique && effectiveLinks > 0) {
      if (d.rarity !== 0) {
        addIssue(true, '仅普通(白装)可手动添加融合链接', 'Only Common (White) items can add Fusion Links manually', 'fusion_non_white');
      } else if (!cap.canAddFusionLinks) {
        addIssue(true, '该装备不支持融合链接', 'Item cannot have Fusion Links', 'fusion_unsupported');
      } else if (effectiveLinks > 2) {
        addIssue(true, '融合链接上限为 2', 'Maximum Fusion Links is 2', 'fusion_max');
      } else if (budget.gemSlots < effectiveLinks * 2) {
        addIssue(
          true,
          `融合链接需要至少 ${effectiveLinks * 2} 个宝石槽（当前 ${budget.gemSlots}）`,
          `Fusion Links require at least ${effectiveLinks * 2} gem sockets (current ${budget.gemSlots})`,
          'fusion_sockets'
        );
      }
    }

    // Gem socket invariants
    if ((d.gems.length > 0 || (rawGemSlotsInput != null && rawGemSlotsInput > 0)) && !cap.canHaveSockets) {
      addIssue(true, '该装备不支持宝石镶嵌', 'Item cannot hold gems', 'gem_unsupported');
    }
    const activeGems = getActiveGemEntries(d, item);
    if (activeGems.length > budget.gemSlots) {
      addIssue(
        true,
        `已镶嵌宝石数（${activeGems.length}）超过解锁孔数（${budget.gemSlots}）`,
        `Socketed gems (${activeGems.length}) exceed unlocked sockets (${budget.gemSlots})`,
        'gem_over_slots'
      );
    }

    if (d.affixes.length > 6) addIssue(true, '词条总数不能超过 6 条', 'Maximum of 6 affixes', 'affix_limit');
    const expected = original?.affixes || [];
    const sameFixedIds = cap.isUnique && expected.length === d.affixes.length &&
      expected.every((a, i) => a.guid === d.affixes[i]?.guid);
    if (cap.isUnique && !sameFixedIds) {
      const missingInnate = (from, to) => from.some(a => a && isInnateAffix(d.itemGuid, a.guid) && !to.some(b => b?.guid === a.guid));
      if (missingInnate(expected, d.affixes)) {
        addIssue(true, '不可删除或替换固有词条', 'Cannot remove or replace innate affixes', 'innate_missing');
      } else if (original && missingInnate(d.affixes, expected)) {
        addIssue(true, '不可添加固有词条', 'Cannot add innate affixes', 'innate_added');
      }
      if ((original || d.affixes.some(a => a && !isInnateAffix(d.itemGuid, a.guid))) && (strict || !item.enchantableBit)) {
        addIssue(true, strict ? '请切到自由模式编辑额外词条' : '该装备没有附魔位',
          strict ? 'Switch to Free mode to edit extra affixes' : 'No enchantment slots', 'fixed_affix');
      }
    }

    // Blue/Purple budget invariants
    if (!cap.isUnique && (d.rarity === 1 || d.rarity === 2)) {
      if (budget.gemSlots > 3 || (rawGemSlotsInput != null && rawGemSlotsInput > 3)) {
        addIssue(true, '魔法/瘟疫装备宝石槽上限为 3', 'Magic/Plagued items allow at most 3 gem sockets', 'gem_max_enchanted');
      }
      if (budget.usedNonPurple + budget.gemSlots > 4) {
        addIssue(
          true,
          `常规词条(${budget.usedNonPurple}) + 宝石槽(${budget.gemSlots}) 超出上限 4`,
          `Regular affixes (${budget.usedNonPurple}) + gem slots (${budget.gemSlots}) exceed max 4`,
          'budget_over_4'
        );
      }
      if (d.rarity === 1 && budget.usedPurple > 0) {
        addIssue(true, '魔法(蓝装)不可包含瘟疫增益/诅咒词条', 'Magic items cannot have Plagued buff/curse affixes', 'blue_purple_affix');
      }
      if (d.rarity === 2 && budget.usedPurple > 2) {
        addIssue(true, `瘟疫增益/诅咒词条超出上限 2（当前 ${budget.usedPurple}）`, `Plagued affixes exceed max 2 (${budget.usedPurple})`, 'purple_over_2');
      }
    }
    if (!cap.isUnique && d.rarity === 0) {
      if (rawGemSlotsInput != null && rawGemSlotsInput > 4) {
        addIssue(true, '白装宝石槽上限为 4', 'Common items allow at most 4 gem sockets', 'gem_max_white');
      }
      if (d.affixes.some(Boolean)) {
        addIssue(true, '普通(白装)不可附加常规词条', 'Common items cannot hold regular affixes', 'white_affixes');
      }
    }

    // Check duplicate gems, overlapping familyFlags, and gem GroupType exclusion
    const seenGemGuids = new Set();
    let seenFamMask = 0;
    const seenGroups = new Map(); // groupType -> { kind, labelZh, labelEn }

    // Register facet first
    if (d.facet) {
      const fDef = affixesMap[d.facet.guid];
      if (!fDef || !fDef.isFacet) {
        addIssue(true, '无效的切面 GUID', 'Invalid facet GUID', 'facet_invalid');
      } else {
        if ((fDef.allowedItemMask & item.enchantableBit) === 0) {
          addIssue(strict, `切面「${fDef.nameZh}」不适用于该部位`, `Facet "${fDef.nameEn}" is not allowed on this slot`, 'facet_mask');
        }
        if (fDef.groupType > 0) {
          seenGroups.set(fDef.groupType, { kind: 'facet', labelZh: fDef.nameZh, labelEn: fDef.nameEn });
        }
      }
    }

    // Affixes check
    const seenAffixGuids = new Set();
    for (const { def } of getActiveAffixEntries(d)) {
      if (def.retired) {
        addIssue(true, '该装备包含已退役职业词条', 'Gear contains a retired class trait', 'affix_retired');
      }
      if (seenAffixGuids.has(def.guid)) {
        addIssue(true, `词条重复：「${def.nameZh}」`, `Duplicate affix: "${def.nameEn}"`, 'affix_dup');
      }
      seenAffixGuids.add(def.guid);
      if (!sameFixedIds && !(cap.isUnique && isInnateAffix(item.guid, def.guid)) && (def.allowedItemMask & item.enchantableBit) === 0) {
        addIssue(strict, `词条「${def.nameZh}」不适用于该部位`, `Affix "${def.nameEn}" is not allowed on this slot`, 'affix_mask');
      }
      if (def.groupType > 0) {
        if (!sameFixedIds && seenGroups.has(def.groupType)) {
          const prev = seenGroups.get(def.groupType);
          addIssue(
            strict,
            `互斥组冲突（${getGroupLabel(def.groupType, 'zh')}）：「${def.nameZh}」与「${prev.labelZh}」`,
            `Group conflict (${getGroupLabel(def.groupType, 'en')}): "${def.nameEn}" vs "${prev.labelEn}"`,
            'group_conflict'
          );
        } else {
          seenGroups.set(def.groupType, { kind: 'affix', labelZh: def.nameZh, labelEn: def.nameEn });
        }
      }
    }

    // Gems check
    for (const { gem, resolvedEnch } of activeGems) {
      if (seenGemGuids.has(gem.guid)) {
        addIssue(true, `宝石重复：「${gem.nameZh}」`, `Duplicate gem: "${gem.nameEn}"`, 'gem_dup');
      }
      seenGemGuids.add(gem.guid);
      if ((seenFamMask & gem.familyFlags) !== 0) {
        addIssue(true, `同系宝石冲突：「${gem.nameZh}」（${gem.familyName}）`, `Overlapping gem family: ${gem.familyName}`, 'gem_family');
      }
      seenFamMask |= gem.familyFlags;
      const gt = resolvedEnch?.groupType || gem.groupType || 0;
      if (gt > 0) {
        if (seenGroups.has(gt)) {
          const prev = seenGroups.get(gt);
          addIssue(
            true,
            `宝石与已有词条互斥（${getGroupLabel(gt, 'zh')}）：「${gem.nameZh}」vs「${prev.labelZh}」`,
            `Gem group conflict (${getGroupLabel(gt, 'en')}): "${gem.nameEn}" vs "${prev.labelEn}"`,
            'gem_group_conflict'
          );
        } else {
          seenGroups.set(gt, { kind: 'gem', labelZh: gem.nameZh, labelEn: gem.nameEn });
        }
      }
    }

    // Runes check
    const seenRunes = new Set();
    const isBowgun = isBowgunItem(item);
    for (const r of d.runes) {
      if (!r.runeGuid || r.runeGuid === '0') continue;
      const rn = runesMap[r.runeGuid];
      if (!rn) {
        addIssue(true, `未知符文 GUID: ${r.runeGuid}`, `Unknown rune GUID: ${r.runeGuid}`, 'rune_unknown');
        continue;
      }
      if (!cap.canHaveRunes) {
        addIssue(true, '该部位不可镶嵌符文', 'Item cannot hold runes', 'rune_unsupported');
        continue;
      }
      if (isBowgun) {
        addIssue(true, `弩机不可镶嵌符文「${rn.nameZh}」`, `Bowgun cannot hold rune "${rn.nameEn}"`, 'rune_bowgun');
        continue;
      }
      if (seenRunes.has(rn.guid)) {
        addIssue(true, `符文重复：「${rn.nameZh}」`, `Duplicate rune: "${rn.nameEn}"`, 'rune_dup');
      }
      seenRunes.add(rn.guid);
      if (rn.compatibleClasses.length > 0 && !rn.compatibleClasses.includes(item.weaponClass)) {
        addIssue(
          strict,
          `符文「${rn.nameZh}」与当前武器类型不兼容`,
          `Rune "${rn.nameEn}" is incompatible with this weapon class`,
          'rune_class'
        );
      }
    }

    return {
      valid: hardErrors.length === 0,
      hardErrors,
      ruleWarnings,
      budget,
    };
  }

  function autoNormalizeDraft(draft) {
    const d = cloneDraft(draft);
    const changesZh = [];
    const changesEn = [];
    const item = getItemProfile(d.itemGuid);
    if (!item) {
      return { draft: d, changesZh, changesEn };
    }
    const cap = item.capabilities || defaultCapabilities();

    // 1. Rarity normalization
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
        if (!isPurple && nonPurpleCount >= 4) {
          changesZh.push(`常规词条已达上限 4，已移除「${def.nameZh}」`);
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

    // 4. Sockets & gems cleanup
    const maxAllowedSockets = !cap.canHaveSockets
      ? 0
      : cap.isUnique
      ? clamp(1 + d.extraGemSlots, 0, 4)
      : d.rarity === 0
      ? 4
      : Math.min(3, Math.max(0, 4 - nonPurpleCount));

    let curSlots = cap.isUnique ? maxAllowedSockets : (d.potentialGemSlots ?? d.gems.filter(Boolean).length);
    if (!cap.canHaveSockets) {
      if (curSlots > 0 || d.gems.some(Boolean)) {
        changesZh.push('该装备不支持宝石槽，已清空宝石与孔位');
        changesEn.push('Cleared gems and sockets (unsupported item)');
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
        keptGems.push({ ...g, enchGuid: resolved ? resolved.guid : g.enchGuid });
      }
      d.gems = keptGems;
    }

    // 5. Recompute links after socket cleanup, including automatic Unique links.
    const { fusionLinks } = getSlotBudget(d);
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

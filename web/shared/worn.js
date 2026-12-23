/* ============================================================================
 * Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
 * NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
 * Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
 *                    https://pan.quark.cn/s/f2975fac53da
 * Free non-commercial sharing & derivative works are permitted ONLY if 100%
 * free with full MoonKnight / Venompool888 attribution preserved. Commercial
 * use, monetization, resale, paid bundling, or removing author attribution
 * (manually or via automated/AI tools) is strictly prohibited.
 * See LICENSE and NOTICE in the repository root.
 * ============================================================================ */

import { BAG_FILTER_TABS, t } from './i18n.js';
import { spriteUrl } from './sprites.js';

// "All" still applies to the item catalogue, which includes unequipped items.
export const inventoryTabs = [
  { ...BAG_FILTER_TABS[0], key: 'worn', labelZh: '全身', labelEn: 'Worn' },
  ...BAG_FILTER_TABS.slice(1),
];

function hand(index, fallback) {
  return Number.isInteger(index) && index >= 0 && index <= 2 ? index : fallback;
}
export function handKey(s) {
  const right = hand(s?.activeHandIndex, 0);
  return right * 3 + hand(s?.activeOffhandIndex, right);
}

// Mirror the six rows in the game's equipment view, preserving empty slots.
export function wornSlots(s, items) {
  const key = handKey(s);
  const slots = [9 + Math.floor(key / 3), 5 + key % 3, 0, 1, 2, 3, 12, 13, 14, 28, 29, 30, 31, 32, 33];
  const worn = new Map(items.filter(item => item.equipped).map(item => [item.equipSlotIndex, item]));
  return slots.map(slot => worn.get(slot) || null);
}

const silhouettes = ['Mainhand', 'Offhand', 'Helm', 'Body', 'Pants', 'Gloves', 'Ring', 'Ring', 'Ring'];
export function emptyWornSlot(index) {
  const tile = document.createElement('div');
  tile.className = 'worn-empty';
  tile.setAttribute('aria-hidden', 'true');
  if (index < silhouettes.length) {
    const icon = document.createElement('img');
    icon.alt = '';
    const src = spriteUrl('SlotSilhouette' + silhouettes[index]);
    if (src) icon.src = src;
    tile.appendChild(icon);
  } else {
    tile.textContent = t('工具 ', 'Tool ') + (index - 8);
  }
  return tile;
}

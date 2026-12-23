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

import { MULTIPLIER_META } from './api.js';
import { t } from './i18n.js';

function snap(n, { min, max, step }) {
  const stepsPerUnit = 1 / step;
  return Math.round(Math.max(min, Math.min(max, n)) * stepsPerUnit) / stepsPerUnit;
}

function bindRow(field, meta, { mobile, revision, send, tap }) {
  const chips = [...document.querySelectorAll(`[data-qol-mult="${field}"]`)];
  const row = chips[0].closest('.qol-mult-card, .qol-mult-row');
  const slider = row.querySelector('input[type="range"]');
  const edit = row.querySelector('.rate-edit');
  const badge = row.querySelector('.qol-scope-pill, .badge');
  const realm = meta.scope === 'realm';
  const title = row.querySelector('.qol-speed-head > span, .qol-mult-head > span');
  let live = 1, pending = null, timer = null;
  slider.step = edit.step = String(meta.step);

  function cancel() {
    clearTimeout(timer);
    pending = null;
  }
  function display(n, typing = false) {
    slider.value = String(n);
    if (!typing) edit.value = n.toFixed(meta.integer ? 0 : 2);
    row.classList.toggle('is-boosted', n > 1);
    for (const chip of chips) {
      const selected = n === Number(chip.dataset.val);
      chip.classList.toggle('is-active', selected);
      chip.setAttribute('aria-pressed', String(selected));
    }
  }
  function current(control) {
    return !control.disabled && Number.isSafeInteger(revision()) &&
      control.dataset.worldRev === String(revision());
  }
  function commit(control, raw) {
    cancel();
    if (!current(control) || !Number.isFinite(raw) || (meta.integer && !Number.isInteger(raw))) {
      display(live);
      return;
    }
    const n = snap(raw, meta);
    display(n);
    send({ [field]: n, worldRevision: revision() }).catch(() => {});
  }
  slider.addEventListener('input', () => {
    if (!current(slider)) return;
    cancel();
    pending = slider;
    const n = snap(slider.valueAsNumber, meta);
    display(n);
    if (mobile) timer = setTimeout(() => commit(slider, n), 150);
  });
  slider.addEventListener('change', () => commit(slider, slider.valueAsNumber));
  edit.addEventListener('input', () => {
    cancel();
    pending = edit;
    if (Number.isFinite(edit.valueAsNumber)) display(snap(edit.valueAsNumber, meta), true);
  });
  edit.addEventListener('change', () => commit(edit, edit.valueAsNumber));
  edit.addEventListener('blur', () => {
    if (pending === edit) { cancel(); display(live); }
  });
  edit.addEventListener('keydown', e => {
    if (e.key === 'Escape') {
      e.preventDefault();
      cancel();
      display(live);
    } else if (e.key === 'Enter') {
      e.preventDefault();
      edit.blur();
    }
  });
  for (const chip of chips) chip.addEventListener('click', () => {
    if (!current(chip)) return;
    tap();
    commit(chip, Number(chip.dataset.val));
  });

  function update(s, realmAllowed) {
    const rev = Number.isSafeInteger(s?.worldRevision) ? String(s.worldRevision) : '';
    const avail = Boolean(rev && (realm ? realmAllowed : s.writeAllowed) && s.qol?.[meta.availKey]);
    if (!avail || rev !== slider.dataset.worldRev) cancel();
    live = snap(Number(s?.qol?.[field] ?? s?.toggles?.[field]) || 1, meta);
    if (!pending) display(live);
    for (const control of [slider, edit, ...chips]) {
      control.dataset.worldRev = rev;
      control.disabled = !avail;
    }
    if (title) edit.setAttribute('aria-label', title.textContent);
    badge.textContent = realm
      ? (s?.riskModeActive ? t('风险解锁', 'Risk unlocked') : t('仅单人', 'Solo only'))
      : t('个人 · 联机可用', 'Personal · Co-op OK');
    badge.className = mobile
      ? `qol-scope-pill ${!avail ? 'is-muted' : realm ? 'is-realm' : 'is-personal'}`
      : `badge ${!avail ? 'badge-muted' : !realm ? 'badge-green' : s?.riskModeActive ? 'badge-amber' : 'badge-gold'}`;
  }
  return { update, cancel };
}

export function createRateControls(options) {
  const rows = Object.entries(MULTIPLIER_META).map(([field, meta]) => bindRow(field, meta, options));
  return {
    update: (s, realmAllowed) => rows.forEach(row => row.update(s, realmAllowed)),
    cancel: () => rows.forEach(row => row.cancel()),
  };
}

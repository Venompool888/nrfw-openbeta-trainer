#!/usr/bin/env node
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
// Builds the player-friendly Quark Drive distribution folder:
//   mods/OpenBetaTrainer/dist/quark_stage_v<version>/
// including:
//   - 【必看】当前最新_v<version>_使用与更新说明.txt
//   - NRFW_OpenBeta_Trainer_v<version>.exe
//   - 01_使用图文指南与说明书/
//       ├── 01_一图看懂使用_高清功能图解.png   (2560x1440 dark-gold visual guide)
//       ├── 02_详细使用说明与常见问题FAQ.txt
//       └── 03_更新日志_v<version>.txt

import crypto from 'node:crypto';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { resolveOpenBetaRoot, resolveSharp } from './resolve_paths.mjs';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const trainerRoot = path.resolve(__dirname, '..');
const MOONKNIGHT_VENOMPOOL_AUTHOR = 'MoonKnight (Venompool888 / venompool)';
const MOONKNIGHT_VENOMPOOL_FREEWARE_BANNER = `原创作者：${MOONKNIGHT_VENOMPOOL_AUTHOR} · 允许免费传播与非商用二开（须保留署名） · 严禁任何形式盈利/倒卖/收费打包 · 花钱买到的请立刻退款举报`;

const LINKS = {
  trainerQuark: 'https://pan.quark.cn/s/f2975fac53da',
  trainerGithub: 'https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest',
  zhQuark: 'https://pan.quark.cn/s/41f4b68413eb',
  zhGithub: 'https://github.com/Venompool888/nrfw-zh/releases/latest',
};

function parseArgs(argv) {
  const opts = {
    version: '0.4.0',
    exe: null,
    apk: null,
    out: null,
    tab0: null,
    tab1: null,
    tab2: null,
    skipGuide: false,
  };
  for (let i = 0; i < argv.length; i++) {
    const k = argv[i];
    const v = argv[i + 1];
    if (k === '--version' && v) { opts.version = v; i++; }
    else if (k === '--exe' && v) { opts.exe = path.resolve(v); i++; }
    else if (k === '--apk' && v) { opts.apk = path.resolve(v); i++; }
    else if (k === '--out' && v) { opts.out = path.resolve(v); i++; }
    else if (k === '--tab0' && v) { opts.tab0 = path.resolve(v); i++; }
    else if (k === '--tab1' && v) { opts.tab1 = path.resolve(v); i++; }
    else if (k === '--tab2' && v) { opts.tab2 = path.resolve(v); i++; }
    else if (k === '--skip-guide') { opts.skipGuide = true; }
  }
  if (!opts.exe) {
    opts.exe = path.join(trainerRoot, 'dist', `NRFW_OpenBeta_Trainer_v${opts.version}.exe`);
  }
  if (!opts.apk) {
    const candidateApk = path.join(trainerRoot, 'dist', `NRFW_OpenBeta_Companion_v${opts.version}.apk`);
    if (fs.existsSync(candidateApk)) {
      opts.apk = candidateApk;
    }
  }
  if (!opts.out) {
    opts.out = path.join(trainerRoot, 'dist', `quark_stage_v${opts.version}`);
  }
  return opts;
}

function findBrowserExe() {
  const candidates = [
    'C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe',
    'C:\\Program Files\\Microsoft\\Edge\\Application\\msedge.exe',
    'C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe',
  ];
  for (const p of candidates) {
    if (fs.existsSync(p)) return p;
  }
  throw new Error('Could not find msedge.exe or chrome.exe for high-DPI HTML visual guide rendering.');
}

function fileToDataUrl(filePath, mime) {
  const buf = fs.readFileSync(filePath);
  return `data:${mime};base64,${buf.toString('base64')}`;
}

function sha256HexUpper(filePath) {
  const buf = fs.readFileSync(filePath);
  return crypto.createHash('sha256').update(buf).digest('hex').toUpperCase();
}

function writeTextCrlf(filePath, text) {
  const normalized = text.replace(/\r?\n/g, '\r\n');
  fs.writeFileSync(filePath, normalized, 'utf8');
}

async function prepareCleanBackdropDataUrl(uiKitRoot, sharp) {
  // Crop out the right-hand white fog strip of loadingScreenBgWide__8.png so the
  // dark hand-inked Sacrament architecture fills 2560x1440 cleanly.
  const src = path.join(uiKitRoot, '02-backgrounds-loading-realms', '加载画面', 'loadingScreenBgWide__8.png');
  const meta = await sharp(src).metadata();
  const cropW = Math.round(meta.width * 0.78);
  const buf = await sharp(src)
    .extract({ left: 0, top: 0, width: cropW, height: meta.height })
    .resize(2560, 1440, { fit: 'cover', position: 'center', kernel: sharp.kernel.lanczos3 })
    .modulate({ brightness: 0.72, saturation: 0.9 })
    .jpeg({ quality: 90 })
    .toBuffer();
  return `data:image/jpeg;base64,${buf.toString('base64')}`;
}

async function buildVisualGuidePng(opts, outPngPath) {
  for (const [label, p] of [['tab0', opts.tab0], ['tab1', opts.tab1], ['tab2', opts.tab2]]) {
    if (!p || !fs.existsSync(p)) {
      throw new Error(`Missing screenshot for --${label}: ${p || '(not provided)'}`);
    }
  }

  // Text-only staging also runs in clean worktrees without the artwork archive.
  const kit = path.join('ui-kit', 'NRFW-Open-Beta-UI');
  const uiKitRoot = path.join(resolveOpenBetaRoot(trainerRoot, kit), kit);
  const sharp = resolveSharp(trainerRoot);
  const fontBoldUrl = pathToFileURL(
    path.join(uiKitRoot, '11-ui-fonts', '中日韩', 'NotoSerifSC-Bold.otf')
  ).href;
  const fontRegUrl = pathToFileURL(
    path.join(uiKitRoot, '11-ui-fonts', '中日韩', 'NotoSerifSC-Regular.otf')
  ).href;

  const backdropDataUrl = await prepareCleanBackdropDataUrl(uiKitRoot, sharp);
  const logoDataUrl = fileToDataUrl(
    path.join(uiKitRoot, '10-official-media-kit', '标志', 'nrftw-logo-horizontal.png'),
    'image/png'
  );
  const dividerDataUrl = fileToDataUrl(
    path.join(uiKitRoot, '01-ui-frames-panels', '花纹与分隔线', 'uiWickedDivider.png'),
    'image/png'
  );
  const goldCoinDataUrl = fileToDataUrl(
    path.join(uiKitRoot, '07-icons-hud-input-glyphs', '货币', 'uiHudMoneyGoldIcon.png'),
    'image/png'
  );
  const gloamseedDataUrl = fileToDataUrl(
    path.join(uiKitRoot, '05-icons-items-equipment', '道具与材料', 'gloamseed.png'),
    'image/png'
  );

  const tab0DataUrl = fileToDataUrl(opts.tab0, 'image/png');
  const tab1DataUrl = fileToDataUrl(opts.tab1, 'image/png');
  const tab2DataUrl = fileToDataUrl(opts.tab2, 'image/png');

  const html = `<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8" />
<style>
  @font-face {
    font-family: 'NrfwSerif';
    src: url('${fontRegUrl}') format('opentype');
    font-weight: 400;
    font-style: normal;
  }
  @font-face {
    font-family: 'NrfwSerif';
    src: url('${fontBoldUrl}') format('opentype');
    font-weight: 700;
    font-style: normal;
  }

  * { box-sizing: border-box; margin: 0; padding: 0; }
  html, body {
    width: 2560px;
    height: 1440px;
    overflow: hidden;
    background: #0b0a0d;
    color: #efe5cf;
    font-family: 'NrfwSerif', 'Microsoft YaHei', sans-serif;
    -webkit-font-smoothing: antialiased;
  }

  .canvas {
    position: relative;
    width: 2560px;
    height: 1440px;
    padding: 36px 48px 34px 48px;
    display: flex;
    flex-direction: column;
    justify-content: space-between;
    background:
      radial-gradient(ellipse 70% 50% at 18% 8%, rgba(212, 160, 74, 0.16), transparent 65%),
      radial-gradient(ellipse 55% 45% at 85% 92%, rgba(164, 108, 42, 0.14), transparent 65%),
      linear-gradient(180deg, rgba(10, 9, 13, 0.78) 0%, rgba(11, 10, 14, 0.86) 52%, rgba(8, 7, 10, 0.94) 100%),
      url('${backdropDataUrl}') center/cover no-repeat;
  }

  /* Subtle outer gold hairline frame */
  .canvas::before {
    content: '';
    position: absolute;
    inset: 14px;
    border: 1px solid rgba(216, 178, 106, 0.28);
    pointer-events: none;
  }

  /* HEADER */
  .header {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 28px;
  }

  .brand-left {
    display: flex;
    align-items: center;
    gap: 26px;
  }

  .logo-img {
    height: 82px;
    width: auto;
    filter: drop-shadow(0 4px 16px rgba(0, 0, 0, 0.85));
  }

  .title-block {
    display: flex;
    flex-direction: column;
    gap: 6px;
  }

  .title-row {
    display: flex;
    align-items: center;
    gap: 16px;
  }

  .main-title {
    font-size: 46px;
    font-weight: 700;
    letter-spacing: 2px;
    color: #f6ead0;
    text-shadow: 0 3px 14px rgba(0, 0, 0, 0.9);
    line-height: 1.1;
  }

  .ver-pill {
    font-family: 'Microsoft YaHei', sans-serif;
    font-size: 20px;
    font-weight: 700;
    color: #16110a;
    background: linear-gradient(180deg, #f3d285 0%, #c8943c 100%);
    padding: 5px 16px;
    border-radius: 6px;
    letter-spacing: 0.5px;
    box-shadow: 0 2px 10px rgba(212, 160, 74, 0.35);
  }

  .subtitle {
    font-family: 'Microsoft YaHei', sans-serif;
    font-size: 20px;
    color: #c9bca2;
    letter-spacing: 0.6px;
  }
  .subtitle b { color: #ebd094; font-weight: 700; }

  /* HOTKEY BAR */
  .hotkey-bar {
    display: flex;
    align-items: center;
    gap: 7px;
    padding: 14px 10px;
    background: linear-gradient(180deg, rgba(28, 23, 21, 0.92), rgba(16, 13, 14, 0.94));
    border: 1px solid rgba(212, 170, 96, 0.42);
    border-radius: 10px;
    box-shadow: 0 8px 24px rgba(0, 0, 0, 0.55);
  }

  .hotkey-label {
    font-size: 20px;
    font-weight: 700;
    color: #e6c278;
    margin-right: 4px;
    white-space: nowrap;
  }

  .hk-item {
    display: flex;
    align-items: center;
    gap: 7px;
    padding: 5px 6px;
    background: rgba(255, 235, 195, 0.04);
    border: 1px solid rgba(212, 170, 96, 0.22);
    border-radius: 6px;
    font-family: 'Microsoft YaHei', sans-serif;
    font-size: 17px;
    color: #e6dcc8;
    white-space: nowrap;
  }

  .hk-key {
    display: inline-block;
    min-width: 34px;
    text-align: center;
    padding: 2px 7px;
    border-radius: 4px;
    font-weight: 700;
    font-size: 16px;
    color: #f8dfa4;
    background: linear-gradient(180deg, #352b22, #1e1813);
    border: 1px solid rgba(230, 190, 114, 0.55);
    box-shadow: inset 0 1px 0 rgba(255, 240, 200, 0.2);
  }
  .hk-key.f9 {
    color: #9be8d8;
    border-color: rgba(110, 210, 190, 0.55);
    background: linear-gradient(180deg, #1b312f, #111e1d);
  }

  /* DIVIDER */
  .divider-wrap {
    width: 100%;
    height: 18px;
    display: flex;
    align-items: center;
    justify-content: center;
    margin: 4px 0 6px 0;
  }
  .divider-wrap img {
    width: 100%;
    height: 16px;
    object-fit: fill;
    opacity: 0.92;
    filter: brightness(1.35) sepia(0.45) saturate(1.4);
  }

  /* 3-COLUMN SCREENSHOT CARDS */
  .cards-grid {
    display: grid;
    grid-template-columns: repeat(3, 1fr);
    gap: 26px;
    flex: 1;
    min-height: 0;
    margin-bottom: 18px;
  }

  .card {
    display: flex;
    flex-direction: column;
    background: linear-gradient(180deg, rgba(24, 21, 24, 0.92) 0%, rgba(14, 13, 16, 0.96) 100%);
    border: 1px solid rgba(212, 170, 96, 0.36);
    border-radius: 12px;
    padding: 16px 18px 16px 18px;
    box-shadow: 0 14px 36px rgba(0, 0, 0, 0.65), inset 0 1px 0 rgba(255, 232, 185, 0.12);
    min-height: 0;
  }

  .card-head {
    display: flex;
    align-items: center;
    gap: 13px;
    margin-bottom: 12px;
  }

  .step-circle {
    width: 40px;
    height: 40px;
    border-radius: 50%;
    flex-shrink: 0;
    display: flex;
    align-items: center;
    justify-content: center;
    font-size: 22px;
    font-weight: 700;
    color: #f6dfa5;
    background: radial-gradient(circle at 35% 30%, #3d301d, #19140d);
    border: 2px solid #d7aa58;
    box-shadow: 0 0 12px rgba(215, 170, 88, 0.35);
  }

  .card-title-group {
    display: flex;
    flex-direction: column;
    gap: 1px;
  }

  .card-title {
    font-size: 26px;
    font-weight: 700;
    color: #f4e3bc;
    letter-spacing: 0.8px;
    line-height: 1.15;
  }

  .card-sub {
    font-family: 'Microsoft YaHei', sans-serif;
    font-size: 15px;
    color: #b4a58a;
  }

  .shot-frame {
    position: relative;
    height: 622px;
    flex: 0 0 622px;
    background: #121014;
    border: 1px solid rgba(226, 188, 118, 0.45);
    border-radius: 8px;
    overflow: hidden;
    display: flex;
    align-items: center;
    justify-content: center;
    box-shadow: 0 8px 22px rgba(0, 0, 0, 0.7);
  }

  .shot-frame img {
    width: 100%;
    height: 100%;
    object-fit: contain;
    display: block;
  }

  .callouts {
    margin-top: 12px;
    flex: 1;
    display: flex;
    flex-direction: column;
    justify-content: center;
    gap: 7px;
    font-family: 'Microsoft YaHei', sans-serif;
    font-size: 17px;
    line-height: 1.38;
    color: #dfd5c2;
  }

  .callout-row {
    display: flex;
    align-items: flex-start;
    gap: 9px;
  }

  .diamond {
    color: #dfa951;
    font-size: 13px;
    margin-top: 4px;
    flex-shrink: 0;
  }

  .hl { color: #f6d58e; font-weight: 700; }
  .hl-teal { color: #8ae4d4; font-weight: 700; }

  /* BOTTOM BAR: QUICKSTART + PERMANENT LINKS */
  .bottom-grid {
    display: grid;
    grid-template-columns: 1.62fr 1fr;
    gap: 24px;
    height: 238px;
  }

  .panel-box {
    background: linear-gradient(180deg, rgba(24, 20, 22, 0.94) 0%, rgba(14, 12, 15, 0.97) 100%);
    border: 1px solid rgba(212, 170, 96, 0.38);
    border-radius: 12px;
    padding: 16px 22px;
    box-shadow: 0 10px 28px rgba(0, 0, 0, 0.6);
    display: flex;
    flex-direction: column;
    justify-content: space-between;
  }

  .panel-heading {
    display: flex;
    align-items: center;
    justify-content: space-between;
    margin-bottom: 10px;
  }

  .panel-heading-left {
    display: flex;
    align-items: center;
    gap: 12px;
  }

  .panel-heading h2 {
    font-size: 25px;
    font-weight: 700;
    color: #f2da9e;
    letter-spacing: 1px;
  }

  .panel-tag {
    font-family: 'Microsoft YaHei', sans-serif;
    font-size: 15px;
    color: #d6c5a3;
    background: rgba(215, 170, 88, 0.14);
    border: 1px solid rgba(215, 170, 88, 0.32);
    padding: 3px 12px;
    border-radius: 99px;
  }

  .steps-4 {
    display: grid;
    grid-template-columns: repeat(4, 1fr);
    gap: 14px;
    flex: 1;
  }

  .mini-step {
    background: rgba(255, 238, 204, 0.035);
    border: 1px solid rgba(212, 170, 96, 0.2);
    border-radius: 8px;
    padding: 11px 13px;
    display: flex;
    flex-direction: column;
    gap: 6px;
  }

  .mini-step-top {
    display: flex;
    align-items: center;
    gap: 9px;
  }

  .mini-badge {
    width: 28px;
    height: 28px;
    border-radius: 50%;
    flex-shrink: 0;
    display: flex;
    align-items: center;
    justify-content: center;
    font-size: 15px;
    font-weight: 700;
    color: #16110a;
    background: linear-gradient(180deg, #f3d285, #c8943c);
  }

  .mini-step-title {
    font-size: 19px;
    font-weight: 700;
    color: #f4e3bc;
  }

  .mini-step-desc {
    font-family: 'Microsoft YaHei', sans-serif;
    font-size: 15.5px;
    line-height: 1.42;
    color: #cfc4b0;
  }

  /* LINKS PANEL */
  .links-list {
    display: flex;
    flex-direction: column;
    gap: 10px;
    flex: 1;
    justify-content: center;
  }

  .link-row {
    display: flex;
    align-items: center;
    gap: 12px;
    padding: 8px 13px;
    background: rgba(255, 236, 196, 0.04);
    border: 1px solid rgba(212, 170, 96, 0.22);
    border-radius: 8px;
    font-family: 'Microsoft YaHei', sans-serif;
  }

  .link-icon {
    width: 30px;
    height: 30px;
    object-fit: contain;
    flex-shrink: 0;
  }

  .link-meta {
    display: flex;
    flex-direction: column;
    gap: 1px;
    min-width: 0;
  }

  .link-name {
    font-size: 15px;
    color: #d6c5a3;
    font-weight: 700;
  }

  .link-url {
    font-size: 16.5px;
    color: #9be8d8;
    font-weight: 700;
    letter-spacing: 0.2px;
    white-space: nowrap;
  }

  .link-url.gold { color: #f6d58e; }

  .footer-note {
    font-family: 'Microsoft YaHei', sans-serif;
    font-size: 14px;
    color: #9a8f7c;
    margin-top: 6px;
    display: flex;
    justify-content: space-between;
  }
</style>
</head>
<body>
  <div class="canvas">
    <!-- HEADER -->
    <div class="header">
      <div class="brand-left">
        <img class="logo-img" src="${logoDataUrl}" alt="No Rest for the Wicked" />
        <div class="title-block">
          <div class="title-row">
            <div class="main-title">职业公测 · 外部修改器功能图解</div>
            <div class="ver-pill">v${opts.version} · 单文件独立版</div>
          </div>
          <div class="subtitle">
            <b>${MOONKNIGHT_VENOMPOOL_FREEWARE_BANNER}</b><br/>
            <b>MoonKnight</b> · 电脑端单文件运行 · 安卓伴侣按需安装 · 请先备份存档 · 永久免费，禁止倒卖
          </div>
        </div>
      </div>

      <div class="hotkey-bar">
        <span class="hotkey-label">全局热键</span>
        <div class="hk-item"><span class="hk-key">F1</span>锁血</div>
        <div class="hk-item"><span class="hk-key">F2</span>锁体力</div>
        <div class="hk-item"><span class="hk-key">F3</span>无限专注</div>
        <div class="hk-item"><span class="hk-key">F4</span>无敌防死</div>
        <div class="hk-item"><span class="hk-key">F5</span>隐身</div>
        <div class="hk-item"><span class="hk-key">F6</span>无限耐久</div>
        <div class="hk-item"><span class="hk-key">F7</span>免费升级</div>
        <div class="hk-item"><span class="hk-key">Num 6</span>秒杀</div>
      </div>
    </div>

    <div class="divider-wrap">
      <img src="${dividerDataUrl}" alt="" />
    </div>

    <!-- 3 REAL SCREENSHOTS -->
    <div class="cards-grid">
      <!-- TAB 0 -->
      <div class="card">
        <div class="card-head">
          <div class="step-circle">2</div>
          <div class="card-title-group">
            <div class="card-title">核心与职业</div>
            <div class="card-sub">页签一 · 单人秒杀 / 小键盘快捷键</div>
          </div>
        </div>
        <div class="shot-frame">
          <img src="${tab0DataUrl}" alt="页签一 核心与职业" />
        </div>
        <div class="callouts">
          <div class="callout-row"><span class="diamond">◆</span><span>本地单人王国打开「扩展 · Num」，点击<span class="hl">「秒杀(单人慎用)」</span>。</span></div>
          <div class="callout-row"><span class="diamond">◆</span><span>开启 Num Lock 后按 <span class="hl">Num 6</span> 切换。关闭后伤害恢复正常。</span></div>
          <div class="callout-row"><span class="diamond">◆</span><span>剧情首领战前建议关闭秒杀，避免跳过战斗阶段。</span></div>
        </div>
      </div>

      <!-- TAB 1 -->
      <div class="card">
        <div class="card-head">
          <div class="step-circle">3</div>
          <div class="card-title-group">
            <div class="card-title">物品与背包</div>
            <div class="card-sub">页签三 · 全身装备 / 备用件 / 工坊精修</div>
          </div>
        </div>
        <div class="shot-frame">
          <img src="${tab1DataUrl}" alt="页签三 物品与背包" />
        </div>
        <div class="callouts">
          <div class="callout-row"><span class="diamond">◆</span><span>在<span class="hl">「全身」</span>查看穿戴中的物品，在「装备」选择备用件。</span></div>
          <div class="callout-row"><span class="diamond">◆</span><span>按 <span class="hl">Ctrl+4</span> 打开装备工坊 2.0，按职业或武器类型筛选。</span></div>
          <div class="callout-row"><span class="diamond">◆</span><span>修改装备前先备份存档。替换武器模板前先卸下武器。</span></div>
        </div>
      </div>

      <!-- TAB 2 -->
      <div class="card">
        <div class="card-head">
          <div class="step-circle">4</div>
          <div class="card-title-group">
            <div class="card-title">升级与伴侣</div>
            <div class="card-sub">页签五 · 检查更新 / 手机连接 / 汉化</div>
          </div>
        </div>
        <div class="shot-frame">
          <img src="${tab2DataUrl}" alt="页签五 升级与伴侣" />
        </div>
        <div class="callouts">
          <div class="callout-row"><span class="diamond">◆</span><span>仅用电脑时下载 EXE 即可。安卓伴侣请安装同版本 APK。</span></div>
          <div class="callout-row"><span class="diamond">◆</span><span>手机和电脑连入同一局域网。在电脑顶栏打开「网页」。</span></div>
          <div class="callout-row"><span class="diamond">◆</span><span>本页可检查更新。使用配套汉化包时可按 <span class="hl-teal">F9</span> 热重载。</span></div>
        </div>
      </div>
    </div>

    <!-- BOTTOM QUICKSTART + PERMANENT LINKS -->
    <div class="bottom-grid">
      <div class="panel-box">
        <div class="panel-heading">
          <div class="panel-heading-left">
            <div class="step-circle" style="width:34px;height:34px;font-size:19px;">1</div>
            <h2>单文件双击即用 · 10 秒上手指南</h2>
          </div>
          <span class="panel-tag">64 位 Windows 10 / 11 · Steam Open Beta</span>
        </div>

        <div class="steps-4">
          <div class="mini-step">
            <div class="mini-step-top">
              <div class="mini-badge">①</div>
              <div class="mini-step-title">放任意目录</div>
            </div>
            <div class="mini-step-desc">下载单个 <span class="hl">NRFW_OpenBeta_Trainer_v${opts.version}.exe</span> 到桌面即可，<span class="hl">无需放入游戏目录</span>。</div>
          </div>

          <div class="mini-step">
            <div class="mini-step-top">
              <div class="mini-badge">②</div>
              <div class="mini-step-title">启动并连接</div>
            </div>
            <div class="mini-step-desc">进入游戏世界后运行电脑端，等顶栏显示已连接并读出角色状态。</div>
          </div>

          <div class="mini-step">
            <div class="mini-step-top">
              <div class="mini-badge">③</div>
              <div class="mini-step-title">查看地图</div>
            </div>
            <div class="mini-step-desc">在「世界与导航」查看圣地岛或黑沟渠地图，追踪芬利和附近捷径。</div>
          </div>

          <div class="mini-step">
            <div class="mini-step-top">
              <div class="mini-badge">④</div>
              <div class="mini-step-title">安全退出</div>
            </div>
            <div class="mini-step-desc">退出前关闭临时开关。物品、等级和世界变化可写入存档，请提前备份。</div>
          </div>
        </div>
      </div>

      <div class="panel-box">
        <div class="panel-heading">
          <div class="panel-heading-left">
            <h2>永久下载渠道（建议收藏）</h2>
          </div>
          <span class="panel-tag">旧版自动清理 · 永不换链</span>
        </div>

        <div class="links-list">
          <div class="link-row">
            <img class="link-icon" src="${goldCoinDataUrl}" alt="" />
            <div class="link-meta">
              <div class="link-name">修改器 · 国内夸克网盘（永久免提取码）</div>
              <div class="link-url gold">https://pan.quark.cn/s/f2975fac53da</div>
            </div>
          </div>

          <div class="link-row">
            <img class="link-icon" src="${gloamseedDataUrl}" alt="" />
            <div class="link-meta">
              <div class="link-name">配套汉化优化补丁 (nrfw_zh) · 国内夸克网盘（免提取码）</div>
              <div class="link-url">${LINKS.zhQuark}</div>
            </div>
          </div>
        </div>

        <div class="footer-note">
          <span>© 2026 ${MOONKNIGHT_VENOMPOOL_AUTHOR} · 永久免费无偿·严禁倒卖</span>
          <span>仅限单人体验测试 · v${opts.version}</span>
        </div>
      </div>
    </div>
  </div>
</body>
</html>`;

  const tmpDir = fs.mkdtempSync(path.join(os.tmpdir(), 'nrfw-guide-'));
  const htmlPath = path.join(tmpDir, 'guide.html');
  const rawPngPath = path.join(tmpDir, 'guide_raw.png');
  fs.writeFileSync(htmlPath, html, 'utf8');

  const browser = findBrowserExe();
  try {
    execFileSync(
      browser,
      [
        '--headless=new',
        '--disable-gpu',
        '--no-sandbox',
        '--hide-scrollbars',
        '--force-device-scale-factor=1',
        '--window-size=2560,1440',
        `--screenshot=${rawPngPath}`,
        pathToFileURL(htmlPath).href,
      ],
      { stdio: 'pipe', timeout: 30000 }
    );

    if (!fs.existsSync(rawPngPath)) {
      throw new Error('Headless browser did not produce screenshot output.');
    }

    // Re-encode with sharp compressionLevel 9 to keep crisp lossless PNG compact
    const info = await sharp(rawPngPath)
      .png({ compressionLevel: 9, adaptiveFiltering: true })
      .toFile(outPngPath);

    const bytes = fs.statSync(outPngPath).size;
    console.log(
      `[build_quark_stage] Rendered visual guide: ${outPngPath} (${info.width}x${info.height}, ${(bytes / 1024 / 1024).toFixed(2)} MB)`
    );
  } finally {
    fs.rmSync(tmpDir, { recursive: true, force: true });
  }
}

function buildPinnedMustReadTxt(version, exeSize, exeSha256, apkInfo) {
  const exeName = `NRFW_OpenBeta_Trainer_v${version}.exe`;
  const apkBlock = apkInfo
    ? `\r\n  * ${apkInfo.name} (${apkInfo.size.toLocaleString('en-US')} 字节)\r\n    SHA-256: ${apkInfo.sha256}`
    : '';
  return `====================================================================
《恶意不息 (No Rest for the Wicked)》职业公测（Open Beta）外部修改器
====================================================================

■ 原创作者：${MOONKNIGHT_VENOMPOOL_AUTHOR}
■ ★ 版权与防倒卖严正声明：${MOONKNIGHT_VENOMPOOL_FREEWARE_BANNER}
■ 当前最新版本：v${version}
■ 永久免费，禁止倒卖。
■ 适用客户端：Steam《恶意不息》职业公测版（Open Beta · Unity 6 / IL2CPP）
■ 下载同版本 EXE 与 APK。只用电脑时无需安装安卓伴侣。修改存档前请先备份。
■ 永久链接说明：本夸克分享链接【永久有效、免提取码】！
  本目录仅保留最新版，建议收藏原分享链接。
  -> 修改器与安卓伴侣永久夸克链接：${LINKS.trainerQuark}
  -> 海外 GitHub 下载：            ${LINKS.trainerGithub}
  -> QQ 文件闪传备用入口：https://qfile.qq.com/q/HEeMhTzJOW

【本版更新与首次升级】
  - 在本地单人王国打开「核心与职业 → 扩展 · Num → 秒杀(单人慎用)」。已在游戏 37081 版实测，开启后秒杀生效，关闭后伤害恢复正常。
  - 按 Ctrl+4 打开装备工坊 2.0，可按职业和武器类型筛选、给采集工具附魔，并在符合条件的装备上预览第五、第六条词条。替换武器模板前请先卸下武器。
  - 改善低语传送和读图后的单人开关恢复，修复重复读图后采集倍率叠加的问题。
  - 退出旧版后运行 ${exeName}。旧版更新后若没有自动重启，请手动下载并运行新版。安卓伴侣请同步安装 v${version} 并重新连接，网页端请刷新。

====================================================================
【首次使用】
====================================================================
1. 直接下载本目录下的程序：【${exeName}】（电脑端修改器）
   * 放在桌面或电脑任意文件夹即可——【不需要】放到游戏安装目录！
   * 不需要解压、不需要安装任何运行库或额外配置文件。
   * 如需手机实时遥控，可同时下载安卓伴侣：【NRFW_OpenBeta_Companion_v${version}.apk】

2. 启动 Steam《恶意不息》Open Beta 并进入游戏世界，然后双击运行【${exeName}】。
   * 顶部状态栏亮绿显示「已连接 · PID · V+P」并跳出实时血量/体力/专注数值，即表示连接成功！
   * 若连接失败，先核对游戏版本、角色是否进入世界及程序权限。

3. 按当前王国可用状态选择功能：
   * 全局热键（完美避让汉化补丁的 F8 / F9）：
     - F1：实时锁血      - F2：实时锁体力      - F3：无限专注
     - F4：无敌防死      - F5：隐身模式（敌人无视玩家）
     - F6：无限耐久（持续保持装备/工具满耐久，维持耐久缩放词条最高加成）
     - F7：免费装备升级、附魔与达诺斯建造（仅限 37081、37072 或 36880 的本地单人王国，打开商人菜单前开启）
     - Num 6：切换一击必杀（仅限本地单人王国，请开启 Num Lock。剧情首领战前建议关闭）
   * 【核心与职业】：改角色等级 (1–60)、改塞利姆核心货币 (0–99,999)、改全部 24 个职业洞察（上限 60000）与解锁全职业。
   * 【世界与导航】查看圣地岛与黑沟渠地图、芬利位置和附近捷径。世界操作会影响王国，请先备份。
   * 【物品与背包】去「全身」选穿戴中的物品，去「装备」选备用件。点可堆叠物品可修改数量。
     支持配装预设（Loadouts）与一键神装锻造、改金/银/铜币与幽光之种、刷取 2,246 件物品（单人模式满格时掉到脚下）、编辑 4 孔潜能系统与 1,071 条词条，以及抄写台 950 项配方一键静默全解锁（SimBridge v12）。
   * 【装备工坊】按 Ctrl+4 打开工坊，从穿戴、背包或图鉴选择装备，预览等级、耐久、词条、宝石和符文。局域网网页端可通过 /forge/ 访问。
   * 【捷径与雷达】位于「世界与导航」内，可筛选并查看附近机关。
   * 【升级与伴侣】检查电脑端与汉化包更新。安卓端与网页伴侣请按下方步骤连接。

====================================================================
【手机 App 与网页版实时遥控连接教程（推荐同一 Wi-Fi / 同一局域网）】
====================================================================
* 请将电脑与手机连接到【同一个 Wi-Fi 或同一局域网】（电脑插网线 + 手机连同路由器 Wi-Fi 同属一个局域网）。
1. 电脑端点击顶栏「网页」按钮（远程服务默认严格关闭，每次启动需手动开启）。
2. 首次使用点击「申请放行防火墙 (UAC)」，为当前程序放行 TCP 入站与 mDNS (UDP 5353) 入站规则（覆盖 Private/Domain/Public，动态端口与 VPN 网卡均有效；随时可点「移除放行规则」撤销）。
3. 点击「启动服务」（端口留 0 由系统分配随机空闲端口，可选 4 位配对 PIN 码）。
4. 手机端任选一种方式连接：
   - 安卓 App 自动发现（推荐）：安装 NRFW_OpenBeta_Companion_v${version}.apk，同 Wi-Fi 打开即通过 mDNS 自动发现电脑，点击「连接」。
   - 扫码免安装网页版：用 App「扫码配对」或手机相机/浏览器扫码，自动跳转 Material 3 手机网页版 (/mobile/) 或桌面版 (/pc/)。
   - VPN 组网（Tailscale/ZeroTier/WireGuard）：电脑端下拉框切换到 [VPN] 网卡后扫码（内含主备多 IP 自动探测），或手动填 VPN IP + 动态端口 + PIN。

====================================================================
【图解、详细使用说明与常见问题】
====================================================================
点进本目录的文件夹：【01_使用图文指南与说明书】（网盘内无需下载，直接点开就能看）：
  - 01_一图看懂使用_高清功能图解.png   （常用页签、快捷键与上手步骤）
  - 02_详细使用说明与常见问题FAQ.txt    （热键、手机连接教程、文件校验与排查指南）
  - 03_更新日志_v${version}.txt               （v${version} 完整更新日志与 SHA-256 校验）

====================================================================
【配套推荐：恶意不息 Open Beta 汉化优化补丁 (nrfw_zh)】
====================================================================
本修改器与《恶意不息》Open Beta 汉化优化补丁完全兼容，并在「升级与伴侣」页签内置了
本地汉化检测、双通道更新以及「一键 F9 零重启热重载汉化」：
  -> 汉化包 · 国内夸克网盘（永久免提取码）：${LINKS.zhQuark}
  -> 汉化包 · 海外 GitHub Release：        ${LINKS.zhGithub}

====================================================================
【v${version} 文件完整性校验 (SHA-256)】
====================================================================
  * ${exeName} (${exeSize.toLocaleString('en-US')} 字节)
    SHA-256: ${exeSha256}${apkBlock}
`;
}

function buildFaqTxt(version) {
  const exeName = `NRFW_OpenBeta_Trainer_v${version}.exe`;
  return `====================================================================
《恶意不息》Open Beta 外部修改器 v${version} - 详细使用说明与常见问题 FAQ
====================================================================
★ ${MOONKNIGHT_VENOMPOOL_FREEWARE_BANNER}
★ © 2026 ${MOONKNIGHT_VENOMPOOL_AUTHOR}. All Rights Reserved (非商业署名许可：允许免费传播与非商用二开，须保留署名；严禁盈利倒卖或去署名).
★ 永久免费，禁止倒卖。请通过以下渠道获取同版本的电脑端和安卓伴侣。
  ${LINKS.trainerQuark}
  ${LINKS.trainerGithub}

【一、单文件用法与运行机制】
1. 真正单文件独立运行：
   - 只需保留 ${exeName} 这 1 个文件，放在桌面或任意常用目录即可。
   - 请勿把修改器放进游戏安装目录（本工具为纯外部进程内存工具，不修改也不向游戏目录写文件）。
   - 所有 2,234 个物品实景图标（覆盖 2,246 件物品中全部有图标资产）、25 个职业徽章、官方 UI 套件及永久夸克/GitHub 地址均已内嵌于单个 .exe。
   - 若你在「升级与伴侣」页签里手动指定过游戏目录或切换过语言，配置会自动保存在：
     %LOCALAPPDATA%\\NRFWOpenBetaTrainer\\updater_config.json
     不会在修改器旁边生成任何杂乱文件。
2. 零外部依赖：
   - 仅依赖 Windows 10/11 原生系统 DLL，无需安装 VC++ 运行库、.NET 或额外插件。
3. 退出自动还原：
   - 本工具通过标准 Windows API 同步游戏 Quantum 双帧状态（Verified + Predicted）。
   - 当你关闭 F1–F6 任意保护开关，或完全退出修改器时，会自动把游戏内的锁定/无敌/隐身标记还原为原始状态。
4. 防多开单实例保护与管理员平滑接管：
   - 同一时间仅允许运行 1 个修改器进程，彻底避免双份模拟桥接、状态还原互相覆盖与热键冲突。
   - 若已有普通权限窗口在运行、再以管理员权限启动（或点击「升级与伴侣 -> 以管理员重启」），新管理员进程会自动关闭旧普通窗口并平滑接管，彻底消除“右键管理员运行却被弹回普通权限旧窗口”的假提权陷阱。
   - 若同权限重复启动，新进程会立即退出并自动唤起/还原已有窗口；同时支持跨 UAC 权限唤醒与旧版本（v0.3.4 及更早）窗口检测。

【二、全局热键一览（零冲突设计）】
  F1  -  实时锁血（锁定生命值并持续维持满血）
  F2  -  实时锁体力（锁定体力并持续维持满体力）
  F3  -  无限专注（锁定专注值并持续维持满专注）
  F4  -  无敌防死（开启无敌与防死保护）
  F5  -  隐身模式（敌人忽略玩家仇恨）
  F6  -  无限耐久（持续保持已装备装备、工具、火把、鱼竿及背包内受损物品满耐久，使 *ScalesWithDurability 词条始终维持最高加成；开启 F6 前已归 0 损坏的物品如需恢复词条加成，请卸下后重新装备）
  F7  -  免费装备升级、附魔与达诺斯建造（仅限 37081、37072 或 36880 的本地单人王国；打开商人菜单前开启，保留装备等级上限、项目条件及施工时间，关闭后重开菜单恢复原费用）
  Num 6  -  切换一击必杀（本地单人王国，需开启 Num Lock）。也可点击「核心与职业 → 扩展 · Num → 秒杀(单人慎用)」。
  * 特意避让 F8 / F9，完全不与汉化补丁 (nrfw_zh) 的 F8 切换译文 / F9 热重载冲突。

【三、五个页签的使用方法】
1. 页签一【核心与职业】
   - 实时状态：20Hz 显示原版手绘 HP / 体力 / 专注条与精确数值；支持窗口「置顶」与 QoL 便利开关套件（无视特质需求、无损钓鱼、仅钓稀有、弹反窗口倍率，仅限本地单人王国）。
   - 角色等级 (1–60) 与塞利姆核心 (0–99,999)：
     * 等级：输入目标等级按回车，或点 -1 / +1 / +5 / 设为 60；改级后自动重算血/体/专注上限。
     * 塞利姆核心：实时显示未花费塞利姆核心数量，支持手动输入或 -1 / +1 / +5 / +10（Verified + Predicted 双帧直写持久化，重开核心界面刷新显示）。
   - 职业洞察（全部 24 个 Open Beta 职业，上限 60000）：
     在 6×4 徽章网格中选择职业，支持单项修改、「全部职业 +10000 洞察」与「解锁全部职业发现」。
     * 提示：若修改洞察时游戏里正好开着职业面板，关闭重开或切一下职业标签即可看到最新数值。
   - 在「核心与职业」打开「倍率调节」。经验、职业洞察支持 1.00× 至 10.00×，每档 0.05×。采集掉落为 1 至 10 的整数倍，默认限单人王国。调回 1× 可恢复原倍率。
   - 输入小数后按回车或点到别处确认。例如 2.37× 会取最近一档 2.35×。

2. 页签二【世界与导航】
   - 在圣地岛地图上查看芬利和低语点，统一路由至最近已解锁黄低语点（大地图与小地图雷达结果一致）。图鉴会列出候选位置，实际位置以当前王国读取结果为准。
   - 补货、调整时间和天气需要本地单人王国，按钮变灰时请先确认王国和角色状态。
   - 圣地岛大地图和雷达按游戏地图切片定位。进入黑沟渠或酒窖时自动切换地图，也可用「黑沟渠」按钮手动切换。
   - 灾地消除仅处理状态和词缀，区域里的怪物可能保留。
   - 实时捷径雷达：仅在切入捷径视图且窗口未最小化时以 ~5Hz 扫描周围踢落梯子/绳索、吊桥、单向捷径门、闸门/桥梁/升降梯拉杆、活板门、钥匙门与转动舵轮；内置全图 182 处物理捷径（235 个运行时 InstanceGuid）与 56 个区域坐标框。
   - 多维筛选与搜索：支持「仅核心捷径」「仅未开启」「类型」「半径 (5m / 20m / 50m / 100m / 全图)」以及 Ctrl+F 关键词筛选。
   - 选择目标后点击「开启捷径」或「关闭/还原」。双击、Enter 和「开启最近未开捷径」只用于开启。舵轮可以单独转动或复位。
   - 旧存档中的捷径若被反向关闭，进入对应区域，保留「包含已开启」，选中拉杆后点击「开启捷径」或「修复捷径」。等机关停止移动后刷新。没有可逆机关的剧情捷径无法关闭。

3. 页签三【物品与背包】
   - 选中装备后可保存配装预设（Loadouts）。「锻造选中」支持一键神装锻造与修改所选装备，「生成新件」按模板生成基础物品。切换角色或替换物品后请重新选择目标（内置 ItemRef 与会话身份校验，防止过时误改）。
   - 左侧物品栏
     * 顶部可直接修改「金币」和「坩埚货币（幽光之种）」，或在搜索框输入物品名/词条名筛选背包。
     * 「物品与背包」新增「全身」。当前主副手、护甲、戒指和六个工具槽按穿戴位置显示。已装备的物品从「装备」页隐藏，同款备用件仍可选。
     * 其他分类保留食物、消耗、材料和杂物。换装后按当前穿戴状态刷新。
     * 【点击格子秒改数量】：点击任意可堆叠物品（材料、食物、消耗品等），格子旁会自动弹出浮动输入框，直接输入数量按回车（或点 ×10 / ×99）即可即时生效。
     * 【不可堆叠安全保护】：武器、防具、工具、戒指等不可堆叠物品会自动拦截堆叠修改，防止背包数据错乱。
   - 右上【选中物品详情】：一键调整等级（常规强化上限 34 级）、稀有度 (白/蓝/紫/金)、数量、一键满耐久，并支持完整潜能编辑（白装 1–4 孔 / 蓝紫装 0–3 孔且常规词条+孔位≤4、白装非副手融合连结 0–2、潜能点数 0–999；独特非戒指仍支持最多 3 个额外孔）。
   - 右下模式一【刷装备 / 物品替换】：内置 2,246 件 Open Beta 全量物品库（带实景缩略图，已通过 oldZh/本地化回退补全 360 项遗漏中文译名），按中/英文名、武器类型、职业或套装搜索，支持「添加到背包」或「替换选中槽位」（烟斗类武器安全锁定白装直出，已装备槽位禁止跨大类替换）。
     * 【已装备安全保护】：已穿戴在身上的槽位禁止跨大类替换（例如不能把已装备的胸甲直接换成大剑），请先在游戏内卸下，或先选中背包里未装备的普通格子再替换。
   - 右下模式二【词条搜索与编辑】：内置 1,071 条词条（已自动区分新版/旧版/来源无重名歧义），支持按「暴击 / 生命 / 攻击 / 专注 / 吸血 / 护甲」等关键词搜索，自由添加/替换/移除/清空（最多 6 条）、调整阶级 (1–10) 与升华 (0–3) 或一键「全满级升华」，点「应用词条」立即重算属性。
     * 提示：若修改背包或词条时游戏里正打开着背包窗口，关闭再重开背包（或移开鼠标再悬停）即可刷新图标与浮窗说明。
   - 底部【抄写台配方一键全解锁】：实时显示「抄写台配方：X / 950」已学进度；一键通过 SimBridge v12 调用原生 RuntimeCharacterDataAPI::MarkItemKnown 分批静默解锁（64 项/帧、无弹窗轰炸、幂等跳过已学配方，并通过 KnownItemsViewAPI 即时刷新游戏抄写台 UI）。

4. 页签四【装备工坊 2.0】
   - 桌面工坊使用原生 Windows 界面，无需安装 WebView2，也不会自动启动局域网服务。局域网网页端可通过 /forge/ 访问，网页和桌面各自保存预设。
   - 左侧从「穿戴」「背包」选择已有装备，或点「新锻造」浏览图鉴。中间显示护甲预览、实时耐久和附魔效果。点词条可替换，点 T 调整阶级，点 + 调整升华。右侧配置基础属性、切面、宝石和符文。
   - 按 Ctrl+4 打开工坊，可按职业和武器类型筛选。右上角可切换「原版规则」和「深度自由」。桌面、网页和安卓伴侣使用一致的编辑规则。常规强化上限为 34 级。
   - 在「采集工具」选择镐、铲、樵夫斧或钓竿，再点「添加词条」。钓竿最高为魔法品质。替换武器模板前请先在游戏中卸下武器。

5. 页签五【升级与伴侣】
   - 检测到可直连下载的新版时，点击「更新并重启」。修改器准备好文件后会自动关闭并启动新版。也可点击「GitHub Release」或「前往夸克网盘」手动下载。
   - 永久夸克更新地址：界面始终展示并支持一键打开修改器与汉化包的永久夸克网盘分享链接（免提取码，每次更新覆盖为最新版）。
   - 汉化包检测与 F9 热重载：
     * 自动识别游戏目录与已安装的 version.dll 版本。
     * 点击「F9 热重载汉化」可在不切出游戏的情况下向运行中的游戏发送 F9 热重载指令并回显日志结果。

【v${version} 使用提示】
  - 旧版升级到本版时仍由旧版执行更新。若没有自动重启，请按下方说明手动升级一次。
  - 安卓伴侣与电脑端请使用相同版本，更新后重新连接。网页端请刷新。

【v0.4.5 起适用的游戏功能】
  - 适配 Steam 27657695（37081），更新背包、耐久和 F7。F7 仅用于本地单人王国，版本不匹配时保持关闭。
  - 电脑端装备工坊改用原生界面，可悬停预览词条数值。提灯掉落等级调整至 3，抄写台新增提灯配方。
  - 电脑、网页和安卓伴侣的「世界与导航」新增雪天和暴雨。选择「自动」恢复动态天气。
  - 修改装备或世界前，请先备份角色与王国存档。

【四、常见问题排查 (FAQ)】

Q：一击必杀开关是灰色的，或按 6 没反应，怎么办？
A：先确认已进入适配版本的本地单人王国。共享王国或无法识别的版本会禁用秒杀。
   打开 Num Lock 后按小键盘 6，或直接点击「核心与职业 → 扩展 · Num → 秒杀(单人慎用)」。
   护盾、免疫和防死机制仍按游戏规则生效。剧情首领战前建议关闭，避免跳过战斗阶段。关闭后伤害恢复正常。

Q：装备工坊为什么不能添加第五、第六条词条？
A：常规词条和宝石孔共用四格。支持瘟疫品质的装备已有四条常规词条时，点「添加词条」，查看可选的瘟疫增益、职业特质或诅咒。
   可用数量取决于装备类型和品质。确认预览后再应用修改。

Q：点「更新并重启」后窗口消失，或提示「更新脚本未就绪」，怎么办？
A：从 ${LINKS.trainerGithub} 或 ${LINKS.trainerQuark} 下载 ${exeName}。
   在「更新日志」中核对 SHA-256，退出旧版，放到有写入权限的目录后双击新版，确认标题显示 v${version}。
   如同名文件正由其他程序占用，请先关闭占用它的程序。确认新版可用后再清理旧文件，并更新桌面快捷方式。

Q1：Windows Defender 或杀毒软件报毒/把 .exe 删了怎么办？
A：先暂停运行并查看 Windows 安全中心的保护历史记录。核对文件来源和更新日志中的 SHA-256。
   如果来源或校验值有疑问，请勿运行。可将检测名称、版本和校验值反馈给作者核查。

Q2：顶部一直显示「未检测到游戏」「权限被拒」或「句柄被拦截」？
A：1) 确认正在运行的是 Steam《恶意不息》Open Beta（进程名 NoRestForTheWicked.exe），且已进入角色/游戏世界；
   2) 若显示「权限被拒」，请前往「升级与伴侣」页签点击「以管理员重启」（或右键 ${exeName} 选择「以管理员身份运行」）；
   3) 若已显示「✓ 已管理员运行」但仍报「权限被拒 (E5)」或「句柄被拦截」，请核对游戏版本并记录完整错误码。
   4) 如仍无法连接，请在「升级与伴侣」页签点击「复制诊断信息」并将粘贴内容反馈给作者排查。

Q3：游戏小更新后还能用吗？
A：本版面向 Build 27657695（37081）。游戏更新后部分功能可能不可用，请在「升级与伴侣」页查看适配说明。

Q4：会破坏存档或影响联机吗？
A：请先备份存档。等级、物品和世界操作可能写入存档。优先在本地单人王国使用，联机时个人效果可能回滚。可用范围以界面提示为准。

Q：圣地岛上人物或低语标记偏到水面怎么办？
A：退出旧版电脑程序，确认电脑端和安卓伴侣都已更新至 v${version}。重新启动局域网服务并连接，网页端关闭旧标签后重新打开。
   如果手动切换过地图，请切回圣地岛或打开跟随。如仍有偏移，请提供区域名称、附近低语点和两端同一位置的截图，注意遮挡配对码和二维码。

Q：穿上的装备怎么找不到了？
A：打开「全身」查看当前装备，备用武器组可在游戏内切换后查看。「装备」只显示未穿戴的物品。

Q：为什么采集不能设置 1.25×？
A：采集按整件计算，只提供整数倍。经验与职业洞察支持每档 0.05×。

Q5：手机 App 和网页版怎么连接？（推荐同一 Wi-Fi / 同一局域网）
A：1) 电脑与手机连接到【同一个 Wi-Fi / 同一局域网】（电脑插网线 + 手机连同路由器 Wi-Fi 属于同一局域网；请确保路由器未开启 AP 隔离 / 访客网络）。
   2) 打开电脑端修改器（远程服务默认关闭，每次启动需手动开启）：点击顶栏「网页 / LAN」按钮。
   3) 首次使用点击「申请放行防火墙 (UAC)」，系统会为当前修改器程序放行 TCP 入站与 UDP 5353 (mDNS) 入站规则（覆盖 Private/Domain/Public 配置文件以兼容 VPN 网卡；可随时点击「移除放行规则」撤销）。
   4) 点击「启动服务」——端口设为 0 会由系统自动分配空闲动态端口，并自动生成可选 4 位配对 PIN 码。
   5) 三种连接方式任选其一：
      - 安卓 App 自动发现（推荐）：安装 NRFW_OpenBeta_Companion_v${version}.apk（内置完整图标与手机界面），在同一 Wi-Fi / 局域网下打开即通过 mDNS（_nrfw-trainer._tcp.local.）自动发现电脑，点击「连接」。
      - 扫码直连 / 免安装网页版：使用 App 的「扫码配对」或手机相机/浏览器扫描电脑面板二维码（自动识别手机/电脑设备，跳转到 Material 3 手机网页版 /mobile/ 或桌面网页版 /pc/）。
      - VPN 组网（Tailscale / ZeroTier / WireGuard）：在电脑面板网卡下拉框切换至 [VPN] 地址后扫码（二维码内含主备多 IP，手机自动探测最快可达线路），或手动输入 VPN IP + 动态端口 + PIN。
`;
}

function buildChangelogTxt(version, exeSize, exeSha256, apkInfo) {
  const exeName = `NRFW_OpenBeta_Trainer_v${version}.exe`;
  const apkChecksumBlock = apkInfo
    ? `\r\n  文件名：${apkInfo.name}\r\n  大小：  ${apkInfo.size.toLocaleString('en-US')} 字节 (${(apkInfo.size / 1024 / 1024).toFixed(2)} MB)\r\n  SHA-256: ${apkInfo.sha256}`
    : '';
  return `====================================================================
《恶意不息》Open Beta 外部修改器 - 更新日志 (v${version})
====================================================================
★ ${MOONKNIGHT_VENOMPOOL_FREEWARE_BANNER}
★ © 2026 ${MOONKNIGHT_VENOMPOOL_AUTHOR}. All Rights Reserved (非商业署名许可：允许免费传播与非商用二开，须保留署名；严禁盈利倒卖或去署名).
★ 永久免费，禁止倒卖。

【永久下载渠道】
- 修改器 · 国内夸克网盘（永久免提取码）：${LINKS.trainerQuark}
- 修改器 · 海外 GitHub Release：        ${LINKS.trainerGithub}
- 汉化包 · 国内夸克网盘（永久免提取码）：${LINKS.zhQuark}
- 汉化包 · 海外 GitHub Release：        ${LINKS.zhGithub}

--------------------------------------------------------------------
■ v0.4.7 装备工坊 2.0 与单人一击必杀修复
  - 修复本地单人王国一击必杀开启后仍按普通伤害扣血的问题。维护者已在 37081 版实机确认，开启后秒杀生效，关闭后伤害恢复正常。小键盘 6 切换，剧情首领战前建议关闭。
  - 装备工坊 2.0 统一桌面、网页和安卓伴侣的编辑规则，支持职业和武器类型筛选、采集工具附魔，以及符合条件的装备第五、第六条词条预览。
  - 校准常规强化上限（34 级）、词条百分比、耐久和工具附魔数量。替换武器模板前请先卸下武器，修改装备前请备份存档。
  - 改善同一角色低语传送、读图后的单人开关恢复，修复 F7 可能影响锁血、无限体力和无限专注恢复的问题。
  - 采集倍率新增鲎等资源，修复重复读图后同一份资源再次叠加倍率的问题。
  - 退出旧版后运行新版 EXE。安卓伴侣请同步安装 v0.4.7 APK 并重新连接，网页端请刷新。

■ v0.4.6 Windows 更新后自动重启修复
  - 修复下载完成后旧版关闭、新版未启动的问题。更新脚本备好文件后才通知旧版退出。
  - 更新准备失败时保留当前窗口并提示手动下载。启动新版成功后才清理不同文件名的旧版。
  - 从旧版升级时若窗口没有重新打开，请手动下载并运行 v0.4.6 一次。安卓伴侣同步版本号，连接前请更新。

■ v0.4.5 Open Beta 37081
  - 适配 Steam 27657695（37081），更新背包、耐久和 F7。F7 仅用于本地单人王国，版本不匹配时保持关闭。
  - 电脑端装备工坊改用原生界面，可悬停预览词条数值。提灯掉落等级调整至 3，抄写台新增提灯配方。
  - 电脑、网页和安卓伴侣的「世界与导航」新增雪天和暴雨。选择「自动」恢复动态天气。
  - 已完成离线回归，真实交易和存档仍待实测。请先备份角色与王国。图解沿用旧版基础操作，功能以本版说明为准。

■ v0.4.4 圣地岛地图漂移紧急修复
- 修复圣地岛大地图和雷达的定位偏移。电脑端、网页和安卓伴侣按游戏地图切片的真实边界换算玩家、低语和芬利的位置。
- 修复电脑端拖动、缩放时底图和标记取整不一致的问题。黑沟渠与酒窖继续使用原有独立地图。此次修复不改变游戏内坐标或存档。
- 更新时先退出旧版修改器，再启动新版 EXE。使用安卓伴侣时请同时更新同版本 APK 并重新连接。使用网页版时请重新打开页面。

■ v0.4.3 更新内容
- 「物品与背包」新增「全身」。当前主副手、护甲、戒指和六个工具槽按穿戴位置显示。已装备的物品从「装备」页隐藏，同款备用件仍可选。
- 在「核心与职业」打开「倍率调节」。经验、职业洞察支持 1.00× 至 10.00×，每档 0.05×。采集掉落为 1 至 10 的整数倍，默认限单人王国。调回 1× 可恢复原倍率。
- 「世界与导航」支持黑沟渠地图。圣地岛使用 Open Beta 底图，隐藏尚未开放区域的完整地形，保留原有标记坐标。
- 修正塞利姆核心全解锁范围，涵盖 39 个商店核心和 9 个 Boss 脓液核心，保留已装备核心。新增单人消除灾地，可清除灾地状态和词缀，已生成的怪物可能仍在。
- 同步更新电脑端、网页和安卓伴侣，增加 QQ 文件闪传备用下载入口。

■ v0.4.2 更新内容
- 「世界与导航」整合芬利追踪、地图与雷达。雷达新增 5 米范围，室内也可查看方向提示。
- 装备工坊支持调整独特装备孔位，预览宝石组合效果。仅第一对宝石自动融合，提交前请核对预览。
- 修复单人读图及会话切换时的开关状态问题。联机时 F1–F6 仅作用于本人，可能回滚或不同步。F7 和扩展功能限本地单人使用。

■ v0.4.0 更新内容（装备定制工坊 · 三端 UI 重构 · 配装预设与 QoL · v0.3.9 核心 Bug 全面修复）
--------------------------------------------------------------------
1. 【重点修复 v0.3.9 反馈的多项高发 Bug】
   - 彻底修复过时编辑与目标漂移：严格校验 ItemRef 与会话身份，防止切换角色、切换王国或背包变动后误改其他装备。
   - 修复配装预设保存丢失 / 不可读问题，并修复轮询刷新时的瞬态帧抖动导致的控件状态回弹与回归。
   - 修复 ResolveActiveWorld 瞬态撕裂导致的会话误重置，并补充详细失败诊断日志。
   - 修复联机 / 刷装路径中的 CreateInto sret 别名、.Lfind_comp 失败返回码与 selfTestState 竞态问题。
   - 修复网页伴侣端 mobile.js 语法错误、pc.js canEditRealm 作用域遮蔽及 QoL 过时 revision 问题。
   - 修复装备工坊图鉴与背包装备网格在定高滚动容器下多行压扁重叠的问题（grid-auto-rows: max-content）。

2. 【全新「装备定制工坊 (Gear Forge Studio)」】
   - 桌面端新增内嵌 WebView2「装备工坊」页签（同时支持局域网网页端 /forge/ 访问），提供角色纸娃娃装备栏、全量 761+ 装备图鉴筛选与游戏原版质感实时检视卡。
   - 基于 Open Beta Build 27544212 / Quantum 数据逆向构建完整规则引擎：支持 8 槽符文兼容校验、4 槽宝石与族系/互斥校验、白装宝石融合（93 组协同配方）、词条/特质组互斥与升华编辑，纯双帧直写即时刷新。

3. 【三端 UI 大改版、配装预设、QoL 套件与世界路由】
   - Win32 原生桌面端、Web 电脑端与安卓伴侣 App 全面视觉与交互重构，统一黑曜石金边质感。
   - 新增配装预设（Loadouts）与一键神装锻造（God-Roll Forge）。
   - 新增 QoL 开关套件：无视特质需求、无损钓鱼、仅钓稀有、弹反窗口倍率（仅限本地单人王国，退出自动还原）。
   - 新增最近已解锁快速传送低语点统一路由（世界大地图与小地图雷达共享一致指引）。
   - 升级更新器 v2（完整 SemVer 2.0 预发布版本比较）与客户端/服务端严格版本一致性校验。

--------------------------------------------------------------------
■ v0.3.9 更新内容（适配 Open Beta Build 27544212 / 36880 · 5 页签改版与 6×4 职业徽章 · F7 免费升级 · 芬利仪表盘与世界地图 · 实验性联机）
--------------------------------------------------------------------
1. 【适配最新 Open Beta Build 27544212 (36880 / SVN 184993)】
   - 校准 Quantum._globals_ 位移偏移：WeatherState (0xB28→0xA80)、PersistentClock (0xA80→0xAE0)、PlagueState (0xAD8→0xB38)、ItemsPendingStatsUpdate (0xB88→0xB90)、RealmDifficultyLevel (0xB98→0xBA0)、ToggleIgnoreTraitRequirements (0xB9C→0xBA4)、ToggleLosslessFishing (0xB9D→0xBA5)、ToggleRareOnlyFishing (0xB9E→0xBA6)。
   - 校准 WeatherSystemState 位移偏移（结构体由 0x58 增至 0x60）：CurrentSnapshot (0x28→0x30)、Enabled (0x54→0x5C)。
   - 重定位 F7 免费升级/附魔/达诺斯全部代码校验点（PE ImageSize=0x75d5000 / TimeDateStamp=0x6b27790e）；将原达诺斯跨 8 字节边界的 8 字节补丁拆分为两处严格单 qword 原子点位（跳过扣料 + 可用量无限，保留坩埚总管原有分支），共 9 处点位并升级 32 位恢复日志（TGL5）。
   - 验证 Il2CppResolver、Frame、ComponentDataSparseSet、Session、Hero/Health/Stamina/Focus/Level/Class/Stats/Poise、背包/词条/潜能、捷径与商人补货等全部核心结构保持兼容。

2. 【界面与功能重大更新（合入自 v0.3.8 以来全部 main 特性）】
   - 全新 6×4 职业洞察徽章选择面板：按阵营排列 24 个职业，支持点击/方向键导航与定位当前职业，联动职业立绘与当前/累计洞察。
   - 新增芬利（Finley）仪表盘、圣地岛大地图、5 页签视觉改版与 QoL 功能套件；标题栏直接显示当前版本号与更新提示。
   - 新增 F7 免费装备升级、附魔与达诺斯建造（仅限本地单人王国，含独立还原守护进程与整组进程树终止恢复）。
   - 新增实验性联机支持（本地角色 F1–F6 与个人编辑，严格隔离其他玩家角色与单人世界操作）。
   - 合入 #11 退出清理与 F7 模拟桥恢复加固，以及 #14 捷径反向关闭/拉杆卡死修复（分离开启与关闭操作）。

--------------------------------------------------------------------
■ v0.3.8 更新内容（游戏进程附加深度修复 · 管理员平滑接管 · 实时诊断面板 · 汉化版本精准识别）
--------------------------------------------------------------------
1. 【修复单实例 + UAC“假管理员”接管陷阱】
   - 修复旧版本中“普通权限修改器已在运行，右键以管理员身份运行却被单实例互斥锁弹回旧普通窗口”的隐患：管理员新实例现会自动检测旧窗口权限，向旧普通权限窗口发送安全退出信号并等待其释放互斥锁，随后由真正的管理员实例平滑接管（若 3 秒内未退出则给出明确提示，绝不静默弹回普通窗口）。
   - 「检测升级」页签新增一键「以管理员重启」按钮（已提权时显示绿色「✓ 已管理员运行」徽章）与「复制诊断信息」按钮。

2. 【内存引擎附加可靠性全面加固】
   - 提权后自动启用 SeDebugPrivilege；进程扫描支持多候选 PID 完整遍历并自动跳过已退出/僵尸 PID；模块解析新增重试与 K32EnumProcessModulesEx 回退，并准确区分「权限被拒 (E5)」「句柄被杀软/反作弊拦截」「进程快照失败」与「等待模块/等待进图」。
   - 顶栏状态胶囊实时展示具体附加错误与 PID，并自动弹出一次性的可操作排查提示（不刷屏）。

3. 【修复汉化包 (nrfw_zh) 本地版本识别】
   - 升级本地 nrfw_zh 版本多源识别机制（PE 版本信息 + 元数据/日志 + GitHub Release SHA-256 校验），解决已安装新版汉化包仍显示「版本未知」与反复误报更新的问题。

--------------------------------------------------------------------
■ v0.3.7 更新内容（手机 App & 局域网/VPN 实时网页版 · 动态端口 mDNS · 防火墙一键放行 · 低语图标）
--------------------------------------------------------------------
1. 【原生安卓伴侣 App（Material Design 3 × 暗黑手绘 · 低语 Adaptive Icon）】
   - 新增独立安卓伴侣 NRFW_OpenBeta_Companion_v0.3.7.apk（minSdk 26 / targetSdk 35），完整内置 nrfw_assets.pak（2,234 物品实景图标与 25 职业徽章）与手机前端资源，图标本地零延迟加载。
   - 采用官方「低语（Cerim Whisper）」Adaptive Icon（含 Android 13–17 Material You 单色主题层）；全面适配居中挖孔摄像头、状态栏、手势条、软键盘与横屏安全区。
   - 支持 mDNS 双引擎自动发现（NsdManager + 直连 224.0.0.251:5353 多播）、扫码直连（多 IP 自动探测故障转移）、VPN 组网手动连接、历史记录、触感震动与屏幕常亮。

2. 【双端设备自适应实时网页版（内嵌于单文件 .exe）】
   - 访问局域网地址自动识别 PC / 手机并跳转至 /pc/（高度还原桌面端暗黑手绘界面）或 /mobile/（Material Design 3 黑曜石金边触控界面 + 底部抽屉 Sheet + 金色 FAB 刷装备）。
   - 全功能实时同步（SSE + 轮询回退）：F1–F6 开关、等级、塞利姆核心、24 职业洞察、金银铜/幽光之种、抄写台 943 配方、5 列/4 列可视化背包、潜能/词条编辑、2,246 物品刷取、附近捷径雷达与原生触发、汉化 F9 热重载。

3. 【动态随机端口 · mDNS 自动发现 · VPN 支持 · Windows 防火墙一键放行】
   - 远程服务默认严格关闭（每次启动不会自动监听端口），需在顶栏「网页 / LAN」面板手动启动；默认端口 0 由系统分配随机空闲端口，并通过纯 C++20 mDNS 响应器（_nrfw-trainer._tcp.local.）自动广播。
   - 新增网卡/IP 选择下拉框（自动识别 [LAN] / [VPN] 网卡并在二维码内写入主备多 IP）、mDNS 重新广播按钮，以及 Windows 防火墙「申请放行防火墙 (UAC) / 移除放行规则」完整控制。
   - 推荐在同一 Wi-Fi 或同一局域网下使用，详见 README.md 与 FAQ Q5。

4. 【统一官方「低语」图标 & 小修复】
   - Windows .exe 新增多分辨率低语图标（src/app.ico，16..256），网页 PWA / Favicon 与安卓 App 统一低语视觉风格。
   - 修复安卓 WebView 请求 sprites.json 时的路径告警，补全 /icons/* 免 PIN 公共路由与 /pc /mobile 尾斜杠自动跳转。

--------------------------------------------------------------------
■ v0.3.6 更新内容（附近捷径雷达 · F6 无限耐久 · 塞利姆核心 · 抄写台 943 配方全解锁 · 360 汉化补全 · 版权与红队加固）
--------------------------------------------------------------------
1. 【附近捷径雷达与游戏原生触发（页签三 / SimBridge v5）】
   - 新增「附近捷径」页签，内置 Open Beta 全图 182 处物理捷径（235 个运行时 InstanceGuid）双语地标描述与 56 个区域坐标框。
   - 仅在切入本页签且窗口未最小化时以 ~5Hz 扫描周围梯子/绳索、吊桥、单向门、拉杆、活板门、钥匙门与转动舵轮；支持核心/未开/类型/半径/Ctrl+F 搜索筛选。
   - 通过 W^X 模拟桥（SimBridge v5）调用原生 Quantum.TriggerEntityApi.TriggerEntity（舵轮写入 PushCogData.TargetAngle 自动平滑驱动），完整播放动画/音效、更新碰撞并持久化到王国存档，不卡角色。

2. 【F6 无限耐久实时开关 (#1)】
   - 新增全局热键 F6（避让 F8/F9）：实时维持已装备装备、工具、火把、鱼竿及背包内受损物品满耐久，使所有 *ScalesWithDurability 词条始终保持最高加成。

3. 【塞利姆核心货币手动编辑 (#4)】
   - 页签一新增塞利姆核心编辑器（0–99,999），支持手动输入或 -1 / +1 / +5 / +10 快捷调整，Verified + Predicted 双帧直写持久化。

4. 【抄写台 943 项配方一键静默全解锁 (#5)】
   - 页签二底部新增「抄写台配方：X / 943」实时计数与一键全解锁按钮；经 SimBridge v5 调用原生 RuntimeCharacterDataAPI::MarkItemKnown 分批静默解锁（64 项/帧、无弹窗轰炸、幂等跳过已学配方并即时刷新抄写台 UI）。

5. 【补全 360 项物品中文译名 (#3)】
   - 通过 Open Beta oldZh/本地化回退逻辑补齐 360 项遗漏中文译名，修复决斗士护手/寂静手甲等物品显示英文的问题。

6. 【原作者署名加固、非商业署名许可与红队审计修复 (#2 / PR #6 / PR #7)】
   - 全仓库与 PE 资源/二进制内嵌强化 MoonKnight / Venompool888 署名与免费无偿禁倒卖声明，采用非商业署名许可协议（允许免费传播与非商用二开，严禁盈利倒卖或去署名）。
   - 修复多项红队审计问题：SimBridge v4→v5 升级排空保护、配方解锁并发与状态校验、拉杆清理顺序、数组/步长边界检查，以及 Win32 GDI 文本裁剪与紧凑排版细节。

--------------------------------------------------------------------
■ v0.3.5 更新内容（防多开单实例保护 · 跨权限自动唤起已有窗口）
--------------------------------------------------------------------
1. 【进程级单实例互斥锁保护】
   - 新增 Local\\NRFW_OpenBeta_Trainer_SingleInstance_Mutex_v1 命名互斥锁，彻底禁止同时运行两个修改器进程，避免双份模拟桥接（SimBridge v3）、F1–F5 状态还原打架与全局热键冲突。
   - 重复启动时自动唤起并还原已最小化的现有窗口，顶部弹出中/英切换提示；退出还原逻辑（~TrainerApp / Shutdown）完全结束后才释放互斥锁，确保重启时序安全。

2. 【跨 UAC 权限 & 旧版本窗口兼容拦截】
   - 正确处理 ERROR_ACCESS_DENIED（已有窗口为管理员权限、第二次以普通权限双击）并经 ChangeWindowMessageFilterEx 放行跨 UIPI 唤醒消息；若唤醒受阻或检测到旧版（v0.3.4 及更早）窗口，则弹出清晰的中/英提示并安全退出。

--------------------------------------------------------------------
■ v0.3.4 更新内容（7 项红队深度加固 · 文件名内置版本号）
--------------------------------------------------------------------
1. 【红队 P0/P1 加固】
   - 烟斗禁插词条 + 紫词条自动正确升紫（不再错挂在蓝装上）+ 封死 autoUpgradeRarity=false 绕过潜能孔位夹紧。
   - 修复 PollAllSnapshots 中 std::move 后误读 next.inWorld 的状态刷新 bug。
   - 修复词条编辑器增/删/替/清后 lastWorkingAffixSel_ 失同步误改其他词条行的问题。
   - 修复 maxSafeForcedRarity=-1 被误翻成紫装 (2) 的隐患，并在替换装备时彻底清理僵尸 PotentialData。
   - 移除切换语言时 UI 线程同步 RefreshLocalState()（消除读盘/SHA-256 卡顿）。
   - 修复初始窗口边框 rawDpi_ 计算、未知热更物品 GUID 动态推断能力、潜能应用仅写变更字段（dirty-only）。

2. 【发布规范升级】
   - 构建与发布产物统一采用带版本号文件名：NRFW_OpenBeta_Trainer_v0.3.4.exe。

--------------------------------------------------------------------
■ v0.3.3 热修复（修复「孔位」「融合」下拉框空白显示 bug）
--------------------------------------------------------------------
- 修复 v0.3.2 新增的「孔位 (ID_COMBO_POT_SOCKETS)」与「融合 (ID_COMBO_FUSION_LINKS)」两个自绘下拉框遗漏 WM_DRAWITEM / WM_MEASUREITEM 路由导致显示为空白的问题。
- 优化潜能编辑行标签（孔位 / 融合 / 潜能）与控件框的动态右对齐排版，避免不同 DPI 下偏移。

--------------------------------------------------------------------
■ v0.3.2 更新内容（4孔潜能编辑 · 烟斗/魔典全补齐 · 烟斗锁白防崩 · 更新器与DPI打磨）
--------------------------------------------------------------------
1. 【完整 4 孔潜能系统编辑器 & 安全不变量校验】
   - 新增独立潜能编辑行：直接编辑潜能宝石槽（白装 1–4 孔 / 蓝紫装 0–3 孔，独特非戒指支持最多 3 个额外孔）、融合链（0–2，白装非副手可用且需满足 孔位≥链×2）、已存潜能点数（0–999）与一键「满宝石槽」。
   - 严格对齐 Build 27503322 (36823) Quantum.PotentialData 与 ConvertPotentialRarity 规则：非紫词条+孔位≤4（合法支持 4 普通+2 紫顶配词条），降孔自动清理溢出宝石，转换戒指/工具分别正确清理潜能或初始化属性与耐久。
   - 新增权威 QueryItemCapabilities 能力查询，界面自动禁用不支持的选项并在原生桥未就绪时保护「添加到背包」。

2. 【烟斗防崩修复 & SimBridge v3】
   - 经反汇编确认烟斗（WeaponType 39）无蓝/紫词条池，强制蓝/紫会触发游戏断言崩溃（int 3 @ 0x1817F8318）。宿主端与 SimBridge v3 现已双重强制锁定白装（0），戒指/箭袋锁定蓝装上限（1），魔典（38）与弩枪（40）支持安全紫装（2）。
   - SimBridge v3 加入 lock cmpxchg 原子认领、count≥1 下限、INT32_MIN 防溢出及双帧写入前 ItemRef/pendingDestroy 漂移校验。

3. 【Build 27503322 图鉴与汉化全面补齐】
   - 补齐 6 件 Build 27503322 新增烟斗与魔典（教堂执事烟斗 / 金色余烬 / 窃智烟斗 / 倚翠烟斗 / 地狱魔典 / 以太魔典）及官方 Sprite 图标，并加入「以太宝典 / 地狱宝典」等搜索别名（共 2,246 件物品、2,234 个图标）。
   - 同步 27503322 DropLevel 变更（猩红弧光 11→21、狂暴螺旋 21→11），修复 7 把烟斗 subTag「暂无描述」泄漏，归正 plagueWhip 分类，清理 586 行中文重复名称显示，并恢复 37 条中文词条（共 834 / 1,010 条含中文）。

4. 【更新器安全加固 & Win32 UI/DPI/快捷键全面打磨】
   - 更新器改用 shared_ptr 共享状态并追踪全部 3 个 WinHTTP 句柄，彻底消除退出 UAF；禁止 HTTPS→HTTP 降级重定向，限定 github.com 跳转白名单，异步化 F9 热重载并改进日志截断处理；修复语言切换 UI 线程阻塞。
   - 修复多处 100%–250% DPI 截断与标题碰撞（kMinClientH=640 并按工作区限制 effectiveDpi），修复 WIC/COM 失败泄漏，增加输入框聚焦保护、脏词条切换提醒，支持 Ctrl+F / Shift+Ctrl+F / Esc / 上下键快速操作。

--------------------------------------------------------------------
■ 近期核心版本亮点回顾 (v0.2.0 – v0.3.1)
--------------------------------------------------------------------
- 适配 Open Beta Build 27503322 (36823)，移除 Cloudflare Worker 直连 GitHub + 永久夸克地址。
- 游戏原版暗黑手绘视觉重构：内置官方 Open Beta UI 套件、2,234 个实景物品图标与 25 个职业徽章。
- 游戏同款 5 列实景物品栏：金色光环分类栏、稀有度手绘底纹、已装备角标、点击格子浮动弹框直接改数量，原生 InventoryAPI::CreateInto 刷装备（满格自动掉脚下）。
- 完整 2,246 件物品库 + 1,010 条无歧义词条库搜索、金/银/铜币与幽光之种实时修改、完整中英双语一键切换。
- 真正单文件独立运行：自定义配置自动存入 %LOCALAPPDATA%，一键 F9 零重启热重载汉化补丁。

--------------------------------------------------------------------
■ v${version} 文件校验信息 (SHA-256)
--------------------------------------------------------------------
  文件名：${exeName}
  大小：  ${exeSize.toLocaleString('en-US')} 字节 (${(exeSize / 1024 / 1024).toFixed(2)} MB)
  SHA-256: ${exeSha256}${apkChecksumBlock}
`;
}

async function main() {
  const opts = parseArgs(process.argv.slice(2));
  if (!fs.existsSync(opts.exe)) {
    throw new Error(`Missing built trainer executable: ${opts.exe}`);
  }

  const exeSize = fs.statSync(opts.exe).size;
  const exeSha256 = sha256HexUpper(opts.exe);

  // Recreate clean output stage folder
  if (fs.existsSync(opts.out)) {
    fs.rmSync(opts.out, { recursive: true, force: true });
  }
  const guideDir = path.join(opts.out, '01_使用图文指南与说明书');
  fs.mkdirSync(guideDir, { recursive: true });

  // 1. Copy single-file executable (and optional Android Companion APK)
  const exeName = `NRFW_OpenBeta_Trainer_v${opts.version}.exe`;
  const stagedExePath = path.join(opts.out, exeName);
  fs.copyFileSync(opts.exe, stagedExePath);

  let apkInfo = null;
  if (opts.apk && fs.existsSync(opts.apk)) {
    const apkName = `NRFW_OpenBeta_Companion_v${opts.version}.apk`;
    const stagedApkPath = path.join(opts.out, apkName);
    fs.copyFileSync(opts.apk, stagedApkPath);
    apkInfo = {
      name: apkName,
      size: fs.statSync(stagedApkPath).size,
      sha256: sha256HexUpper(stagedApkPath),
    };
  }

  // 2. Render 2560x1440 dark-gold visual guide PNG (optional --skip-guide when UI is unchanged)
  const guidePngPath = path.join(guideDir, '01_一图看懂使用_高清功能图解.png');
  if (!opts.skipGuide) {
    await buildVisualGuidePng(opts, guidePngPath);
  } else {
    console.log('[build_quark_stage] Skipped visual guide PNG (--skip-guide); keeping existing guide on Quark Drive.');
  }

  // 3. Write player-friendly TXT guides
  const pinnedTxtPath = path.join(opts.out, `【必看】当前最新_v${opts.version}_使用与更新说明.txt`);
  const faqTxtPath = path.join(guideDir, '02_详细使用说明与常见问题FAQ.txt');
  const changelogTxtPath = path.join(guideDir, `03_更新日志_v${opts.version}.txt`);

  writeTextCrlf(pinnedTxtPath, buildPinnedMustReadTxt(opts.version, exeSize, exeSha256, apkInfo));
  writeTextCrlf(faqTxtPath, buildFaqTxt(opts.version));
  writeTextCrlf(changelogTxtPath, buildChangelogTxt(opts.version, exeSize, exeSha256, apkInfo));

  console.log('\n=== Quark Stage Package Ready ===');
  console.log(`Output folder : ${opts.out}`);
  console.log(`  - ${path.basename(pinnedTxtPath)} (${fs.statSync(pinnedTxtPath).size} B)`);
  console.log(`  - ${exeName} (${exeSize.toLocaleString('en-US')} B, SHA-256: ${exeSha256})`);
  if (apkInfo) {
    console.log(`  - ${apkInfo.name} (${apkInfo.size.toLocaleString('en-US')} B, SHA-256: ${apkInfo.sha256})`);
  }
  console.log(`  - 01_使用图文指南与说明书/`);
  if (!opts.skipGuide && fs.existsSync(guidePngPath)) {
    console.log(`      - 01_一图看懂使用_高清功能图解.png (${fs.statSync(guidePngPath).size.toLocaleString('en-US')} B)`);
  }
  console.log(`      - 02_详细使用说明与常见问题FAQ.txt (${fs.statSync(faqTxtPath).size} B)`);
  console.log(`      - 03_更新日志_v${opts.version}.txt (${fs.statSync(changelogTxtPath).size} B)`);
}

main().catch((err) => {
  console.error('[build_quark_stage] FATAL:', err);
  process.exit(1);
});

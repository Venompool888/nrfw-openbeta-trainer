#!/usr/bin/env node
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
// Deterministic generator for OpenBetaTrainer's fixed world shortcut catalog.
// Reads Open Beta (27479978) baked Quantum world data & official bilingual localization
// and emits src/shortcut_catalog.hpp and src/shortcut_catalog.cpp.

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { resolveOpenBetaRoot } from './resolve_paths.mjs';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const TRAINER_ROOT = path.resolve(__dirname, '..');
const OPEN_BETA_ROOT = resolveOpenBetaRoot(TRAINER_ROOT, path.join('experimental', 'qdata', 'beta-objects.tsv'));

const PATHS = {
  betaObjects: path.join(OPEN_BETA_ROOT, 'experimental', 'qdata', 'beta-objects.tsv'),
  betaFields: path.join(OPEN_BETA_ROOT, 'experimental', 'qdata', 'beta-fields.jsonl'),
  betaCatalog: path.join(OPEN_BETA_ROOT, 'experimental', 'quantum', 'beta-catalog.tsv'),
  anchor: path.join(OPEN_BETA_ROOT, 'experimental', 'progression', 'anchor.tsv'),
  nodes: path.join(OPEN_BETA_ROOT, 'experimental', 'progression', 'nodes.tsv'),
  whispers: path.join(OPEN_BETA_ROOT, 'atlas', 'whispers.tsv'),
  outHpp: path.join(TRAINER_ROOT, 'src', 'shortcut_catalog.hpp'),
  outCpp: path.join(TRAINER_ROOT, 'src', 'shortcut_catalog.cpp'),
};

const ZONE_MAP = {
  'isolaSacra/coast/coastA': { zh: '浅滩', en: 'The Shallows' },
  'isolaSacra/coast/coastTowerCellar': { zh: '浅滩 · 盐水地窖', en: 'The Shallows · Brine Vault' },
  'isolaSacra/fortress/fortressA': { zh: '水手寨', en: "Mariner's Keep" },
  'isolaSacra/outskirts/outskirtsA': { zh: '欧尔班沼泽地', en: 'Orban Glades' },
  'isolaSacra/outskirts/potionSellerCave': { zh: '欧尔班沼泽地 · 伊欧纳洞窟', en: "Orban Glades · Iona's Cavern" },
  'isolaSacra/outskirts/outskirtsPlayerHousingCaveHideout': { zh: '欧尔班沼泽地 · 灵魂洞窟', en: 'Orban Glades · Spirit Cavern' },
  'isolaSacra/sacrament/sacramentA': { zh: '圣城', en: 'Sacrament' },
  'isolaSacra/sacrament/sacramentWarRoom': { zh: '圣城 · 作战指挥室', en: 'Sacrament · War Room' },
  'isolaSacra/sacrament/sacramentTavern': { zh: '圣城 · 旅店', en: 'Sacrament · Tavern' },
  'isolaSacra/sacrament/sacramentInteriorRookeryLodgingA': { zh: '圣城 · 鸦巢住所', en: 'Sacrament · Rookery Lodgings' },
  'isolaSacra/sacrament/sacramentBeggarsAlleyInteriorA': { zh: '圣城 · 乞丐巷', en: "Sacrament · Beggar's Alley" },
  'isolaSacra/sacrament/sacramentPlayerHousingInteriorA': { zh: '圣城 · 玩家住宅', en: 'Sacrament · Player House' },
  'isolaSacra/sacrament/sacramentPlayerHousingInteriorB': { zh: '圣城 · 玩家住宅', en: 'Sacrament · Player House' },
  'isolaSacra/sacrament/sacramentPlayerHousingInteriorD': { zh: '圣城 · 玩家住宅', en: 'Sacrament · Player House' },
  'isolaSacra/sacrament/sacramentPlayerHousingInteriorE': { zh: '圣城 · 玩家住宅', en: 'Sacrament · Player House' },
  'isolaSacra/sacrament/sacramentPlayerHousingInteriorF': { zh: '圣城 · 玩家住宅', en: 'Sacrament · Player House' },
  'isolaSacra/sacrament/sacramentPlayerHousingInteriorG': { zh: '圣城 · 玩家住宅', en: 'Sacrament · Player House' },
  'isolaSacra/sewerDungeon/sewerDungeonA': { zh: '黑沟渠', en: 'The Black Trench' },
  'isolaSacra/sewerDungeon/sewerDungeonDarakBossArena': { zh: '黑沟渠 · 酒窖', en: 'The Black Trench · Wine Cellar' },
  'isolaSacra/mountainPass/mountainPassA': { zh: '无名山口', en: 'Nameless Pass' },
  'isolaSacra/mountainPass/mountainPassWolfDen': { zh: '无名山口 · 狼穴', en: 'Nameless Pass · Wolf Den' },
  'isolaSacra/hills/hillsA': { zh: '低地草甸', en: 'Lowland Meadows' },
  'isolaSacra/hills/hillsACoastConnection': { zh: '低地草甸 · 海岸升降梯', en: 'Lowland Meadows · Coast Lift' },
  'isolaSacra/hills/hillsCaveA': { zh: '低地草甸 · 洞窟', en: 'Lowland Meadows · Cave' },
  'isolaSacra/hills/hillsCaveB': { zh: '低地草甸 · 水淹洞窟', en: 'Lowland Meadows · Flooded Cave' },
  'isolaSacra/hills/LaraAndReedHouseInterior': { zh: '低地草甸 · 里德农庄', en: "Lowland Meadows · Reed's Farmstead" },
  'isolaSacra/marinWoods/marinWoodsA': { zh: '马林森林', en: 'Marin Woods' },
  'isolaSacra/marinWoods/marinWoodsTempleA': { zh: '马林森林 · 日夜神殿', en: 'Marin Woods · Temple of Day and Night' },
  'isolaSacra/willsFarm/willsFarmA': { zh: '马林村', en: 'Marin Village' },
  'isolaSacra/phalen/phalenChurch': { zh: '法伦教堂', en: 'Phalen Cathedral' },
  'isolaSacra/caylen/caylenMountainGate': { zh: '凯伦山门', en: 'Caylen Mountain Gate' },
  'isolaSacra/caylen/caylenVista': { zh: '凯伦瞭望处', en: 'Caylen Vista' },
  'isolaSacra/shipPrologue/shipPrologueA': { zh: '商船（序章）', en: 'Merchant Ship (Prologue)' },
  'isolaSacra/shipPrologue/shipPrologueInteriorA': { zh: '商船船舱', en: 'Merchant Ship Interior' },
  'infiniteDungeon/entrance/Cerim Crypts Entrance': { zh: '塞利姆试炼 · 试炼中庭', en: 'Cerim Crucible · Atrium' },
  'infiniteDungeon/rewards/infiniteDungeonRewardA': { zh: '塞利姆试炼 · 奖励室', en: 'Cerim Crucible · Reward Chamber' },
  'infiniteDungeon/checkpoints/infiniteDungeonCheckpointA': { zh: '塞利姆试炼 · 中继厅', en: 'Cerim Crucible · Checkpoint' },
  'infiniteDungeon/bosses/infiniteDungeonBossC': { zh: '塞利姆试炼 · 首领厅', en: 'Cerim Crucible · Boss Arena' },
  'infiniteDungeon/global/global': { zh: '塞利姆试炼', en: 'Cerim Crucible' },
  'isolaSacra/global/global': { zh: '圣地岛', en: 'Isola Sacra' },
};

const KEY_LABELS = {
  quarryGuardKey: { zh: '采石场看守钥匙', en: 'Quarry Guard Key' },
  oldCottagekey: { zh: '旧棚屋钥匙', en: 'Old Cottage Key' },
  windmillKey: { zh: '磨坊钥匙', en: 'Windmill Key' },
  messHallKey: { zh: '餐厅钥匙', en: 'Mess Hall Key' },
  storageRoomKey: { zh: '储藏室钥匙', en: 'Storage Room Key' },
  westernBridgeKey: { zh: '西桥钥匙', en: 'Western Bridge Key' },
  waterChannelKey: { zh: '水道钥匙', en: 'Water Channel Key' },
  drainageCellarsKey: { zh: '排水窖钥匙', en: 'Drainage Cellars Key' },
  rustedBarnacleKey: { zh: '生锈藤壶钥匙', en: 'Rusted Barnacle Key' },
  sacramentPrisonTowerKey: { zh: '监狱塔钥匙', en: 'Prison Tower Key' },
  sacramentGraveyardKey: { zh: '圣城墓地钥匙', en: 'Sacrament Cemetery Key' },
  watermillKey: { zh: '水磨坊钥匙', en: 'Watermill Key' },
  captainsQuartersKey: { zh: '船长舱室钥匙', en: "Captain's Quarters Key" },
  tortureRoomKey: { zh: '拷问室钥匙', en: 'Torture Room Key' },
};

const KIND_ENUM = {
  KickdownLadder: { enumName: 'ShortcutKind::KickdownLadder', isCore: true, zh: '踢落梯子', en: 'Kick-down Ladder' },
  KickdownRope: { enumName: 'ShortcutKind::KickdownRope', isCore: true, zh: '踢落绳索', en: 'Kick-down Rope' },
  Drawbridge: { enumName: 'ShortcutKind::Drawbridge', isCore: true, zh: '吊桥', en: 'Drawbridge' },
  OneWayDoor: { enumName: 'ShortcutKind::OneWayDoor', isCore: true, zh: '单向捷径门', en: 'One-Way Shortcut Door' },
  GateLever: { enumName: 'ShortcutKind::GateLever', isCore: true, zh: '闸门拉杆', en: 'Gate Lever' },
  BridgeLever: { enumName: 'ShortcutKind::BridgeLever', isCore: true, zh: '桥梁拉杆', en: 'Bridge Lever' },
  Trapdoor: { enumName: 'ShortcutKind::Trapdoor', isCore: true, zh: '活板门', en: 'Trapdoor' },
  ElevatorLever: { enumName: 'ShortcutKind::ElevatorLever', isCore: false, zh: '升降梯拉杆', en: 'Elevator Lever' },
  KeyLockedDoor: { enumName: 'ShortcutKind::KeyLockedDoor', isCore: false, zh: '钥匙门', en: 'Key-Locked Door' },
  PushCog: { enumName: 'ShortcutKind::PushCog', isCore: false, zh: '转动舵轮', en: 'Push-Cog Crank' },
  MechanismLever: { enumName: 'ShortcutKind::MechanismLever', isCore: false, zh: '机关拉杆', en: 'Mechanism Lever' },
  SpecialDoor: { enumName: 'ShortcutKind::SpecialDoor', isCore: false, zh: '特殊门', en: 'Special Door' },
};

// Hand-verified bilingual descriptions keyed by representative InstanceGuid (or puzzle/path rule).
// Covers every distinctive landmark, multi-state puzzle, and area setup cleanly with zero camelCase junk.
const EXPLICIT_NAMES_BY_ID = {
  // === Kick-down Ropes ===
  '-638803043': ['东采石场入口 · 踢落绳索', 'East Quarry Entrance · Kick-down Rope'],
  '-2146018696': ['迷雾洞窟旁 · 踢落绳索', 'Near Shrouded Cavern · Kick-down Rope'],
  '612490078': ['管道室高处 · 踢落绳索', 'Upper Pipe Room · Kick-down Rope'],
  '-1603062448': ['圣城教堂南侧 · 踢落绳索', 'South Sacrament Church · Kick-down Rope'],
  '-1365890087': ['圣城东北城墙 · 踢落绳索', 'NE Sacrament Rampart · Kick-down Rope'],
  '599452199': ['圣城监狱塔外 · 踢落绳索', 'Outside Prison Tower · Kick-down Rope'],

  // === Kick-down Ladders (explicit landmarks & multi-state puzzles) ===
  '876146472': ['洞窟内上层 · 踢落梯子', 'Upper Cave Ledge · Kick-down Ladder'],
  '446493253': ['作战指挥室内 · 踢落梯子', 'War Room Interior · Kick-down Ladder'],
  '-1249638673': ['盐水地窖深处 · 踢落梯子', 'Brine Vault Interior · Kick-down Ladder'],
  '-1970898308': ['伊欧纳洞窟入口 · 踢落梯子', "Iona's Cavern Entrance · Kick-down Ladder"],
  '-307479375': ['伊欧纳洞窟入口 · 踢落梯子', "Iona's Cavern Entrance · Kick-down Ladder"],
  '-2115220157': ['灰烬之路旁 · 踢落梯子', 'Near Ashen Road · Kick-down Ladder'],
  '436036500': ['灰烬之路旁 · 踢落梯子', 'Near Ashen Road · Kick-down Ladder'],
  '1808632814': ['灰烬之路旁 · 踢落梯子', 'Near Ashen Road · Kick-down Ladder'],
  '-1399864726': ['灰烬之路旁 · 踢落梯子', 'Near Ashen Road · Kick-down Ladder'],
  '271072662': ['灰烬之路东坡 · 踢落梯子', 'East Ashen Road Slope · Kick-down Ladder'],
  '492821085': ['灰烬之路东坡 · 踢落梯子', 'East Ashen Road Slope · Kick-down Ladder'],
  '-757859974': ['灰烬之路东坡 · 踢落梯子', 'East Ashen Road Slope · Kick-down Ladder'],
  '-1552383480': ['采石场西坡 · 踢落梯子', 'West Quarry Slope · Kick-down Ladder'],
  '93716168': ['采石场西坡 · 踢落梯子', 'West Quarry Slope · Kick-down Ladder'],
  '1358067962': ['采石场西坡 · 踢落梯子', 'West Quarry Slope · Kick-down Ladder'],
  '1917326539': ['采石场西坡 · 踢落梯子', 'West Quarry Slope · Kick-down Ladder'],
  '-2035861557': ['巴勒陶栖息地旁 · 踢落梯子', 'Near Balak Taw Roost · Kick-down Ladder'],
  '-1267081745': ['巴勒陶栖息地旁 · 踢落梯子', 'Near Balak Taw Roost · Kick-down Ladder'],
  '-725409390': ['巴勒陶栖息地旁 · 踢落梯子', 'Near Balak Taw Roost · Kick-down Ladder'],
  '27670286': ['巴勒陶栖息地旁 · 踢落梯子', 'Near Balak Taw Roost · Kick-down Ladder'],
  '-1471902894': ['首领高台战利品 · 踢落梯子', 'Boss Ledge Loot · Kick-down Ladder'],
  '-998874234': ['圣城东南船坞 · 踢落梯子', 'SE Sacrament Docks · Kick-down Ladder'],
  '-42759271': ['遗忘之桥西下层 · 踢落梯子', 'Lower West Forgotten Bridge · Kick-down Ladder'],
  '169844264': ['遗忘之桥东北中层 · 踢落梯子', 'Mid NE Forgotten Bridge · Kick-down Ladder'],
  '1251096477': ['遗忘之桥东北高台 · 踢落梯子', 'Upper NE Forgotten Bridge · Kick-down Ladder'],
  '811967372': ['贤者之路东侧 · 踢落梯子', 'East of Sage Road · Kick-down Ladder'],
  '-1498085234': ['伐木场南侧高台 · 踢落梯子', 'South Lumber Mill Ledge · Kick-down Ladder'],
  '1533094806': ['伐木场西南木架 · 踢落梯子', 'SW Lumber Mill Scaffold · Kick-down Ladder'],
  '-470177741': ['马林村东侧 · 踢落梯子', 'East Marin Village · Kick-down Ladder'],
  '222316991': ['马林村北侧 · 踢落梯子', 'North Marin Village · Kick-down Ladder'],
  '512016601': ['马林村西北 · 踢落梯子', 'NW Marin Village · Kick-down Ladder'],
  '-2042505619': ['水手寨西南底层 · 踢落梯子', 'SW Lower Keep · Kick-down Ladder'],
  '-1465662833': ['水手寨西塔楼 · 踢落梯子', 'West Keep Tower · Kick-down Ladder'],
  '79935613': ['水手寨东城墙上层 · 踢落梯子', 'Upper East Keep Wall · Kick-down Ladder'],
  '1975383240': ['水手寨东侧水边 · 踢落梯子', 'East Keep Waterside · Kick-down Ladder'],
  '-2092432072': ['管道入门室 · 踢落梯子', 'Pipe Intro Chamber · Kick-down Ladder'],
  '-1704241553': ['真菌神殿北侧 · 踢落梯子', 'North of Fungal Shrine · Kick-down Ladder'],
  '-872485866': ['真菌神殿东上层 · 踢落梯子', 'Upper East Fungal Shrine · Kick-down Ladder'],
  '512578885': ['中央密室西北 · 踢落梯子', 'NW of Central Chamber · Kick-down Ladder'],
  '-1536685384': ['采石场东牢房区 · 踢落梯子', 'East Quarry Cells · Kick-down Ladder'],
  '-1396181459': ['采石场升降梯北侧 · 踢落梯子', 'North of Quarry Elevator · Kick-down Ladder'],
  '-252379505': ['迷雾洞窟东上层 · 踢落梯子', 'Upper East Shrouded Cavern · Kick-down Ladder'],
  '-3660847': ['东采石场外崖 · 踢落梯子', 'East Quarry Cliff · Kick-down Ladder'],
  '288397716': ['坦斯营地上方高台 · 踢落梯子', 'Upper Tanth Camp Ridge · Kick-down Ladder'],
  '423814282': ['采石场地牢南侧 · 踢落梯子', 'South of Quarry Dungeon · Kick-down Ladder'],
  '1218799478': ['采石场地牢上方 · 踢落梯子', 'Above Quarry Dungeon · Kick-down Ladder'],
  '1503429053': ['坩埚东侧高台 · 踢落梯子', 'East of The Cauldron · Kick-down Ladder'],
  '2145572608': ['山门东北堡垒 · 踢落梯子', 'NE of Mountain Gate · Kick-down Ladder'],
  '-29623864': ['探求神之所东南 · 踢落梯子', "SE of Seeker's Rest · Kick-down Ladder"],
  '-1668869200': ['探求神之所东上层 · 踢落梯子', "Upper East Seeker's Rest · Kick-down Ladder"],
  '-1276726078': ['丰收之路东侧 · 踢落梯子', 'East of Harvest Road · Kick-down Ladder'],
  '-1135986809': ['巴勒陶栖息地底层 · 踢落梯子', 'Lower Balak Taw Roost · Kick-down Ladder'],
  '-303590809': ['丰收之路西北 · 踢落梯子', 'NW of Harvest Road · Kick-down Ladder'],
  '17158463': ['巴勒陶栖息地西高台 · 踢落梯子', 'Upper West Balak Taw Roost · Kick-down Ladder'],
  '269888460': ['翼形门西南下层 · 踢落梯子', 'Lower SW Winged Door · Kick-down Ladder'],
  '910650555': ['翼形门西北高台 · 踢落梯子', 'Upper NW Winged Door · Kick-down Ladder'],

  // === Drawbridges (14 physical) ===
  '-958418458': ['马林村西桥 · 踢落吊桥', 'West Marin Village · Kick-down Drawbridge'],
  '-1550803699': ['采石场地牢东侧 · 踢落吊桥', 'East of Quarry Dungeon · Kick-down Drawbridge'],
  '-1420882845': ['采石场地牢高台 · 山道吊桥', 'Upper Quarry Dungeon · Mountain Drawbridge'],
  '-1223072169': ['塞利姆密室西侧 · 踢落吊桥', 'West of Cerim Chamber · Kick-down Drawbridge'],
  '-1192963283': ['坦斯营地 · 踢落吊桥', 'Tanth Camp · Kick-down Drawbridge'],
  '1253880646': ['塞利姆密室北侧 · 踢落吊桥', 'North of Cerim Chamber · Kick-down Drawbridge'],
  '1407543143': ['灰烬之路东北 · 踢落吊桥', 'NE of Ashen Road · Kick-down Drawbridge'],
  '-2056386312': ['伐木场东侧 · 吊桥', 'East Lumber Mill · Drawbridge'],
  '1055909879': ['伐木场东侧 · 吊桥', 'East Lumber Mill · Drawbridge'],
  '-1847285199': ['哭泣姊妹之地西北 · 踢落吊桥', 'NW of Weeping Sisters · Kick-down Drawbridge'],
  '332391321': ['伐木场西侧 · 吊桥', 'West Lumber Mill · Drawbridge'],
  '1414447602': ['伐木场西崖 · 踢落吊桥', 'West Lumber Mill Cliff · Kick-down Drawbridge'],
  '-438643494': ['水手寨东桥（通往沼泽）· 踢落吊桥', 'East Keep Bridge (To Glades) · Kick-down Drawbridge'],
  '-1975488085': ['丰收之路西侧 · 踢落吊桥', 'West of Harvest Road · Kick-down Drawbridge'],
  '1959039875': ['丰收之路北侧 · 踢落吊桥', 'North of Harvest Road · Kick-down Drawbridge'],

  // === Trapdoors (3 physical) ===
  '223340004': ['盐裔之塔（通往地窖）· 活板门', 'Saltborn Tower (To Cellar) · Trapdoor'],
  '232916542': ['盐裔之塔（通往地窖）· 活板门', 'Saltborn Tower (To Cellar) · Trapdoor'],
  '454605172': ['通往黑沟渠下水道 · 活板门', 'To Black Trench Sewers · Trapdoor'],
  '-424225824': ['通往黑沟渠下水道 · 活板门', 'To Black Trench Sewers · Trapdoor'],
  '1777719060': ['山道通往黑沟渠 · 活板门', 'Pass to Black Trench · Trapdoor'],
  '-1082057810': ['山道通往黑沟渠 · 活板门', 'Pass to Black Trench · Trapdoor'],

  // === One-Way Shortcut Doors (28 physical) ===
  '-1650038306': ['马林村中心 · 单向捷径门', 'Central Marin Village · One-Way Shortcut Door'],
  '-327031131': ['马林村西侧 · 单向捷径门', 'West Marin Village · One-Way Shortcut Door'],
  '943628046': ['马林村东口（通往石窟）· 单向捷径门', 'East Marin Village (To Grotto) · One-Way Shortcut Door'],
  '-2058181893': ['采石场升降梯西上层 · 单向捷径门', 'Upper West Quarry Elevator · One-Way Shortcut Door'],
  '1651122447': ['采石场地牢旁 · 单向捷径门', 'Near Quarry Dungeon · One-Way Shortcut Door'],
  '1843121758': ['采石场南坡底层 · 单向捷径门', 'Lower South Quarry Slope · One-Way Shortcut Door'],
  '2065801727': ['坩埚东侧通道 · 单向捷径门', 'East Cauldron Passage · One-Way Shortcut Door'],
  '-408922209': ['水淹洞窟深处 · 单向捷径门', 'Flooded Cave Depths · One-Way Shortcut Door'],
  '-1573027842': ['伐木场西侧木门 · 单向捷径门', 'West Lumber Mill · One-Way Shortcut Door'],
  '-888231338': ['海岸塔楼下层 · 单向捷径门', 'Lower Coast Tower · One-Way Shortcut Door'],
  '-620216410': ['伐木场西南上层 · 单向捷径门', 'Upper SW Lumber Mill · One-Way Shortcut Door'],
  '-308850634': ['哭泣姊妹之地高台 · 单向捷径门', 'Upper Weeping Sisters Ridge · One-Way Shortcut Door'],
  '-122376743': ['伐木场西下层 · 单向捷径门', 'Lower West Lumber Mill · One-Way Shortcut Door'],
  '-14039622': ['达拉克酒窖通道 · 单向捷径门', 'Wine Cellar Passage · One-Way Shortcut Door'],
  '-2136481920': ['真菌神殿北通廊 · 单向捷径门', 'North Fungal Shrine Corridor · One-Way Shortcut Door'],
  '-2016303709': ['城堡上层南门（单向/钥匙）', 'Upper Castle South Door (One-Way/Key)'],
  '906245428': ['城堡上层北门（单向/钥匙）', 'Upper Castle North Door (One-Way/Key)'],
  '-1830198573': ['断手会拷问室（单向/拷问室钥匙）', 'Severed Hand Torture Room (One-Way/Key)'],
  '-373262901': ['断手会密室 · 单向捷径门', 'Severed Hand Chamber · One-Way Shortcut Door'],
  '-928127270': ['教堂塔楼西上层 · 单向捷径门', 'Church Tower Upper West · One-Way Shortcut Door'],
  '101194476': ['教堂塔楼西下层 · 单向捷径门', 'Church Tower Lower West · One-Way Shortcut Door'],
  '-724876956': ['教堂塔楼东底层 · 单向捷径门', 'Church Tower Ground East · One-Way Shortcut Door'],
  '15556653': ['教堂塔楼东中层 · 单向捷径门', 'Church Tower Mid East · One-Way Shortcut Door'],
  '-679203836': ['教堂塔楼南侧 · 单向捷径门', 'Church Tower South · One-Way Shortcut Door'],
  '983963296': ['图书馆底层 · 单向捷径门', 'Lower Library · One-Way Shortcut Door'],
  '1187008564': ['墓地下水道首领通道 · 单向捷径门', 'Cemetery Sewer Boss Passage · One-Way Shortcut Door'],
  '-1685985262': ['丰收之路东北 · 单向捷径门', 'NE of Harvest Road · One-Way Shortcut Door'],
  '-271786723': ['巴勒陶栖息地下层 · 单向捷径门', 'Lower Balak Taw Roost · One-Way Shortcut Door'],

  // === Key-Locked Doors (14 physical) ===
  '-2113927944': ['芬利牢房门（采石场看守钥匙）', "Finley's Cell Door (Quarry Guard Key)"],
  '1705414671': ['芬利牢房门（采石场看守钥匙）', "Finley's Cell Door (Quarry Guard Key)"],
  '1576047741': ['芬利牢房门（采石场看守钥匙）', "Finley's Cell Door (Quarry Guard Key)"],
  '-1759495124': ['旧棚屋门（旧棚屋钥匙）', 'Old Cottage Door (Old Cottage Key)'],
  '-1686625676': ['旧棚屋门（旧棚屋钥匙）', 'Old Cottage Door (Old Cottage Key)'],
  '1644839755': ['旧棚屋门（旧棚屋钥匙）', 'Old Cottage Door (Old Cottage Key)'],
  '-1754070751': ['磨坊门（磨坊钥匙）', 'Windmill Door (Windmill Key)'],
  '810323510': ['磨坊门（磨坊钥匙）', 'Windmill Door (Windmill Key)'],
  '729848361': ['磨坊门（磨坊钥匙）', 'Windmill Door (Windmill Key)'],
  '-431960436': ['船长舱室门（船长舱室钥匙）', "Captain's Quarters Door (Captain's Key)"],
  '-2032330567': ['水手寨餐厅门（餐厅钥匙）', 'Keep Mess Hall Door (Mess Hall Key)'],
  '882045288': ['水手寨餐厅门（餐厅钥匙）', 'Keep Mess Hall Door (Mess Hall Key)'],
  '1241751554': ['水手寨餐厅门（餐厅钥匙）', 'Keep Mess Hall Door (Mess Hall Key)'],
  '-1729556062': ['水手寨储藏室门（储藏室钥匙）', 'Keep Storage Room Door (Storage Key)'],
  '47583161': ['水手寨储藏室门（储藏室钥匙）', 'Keep Storage Room Door (Storage Key)'],
  '1748195319': ['水手寨储藏室门（储藏室钥匙）', 'Keep Storage Room Door (Storage Key)'],
  '-1170247676': ['水手寨西桥门（西桥钥匙）', 'Keep West Bridge Door (West Bridge Key)'],
  '1520481749': ['水手寨西桥门（西桥钥匙）', 'Keep West Bridge Door (West Bridge Key)'],
  '1504206705': ['水手寨西桥门（西桥钥匙）', 'Keep West Bridge Door (West Bridge Key)'],
  '-183012394': ['黑沟渠水道门（水道钥匙）', 'Water Channel Door (Water Channel Key)'],
  '411490193': ['黑沟渠水道门（水道钥匙）', 'Water Channel Door (Water Channel Key)'],
  '824341820': ['黑沟渠水道门（水道钥匙）', 'Water Channel Door (Water Channel Key)'],
  '-1742463097': ['黑沟渠排水窖门（排水窖钥匙）', 'Drainage Cellar Door (Drainage Key)'],
  '-234710346': ['黑沟渠排水窖门（排水窖钥匙）', 'Drainage Cellar Door (Drainage Key)'],
  '2101097623': ['黑沟渠排水窖门（排水窖钥匙）', 'Drainage Cellar Door (Drainage Key)'],
  '481267039': ['盐水地窖上锁门（生锈藤壶钥匙）', 'Brine Vault Locked Door (Barnacle Key)'],
  '1794894650': ['盐水地窖上锁门（生锈藤壶钥匙）', 'Brine Vault Locked Door (Barnacle Key)'],
  '1839579511': ['盐水地窖上锁门（生锈藤壶钥匙）', 'Brine Vault Locked Door (Barnacle Key)'],
  '-529327664': ['圣城监狱塔门（监狱塔钥匙）', 'Prison Tower Door (Prison Tower Key)'],
  '993813778': ['圣城监狱塔门（监狱塔钥匙）', 'Prison Tower Door (Prison Tower Key)'],
  '2147891': ['圣城监狱塔门（监狱塔钥匙）', 'Prison Tower Door (Prison Tower Key)'],
  '2087884212': ['圣城图书馆内门（钥匙门）', 'Sacrament Library Inner Door (Key-Locked)'],
  '-1376738616': ['圣城墓地通道门（圣城墓地钥匙）', 'Sacrament Cemetery Gate (Cemetery Key)'],
  '-120764426': ['圣城墓地通道门（圣城墓地钥匙）', 'Sacrament Cemetery Gate (Cemetery Key)'],
  '-1114193756': ['圣城墓地通道门（圣城墓地钥匙）', 'Sacrament Cemetery Gate (Cemetery Key)'],
  '-1251344859': ['马林水磨坊门（水磨坊钥匙）', 'Marin Watermill Door (Watermill Key)'],
  '-1149588155': ['马林水磨坊门（水磨坊钥匙）', 'Marin Watermill Door (Watermill Key)'],
  '1335656232': ['马林水磨坊门（水磨坊钥匙）', 'Marin Watermill Door (Watermill Key)'],

  // === Special / Quest Doors (7 physical) ===
  '-2030756680': ['圣城东区通往山口门', 'Sacrament East Pass Door'],
  '1123203981': ['圣城东区通往山口门', 'Sacrament East Pass Door'],
  '1686291804': ['奥德萨之塔铁门', "Odessa's Tower Gate"],
  '1161997888': ['卫队总部后门', 'Guards HQ Back Door'],
  '-253832589': ['地下墓穴铁闸门', 'Crypt Iron Gate'],
  '1536992170': ['采石场监工房门', "Quarry Master's Room Door"],
  '924999775': ['水手寨西狱墓地门', 'Keep West Prison Graveyard Door'],
  '-1262524767': ['马林森林翼形门', 'Marin Woods Winged Door'],

  // === Gate Levers (13 physical) ===
  '1253529856': ['洞窟储藏室铁闸 · 墙壁拉杆', 'Cave Storage Gate · Wall Lever'],
  '1163983178': ['欧尔班沼泽铁闸 · 墙壁拉杆', 'Orban Glades Gate · Wall Lever'],
  '-1774615308': ['采石场南入口铁闸 · 墙壁拉杆', 'Quarry South Entrance Gate · Wall Lever'],
  '-1762461910': ['采石场南入口铁闸 · 墙壁拉杆', 'Quarry South Entrance Gate · Wall Lever'],
  '-1419185465': ['采石场南入口铁闸 · 墙壁拉杆', 'Quarry South Entrance Gate · Wall Lever'],
  '110605773': ['采石场南入口铁闸 · 墙壁拉杆', 'Quarry South Entrance Gate · Wall Lever'],
  '-1567786910': ['山道地下通道铁闸 · 墙壁拉杆', 'Mountain Underpass Gate · Wall Lever'],
  '-999689919': ['山道地下通道铁闸 · 墙壁拉杆', 'Mountain Underpass Gate · Wall Lever'],
  '216662841': ['山道地下通道铁闸 · 墙壁拉杆', 'Mountain Underpass Gate · Wall Lever'],
  '705353760': ['山道地下通道铁闸 · 墙壁拉杆', 'Mountain Underpass Gate · Wall Lever'],
  '-590519475': ['采石场主入口铁闸 · 墙壁拉杆', 'Quarry Main Entrance Gate · Wall Lever'],
  '320028924': ['采石场主入口铁闸 · 墙壁拉杆', 'Quarry Main Entrance Gate · Wall Lever'],
  '597172309': ['采石场主入口铁闸 · 墙壁拉杆', 'Quarry Main Entrance Gate · Wall Lever'],
  '1673393218': ['采石场主入口铁闸 · 墙壁拉杆', 'Quarry Main Entrance Gate · Wall Lever'],
  '1375053548': ['采石场通往牢房铁闸 · 墙壁拉杆', 'Quarry to Cells Gate · Wall Lever'],
  '-1805565161': ['伐木场北采石门闸 · 墙壁拉杆', 'North Quarry Gate · Wall Lever'],
  '-1338187345': ['池塘捷径铁闸 · 拉杆', 'Pond Shortcut Gate · Lever'],
  '1398687775': ['城堡废墟铁闸 · 拉杆', 'Castle Ruins Gate · Lever'],
  '-1391356595': ['水手寨正门大闸 · 破损拉杆', 'Main Keep Gate · Broken Wall Lever'],
  '-1000360982': ['盐水地窖中庭三道铁闸 · 墙壁拉杆', 'Brine Vault Triple Gates · Wall Lever'],
  '-836637124': ['巴勒陶栖息地上层机关 · 拉杆', 'Upper Balak Taw Roost Shortcut · Lever'],
  '296468324': ['巴勒陶栖息地通道铁闸 · 墙壁拉杆', 'Balak Taw Roost Passage Gate · Wall Lever'],
  '424497029': ['巴勒陶栖息地通道铁闸 · 墙壁拉杆', 'Balak Taw Roost Passage Gate · Wall Lever'],
  '1552021497': ['巴勒陶栖息地通道铁闸 · 墙壁拉杆', 'Balak Taw Roost Passage Gate · Wall Lever'],
  '1600557213': ['巴勒陶栖息地通道铁闸 · 墙壁拉杆', 'Balak Taw Roost Passage Gate · Wall Lever'],

  // === Bridge Levers (10 physical) ===
  '-928337022': ['伐木场东侧吊桥 · 墙壁拉杆', 'East Lumber Mill Drawbridge · Wall Lever'],
  '21599754': ['伐木场东侧吊桥 · 墙壁拉杆', 'East Lumber Mill Drawbridge · Wall Lever'],
  '511435124': ['伐木场西侧吊桥 · 墙壁拉杆', 'West Lumber Mill Drawbridge · Wall Lever'],
  '448719555': ['水坝木桥泄洪 · 墙壁拉杆', 'Dam Bridge Floodgate · Wall Lever'],
  '-542536351': ['达拉克东通道桥 · 破损拉杆', 'East Darak Passage Bridge · Broken Lever'],
  '-2056270480': ['二号水室桥梁 · 破损拉杆', 'Second Chamber Bridge · Broken Lever'],
  '-1786600295': ['管道室东支路桥 · 墙壁拉杆', 'Pipe Room East Bridge · Wall Lever'],
  '-1309900188': ['中央密室通往达拉克桥 · 破损拉杆', 'Central Chamber to Darak Bridge · Lever'],
  '-397081056': ['管道室通往圆厅桥 · 墙壁拉杆', 'Pipe Room to Round Room Bridge · Lever'],
  '1249016429': ['管道室第一座桥 · 墙壁拉杆', 'Pipe Room First Bridge · Wall Lever'],
  '1555857611': ['B号水室桥梁 · 墙壁拉杆', 'Water Chamber B Bridge · Wall Lever'],

  // === Elevator / Gondola Levers (26 physical) ===
  '226588481': ['鸦巢升降梯（顶层）· 拉杆', 'Rookery Elevator (Top) · Lever'],
  '606253140': ['鸦巢升降梯（底层）· 拉杆', 'Rookery Elevator (Bottom) · Lever'],
  '-1033118259': ['马林森林捷径升降梯（顶层）· 拉杆', 'Marin Woods Shortcut Lift (Top) · Lever'],
  '-246364792': ['马林森林捷径升降梯（底层）· 拉杆', 'Marin Woods Shortcut Lift (Bottom) · Lever'],
  '1104810411': ['无名山口升降梯（顶层）· 拉杆', 'Nameless Pass Elevator (Top) · Lever'],
  '1348994906': ['无名山口升降梯（底层）· 拉杆', 'Nameless Pass Elevator (Bottom) · Lever'],
  '-1130308134': ['绞刑架缆车（西站）· 拉杆', 'Gallows Gondola (West) · Lever'],
  '1550861494': ['绞刑架缆车（东站）· 拉杆', 'Gallows Gondola (East) · Lever'],
  '-1184528265': ['圣城东南缆车（下站）· 拉杆', 'SE Sacrament Gondola (Lower) · Lever'],
  '-727077926': ['圣城东南缆车（上站）· 拉杆', 'SE Sacrament Gondola (Upper) · Lever'],
  '928998324': ['海岸连接升降梯（轿厢内）· 拉杆', 'Coast Connector Lift (Cab) · Lever'],
  '1819165873': ['海岸连接升降梯（站台）· 拉杆', 'Coast Connector Lift (Landing) · Lever'],
  '-2033864684': ['山顶起重机升降梯 · 墙壁拉杆', 'Mountaintop Crane Lift · Wall Lever'],
  '-1289076016': ['水淹洞窟北侧升降梯（上层）· 拉杆', 'Flooded Cave North Lift (Top) · Lever'],
  '-211857853': ['水淹洞窟北侧升降梯（下层）· 拉杆', 'Flooded Cave North Lift (Bottom) · Lever'],
  '-1595116596': ['海岸塔楼升降梯（轿厢内）· 拉杆', 'Coast Tower Elevator (Cab) · Lever'],
  '-854730082': ['海岸塔楼升降梯（站台）· 拉杆', 'Coast Tower Elevator (Landing) · Lever'],
  '-549457998': ['猎人营地升降梯（下层）· 拉杆', "Hunter's Camp Elevator (Bottom) · Lever"],
  '1983428035': ['猎人营地升降梯（上层）· 拉杆', "Hunter's Camp Elevator (Top) · Lever"],
  '1042964555': ['伐木场高空缆车 · 拉杆', 'Lumber Mill Gondola · Lever'],
  '-1221610809': ['水手寨升降梯（顶层）· 拉杆', 'Keep Elevator (Top) · Lever'],
  '1926162781': ['水手寨升降梯（底层）· 拉杆', 'Keep Elevator (Bottom) · Lever'],
  '-1718867304': ['圆厅升降梯 · 墙壁拉杆', 'Round Chamber Elevator · Wall Lever'],
  '2094015190': ['二号水室升降梯 · 破损拉杆', 'Second Chamber Elevator · Broken Lever'],
  '1635322666': ['巴勒陶栖息地升降梯（顶层）· 拉杆', 'Balak Taw Roost Elevator (Top) · Lever'],
  '1654598727': ['巴勒陶栖息地升降梯（底层）· 拉杆', 'Balak Taw Roost Elevator (Bottom) · Lever'],

  // === Water-Level / Mill Mechanism Levers (8 physical) ===
  '-16702756': ['伐木场运木滑道 · 拉杆', 'Lumber Mill Log Chute · Lever'],
  '2146174265': ['磨坊风车机关 · 拉杆', 'Windmill Wheel Mechanism · Lever'],
  '-1941059627': ['B号水室水位调节 · 破损拉杆', 'Water Chamber B Flood Control · Lever'],
  '-1460942251': ['圆厅排水降水位 · 墙壁拉杆', 'Round Chamber Drain Control · Lever'],
  '-503019961': ['入口水室涨水 · 墙壁拉杆', 'Entrance Chamber Flood Control · Lever'],
  '-476394722': ['管道室水位调节（西侧）· 拉杆', 'Pipe Room Flood Control (West) · Lever'],
  '1437067440': ['管道室水位调节（东侧）· 拉杆', 'Pipe Room Flood Control (East) · Lever'],
  '1950285411': ['二号水室涨水 · 墙壁拉杆', 'Second Chamber Flood Control · Lever'],

  // === Push-Cog Cranks (9 physical) ===
  '-1019271049': ['采石场牢房铁门 · 转动舵轮', 'Quarry Cell Gates · Push-Cog Crank'],
  '-691360121': ['采石场南吊车 · 转动舵轮', 'South Quarry Crane · Push-Cog Crank'],
  '-634575396': ['采石场西南吊车 · 转动舵轮', 'SW Quarry Crane · Push-Cog Crank'],
  '-36593727': ['采石场北吊车 · 转动舵轮', 'North Quarry Crane · Push-Cog Crank'],
  '885836223': ['采石场中吊车 · 转动舵轮', 'Central Quarry Crane · Push-Cog Crank'],
  '1949166600': ['采石场东吊车 · 转动舵轮', 'East Quarry Crane · Push-Cog Crank'],
  '-2017357672': ['伐木场内上层吊车 · 转动舵轮', 'Upper Lumber Mill Crane · Push-Cog Crank'],
  '-1178353789': ['伐木场内下层吊车 · 转动舵轮', 'Lower Lumber Mill Crane · Push-Cog Crank'],
  '-1924992906': ['营救戈登铁门 · 转动舵轮', 'Gordon Rescue Gate · Push-Cog Crank'],
};

function decodeExt42(ext) {
  if (!ext || !ext.data || ext.data.length <= 4) return [];
  const buf = Buffer.from(ext.data.slice(4), 'hex');
  const out = [];
  for (let i = 0; i + 4 <= buf.length; i += 4) out.push(buf.readInt32LE(i));
  return out;
}

function escapeWStr(s) {
  return String(s).replace(/\\/g, '\\\\').replace(/"/g, '\\"');
}

function fmtFloat(v) {
  const n = Number(v);
  if (!Number.isFinite(n)) return '0.0f';
  const s = n.toFixed(3).replace(/\.?0+$/, '');
  return (s.includes('.') ? s : s + '.0') + 'f';
}

function main() {
  // 1. Load quantum beta-catalog
  const catalog = new Map();
  for (const l of fs.readFileSync(PATHS.betaCatalog, 'utf8').split(/\r?\n/).slice(1)) {
    if (!l) continue;
    const c = l.split('\t');
    catalog.set(c[0], { cls: c[1], name: c[2], zh: c[3], addr: c[4] });
  }

  // 2. Load qdata beta-objects
  const objs = fs.readFileSync(PATHS.betaObjects, 'utf8').split(/\r?\n/).slice(1).filter(Boolean).map(l => {
    const c = l.split('\t');
    return {
      seq: +c[0], kind: c[1], id: c[2], name: c[3],
      x: +c[4], y: +c[5], z: +c[6], guid: c[7], path: c[8],
      chunk: c[9], flow: c[10], off: +c[12], len: +c[13],
    };
  });
  const byId = new Map();
  for (const o of objs) {
    if (!byId.has(o.id)) byId.set(o.id, []);
    byId.get(o.id).push(o);
  }

  // 3. Load anchor + nodes for zone mapping and ZoneBoxEntry
  const anchorChunk = new Map();
  for (const l of fs.readFileSync(PATHS.anchor, 'utf8').split(/\r?\n/).slice(1)) {
    if (!l) continue;
    const c = l.split('\t');
    if (c[0] !== 'beta') continue;
    anchorChunk.set(`${c[7]}|${c[8]}`, { node: c[5], chunkGuid: c[6] });
  }

  const chunkPathByGuid = new Map();
  const zoneBoxes = [];
  for (const l of fs.readFileSync(PATHS.nodes, 'utf8').split(/\r?\n/).slice(1)) {
    if (!l) continue;
    const c = l.split('\t');
    if (c[0] !== 'beta') continue;
    chunkPathByGuid.set(c[4], c[10]);
    if (c[3] !== 'chunk') continue;
    const p = c[10];
    const minX = +c[29], minZ = +c[30], maxX = +c[31], maxZ = +c[32], minY = +c[33], maxY = +c[34];
    const vol = Math.max(1, (maxX - minX) * (maxY - minY) * (maxZ - minZ));
    let zm = ZONE_MAP[p];
    if (!zm) {
      if (p.startsWith('infiniteDungeon/arenas/') || p.startsWith('infiniteDungeon/large/')) {
        zm = { zh: '塞利姆试炼 · 竞技场', en: 'Cerim Crucible · Arena' };
      } else {
        continue;
      }
    }
    zoneBoxes.push({ path: p, minX, minY, minZ, maxX, maxY, maxZ, vol, zoneZh: zm.zh, zoneEn: zm.en });
  }
  zoneBoxes.sort((a, b) => a.vol - b.vol);

  // 4. Open beta-fields.jsonl for exact sliced reads
  const fd = fs.openSync(PATHS.betaFields, 'r');
  function readFields(o) {
    const buf = Buffer.alloc(o.len);
    fs.readSync(fd, buf, 0, o.len, o.off);
    return JSON.parse(buf.toString('utf8')).fields;
  }

  // Puzzle linkage
  const puzzleOf = new Map();
  for (const o of objs) {
    if (o.kind !== 'PuzzleStaticInstanceData') continue;
    const f = readFields(o);
    for (const st of (f.PredefinedPersistentStates?.States || [])) {
      for (const ce of (st.ControlledEntities || [])) {
        puzzleOf.set(String(ce.Id?.Value), { puzzleId: o.id, puzzleName: o.name, stateId: st.StateId, stateName: st.StateName });
      }
    }
  }

  function getZoneKey(o) {
    const a = anchorChunk.get(`${o.guid}|${o.id}`);
    if (a && chunkPathByGuid.has(a.chunkGuid)) return chunkPathByGuid.get(a.chunkGuid);
    const m = o.name.match(/^([^/]+\/[^/]+\/[^/]+)/);
    return m ? m[1] : 'isolaSacra/global/global';
  }

  // 5. Collect all shortcut instances across the 4 Quantum StaticInstanceData kinds
  const rawEntries = [];

  for (const o of objs) {
    if (o.kind === 'LadderStaticInstanceData') {
      const f = readFields(o);
      const bk = f.BeforeKickDownLocalPosition;
      const hasBk = bk.X.RawValue !== 0 || bk.Y.RawValue !== 0 || bk.Z.RawValue !== 0;
      const isRope = o.flow === 'RopeView';
      if (!(f.Type === 1 || isRope || (f.Type === 0 && hasBk))) continue;
      rawEntries.push({
        id: Number(o.id),
        idStr: o.id,
        kindKey: isRope ? 'KickdownRope' : 'KickdownLadder',
        zoneKey: getZoneKey(o),
        x: o.x, y: o.y, z: o.z,
        puzzleId: puzzleOf.get(o.id)?.puzzleId || '',
        rawName: o.name,
      });
    } else if (o.kind === 'DoorStaticInstanceData') {
      if (/sacramentPlayerHousingInteriorA|shipPrologueA|sacramentIntro\/vignettes\/gateSetup|constableChamberDoorQuest|beforePlagueBear/i.test(o.name)) continue;
      const f = readFields(o);
      const proto = catalog.get(String(f.EntityDataLink?.Id?.Value))?.name || '';
      const reqKeyGuid = String(f.RequiredKeyItem?.Id?.Value || 0);
      const reqKey = reqKeyGuid !== '0' ? (catalog.get(reqKeyGuid)?.name || `GUID:${reqKeyGuid}`) : '';
      const pz = puzzleOf.get(o.id);
      let kindKey = 'SpecialDoor';
      if (proto === 'bridgeData') kindKey = 'Drawbridge';
      else if (f.InteractSide === 1 || f.InteractSide === 2) kindKey = 'OneWayDoor';
      else if (reqKey || (pz && /Door|GraveyardConnection/i.test(pz.puzzleName))) kindKey = 'KeyLockedDoor';
      rawEntries.push({
        id: Number(o.id),
        idStr: o.id,
        kindKey,
        zoneKey: getZoneKey(o),
        x: o.x, y: o.y, z: o.z,
        puzzleId: pz?.puzzleId || '',
        rawName: o.name,
      });
    } else if (o.kind === 'LeverStaticInstanceData') {
      if (/excaliburInteractionView|kestrelEggAltarLeverView|theVow|sacramentChurch|shipPrologue/i.test(o.name)) continue;
      const f = readFields(o);
      const proto = catalog.get(String(f.EntityDataLink?.Id?.Value))?.name || '';
      const linked = decodeExt42(f.LinkedEntitiesInstanceGuids);
      const targetNames = linked.map(tid => {
        const arr = byId.get(String(tid));
        return arr ? arr.map(a => a.name.split('/').slice(-2).join('/')).join('+') : String(tid);
      }).join('; ');
      const pz = puzzleOf.get(o.id);
      // InitialState alone is ambiguous (e.g. drawBridgeWest also starts at 0).
      const startsOpen = f.InitialState === 0 &&
        /^(open|knockeddown|finalknockeddown|raised|finalraised)$/i.test(pz?.stateName ?? '');
      const combo = `${o.name} ${targetNames}`;
      let kindKey = 'MechanismLever';
      if (proto === 'TrapDoorData') kindKey = 'Trapdoor';
      else if (/bridge|drawBridge/i.test(combo)) kindKey = 'BridgeLever';
      else if (/gate|grate/i.test(combo) || o.id === '-836637124') kindKey = 'GateLever';
      else if (/elevator|gondola/i.test(combo) || o.id === '1635322666' || o.id === '1654598727') kindKey = 'ElevatorLever';
      rawEntries.push({
        id: Number(o.id),
        idStr: o.id,
        kindKey,
        startsOpen,
        zoneKey: getZoneKey(o),
        x: o.x, y: o.y, z: o.z,
        puzzleId: pz?.puzzleId || '',
        rawName: o.name,
      });
    } else if (o.kind === 'PushCogStaticInstanceData') {
      rawEntries.push({
        id: Number(o.id),
        idStr: o.id,
        kindKey: 'PushCog',
        zoneKey: getZoneKey(o),
        x: o.x, y: o.y, z: o.z,
        puzzleId: '',
        rawName: o.name,
      });
    }
  }
  fs.closeSync(fd);

  // 6. Attach bilingual names & verify ZERO missing explicit names and ZERO camelCase junk!
  const missingNames = [];
  const entries = rawEntries.map(e => {
    const zm = ZONE_MAP[e.zoneKey] || { zh: '圣地岛', en: 'Isola Sacra' };
    const explicit = EXPLICIT_NAMES_BY_ID[e.idStr];
    if (!explicit) {
      missingNames.push(`${e.idStr}\t${e.kindKey}\t${e.zoneKey}\t${e.rawName}`);
    }
    const [nameZh, nameEn] = explicit || [KIND_ENUM[e.kindKey].zh, KIND_ENUM[e.kindKey].en];
    const km = KIND_ENUM[e.kindKey];
    return {
      instanceGuid: e.id,
      kindKey: e.kindKey,
      kindEnum: km.enumName,
      isCore: km.isCore,
      startsOpen: Boolean(e.startsOpen),
      x: e.x, y: e.y, z: e.z,
      zoneZh: zm.zh,
      zoneEn: zm.en,
      nameZh,
      nameEn,
      puzzleId: e.puzzleId,
    };
  });

  if (missingNames.length > 0) {
    console.error('ERROR: Missing explicit bilingual descriptions for:', missingNames.length);
    missingNames.forEach(m => console.error('  ', m));
    process.exit(1);
  }

  // Sort strictly ascending by signed int32 instanceGuid for std::lower_bound
  entries.sort((a, b) => a.instanceGuid - b.instanceGuid);

  // Verify strict uniqueness of instanceGuid
  for (let i = 1; i < entries.length; i++) {
    if (entries[i].instanceGuid === entries[i - 1].instanceGuid) {
      throw new Error(`Duplicate instanceGuid detected: ${entries[i].instanceGuid}`);
    }
  }

  // Audit: zero camelCase / raw Unity tokens in nameZh / nameEn
  const forbiddenRe = /View|Setup|MovingPlatform|OneHinge|kickdown|fortressOutskirts|doorLeft|doorRight|trapDoor|leverGrid|pushCog|qpure|[a-z][A-Z]/;
  for (const e of entries) {
    if (forbiddenRe.test(e.nameZh) || forbiddenRe.test(e.nameEn)) {
      throw new Error(`Raw internal token leaked into description for ${e.instanceGuid}: ${e.nameZh} / ${e.nameEn}`);
    }
  }

  // Audit: count unique physical shortcuts & check no accidental duplicate (zoneZh, nameZh) across distinct physical spots
  const physByName = new Map();
  for (const e of entries) {
    const k = `${e.zoneZh}|${e.nameZh}`;
    if (!physByName.has(k)) physByName.set(k, []);
    physByName.get(k).push(e);
  }
  for (const [k, grp] of physByName.entries()) {
    for (let i = 1; i < grp.length; i++) {
      const d = Math.hypot(grp[i].x - grp[0].x, grp[i].y - grp[0].y, grp[i].z - grp[0].z);
      if (d > 1.0) {
        throw new Error(`Duplicate label "${k}" used at distinct positions (${d.toFixed(1)}m apart): ${grp.map(g => g.instanceGuid).join(',')}`);
      }
    }
  }

  const corePhys = new Set(entries.filter(e => e.isCore).map(e => `${e.zoneZh}|${e.nameZh}`)).size;
  const extPhys = new Set(entries.filter(e => !e.isCore).map(e => `${e.zoneZh}|${e.nameZh}`)).size;
  const coreIds = entries.filter(e => e.isCore).length;
  const extIds = entries.filter(e => !e.isCore).length;

  // 7. Emit src/shortcut_catalog.hpp
  const licenseHeader = `// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================`;

  const hpp = `${licenseHeader}
#pragma once

#include "moonknight_venompool_provenance.hpp"

// Auto-generated by scripts/generate_shortcut_catalog.mjs from Open Beta (27479978) world data.
// Contains ${entries.length} InstanceGuid entries (${physByName.size} unique physical shortcuts: ${corePhys} core + ${extPhys} extended)
// and ${zoneBoxes.length} chunk bounding boxes sorted smallest-volume-first.

#include <cstddef>
#include <cstdint>

namespace nrfw {

enum class ShortcutKind : uint8_t {
    Unknown = 0,
    KickdownLadder = 1,   // 踢落梯子
    KickdownRope = 2,     // 踢落绳索
    Drawbridge = 3,       // 吊桥
    OneWayDoor = 4,       // 单向捷径门
    GateLever = 5,        // 闸门拉杆
    BridgeLever = 6,      // 桥梁拉杆
    Trapdoor = 7,         // 活板门
    ElevatorLever = 8,    // 升降梯/缆车拉杆
    KeyLockedDoor = 9,    // 钥匙门
    PushCog = 10,         // 转动舵轮
    MechanismLever = 11,  // 机关/水位拉杆
    SpecialDoor = 12,     // 特殊门
};

struct ShortcutCatalogEntry {
    int32_t instanceGuid;
    ShortcutKind kind;
    bool isCore;          // true = core shortcuts (${corePhys} physical); false = extended mechanisms (${extPhys} physical)
    float x, y, z;
    const wchar_t* zoneZh;
    const wchar_t* zoneEn;
    const wchar_t* nameZh;
    const wchar_t* nameEn;
    bool startsOpen = false; // Pre-opened puzzle variant. Platform A is open.
};

struct ZoneBoxEntry {
    float minX, minY, minZ;
    float maxX, maxY, maxZ;
    const wchar_t* zoneZh;
    const wchar_t* zoneEn;
};

const ShortcutCatalogEntry* FindShortcutByGuid(int32_t instanceGuid);
const ShortcutCatalogEntry* FindShortcutByPos(float x, float y, float z, ShortcutKind kindHint, float maxDist = 3.0f, float maxDY = 1.5f);
const ZoneBoxEntry* FindZoneByPos(float x, float y, float z);
const ShortcutCatalogEntry* GetShortcutCatalog(size_t* outCount);

} // namespace nrfw
`;

  // 8. Emit src/shortcut_catalog.cpp
  const entryLines = entries.map(e =>
    `    {${e.instanceGuid}, ${e.kindEnum}, ${e.isCore ? 'true' : 'false'}, ${fmtFloat(e.x)}, ${fmtFloat(e.y)}, ${fmtFloat(e.z)}, L"${escapeWStr(e.zoneZh)}", L"${escapeWStr(e.zoneEn)}", L"${escapeWStr(e.nameZh)}", L"${escapeWStr(e.nameEn)}"${e.startsOpen ? ', true' : ''}},`
  ).join('\n');

  const zoneLines = zoneBoxes.map(z =>
    `    {${fmtFloat(z.minX)}, ${fmtFloat(z.minY)}, ${fmtFloat(z.minZ)}, ${fmtFloat(z.maxX)}, ${fmtFloat(z.maxY)}, ${fmtFloat(z.maxZ)}, L"${escapeWStr(z.zoneZh)}", L"${escapeWStr(z.zoneEn)}"},`
  ).join('\n');

  const cpp = `${licenseHeader}
// Auto-generated by scripts/generate_shortcut_catalog.mjs — DO NOT EDIT MANUALLY.
#include "shortcut_catalog.hpp"
#include "moonknight_venompool_provenance.hpp"

static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed");

#include <algorithm>
#include <cmath>

namespace nrfw {

namespace {

// Sorted strictly ascending by int32_t instanceGuid for O(log N) std::lower_bound lookup.
constexpr ShortcutCatalogEntry kShortcutCatalog[${entries.length}] = {
${entryLines}
};

// Sorted ascending by bounding-box volume so the most specific chunk/sub-zone matches first.
constexpr ZoneBoxEntry kZoneBoxes[${zoneBoxes.length}] = {
${zoneLines}
};

uint8_t ShortcutKindFamily(ShortcutKind kind) {
    switch (kind) {
        case ShortcutKind::KickdownLadder:
        case ShortcutKind::KickdownRope:
            return 1u;
        case ShortcutKind::Drawbridge:
        case ShortcutKind::OneWayDoor:
        case ShortcutKind::KeyLockedDoor:
        case ShortcutKind::SpecialDoor:
            return 2u;
        case ShortcutKind::GateLever:
        case ShortcutKind::BridgeLever:
        case ShortcutKind::Trapdoor:
        case ShortcutKind::ElevatorLever:
        case ShortcutKind::MechanismLever:
            return 3u;
        case ShortcutKind::PushCog:
            return 4u;
        default:
            return 0u;
    }
}

} // namespace

const ShortcutCatalogEntry* FindShortcutByGuid(int32_t instanceGuid) {
    const auto* begin = kShortcutCatalog;
    const auto* end = kShortcutCatalog + (sizeof(kShortcutCatalog) / sizeof(kShortcutCatalog[0]));
    const auto* it = std::lower_bound(
        begin, end, instanceGuid,
        [](const ShortcutCatalogEntry& entry, int32_t target) {
            return entry.instanceGuid < target;
        });
    if (it != end && it->instanceGuid == instanceGuid) {
        return it;
    }
    return nullptr;
}

const ShortcutCatalogEntry* FindShortcutByPos(float x, float y, float z, ShortcutKind kindHint, float maxDist, float maxDY) {
    const float maxDistSq = maxDist * maxDist;
    const uint8_t hintFamily = ShortcutKindFamily(kindHint);
    const ShortcutCatalogEntry* best = nullptr;
    float bestDist = maxDist + 1.0f;
    bool bestExact = false;

    for (const auto& entry : kShortcutCatalog) {
        if (hintFamily != 0u && ShortcutKindFamily(entry.kind) != hintFamily) {
            continue;
        }
        const float dy = std::fabs(entry.y - y);
        if (dy > maxDY) continue;
        const float dx = entry.x - x;
        const float dz = entry.z - z;
        const float distSq = dx * dx + dy * dy + dz * dz;
        if (distSq > maxDistSq) continue;

        const float dist = std::sqrt(distSq);
        const bool isExact = (kindHint != ShortcutKind::Unknown && entry.kind == kindHint);
        if (!best) {
            best = &entry;
            bestDist = dist;
            bestExact = isExact;
            continue;
        }
        const float delta = dist - bestDist;
        if (delta < -0.05f) {
            best = &entry;
            bestDist = dist;
            bestExact = isExact;
        } else if (delta <= 0.05f) {
            if ((isExact && !bestExact) || (isExact == bestExact && dist < bestDist)) {
                best = &entry;
                bestDist = dist;
                bestExact = isExact;
            }
        }
    }
    return best;
}

const ZoneBoxEntry* FindZoneByPos(float x, float y, float z) {
    for (const auto& box : kZoneBoxes) {
        if (x >= box.minX && x <= box.maxX &&
            y >= box.minY && y <= box.maxY &&
            z >= box.minZ && z <= box.maxZ) {
            return &box;
        }
    }
    return nullptr;
}

const ShortcutCatalogEntry* GetShortcutCatalog(size_t* outCount) {
    if (outCount) {
        *outCount = sizeof(kShortcutCatalog) / sizeof(kShortcutCatalog[0]);
    }
    return kShortcutCatalog;
}

} // namespace nrfw
`;

  fs.writeFileSync(PATHS.outHpp, hpp, 'utf8');
  fs.writeFileSync(PATHS.outCpp, cpp, 'utf8');

  // Summary report
  const byKind = new Map();
  for (const e of entries) {
    const cur = byKind.get(e.kindKey) || { ids: 0, phys: new Set() };
    cur.ids++;
    cur.phys.add(`${e.zoneZh}|${e.nameZh}`);
    byKind.set(e.kindKey, cur);
  }
  console.log(`Generated ${PATHS.outHpp}`);
  console.log(`Generated ${PATHS.outCpp}`);
  console.log(`Total: ${entries.length} InstanceGuids (${physByName.size} unique physical: ${corePhys} core [${coreIds} IDs] + ${extPhys} extended [${extIds} IDs]), ${zoneBoxes.length} ZoneBoxes.`);
  for (const [k, v] of byKind.entries()) {
    console.log(`  ${k.padEnd(16)} : ${String(v.phys.size).padStart(3)} physical (${String(v.ids).padStart(3)} IDs)`);
  }
}

main();

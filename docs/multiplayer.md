# 联机原功能逐项核查

对应 [工单 #12](https://github.com/Venompool888/nrfw-openbeta-trainer/issues/12)，适配 Windows Open Beta，Steam Build `27503322`，游戏 build `36823`，SVN `184862`。

**验证范围**　使用本机日志、游戏元数据和模拟会话。没有双机实测结果。

## 联机机制与证据

[Moon Studios 的 Together 说明](https://norestforthewicked.com/news/3-2-1-together)介绍了可持续存在的共享王国。[本次职业测试版 FAQ](https://forum.norestforthewicked.com/t/frequently-asked-questions-class-system-beta/27519)说明支持最多四人合作。由此不能用当前人数或是否连接 Steam 单独判断单人模式。

[Photon Quantum 的模拟说明](https://doc.photonengine.com/quantum/v3/quantum-intro)介绍了输入同步、预测和回滚。[Photon 测试说明](https://doc.photonengine.com/quantum/v3/manual/testing)说明单端改变已确认状态可能造成不同步。即便本机 Verified 与 Predicted 都写入相同数值，也无法证明其他客户端收到等价输入。未实测掉线、丢档、重复掉落或回滚，不能把它们列为已经发生的故障。

### 当前构建的静态证据

`global-metadata.dat` v39 的 SHA-256 为 `2d54263605e631c8cb27051286b7f6d06c18bd0a561aab0cb836bc75d33f4ab9`。REA 元数据证据为 `ev_3020af592cfefe6d41d9966e4ec5a98d958c1a9092a03d0d94706f0ba4791e31`。下列编号为当前构建的类型索引，字段和方法名只能证明结构存在。

- `SessionType`（1418）依次为 Quickplay 0、PrivateRealm 1、SharedRealm 2、PrologueRealm 3、CinematicReplayRealm 4、EncounterRealm 5、CrucibleRealm 6、Reconnection 7。`DeterministicGameMode`（20471）为 Multiplayer 0、Local 1、Replay 2、Spectating 3。识别联机会话要求 Multiplayer、类型 0/2/5/6、有效网络对象且网络类与本地模拟不同。回放、观战、重连、初始化和不明归属单独处理。
- `CharacterContents`（10975）包含物品、配方、等级、经验、金币、坩埚货币、属性及职业。`RealmContents`（8530）包含王国物品、持久库存、场景状态及建设进度。保存相关字符串要求在线角色接入远端存档。在角色档里找到字段不能证明服务器会接受对该字段的直接写入。
- 正常物品使用、修理和学习配方有各自的玩家操作类型（13024、12889–12891、13596）。元数据没有给出所有功能在此构建中的开放权限、服务器判定和生效条件。修改器没有利用内部调试命令，也不发送自制网络指令。

### 本机日志和模拟复现

- 此前的私人王国只读探针连续 100 次识别为本地单人，并读到生命、非空背包、配方和位置扫描。启动在线标志为真、网络对象非空、`m_localPlayerState` 为空，本地玩家表和两个模拟帧仍都指向玩家 1。这批样本仅验证单人数据读取。
- 本次检查的 `Player.log`、`Player-prev.log` 有 HUD 更新和购买核心统计的空引用异常。未找到足以还原双端联机时序的记录，无法把异常归因于修改器。未修改原始日志、游戏进程或存档。
- 本地玩家为 2、场上只剩控制器 1 的旧逻辑曾返回已进入世界。现在要求本地玩家表、两帧唯一控制器、Hero 索引和版本、CharacterRef 一致。视图存在时也须匹配。详见[内存规格](quantum-memory-spec.md#3-locating-the-local-players-hero-entityref)。
- 配方列表中只有队友时，旧逻辑会把默认配方数作为本人进度返回。修复后等待本人条目完整且唯一。交易中库存版本、容量或指针变化时丢弃不一致的读数。
- 原先网页只在背包、机关或动作变化时获得完整快照。现在职业、配方、货币和成员人数变化也刷新完整界面。机关或角色坐标不可读时不再用零坐标推荐附近机关。

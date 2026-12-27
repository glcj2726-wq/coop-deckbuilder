# 战斗与护送接口

## 在哪里找到可用接口

完整的单人开局、出牌、结束回合和失败路径见[掠夺者联调测试](../tests/adventure_tests.cpp)。仅跑核心测试可链接 `battle_core`。要复用两套初始牌组和掠夺者，同时链接 `game_content` 和 `game_adventure`。

| 目的 | 现有入口 | 调用方需要注意 |
| --- | --- | --- |
| 新建角色与牌库 | [`catalog()`](../src/content/catalog.h) 的 `starter(role, playerId)` 和 `definitions` | `starter` 返回初始单位和牌组。玩家 ID、稳定角色 ID、牌种 ID、牌实例 ID 各有用途，不能互换。 |
| 选敌人 | [`adventure::configureEnemy(setup, type, enemyId)`](../src/adventure/enemy.h) 或 `Setup.intents` | 按种类设置敌人和选招策略，清空固定意图。掠夺者沿用 [`configureRaider`](../src/adventure/raider_behavior.h)。`IntentContext.players` 按配置顺序提供所有玩家，旧字段 `player` 是首位玩家副本。 |
| 打一场 | [`Battle`](../src/core/battle.h) 的 `start / view / play / endTurn` | 全部玩家结束后推进敌方阶段。用 `replyFor` 读取另一人的同版本结果。 |
| 运行战斗界面 | [`createBattleScene(options)` / `createSessionBattleScene(...)`](../src/app/battle_scene.h) | 单人和同机双人演示使用本地房主会话。正式房间可提供自己的发送和返回回调，由界面消费个人结果。 |
| 复用界面组件 | 链接 `shared_ui`，使用 [`railui`](../src/app/ui/components.h) | [组件样例](../src/app/ui/README.md)演示布局、点击回调和换图。页面传入显示数据，组件不结算战斗。 |
| 查展示数据与奖励候选 | [`roleLabel / relicLabel / cardLabel / rewardPool`](../src/content/abilities.h) | 牌名按定义 ID 查，费用和目标读 `CardView`，实际操作传实例 ID。奖励候选不含掉落权重。 |
| 适配角色与遗物 | `PlayerSetup.makePlayerAbility`、`PlayerAbility`、[`content::Loadout`](../src/content/ABILITIES.md) | 前两者是核心接口，后者是内容规则对象。[内容适配器](../src/content/battle_adapter.h) 经应用会话接入战斗场景。 |

## 已实现 · 单场战斗的玩家配置

以 [battle.h](../src/core/battle.h) 为准。旧版 `Setup.player`、`Setup.deck`、`Setup.preset` 迁移到 `Setup.players` 列表中的同一个 `PlayerSetup`，对应字段为 `unit`、`deck` 和可选的 `preset`。列车仍由 `Setup.train` 提供，整场共享一份耐久和护盾。

- `start` 接受一或两名玩家。空列表、超过两人、玩家 ID 重复、玩家单位类型错误、玩家 ID 为 0 或空牌组返回 `InvalidSetup`。预设牌序须与该玩家牌组的牌种和张数一致，否则返回 `InvalidPreset`。拒绝后可以修正配置重新开局。
- 玩家身份取自 `unit.actor.id`，与列表下标无关。核心以该 ID 保存角色、能量、结束标记和各自的手牌、抽牌堆、弃牌堆。敌人若预告攻击玩家，目标也要使用这个 ID。
- 开局后，`view`、`play`、`endTurn` 都通过 `Action{battleId, playerId}` 定位玩家。战斗编号正确但玩家 ID 不存在时，查询返回空，操作返回 `WrongPlayer`，不会创建玩家、改变状态或产生事件。`View.player` 仍表示查看者本人。`Result.healthByPlayer` 按玩家 ID 给出全队剩余生命，兼容字段 `playerHealth` 固定表示配置首位玩家。

可参考[测试中的 `example` 和 `playerId`](../tests/battle_tests.cpp)。

### 本地双人联调

执行 `.\scripts\build.ps1 -TestsOnly` 后运行 `.\build\tests\Release\battle_tests.exe coop`。见[固定牌组与固定意图示例 duo、coop](../tests/battle_tests.cpp)。双方按配置顺序各自洗牌和抽牌，之后只预告一次。先结束者保留手牌，最后一人结束时才统一弃牌和结算。双人掠夺者的选招规则见下文「敌人意图」。

- `start` 返回首位玩家的个人结果，`play` 和 `endTurn` 返回操作者的个人结果。成功后在下一次操作前用 `fight.replyFor({battleId, partnerId}, reply.state->version)` 取另一人的独立副本。仅保存最近一次成功操作，战斗、玩家或版本不匹配返回空。拒绝不覆盖上次结果，也不应触发分发。
- `View.players` 按配置顺序列出公开数据。手牌和牌堆详情仅存在于本人的私有字段。全场实例 ID 唯一。队友的洗牌、抽牌及弃牌事件不下发，其他带牌事件保留公开牌种，队友视角的实例 ID 为 0，不可出牌。过滤后序号可跳号。双人毒伤由系统结算。
- 调用方负责将连接绑定到玩家 ID。版本参数用于匹配已产生的结果，请求查重与提交前的版本校验仍归房主会话层。

## 已实现 · 玩家能力配置、快照与请求执行

核心只执行配置的 `PlayerAbility` 返回的计划。没有配置能力工厂时沿用原流程，单独传角色或遗物 ID 不会产生效果。

- `PlayerSetup.roleId` 可省略，传入时须非零。它与玩家 ID 独立。内容层负责把角色映射为稳定编号，勿直接转换从 0 开始的 `content::Role`。`relicIds` 按装备顺序传入，不能有 0 或重复 ID。核心不查询内容目录。
- `makePlayerAbility` 可省略，角色与装备信息仍可展示。提供工厂时，每次开局为该玩家创建独立对象，工厂应按值捕获与配置一致的角色和装备。返回空指针、编号不合法或耐久上限不合法均返回 `InvalidSetup`，可修正后重新开局。
- `Setup.maxTrainDurability` 须大于等于当前正耐久 `train.health`。省略时使用开局耐久，之后受伤不会降低上限。冒险传入受损列车时应显式提供真实上限。
- `View` 按值提供查看者的 `roleId`、`relicIds`、`parts`、`pendingTrainShield` 和共享的 `maxTrainDurability`。零件和待发护盾按玩家保存，每场从 0 开始。快照不暴露能力对象。

以下示例假定 `setup` 已填好基础战斗配置，编号仅作示意。

```cpp
struct NoOpAbility final : battle::PlayerAbility {
    battle::AbilityPlan onEvent(const battle::AbilityContext& ctx,
                                const battle::Event&) const override {
        return {ctx.parts, {}};
    }
};

auto& pilot = setup.players.at(0);
pilot.roleId = 41;
pilot.relicIds = {3, 1};
pilot.makePlayerAbility = [] { return std::make_unique<NoOpAbility>(); };
setup.train.health = 8;
setup.maxTrainDurability = 12;
battle::Battle fight;
auto reply = fight.start(setup);
```

**供内容层适配的契约**　`PlayerAbility::onEvent` 应无状态、确定性、无副作用。调用时，`AbilityContext` 提供事件当时的 `owner`、`train`、`enemy` 单位副本及持有者的能量、零件、待发护盾和列车上限。`playedEffects` 对应 `Played` 的本次实际牌效，保留顺序，其他时点为空。适配器应把这组效果传给 `content::Context::playedEffects`。[Loadout::onEvent](../src/content/abilities.cpp) 已按这组效果判断护车和施毒，同一张牌的同类效果只计一次，见[能力测试](../tests/ability_tests.cpp)。

`AbilityPlan` 返回更新后的 `nextParts` 和有序 `requests`。每个 `AbilityRequest` 包含 `change`（`TrainShield`、`Poison`、`Repair` 或 `ShieldAfterReset`）、目标 `target`、数值 `amount` 和可选来源 `relicId`，角色能力不填来源遗物。内容层负责适配 `Loadout`，核心不依赖 `game_content`。

- 每个触发点按玩家配置顺序各调用一次，后者可见前者已经执行的变化。所有持有人都收到 `Played`，队友牌实例 ID 为 0。只响应本人出牌的条件由适配器判断。衍生变化不触发新一轮调用。
- `nextParts` 非负，具体上限和消耗规则由内容层决定。请求先角色、后遗物，遗物必须已装备且顺序不能倒退。同一来源可连续返回多项请求。数值为正，`Poison` 只能指向本场敌人，其他三项只接受本场列车。维修不超过真实上限。
- `ShieldAfterReset` 只在 `RoundEnded` 接受。按持有人记录，下一轮清盾后、恢复能量和抽牌前逐项发放并清空。双人模式下，两名玩家可以装备同一种遗物。各自满足条件时分别执行，效果可叠加。双方的应急电池都触发时，下一轮清盾后共为列车增加 6 点护盾。同一玩家仍不能重复装备同一种遗物。
- 公共数值事件以持有人为来源。`Event.relicId`、`Parts` 和 `PendingTrainShield` 事件详情仅持有人可见。待发护盾在同一次结束操作内完成记录与发放，可通过事件检查中间值。
- 工厂异常返回 `InvalidSetup`。请求非法或回调抛出异常返回 `InvalidAbilityPlan`。整次操作失败不留下部分结算，之前版本的个人结果仍可读取。回调对外部对象的修改无法回滚。见[核心测试替身](../tests/battle_tests.cpp)中的 `abilityTiming`、`abilityTeam`、`abilityStop`、`abilityRollback`。

## 已实现 · 手牌预览与出牌事件

`Battle::view` 和成功操作的 `Reply.state` 按结算顺序提供 `CardView.effects`。每项 `Effect` 包含类型 `type`、目标语义 `recipient` 和当前数值 `amount`。伤害数值尚未扣除目标的护盾。

[手牌预览](../src/app/battle_inspection.cpp)中，`app::inspect` 根据当前角色和装备生成牌面说明。`app::forecast` 在快照副本上推算打出一张牌后的抵挡、实损和毒层，再假设本回合无人继续出牌，估算敌方行动是否取消及预计伤害。防御只增加自己的盾，加固车厢只增加列车的盾。预测值不发给房主，实际结算以回执事件和新快照为准。

- `SelectedEnemy` 要求从 `choices` 选一个敌人。`Self` 和 `Train` 自动指向出牌者和共享列车。只有自动效果时调用 `play(action, instance)`，省略目标。
- `play` 校验通过后，首个事件是唯一一次 `PlayAccepted`，随后才扣费、移牌并结算。`source` 是出牌者，`card` 含牌种和实例 ID，`target` 是手选目标，未手选时为 `Actor{}`（`System, 0`）。自动效果的实际目标见对应效果事件。
- 仅当全部基础效果完成且战斗继续时发一次 `Played`。拒绝操作只返回错误，不改变战况、版本或事件序号。

[组合牌测试 `lethal`](../tests/battle_tests.cpp) 预览为 `Damage(SelectedEnemy, 5)` → `Shield(Train, 6)`。用这张 1 费牌攻击无盾敌人时，两种情况都先收到 `PlayAccepted → Energy → Discarded → Health`。敌人原有 6 血时接着收到 `Shield → Played`，原有 5 血时则收到 `PhaseChanged → Finished`，列车不加盾。

### 个人战斗手册

[PersonalPiles](../src/app/battle_inspection.cpp) 用当前席位的初始牌组或冒险传入的完整牌组按牌种计数。只消费本人的弃牌与洗牌事件，扣除自己手牌和弃牌后得到抽牌堆数量。数量与个人视图不一致时仅显示总数。每次开战重新初始化，联机沿用原有个人回执。

### 毒素催化

[#38](https://github.com/glcj2726-wq/coop-deckbuilder/pull/38) 已通过[内容适配器](../src/content/battle_adapter.cpp)将研究员的毒素催化接入[战斗核心](../src/core/battle.h)。[内容联调测试](../tests/content_battle_tests.cpp)中，`content.integration.catalyst` 检查零毒拒绝和清毒伤害，`content.integration.catalyst_coop` 检查共享毒层、角色限制和护盾抵扣。

- 催化牌只能有一个效果，类型为 `EffectType::Detonate`，目标为 `Recipient::SelectedEnemy`。在当前出牌者的 `PlayerAbility::catalyst(const Unit&)` 中调用 `Loadout::catalyst(enemy)`。保留空结果，合法请求映射为 `AbilityChange::Detonate`，目标不变，遗物来源留空。不能通过被动 `onEvent` 触发。
- 牌定义和请求的 `amount` 都填每层伤害，两者须一致。`CardView.effects` 和 `playedEffects` 给出清毒前计算的总伤害，展示时不再乘毒层。每层 2 点时，6 层毒、4 点盾会清空毒和盾，再扣 8 点生命。
- 核心先检查行动阶段、手牌归属、能量和目标。零毒、缺少能力或能力拒绝时返回 `ConditionNotMet`，非法请求或回调异常返回 `InvalidAbilityPlan`。失败不扣费、不移牌、不推进版本。
- 研究员初始牌组和战后奖励池已包含毒素催化（ID 8）。手牌直接显示 `CardView` 中的催化总伤害（抵盾前），零毒时禁止选牌。正式目录和初始牌组仍由内容模块维护。
- [网络编解码](../src/network/wire.cpp)已支持 `EffectType::Detonate` 和 `Error::ConditionNotMet`。[网络测试](../tests/network_wire_tests.cpp)覆盖手牌预览、拒绝回执的往返和越界校验。双端出牌时核对清毒、抵盾和战果。

## 已实现 · 敌人意图

每场从两种来源中选一种。旧配置继续用非空的 `Setup.intents` 循环表。接入策略时清空表，通过 `Setup.makeEnemyBehavior` 提供工厂。每次开局由工厂新建一个对象，战斗持有它，后续回合复用。下面的零伤害替身只演示接线，假设 `setup` 已填好玩家、牌组、列车和敌人等其他字段。

```cpp
struct PreviewStub final : battle::EnemyBehavior {
    battle::Intent chooseIntent(const battle::IntentContext& ctx) const override {
        return {ctx.train.actor, 0};
    }
};

setup.intents.clear();
setup.makeEnemyBehavior = [] { return std::make_unique<PreviewStub>(); };
battle::Battle fight;
auto reply = fight.start(setup);
```

- 第一版策略须无状态、确定性、无副作用。从 `IntentContext` 读取从 1 开始的 `round`、按配置顺序排列的 `players`、列车 `train` 和敌人 `enemy`。旧字段 `player` 只表示首位玩家，双人选招应遍历 `players`。不要保留上下文引用、访问随机源或按调用次数选招。
- 每回合抽牌后、进入玩家阶段前调用一次。返回的 `target` 必须等于本场玩家或列车的完整 `Actor`，`damage` 必须非负。核心保存到 `View.intent` 并发出一次 `Announced`。查看、出牌和执行都不重选。敌人中毒致死时发出 `AttackCancelled` 并结束战斗。
- 两种来源都缺失或同时提供、工厂返回空指针、固定表中任一项非法，均返回 `InvalidSetup`。策略返回非法意图则返回 `InvalidIntent`。两类拒绝都不返回快照、事件或结果。
- 首次选招失败后仍可在原对象上重新 `start`。下一回合选招失败会撤销整次 `endTurn`，包括攻击、毒伤、弃抽牌、洗牌随机数进度、事件序号和版本。上次预告和玩家操作权保留。重试会重新选招，相同输入下确定性策略会给出相同结果。核心无法撤销策略对外部对象的修改。

**已接入的例子**　[掠夺者](../src/adventure/README.md) 首轮攻击列车 10 点。之后耐久不超过 4 时打列车 4 点，否则攻击生命最低的玩家 9 点，同血按开局顺序取首位。用 `adventure.threshold` 检查边界，用 `adventure.poison_cancel` 检查中毒致死。

---

## 已实现 · 单人冒险调用一场战斗

[主菜单](../src/app/menu_scene.cpp)调用 `adventure::startEscort(roleId)`，由 [`Run::escort`](../src/adventure/run.cpp) 给工程师装备废旧装甲，给研究员装备毒液增幅器。首战获胜时，`Run::finishBattle` 在提供选牌奖励前自动装备应急电池。`Run::restart` 只保留该角色的初始遗物。直接调用 `Run(app::Seat, rewardSeed)` 时沿用传入的装备，不自动发放遗物。局域网房间独立开战，不继承护送进度。

调用 [`createAdventureBattleScene(seat, train, seed, onFinished, enemyType)`](../src/app/battle_scene.h)。配置非法或回调为空会返回 `nullptr`，调用方应先判空再切换场景。普通战获胜显示「继续冒险」，首领战获胜显示「查看结算」，战败显示「结束冒险」。玩家点击后，游戏主线程按值回传一次 `battle::Result`。冒险模块据此决定发奖、进入下一战或结束本局。

每场只有一个敌人。`createAdventureBattleScene` 和 `BattleHost::start(localId, seats, seed, train, enemyType)` 的末参都可省略，默认 `adventure::EnemyType::Raider`。指定 `TrackBreaker`（破轨手）或 `ArmoredCommander`（装甲指挥官）时，战斗场景按类型选择显示，单位编号仍用于出牌目标。房间沿用默认掠夺者，协议未增加种类字段。

[`adventure::configureEnemy(setup, type, enemyId)`](../src/adventure/enemy.cpp) 按种类配置生命、开局盾和独立选招策略，保留单位编号并清空固定意图。掠夺者沿用 `configureRaider`。

- [`app::Seat`](../src/app/battle_session.h) 的 `progress` 传剩余生命和完整牌组，遗物放在 `equipment`。牌组由冒险模块保存，不从战斗结束时的手牌重建。
- `app::TrainCondition{8, 12, 10}` 表示耐久 8、上限 12、本战开局护盾 10。第三项默认为 0，不能为负。开局盾先于遗物生效，叠加废旧装甲后为 16，剩余旧盾在下回合清除。
- [`session.adventure_entry`](../tests/session_tests.cpp) 验证跨战传参。主菜单的[三战护送](../src/adventure/adventure_scene.cpp)依次对战掠夺者、破轨手和装甲指挥官。通过 `session.enemy_selection` 可复验敌人编号、三种开局和非法类型拒绝。
- [`adventure.flow_escort`](../tests/run_tests.cpp) 用两名角色、四种路线组合分别复验固定牌序和实际洗牌。`Run` 同时检查当前步骤和 `revision`，重复提交已处理的战果或选牌不会重复发奖。

## 跨模块交接约定

`Battle` 只结算本场。下一场开局时，冒险流程通过 `app::Seat` 和 `app::TrainCondition` 传入跨战进度。

### 谁保存什么

- **冒险流程**保存角色生命、列车耐久、完整牌组、装备和路线。前两战胜利后各从三张牌中选一张。维修站最多恢复 4 点耐久，补给站再选一张牌，候选中排除刚拿到的牌种。每次离站给下一战 10 点开局车盾，第二次离站还恢复最多 6 点角色生命。击败首领或任一战失败后进入结算。
- **战斗核心**保存本场玩家、列车、敌人、牌堆、能量、状态和阶段。每个玩家有独立 ID、手牌、牌堆和能量。列车是共享目标。
- **内容模块**提供角色、卡牌和遗物定义。卡牌定义 ID 表示牌种，实例 ID 区分同名的两张牌。出牌用实例 ID，界面排序变化不影响选牌。
- **冒险负责人**负责敌人配置和意图决策。当前意图只有目标和伤害，战况变化可影响下一回合选招。若以后允许改变已预告的行动，需要明确的更新或取消事件。
- **界面与网络**负责传递操作和展示结果，不自行扣费、改血量或重复触发效果。

### 一场战斗的四个交接点

| 操作 | 输入 | 核心处理与返回 |
| --- | --- | --- |
| 开局 | 参战玩家、角色、牌组、遗物、列车当前与最大耐久、敌人配置 | 建立本场状态，返回初始手牌、能量、列车、敌人意图和开局事件 |
| 出牌 | 玩家 ID、手牌实例 ID、目标类型与目标 ID（按牌的要求提供） | 校验阶段、玩家、归属、费用、目标类型、存在性和可选状态。通过后结算一次，返回新状态与有序事件。拒绝时给出原因，不改变战斗状态 |
| 结束操作 | 玩家 ID | 记录谁已结束，返回仍可行动的玩家或下一阶段。若进入敌方阶段，按意图结算并报告结果 |
| 战斗结束 | 核心检测到胜负条件 | 返回胜负、原因、剩余车况、玩家状态和应延续的变化。冒险流程决定进站、到站或失败，不直接沿用战斗手牌作为下一场牌组 |

### 角色和遗物

按 [#7 的约定](https://github.com/glcj2726-wq/coop-deckbuilder/issues/7#issuecomment-7887450888)，核心在事件发生时提供只读上下文，内容层返回 `nextParts` 和有序请求。依固定玩家顺序，先角色后装备，逐项判断终局。衍生效果不再触发 `Played`。校验失败时整次操作回滚，不能只撤销最后一个效果。

| 时点 | 要读取或执行的内容 |
| --- | --- |
| `Started` | 首次抽牌前处理开局遗物。 |
| `Played` | 基础效果全部完成且战斗继续时，按本次实际牌效判断。只收到 `PlayAccepted` 的致胜牌不追加触发。 |
| `RoundEnded` | 在能量重置前读取剩余能量。应急电池先记录奖励，下一轮清旧盾后发放 3 盾。不能拿下一轮的 `View.energy` 反推。 |

### 双人战斗与联机

以 [#15 A1～A5](https://github.com/glcj2726-wq/coop-deckbuilder/issues/15#issuecomment-7888092263) 和 [#13 玩法](https://github.com/glcj2726-wq/coop-deckbuilder/issues/13#issuecomment-7888093116) 为准。应用层提供无 Cocos 的会话。[#16](https://github.com/glcj2726-wq/coop-deckbuilder/issues/16#issuecomment-8090612419) 记录房间和模拟战斗验收。[#15 双机实测](https://github.com/glcj2726-wq/coop-deckbuilder/issues/15#issuecomment-8090612393) 记录两台电脑通过局域网完成一局并回房重开。该测试早于 [v1.0.0](https://github.com/glcj2726-wq/coop-deckbuilder/releases/tag/v1.0.0)，正式包的 [TCP 联调](NETWORK.md) 记录限于同机双进程。

- **选角编号**　按 [#15 选角约定](https://github.com/glcj2726-wq/coop-deckbuilder/issues/15#issuecomment-7889286981)，房间用 0 表示未选，1 表示工程师，2 表示研究员。显式映射到 `content::Role`，不要直接强转。两人角色不同，组装时工程师在前、研究员在后，各自保留原玩家 ID。显示信息用 `roleLabel` 查询。
- **房间与开战**　联机模块交给应用两组玩家 ID、角色 ID 和本机身份。房主应用生成新战斗编号并组装配置，开局失败留在房间。双方收到各自的首份视图后进入战斗。
- **回合与结算**　两人可以交替出牌。A 结束后再操作返回 `WrongPhase`，B 仍可行动。全员结束后敌人只行动一次。任一玩家倒下或车毁即全队失败。正式战斗中断线则提示中断、回菜单、不发奖励。
- **可见性**　公开车况、敌人意图、双方角色、生命、盾、能量、结束标记、手牌张数和已打出的牌种与效果。手牌详情、实例 ID、费用、可选目标、个人牌堆和弃牌堆张数仅本人可见。核心按接收者过滤快照与事件，包括 `PlayAccepted`、抽牌、未公开弃牌和致胜牌。联机层分别发送，不广播原始 `Reply`。
- **请求处理**　房主串行处理两端操作。先核对连接身份和战斗编号，再按场次、玩家、请求编号查重，最后核对版本。相同请求重发只回原结果，同号不同内容拒绝。新请求过期时只给请求方返回提示和最新个人视图，不推进版本。

### #24 会话接入

链接 `battle_session`，包含 [app/battle_session.h](../src/app/battle_session.h)。在仓库根目录执行 `.\scripts\build.ps1 -TestsOnly`，再运行 `.\build\tests\Release\session_demo.exe`。见[内存队列示例](../tests/session_demo.cpp)和[验收测试](../tests/session_tests.cpp)。

1. 单机或房主创建一个 `BattleHost`，同一房间重开时复用它。每名本地玩家只用一个 `BattleSession(localId, send, notify)` 管理请求编号、待确认操作和个人视图。转发已有 `Request` 时保留场次、请求号和预期版本。若再调用另一会话的 `play` 或 `endTurn`，回房重开后两边的请求号可能不同，界面会拒收回执。在游戏主线程串行处理，发送与分发回调只入队，不重入房主。客机不创建战斗核心。
2. 房主调用 `start(localId, seats, seed)`，每个席位传实际玩家 ID 和角色编号。默认使用 `makeStarter(playerId, roleId, equipment)` 和掠夺者，工程师为 1，研究员为 2，装备默认空。启动失败留房，成功后先取齐同版本个人结果，再按 `Update.recipient` 分发，首位可能是客机。两端分别用房间确认的新编号调用 `enter(confirmedBattle, opening)`，确认编号不得取自待校验的开局包。收到本人首份视图后再进战斗。
3. 调用 `play(instance, target)` 或 `endTurn()`。返回真只表示请求已交给发送回调。`waiting()` 时不可重复操作。[联机层](../src/network/battle_link.cpp)转发战斗场景生成的 `Request`，按绑定身份、场次和请求号查重，比较 `expectedVersion` 与 `BattleHost::version()`。过期调用 `refresh(boundId, request)`，合法新请求才调用 `apply(boundId, request)`。只有核心成功才推进版本。
4. 后续消息交给 `receive`。本人响应携带请求号，队友更新用 0。通知从 `Update.reply` 读取状态、事件、错误和战果。`reselect` 表示刷新并提示手动重选，不能自动重发。终局只认带战果的正式消息，先到的无战果刷新不解锁也不吞掉最后一击。传输层需保证正式结果送达。
5. 结算回房时各端与房主分别调用 `leave()`。旧场次的请求、迟到结果和开局包均不能重开旧局。编号在同一房主对象内递增；更换房间连接时销毁旧端点并隔离旧连接队列。

**装备与跨战数据**　旧的三参数开局默认列车 12/12。下例由房主传入工程师剩余生命、完整牌组和列车 10/12，研究员用初始牌组。

```cpp
app::Seat engineer{31, 1, {content::Relic::Armor}, app::PlayerProgress{7, {4, 4, 4, 4}}};
auto error = game.start(11, {{11, 2}, engineer}, 2026, {10, 12});
```

提供进度时会话恢复生命和牌组，再用 `bindAbilities` 绑定本场装备，零件和待发盾重新开始。调用方负责提供进度，无存档读写。非法角色、重复或未知装备、无效生命、牌组或车况返回 `InvalidSetup`，不发布开局也不消耗场次编号，修正后可重试。测试用 `Starter` 只作用于未传进度的席位，显式装备会替换其能力配置。

**#15 战斗界面入口**　房间调用 `createSessionBattleScene(localId, send, returnToRoom)`。发送回调只入队，返回回调由房间管理场景切换和会话清理。房间确认新局后，向本端场景调用 `enter(confirmedBattleId, opening)`，后续个人消息调用 `receive(update)`。这些调用在 Cocos 主线程执行，并限定在场景有效期间。场景面向一个玩家端点，只显示本人的手牌、牌堆和遗物。队友栏读取公开的生命、盾、能量、结束标记及手牌张数。

[战斗场景](../src/app/battle_scene.cpp)按 `View.players` 中的 `roleId` 显示车上人物，切换视角不改变站位。场景已有 `BattleSession`，发送回调应原样转发它生成的 `Request`，保留场次、请求号和预期版本。若再次调用 `play` 或 `endTurn` 生成请求，重开后回执可能无法匹配。动效由本端根据回执播放，无需同步动画帧。

## 跨模块验收用例

| 初始条件与操作 | 预期结果 |
| --- | --- |
| 玩家拿着两张同名牌，指定第二张打出 | 只消耗指定实例和对应能量，出牌遗物只响应一次 |
| 选了队友的牌、能量不足，或对敌人使用列车专用牌 | 分别拒绝并说明原因。手牌、能量、车况不变，无遗物触发 |
| 单人护送首胜后列车剩 8/12，选牌后共 11 张，从此状态分别测试两站 | 已装备应急电池。维修后为 12/12、11 张，补给后为 8/12、12 张。两条路线均获得 10 点开局车盾，工程师另有废旧装甲的 6 点。新牌不保证起手抽到 |
| 同一客户端重发已处理的请求，或玩家冒用队友 ID | 重发不重复扣费，冒用被拒绝。双方看到相同的列车状态和战斗结果 |
| 第二战获胜后选牌、进站，再击败首领。另一次途中失败，分别重开 | 未补给时首领战有 12 张牌，每次补给多 1 张。胜败均能结算，重开后恢复初始生命、车况、牌组和角色初始遗物，清除上局事件 |

## 终局判定

[战斗核心](../src/core/battle.cpp)每结算一项效果就检查胜负，终局后停止处理后续效果。`Battle::replyFor` 依次检查玩家倒下、列车损毁，均未发生时将终局记为胜利。现有单项效果不会同时摧毁列车和敌人。

# 战斗与护送接口草案

## 已实现 · 单场战斗的玩家配置

以 [battle.h](../src/core/battle.h) 为准。旧版 `Setup.player`、`Setup.deck`、`Setup.preset` 迁移到 `Setup.players` 列表中的同一个 `PlayerSetup`，对应字段为 `unit`、`deck` 和可选的 `preset`。列车仍由 `Setup.train` 提供，整场共享一份耐久和护盾。

- `start` 仅接受一名玩家。空列表、多人、角色类型错误、玩家 ID 为 0 或空牌组返回 `InvalidSetup`。预设牌序须与该玩家牌组的牌种和张数一致，否则返回 `InvalidPreset`。拒绝后可以修正配置重新开局。
- 玩家身份取自 `unit.actor.id`，与列表下标无关。核心以该 ID 保存角色、能量、结束标记和各自的手牌、抽牌堆、弃牌堆。敌人若预告攻击玩家，目标也要使用这个 ID。
- 开局后，`view`、`play`、`endTurn` 都通过 `Action{battleId, playerId}` 定位玩家。战斗编号正确但玩家 ID 不存在时，查询返回空，操作返回 `WrongPlayer`，不会创建玩家、改变状态或产生事件。`View.player` 仍表示查看者本人，`Result` 仍按单人结算。

可参考[测试中的 `example` 和 `playerId`](../tests/battle_tests.cpp)。

## 第一阶段 · 玩家能力配置与快照

本阶段只创建并持有能力对象，不调用 `onEvent`、不执行计划。未接入能力的旧配置仍可使用，当前仍只接受一名玩家。[Issue #7 的接入约定](https://github.com/glcj2726-wq/coop-deckbuilder/issues/7#issuecomment-7887450888) 中的触发和结算留到后续阶段。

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

**供内容层适配的契约**　`PlayerAbility::onEvent` 应无状态、确定性、无副作用。未来调用时，`AbilityContext` 提供事件当时的 `owner`、`train`、`enemy` 单位副本及持有者的能量、零件、待发护盾和列车上限。`playedEffects` 对应 `Played` 的本次实际牌效，保留顺序，其他时点为空。请据此判断护车和施毒，不按牌种回查全局牌库。

`AbilityPlan` 返回更新后的 `nextParts` 和有序 `requests`。每个 `AbilityRequest` 包含 `change`（`TrainShield`、`Poison`、`Repair` 或 `ShieldAfterReset`）、目标 `target`、数值 `amount` 和可选来源 `relicId`，角色能力不填来源遗物。内容层负责适配 `Loadout`，核心不依赖 `game_content`。

## 已实现 · 手牌预览与出牌事件

`Battle::view` 和成功操作的 `Reply.state` 都按结算顺序提供 `CardView.effects`。每项 `Effect` 包含类型 `type`、目标语义 `recipient` 和当前数值 `amount`。快照按值返回，修改本地副本不会改变战斗。预览给出护盾抵扣前的伤害，终局还会截断后续效果。实际变化看事件和新快照。

- `SelectedEnemy` 要求从 `choices` 选一个敌人。`Self` 和 `Train` 自动指向出牌者和共享列车。只有自动效果时调用 `play(action, instance)`，省略目标。
- `play` 校验通过后，首个事件是唯一一次 `PlayAccepted`，随后才扣费、移牌并结算。`source` 是出牌者，`card` 含牌种和实例 ID，`target` 是手选目标，未手选时为 `Actor{}`（`System, 0`）。自动效果的实际目标见对应效果事件。
- 仅当全部基础效果完成且战斗继续时发一次 `Played`。拒绝操作只返回错误，不改变战况、版本或事件序号。

[组合牌测试 `lethal`](../tests/battle_tests.cpp) 预览为 `Damage(SelectedEnemy, 5)` → `Shield(Train, 6)`。用这张 1 费牌攻击无盾敌人时，两种情况都先收到 `PlayAccepted → Energy → Discarded → Health`。敌人原有 6 血时接着收到 `Shield → Played`，原有 5 血时则收到 `PhaseChanged → Finished`，列车不加盾。

## 已实现 · 敌人意图

每场从两种来源中选一种。旧配置继续用非空的 `Setup.intents` 循环表。接入策略时清空表，在 `Setup` 末尾的 `makeEnemyBehavior` 提供工厂。每次开局由工厂新建一个对象，战斗持有它，后续回合复用。下面的零伤害替身只演示接线，假设 `setup` 已填好玩家、牌组、列车和敌人等其他字段。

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

- 第一版策略须无状态、确定性、无副作用。只读从 1 开始的 `round` 和 `player`、`train`、`enemy` 三个 `Unit` 值副本。不要保留上下文引用、访问随机源或按调用次数选招。
- 每回合抽牌后、进入玩家阶段前调用一次。返回的 `target` 必须等于本场玩家或列车的完整 `Actor`，`damage` 必须非负。核心保存到 `View.intent` 并发出一次 `Announced`。查看、出牌和执行都不重选。敌人中毒致死时发出 `AttackCancelled` 并结束战斗。
- 两种来源都缺失或同时提供、工厂返回空指针、固定表中任一项非法，均返回 `InvalidSetup`。策略返回非法意图则返回 `InvalidIntent`。两类拒绝都不返回快照、事件或结果。
- 首次选招失败后仍可在原对象上重新 `start`。下一回合选招失败会撤销整次 `endTurn`，包括攻击、毒伤、弃抽牌、洗牌随机数进度、事件序号和版本。上次预告和玩家操作权保留。重试会重新选招，相同输入下确定性策略会给出相同结果。核心无法撤销策略对外部对象的修改。

以下为跨模块交接草案，多人、遗物和冒险流程尚未实现。

## 谁保存什么

- **冒险流程**保存跨战斗的车况、角色、牌组、遗物和进度。v0.1 用固定两战与中间站代替正式章节，后续可换成分支地图。
- **战斗核心**保存本场玩家、列车、敌人、牌堆、能量、状态和阶段。每个玩家有独立 ID、手牌、牌堆和能量。列车是共享目标。
- **内容模块**提供角色、卡牌和遗物定义。卡牌定义 ID 表示牌种，实例 ID 区分同名的两张牌。出牌用实例 ID，界面排序变化不影响选牌。
- **冒险负责人**负责敌人配置和意图决策。当前意图只有目标和伤害，战况变化可影响下一回合选招。若以后允许改变已预告的行动，需要明确的更新或取消事件。
- **界面与网络**负责传递操作和展示结果，不自行扣费、改血量或重复触发效果。

## 一场战斗的四个交接点

| 操作 | 输入 | 核心处理与返回 |
| --- | --- | --- |
| 开局 | 参战玩家、角色、牌组、遗物、列车当前与最大耐久、敌人配置 | 建立本场状态，返回初始手牌、能量、列车、敌人意图和开局事件 |
| 出牌 | 玩家 ID、手牌实例 ID、目标类型与目标 ID（按牌的要求提供） | 校验阶段、玩家、归属、费用、目标类型、存在性和可选状态。通过后结算一次，返回新状态与有序事件。拒绝时给出原因，不改变战斗状态 |
| 结束操作 | 玩家 ID | 记录谁已结束，返回仍可行动的玩家或下一阶段。若进入敌方阶段，按意图结算并报告结果 |
| 战斗结束 | 核心检测到胜负条件 | 返回胜负、原因、剩余车况、玩家状态和应延续的变化。冒险流程决定进站、到站或失败，不直接沿用战斗手牌作为下一场牌组 |

## 事件、遗物和联机

战斗开始、成功出牌和回合结束都需要明确触发点。内容模块声明遗物响应哪些事件、产生什么效果，核心统一执行。记录事件顺序、来源、目标和数值变化，供日志、界面与测试共用。拒绝出牌不触发出牌遗物。

单机直接调用核心。联机时，房主将连接与玩家 ID 对应，验证请求来自本人，按顺序调用同一核心。建议每条请求带唯一编号，重复请求不再结算。房主把处理结果、状态版本和对应玩家可见的状态发回客户端。客户端按版本更新，不从事件重新计算伤害。

## 最少验收例（计划）

| 初始条件与操作 | 预期结果 |
| --- | --- |
| 玩家拿着两张同名牌，指定第二张打出 | 只消耗指定实例和对应能量，出牌遗物只响应一次 |
| 选了队友的牌、能量不足，或对敌人使用列车专用牌 | 分别拒绝并说明原因。手牌、能量、车况不变，无遗物触发 |
| 第一战后列车剩 5 点耐久，从相同战后状态分别测试修车和选牌 | 修车后第二战按修复值开局且不加牌。选牌后仍为 5 点，新牌进入牌组，不保证起手抽到 |
| 同一客户端重发已处理的请求，或玩家冒用队友 ID | 重发不重复扣费，冒用被拒绝。双方看到相同的列车状态和战斗结果 |
| 第二战获胜到站，另一次途中失败，分别重开 | 两次都能看到结算，重开后恢复初始车况和牌组，清除上局事件 |

## 还要一起定

双人出牌顺序、何时进入敌方阶段、队友倒下后能否继续、列车与敌人同时归零的判定、跨战保留哪些状态、维修幅度、护盾与中毒的结算顺序、多个遗物同时触发的优先级。

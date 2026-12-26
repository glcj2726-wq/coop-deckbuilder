# 角色与遗物接入指南

苏健宇 · [触发时点与职责约定](https://github.com/glcj2726-wq/coop-deckbuilder/issues/7#issuecomment-7887450888) · [核心契约](../../docs/INTERFACES.md)

## 当前能用的部分

链接 `game_content` 并包含 `content/abilities.h`。内容层读取事件与只读快照，返回零件数和有序请求。使用下方配置入口时 Battle 会执行这些请求。共八种牌，两套初始牌组各十张。

| 角色或遗物 | 触发 | 规则 |
| --- | --- | --- |
| 工程师 | 自己的 Played | 一张含列车护盾的牌获得一个零件。满三个自动清零，修复最多四点耐久；满耐久仍消耗，列车损毁不能复活。开局清空 |
| 研究员 | 主动打出毒素催化 | 专属牌 ID 8，费用 1。消耗全部毒层，每层造成 2 点普通伤害，护盾可抵扣 |
| 废旧装甲 1 | Started | 列车获得 6 盾 |
| 毒液增幅器 2 | 自己的 Played | 一张含施毒效果的牌额外施毒 1 层，复合牌仅一次 |
| 应急电池 3 | RoundEnded | 持有者有剩余能量时，记录奖励，下回合清盾后给列车加 3 盾 |

## 在应用层绑定能力

链接 game_content，包含 [content/battle_adapter.h](battle_adapter.h)。以下为双人独立遭遇示例，玩家 ID 与选角 ID 分开。单人时只传一名玩家。

```cpp
using content::Relic;
battle::Setup setup;
setup.battleId = 42;
setup.players = {
    content::makeStarter(7, 1, {Relic::Armor, Relic::Battery}),
    content::makeStarter(3, 2, {Relic::Amplifier, Relic::Battery})
};
setup.train = {{battle::Kind::Train, 8}, 8};
setup.maxTrainDurability = 12;
setup.enemy = {{battle::Kind::Enemy, 9}, 28};
setup.definitions = content::catalog().definitions;
setup.intents = {{setup.train.actor, 10}};
battle::Battle battleInstance;
auto reply = battleInstance.start(setup);
```

房间角色 1 为工程师、2 为研究员。未选角色、未知角色或同一玩家重复装备应在应用层拦截，否则配置入口会抛出 std::invalid_argument。不同玩家可携带同款遗物。示例装备仅用于演示。

后续关卡先恢复保存的生命和牌组，再调用 `content::bindAbilities(player, roleId, equipment)`，避免用初始数据覆盖进度。工厂按值持有配置，每次开战创建独立适配器。只调用旧的 catalog().starter 不启用能力。适配器将核心快照和实际牌效交给 Loadout，保留请求顺序和遗物来源。核心执行状态修改及回滚。

## 单独调用内容规则

```cpp
using namespace content;
Loadout loadout(Role::Engineer, {Relic::Armor, Relic::Amplifier, Relic::Battery});
Context snapshot{{battle::Kind::Player, 7}, {battle::Kind::Train, 8},
                 {battle::Kind::Enemy, 9}, 2, 10, 12, 1};
battle::Event played{1, battle::EventType::Played, snapshot.owner, snapshot.enemy,
                     0, 0, battle::Card{6, 17}};
snapshot.playedEffects = {{battle::EffectType::Shield, battle::Recipient::Train, 6},
                          {battle::EffectType::Damage, battle::Recipient::SelectedEnemy, 6}};
const auto plan = loadout.onEvent(snapshot, played);
// 第三个零件自动消耗。列车 10/12，故 nextParts 为 0，Repair 请求量为 2。
```

### 后续联调要求

- 每场每名玩家创建一个 Loadout，按装备顺序传入不同遗物。首版同一遗物不可重复装备。核心保存零件和延迟护盾，以固定玩家顺序分发事件，先角色后遗物。每个事件每人分发一次，重播 UI 不再触发。规则无副作用，调用方负责去重和回滚。
- 使用事件发生时的 Context。Played 时传入本次实际执行的 playedEffects，其他事件留空。升级牌和临时牌不回查全局牌库，同一张牌重复护车或施毒分别只计一次。尤其要在回合结束、新回合恢复能量前读取剩余能量。回合结束返回的最终 View 已经进入下一回合。不能从最终快照反推。
- 核心在事务内写回 nextParts，依次执行 requests，每项后检查终局。衍生效果不重新发送 Played。非法出牌没有事件，致胜只发 PlayAccepted 而无 Played，因此不叠加能力。
- 催化需要核心先验证回合、牌实例归属、费用和目标，再调用 loadout.catalyst(enemy)。空结果拒绝且不扣费、不移牌。有效时原子清毒并按消耗前层数结算普通伤害。例：6 层毒、4 盾，伤害 12，抵扣后扣 8 血。新施加的毒仍在回合结束正常结算。研究员起手牌组中一张射击换为催化，保留全部施毒牌。工程师可帮忙施毒，不能代替研究员引爆。
- 内容层将 `Plan` 转成 `battle::AbilityPlan`。被动请求只覆盖加车盾、施毒、维修和延迟加盾。主动催化走 LoadoutAdapter::catalyst，定义与请求均传每层 2 点。CardView 已提供抵盾前总伤害，不能再乘层数。

## UI 和冒险

用 roleLabel、relicLabel 获取名称、规则和逻辑资源 ID。用 cardLabel(view.card.definition, view.effects) 按当前预览顺序生成中文说明，费用取 view.cost，选牌传实例 ID。催化的 catalystPreview 返回抵盾前伤害。资源 ID 如 card.6 仅供映射，未包含插画文件。角色选择可用 catalog().characters 展示生命和牌组，未接入的能力不要标成已生效。

rewardPool 返回当前角色初始牌种去重后的候选 ID，工程师 1–6，研究员 1–5、7 和 8。是否加入奖励池及掉落权重由冒险模块决定。

## Windows 复验

仓库根目录运行 `./scripts/build.ps1 -TestsOnly`。七组能力测试覆盖零件和耐久上限、引爆准入与预览、三遗物同装备、致胜牌、空装备和零能量、角色展示和奖励。equipment 和 finisher 使用 Battle 的真实事件验证追加请求。另有 [四组联调测试](../../tests/content_battle_tests.cpp) 使用真实 Battle 与 Loadout 检查绑定、维修与遗物来源、队友隔离及双人电池 0/3/6 点护盾。未覆盖 UI 和局域网传输。

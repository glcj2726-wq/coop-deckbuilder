# 掠夺者

首战掠夺者有 28 点生命，护盾和中毒均为 0。建议第一站列车从 12 点耐久开始，不设置轮次或距离上限。后续战斗由调用方传入实际车况。

| 选招时机 | 目标和基础伤害 |
| --- | --- |
| 第一回合 | 固定攻击列车 10 点 |
| 后续回合，列车耐久 ≤ 4 | 追击列车 4 点 |
| 后续回合，列车耐久 > 4 | 攻击当前生命值最低的玩家 9 点，不计护盾。同血取开局顺序靠前者 |

## 接入单场战斗

单人和双人共用 `adventure::configureRaider(setup, enemyId)`。应用链接 `game_adventure`，该库只依赖 `battle_core`。调用方先填好战斗编号、玩家、牌组、卡牌定义、列车和种子，再传入本场非零敌人 ID。下例的两个玩家已由房主应用按选角结果创建。

```cpp
#include "adventure/raider_behavior.h"

// 在开战函数中保留原玩家 ID。单人时只放实际参战角色。
setup.players = {engineer, researcher};
setup.train = {{battle::Kind::Train, trainId}, 12};
adventure::configureRaider(setup, enemyId);
auto opening = fight.start(setup);
```

入口重置 `setup.enemy`、清空固定表 `setup.intents`、设置 `setup.makeEnemyBehavior`，其余字段不变。界面可从开战前的 `setup.enemy.health` 读取敌人生命上限。敌人 ID 为 0 时由 `Battle::start` 返回 `InvalidSetup`。仍使用固定攻击的测试无需调用此入口。

双人按工程师、研究员顺序配置，与房主身份、玩家 ID 大小无关。核心按此顺序填充 `IntentContext.players`。每轮双方抽完后只预告一次，修车跨过阈值也不改变本轮目标。双方结束后才结算攻击。下一轮用最新车况重新判断。

房主只运行一个 `Battle`。`start` 返回首位玩家的个人结果，后续操作返回操作者的结果。成功后在下一次操作前用 `replyFor` 获取另一人的同版本结果，按玩家 ID 分发。详见[双人接口说明](../../docs/INTERFACES.md#本地双人联调)。

## 复验

在仓库根目录运行 `.\scripts\build.ps1 -TestsOnly`。[冒险模块测试](../../tests/adventure_tests.cpp)使用非默认单位 ID。角色联调从 `game_content` 取初始牌组，测试把完整牌组复制为预设牌序，再把指定的牌换到首位。正常开局沿用洗牌规则。

| CTest 用例 | 操作 | 预期结果 |
| --- | --- | --- |
| `adventure.threshold` | 首回合耐久 2，第二回合分别传入耐久 4、5、4 | 先打列车 10，再依次打列车 4、玩家 9、列车 4 |
| `adventure.engineer` | 首回合只打掩护射击，第二回合不出牌 | 列车剩 8，第二回合预告攻击玩家 9，执行后玩家剩 5 |
| `adventure.researcher` | 首回合只打腐蚀弹，第二回合不出牌 | 列车剩 2，第二回合预告追击列车 4，执行后列车被毁，玩家仍有 14 生命 |
| `adventure.poison_cancel` | 掠夺者 4 生命，玩家打毒气弹后结束回合 | 敌人毒发身亡，攻击取消一次，列车保留 12 耐久，战斗胜利 |
| `adventure.raider_setup` | 把固定攻击改为掠夺者，再用零 ID 开局 | 敌人状态重置、车况及种子保留，非法 ID 被拒绝 |
| `adventure.coop_targets` | 工程师 ID 大于研究员，研究员先结束，工程师打掩护射击后结束 | 同血攻击工程师，研究员低血时改打研究员，两份预告一致且只执行一次 |
| `adventure.coop_repair` | 第二回合预告追击后，用测试能力将列车从 2 修到 9 | 本轮仍攻击列车 4 点，剩 5 耐久，第三轮才转攻工程师 |

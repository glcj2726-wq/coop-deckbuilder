# 掠夺者

第一回合掠夺者总是攻击列车 10 点。从第二回合起，每次选招时按当前耐久决定目标。列车耐久不超过 4 时追击列车 4 点，否则攻击玩家 9 点。这里的数值都是护盾抵扣前的基础伤害。

## 接入单场战斗

应用链接 `game_adventure`，该库只依赖 `battle_core`。调用方先填好战斗编号、玩家、牌组、卡牌定义、列车和敌人，再选择意图来源。若原配置使用固定表，切换为策略时要清空它。

```cpp
#include "adventure/raider_behavior.h"
#include <memory>

// 在调用 fight.start(setup) 前配置本场敌人。
setup.intents.clear();
setup.makeEnemyBehavior = [] {
    return std::make_unique<adventure::RaiderBehavior>();
};
```

每场由工厂创建一个策略。核心在抽牌后调用 `chooseIntent`。策略只读取本次传入的战况，用完整的 `Actor` 指定目标，不保存引用或修改状态。界面读取 `View.intent`，当前回合的行动以已公布的预告为准。伤害、中毒、取消攻击及胜负由核心处理，详见[接口说明](../../docs/INTERFACES.md)。

## 复验

在仓库根目录运行 `.\scripts\build.ps1 -TestsOnly`。[冒险模块测试](../../tests/adventure_tests.cpp)使用非默认单位 ID。角色联调从 `game_content` 取初始牌组，测试把完整牌组复制为预设牌序，再把指定的牌换到首位。正常开局沿用洗牌规则。

| CTest 用例 | 操作 | 预期结果 |
| --- | --- | --- |
| `adventure.threshold` | 首回合耐久 2，第二回合分别传入耐久 4、5、4 | 先打列车 10，再依次打列车 4、玩家 9、列车 4 |
| `adventure.engineer` | 首回合只打掩护射击，第二回合不出牌 | 列车剩 8，第二回合预告攻击玩家 9，执行后玩家剩 5 |
| `adventure.researcher` | 首回合只打腐蚀弹，第二回合不出牌 | 列车剩 2，第二回合预告追击列车 4，执行后列车被毁，玩家仍有 14 生命 |
| `adventure.poison_cancel` | 掠夺者 4 生命，玩家打毒气弹后结束回合 | 敌人毒发身亡，攻击取消一次，列车保留 12 耐久，战斗胜利 |

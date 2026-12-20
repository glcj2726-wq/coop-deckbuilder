# 角色与初始牌组（苏健宇，试玩草案）

普通卡牌写在 cards.json 中，按 [效果类型, 目标, 数值] 的顺序配置。CMake 构建时生成 cards.inc，改配置后重新构建。不要手改生成文件。编号 1 至 5 沿用战斗测试，6 和 7 暂用于两张特色牌。角色配置在 catalog.cpp，均为 14 生命，各 10 张牌。专属被动和遗物尚未接入。

## 接入示例

调用方链接 game_content，包含 content/catalog.h。以下仅填充新冒险的角色和牌库，调用方还要提供战斗编号、列车、敌人和意图。后续战斗沿用冒险保存的生命和牌组。

```cpp
const auto& data = content::catalog();
setup.definitions = data.definitions;
setup.players = {data.starter(content::Role::Engineer, 7)};
```

UI 用 data.names.at(cardView.card.definition) 查询 UTF-8 牌名，用 CardView 的 cost、effects 和 choices 显示费用、效果与可选目标。出牌传 card.instance。勿将角色类型当作玩家 ID。

## 验证

在仓库根目录运行 .\scripts\build.ps1 -TestsOnly。两场测试均以列车 12 耐久、敌人 28 生命且即将攻击列车 10 点开局。测试指定首牌，实际开局不固定牌序。

- 工程师先误选列车，再对敌使用掩护射击。剩 1 能量，结算后列车剩 8 耐久、敌人剩 22 生命。
- 研究员同样先误选列车，再对敌使用腐蚀弹。剩 1 能量，结算后列车剩 2 耐久、敌人剩 19 生命。
- 玩家 ID 为 0 时，创建初始牌组应抛出 std::invalid_argument。

[Abilities, relics and UI integration](ABILITIES.md)

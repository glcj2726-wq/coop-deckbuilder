# 角色与初始牌组 · 苏健宇

普通卡牌写在 [cards.json](cards.json) 中，每项效果按 `[效果类型, 目标, 数值]` 配置。CMake 配置时生成 `cards.inc`，改配置后重新构建。不要手改生成文件。编号 1 至 5 沿用战斗测试，6 和 7 对应掩护射击和腐蚀弹。8 为研究员专属的毒素催化，初始牌组含一张，也可在战后获得。工程师和研究员的配置见 [catalog.cpp](catalog.cpp)，均为 14 生命、10 张牌。[能力与遗物规则](ABILITIES.md) 已可通过 [battle_adapter.h](battle_adapter.h) 的 makeStarter 或 bindAbilities 接入战斗。

## 基础牌组示例（不启用能力）

调用方链接 game_content，包含 content/catalog.h。以下仅填充新冒险的角色和牌库，调用方还要提供战斗编号、列车、敌人和意图。后续战斗沿用冒险保存的生命和牌组。

```cpp
const auto& data = content::catalog();
setup.definitions = data.definitions;
setup.players = {data.starter(content::Role::Engineer, 7)};
```

`starter` 只填角色初始单位和牌组。示例中的 7 是玩家 ID。`roleId` 需单独映射为稳定的非零编号，不能直接转换从 0 开始的 `content::Role`。装备和能力工厂也需要另行提供，见[玩家配置](../../docs/INTERFACES.md)。

界面可用 `cardLabel(cardView.card.definition, cardView.effects)` 查询名称、描述和逻辑资源标识，用 `CardView.cost` 和 `choices` 显示费用及目标。出牌传 `cardView.card.instance`。

## 验证

在仓库根目录运行 `.\scripts\build.ps1 -TestsOnly`。两场测试均以列车 12 耐久、敌人 28 生命且即将攻击列车 10 点开局。测试指定首牌，实际开局不固定牌序。

- 工程师先误选列车，再对敌使用掩护射击。剩 1 能量，结算后列车剩 8 耐久、敌人剩 22 生命。
- 研究员同样先误选列车，再对敌使用腐蚀弹。剩 1 能量，结算后列车剩 2 耐久、敌人剩 19 生命。
- 玩家 ID 为 0 时，创建初始牌组应抛出 std::invalid_argument。

相关测试见[牌组与结算](../../tests/content_tests.cpp)、[能力规则](../../tests/ability_tests.cpp)和[动态敌人联调](../../tests/adventure_tests.cpp)。

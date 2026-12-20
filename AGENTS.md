# 末日列车 · 仓库协作入口

先确认你协助的成员和本次任务。查看当前分支、工作区改动、最新 `main` 和相关 Issue / PR，保留其他人的工作。按下表找到对应目录，先读相关头文件、测试和[接口说明](docs/INTERFACES.md)。实际能调用什么，以当前分支的源码和构建目标为准。

## 当前能跑什么

以 `main` 的 `1414aec` 为核对基线，已包含 [#14](https://github.com/glcj2726-wq/coop-deckbuilder/pull/14) 和 [#18](https://github.com/glcj2726-wq/coop-deckbuilder/pull/18)。切换分支或接手新 PR 时重新核对差异。

- **已跑通**　纯 C++17 单场战斗，限一名玩家、一个敌人和一辆列车。工程师、研究员各有 10 张初始牌，共 7 种牌。两套牌组都已与动态掠夺者联测，见[实战用例](tests/adventure_tests.cpp)。
- **已提供接口，待接入**　`Battle` 能保存角色、装备和能力对象，并返回零件、待发车盾和耐久上限。`Loadout` 能独立生成效果请求。当前核心还不调用 `PlayerAbility::onEvent`，维修、遗物和毒素催化不会自动生效。
- **尚未形成可玩流程**　[图形入口](src/app/main.cpp) 只显示窗口。章节、战斗 UI、双人核心和双机实战尚未接通。`src/network/` 在该基线仅有占位文件。[#17](https://github.com/glcj2726-wq/coop-deckbuilder/pull/17) 是房间与模拟战斗原型，[#19](https://github.com/glcj2726-wq/coop-deckbuilder/pull/19) 是实际牌效判断和模拟实验。两者在上述基线之外，使用前先查合入状态。

## 任务归属与交接

| 负责人 | 可独立推进的范围 | 可用入口与交接边界 |
| --- | --- | --- |
| LCJ · `src/core/`、`src/app/` | 公共工程、战斗规则、列车、公共战斗界面、场景切换与集成 | [Battle](src/core/battle.h) 提供 `start / view / play / endTurn`。LCJ 负责能力执行、双人回合和事件过滤。临时两战可由应用层串联，正式路线由冒险模块提供。 |
| 苏健宇 · `src/content/` | 角色、卡牌、初始牌组、能力与遗物、展示数据、平衡性 | [角色目录](src/content/catalog.h) 提供 `catalog()` 和 `Catalog::starter`。[能力规则](src/content/abilities.h) 提供 `Loadout`、名称和奖励候选。内容层负责稳定角色 ID 映射及适配 `PlayerAbility`，见 [#7](https://github.com/glcj2726-wq/coop-deckbuilder/issues/7#issuecomment-7887450888)。 |
| 冒险负责人 @wushuaige0925-ship-it · `src/adventure/` | 敌人、首领、路线、跨战进度、选牌与奖励 | 参照[掠夺者](src/adventure/README.md) 实现 `EnemyBehavior::chooseIntent`。策略只返回意图，核心执行。冒险读取 `Result` 并管理下一战配置。双人目标规则见 [#13](https://github.com/glcj2726-wq/coop-deckbuilder/issues/13#issuecomment-7888093116)，仍待确认。 |
| 李俊辰 · `src/network/` | 建房、加入、选角准备界面、通信、请求去重与同步 | [#16](https://github.com/glcj2726-wq/coop-deckbuilder/issues/16) 可用模拟战况独立验收。正式联调需等核心支持双人、按接收者过滤视图和事件，交接见 [#15](https://github.com/glcj2726-wq/coop-deckbuilder/issues/15#issuecomment-7888092263)。 |

各成员维护自己模块的界面、测试和说明。模块内的类、算法、目录细分和表现方式由负责人决定。[架构图与验收清单](docs/ARCHITECTURE.md) 用于说明职责和可观察的结果，图中的示例类名可以调整。接口尚未接通时，可先用本模块的样例或模拟数据验证，在 PR 写清仍需谁提供什么。

## 协作边界

- 先看[整体玩法 #13](https://github.com/glcj2726-wq/coop-deckbuilder/issues/13)。模块内部问题留在对应 Issue 或 PR。变更公共接口或跨模块规则时，说明涉及的调用方、数据、成功与失败示例和测试影响，与相关负责人确认后同步更新接口文档。
- 更新模块进度时，同时核对本页、[README](README.md) 和[接口说明](docs/INTERFACES.md)中受影响的条目，避免把分支功能提前写成主干能力。
- 核心独立于 Cocos、网络和具体内容。普通牌优先用 [JSON](src/content/cards.json)，特殊机制用 C++ 扩展。界面只提交操作并展示结果。正式联机由房主统一结算，不能把一个人的完整 `Reply` 发给所有人。
- 只处理本次授权范围。分工不代表提交、推送或合并授权。获准开发时从最新 `main` 开小分支，通过 PR 合入，勿直接推送 `main`。保留本人 Git 身份和真实贡献。第三方材料注明来源、用途及许可，勿提交引擎、构建产物、凭据或私人聊天。

## 怎么验收

- [Windows 构建说明](README.md) · 纯规则在仓库根目录执行 `.\scripts\build.ps1 -TestsOnly`，无需 Cocos。按模块查[核心](tests/battle_tests.cpp)、[牌组](tests/content_tests.cpp)、[能力](tests/ability_tests.cpp)、[冒险](tests/adventure_tests.cpp)测试。
- PR 写明改动范围、复验步骤、实际结果和未测项。规则至少覆盖正常操作和一个边界情况。图形界面要实际操作，联机要区分模拟、本机双进程和两台设备实测。
- 课程记录由各成员在本地保存。保留用于生成代码的 AI 原始对话，记录负责人、对话标识、模块和相关提交。按课程要求随期末材料提交相关原对话，排除无关隐私和凭据。本人应能解释设计、交互和边界处理。

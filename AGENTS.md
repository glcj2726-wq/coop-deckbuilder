# 末日列车 · 仓库协作入口

先确认你协助的成员和本次任务，检查当前分支、工作区和最新 `main`，保留他人的工作。查进度看 [README](README.md) 和[开放 PR](https://github.com/glcj2726-wq/coop-deckbuilder/pulls)，查接口看[交接说明](docs/INTERFACES.md)和所在分支的头文件与测试。分支中的功能要核实合入状态后再依赖。

## 按模块找负责人

| 负责人 | 范围 | 交接入口 |
| --- | --- | --- |
| LCJ · `src/core/`、`src/app/` | 公共工程、战斗结算、列车、公共战斗界面、集成与公共文档 | [Battle](src/core/battle.h) 的 `start / view / play / endTurn`，状态、事件与战果 |
| 苏健宇 · `src/content/` | 角色、牌组、能力、遗物、展示数据和平衡性 | [角色目录](src/content/catalog.h)、[能力规则](src/content/abilities.h)、[角色与遗物约定](https://github.com/glcj2726-wq/coop-deckbuilder/issues/7) |
| 冒险负责人 @wushuaige0925-ship-it · `src/adventure/` | 敌人、首领、路线、跨战进度与奖励 | [敌人选招示例](src/adventure/README.md)、`EnemyBehavior::chooseIntent`、`Result` |
| 李俊辰 · `src/network/` | 房间、选角准备界面、通信与双端同步 | [联机接口与分工](https://github.com/glcj2726-wq/coop-deckbuilder/issues/15)、[房间验收](https://github.com/glcj2726-wq/coop-deckbuilder/issues/16) |

各成员负责自己模块的实现、界面和测试。内部类、算法、目录细分和表现方式由负责人决定。[架构与验收清单](docs/ARCHITECTURE.md) 说明协作目标，图中的示例类名可以调整。缺公共接口或行为不明确时，直接找 LCJ 说明要完成的操作、需要的输入和预期结果。可独立验证的部分可以先用样例或模拟数据推进。

## 协作边界

- 影响公共接口或跨模块玩法时，先和相关负责人对齐调用方、数据和测试影响。跨模块玩法在[整体玩法讨论](https://github.com/glcj2726-wq/coop-deckbuilder/issues/13)同步。
- LCJ 根据主干代码和确认过的约定统一维护公共文档。各模块的特殊用法可留在对应目录，无需在多处重复登记进度。
- 核心独立于 Cocos、网络和具体内容。普通牌优先用 [JSON](src/content/cards.json)，特殊机制用 C++ 扩展。界面只提交操作并展示结果。正式联机由房主统一结算，不能把一个人的完整 `Reply` 发给所有人。
- 只处理本次授权范围。分工不代表提交、推送或合并授权。保留本人 Git 身份和真实贡献。第三方材料注明来源、用途及许可，勿提交引擎、构建产物、凭据或私人聊天。

## 提交约定

- **纯文档更新**　只修改说明文字（如 `README.md`、`AGENTS.md`、接口和模块文档）时，基于最新 `main` 核对差异和链接，直接提交到 `main`，无需开 PR。提交前确认没有夹带其他改动。若远端已有新提交，先同步复核，不强推。
- **代码及其他项目改动**　涉及源码、脚本、构建配置、测试、游戏数据或资源时，从最新 `main` 开分支，通过 PR 合入。随代码一起更新的文档放在同一个 PR，说明改动、验证结果和需要配合的事项。

## 怎么验收

- [Windows 构建说明](README.md) · 纯规则在仓库根目录执行 `.\scripts\build.ps1 -TestsOnly`，无需 Cocos。按模块查[核心](tests/battle_tests.cpp)、[牌组](tests/content_tests.cpp)、[能力](tests/ability_tests.cpp)、[冒险](tests/adventure_tests.cpp)测试。
- PR 写明改动范围、复验步骤、实际结果和未测项。规则至少覆盖正常操作和一个边界情况。图形界面要实际操作，联机要区分模拟、本机双进程和两台设备实测。
- 课程记录由各成员在本地保存。保留用于生成代码的 AI 原始对话，记录负责人、对话标识、模块和相关提交。按课程要求随期末材料提交相关原对话，排除无关隐私和凭据。本人应能解释设计、交互和边界处理。

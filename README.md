# 末日列车

《程序设计范式》选题三 · 联机卡组构筑冒险。玩家用卡牌保护列车，单人完成一章冒险，双人在局域网合作迎敌。

[分工与协作](AGENTS.md) · [现有接口与联调约定](docs/INTERFACES.md) · [架构图和验收清单](docs/ARCHITECTURE.md) · [整体玩法讨论](https://github.com/glcj2726-wq/coop-deckbuilder/issues/13)

## 直接运行 Windows 正式版

在 [v1.0.0 发布页](https://github.com/glcj2726-wq/coop-deckbuilder/releases/tag/v1.0.0) 下载 `LastTrain-Win32-201b08f.zip`，选择「全部解压」，进入 `LastTrain-Win32` 文件夹，双击 `CoopDeckbuilder.exe`。请保留同目录的四个 DLL 和整个 `Resources` 文件夹。GitHub 自动生成的 `Source code` 压缩包只含源码。运行环境见 [PLAY.txt](docs/PLAY.txt)。

## 当前进度

启动 `CoopDeckbuilder` 后点「单人护送」，选择工程师或研究员。点「查看初始牌组」可查看牌名、数量、能量和效果，返回后保留选角。点「开始护送」依次挑战掠夺者、破轨手和装甲指挥官。前两战每次获胜后选一张牌，再选维修站或补给站。击败首领后点「查看结算」，任一战失败后点「结束冒险」。结算后可保留角色重新护送或返回主菜单。「双人合作」可进入局域网房间创建或加入，也可选同机双人演示，点「换视角」轮流操作。选角页右上角的「遗物体验」会单独开启带遗物的演示战斗。

**冒险遗物**　工程师自带废旧装甲，开局车盾 +6，与车站的 10 点叠加。研究员自带毒液增幅器，每张施毒牌额外加 1 层。首胜自动装备应急电池，回合结束有余能时，下回合清盾后车盾 +3。重新护送只带初始遗物。联机房间不带冒险遗物。

**查看战况**　悬停手牌查看预计抵挡和实损，点右上「日志」按回合查结算。点「战斗手册」「抽牌」「弃牌」或手册中的「状态与遗物」，查看当前角色的卡牌费用、效果、状态和遗物。抽牌堆按牌种显示数量，隐藏顺序。单机和同机演示点「暂停」或按 Esc 可以继续或确认返回主菜单，退出会放弃本次进度。联机查看详情时战斗照常进行。

**直达战斗**  用 `--battle` 直接体验工程师，`--researcher` 体验研究员，`--coop-demo` 启动同机演示。`--seed` 或 `--demo-relics` 也可直接开战，后者为演示配置遗物。单独传 `--large` 仍从主菜单开始。

默认窗口为 960 × 540。三战洗牌种子依次为 2026、2027、2028，奖励单独随机。构建后可运行 `.\build\win32\Release\CoopDeckbuilder.exe --large --seed 42` 以 1200 × 720 窗口直达单场战斗，种子为 42。同一构建、相同牌组及顺序下，可用相同种子复现牌序。资源随构建复制到程序旁的 `Resources/train`，请保留[素材署名](assets/train/CREDITS.md)。独立的[展示样例](src/app/ui/README.md)仍可单独运行。

| 模块 | 可用内容 | 复验入口 |
| --- | --- | --- |
| [战斗界面](src/app/battle_scene.cpp) | 单人按所选角色显示车上人物。同机双人时工程师和研究员同时在车上，切换视角不换站位。[战斗动效](src/app/battle_effects.cpp)根据战斗回执展示命中、护盾、维修和中毒。`shared_ui` 提供七个 `railui` 组件，可用于房间、选牌与奖励页面 | [组件用法与独立样例](src/app/ui/README.md) |
| [战斗核心](src/core/battle.h) | 单人和本地双人回合、意图预告、团队战果、个人视图与事件过滤、能力请求执行与失败回滚 | [单场规则与回滚](tests/battle_tests.cpp) |
| [角色与卡牌](src/content/README.md) | 工程师、研究员、8 种牌、两套初始牌组。`Loadout` 按实际牌效判断护车和施毒，可独立生成效果请求 | [牌组与结算](tests/content_tests.cpp) · [能力规则](tests/ability_tests.cpp) |
| [本地战斗会话](src/app/battle_session.h) | `BattleHost` 组装单人或双人战斗，按玩家分发个人战况。支持工程师维修、三种遗物及调用方传入的跨战生命和牌组。[毒素催化](docs/INTERFACES.md)已加入研究员初始牌组和奖励池，1 费清空敌人毒层，每层造成 2 点可抵盾伤害 | [会话示例](tests/session_demo.cpp) · [角色与遗物联调](tests/content_battle_tests.cpp) |
| [冒险与敌人](src/adventure/README.md) | [三战护送](src/adventure/run.cpp)按关卡配置敌人，保存车况、角色生命、完整牌组和遗物。[战斗场景](src/app/battle_scene.h)接收开局车盾，玩家确认结算后回传一次战果 | [敌人选招](tests/adventure_tests.cpp) · [整章与重开](tests/run_tests.cpp) |

**双人联机**　两台电脑使用同一版本，在同一局域网进入「双人合作」→「局域网联机」。房主创建房间，队友输入房主的局域网 IPv4 地址加入（TCP 28888）。两人选不同角色，各自准备后由房主开始。打完一场后核对两端的胜负、角色生命和列车耐久，再回房重开。详见[联机步骤](docs/NETWORK.md)。

**验证范围**　队友在 [#15](https://github.com/glcj2726-wq/coop-deckbuilder/issues/15#issuecomment-8090612393) 记录了两台电脑完成一场合作战斗并开始第二局的结果。这次实测早于 v1.0.0。正式版在 Windows 上的无引擎测试和完整打包测试均通过 85/85，解压后已验证两名角色的单人三战及同机双进程 TCP 连续对局。正式包尚缺双机复测记录，也未在另一台无开发环境的电脑上验证。

**牌组对照实验**　[基础牌组对照实验](src/content/BALANCE.md) 用固定敌人意图模拟 8,000 场，未启用动态选招、角色能力或遗物。结果仅用于比较基础牌组。[动态掠夺者实验](src/content/DYNAMIC_BALANCE.md)另有 76 组对照数据，换牌仅用于模拟，未改正式牌组。

## 从干净仓库运行

在 Windows 的仓库根目录打开 PowerShell。建议使用简短的本地英文路径。已验证 VS 2026、MSVC v145、Windows SDK 10.0.26100.0、CMake/CTest 4.3.1、Win32（x86）Release。需要 VS 的「使用 C++ 的桌面开发」、x86/x64 工具、Windows SDK 和 CMake 工具。脚本用 vswhere 查找 VS，优先选其自带的 CMake，找不到时查 PATH。无需改系统环境变量或运行引擎的 Python 脚本。

**只跑测试**可以跳过引擎。脚本会配置独立的 `build/tests`，设置 `BUILD_GAME=OFF`，构建并运行 CTest。构建后运行 `.\build\tests\Release\session_demo.exe`，可验证过期重选、回房重开和跨战配置。

```powershell
.\scripts\build.ps1 -TestsOnly
```

**敌人选招**　[破轨手和装甲指挥官](src/adventure/enemy.cpp)首轮都攻击列车。破轨手随后交替攻击角色和列车。首领从第二回合起按回合开始时的生命选招，不高于 25 时攻击列车，否则攻击角色。回合中跨过阈值不会改写本轮预告。单场调试和联机仍对战掠夺者。掠夺者首轮攻击列车，此后列车耐久不超过 4 时继续攻击列车，否则攻击生命最低的玩家，同血按开局顺序取首位。

**整章护送**　[整章测试](tests/run_tests.cpp)用 `adventure.flow_chapter` 验证固定牌序通关，`adventure.flow_shuffled_chapter` 验证实际洗牌后的胜负和重开。`adventure.flow_escort` 在这两种牌序下检查角色初始遗物、首胜获得电池和重开后的装备，`adventure.flow_preview` 核对战斗预览。

**图形联调**　进入完整构建的输出目录，运行 `.\CoopDeckbuilder.exe --coop-demo --demo-relics`，可在同一窗口切换视角检查装备。运行 `.\CoopDeckbuilder.exe --lan` 直接进入房间，或在仓库根目录运行 [`.\scripts\lan.cmd --pair`](scripts/lan.cmd) 打开两个窗口，用 `127.0.0.1` 在同一台电脑上测试 TCP。

**能力执行测试**　`battle.ability_timing`、`battle.ability_team`、`battle.ability_stop` 和 `battle.ability_rollback` 用测试替身验证触发顺序、双人叠加与隐私、终局停止和失败重试。真实角色与遗物另有 `content.integration.*` 和 `session.*` 联调测试。

**本地双人核心**　测试构建后运行 `.\build\tests\Release\battle_tests.exe coop`，在同一进程中验证两人交替操作和共同结算。另有 `coop_privacy`、`coop_outcomes`、`coop_rollback` 分别覆盖个人视图、团队胜负和失败回滚。见[双人接口与示例](docs/INTERFACES.md#本地双人联调)。同机双人窗口入口为 `CoopDeckbuilder.exe --coop-demo`，可逐个视角检查操作和状态。

想看一场战斗如何改变下一轮预告，可对照 `adventure.engineer` 和 `adventure.researcher`。首轮只打「掩护射击」，车剩 8 耐久，第二轮敌人攻击玩家 9 点。改用「腐蚀弹」，车剩 2 耐久，下一击追打列车 4 点。`battle.scenario` 使用固定牌序和固定意图，单独验证中毒致死时取消攻击。

**运行游戏**需要 [Cocos2d-x 4.0 官方完整发行包](https://digitalocean.cocos2d-x.org/Cocos2D-X/cocos2d-x-4.0.zip)（[官网入口](https://www.cocos.com/cocos2dx-download)）。GitHub 自动源码包缺少配套预编译库。脚本不会下载或安装任何东西。

1. 已有 `third_party/cocos2d-x` 时直接执行下方构建命令。脚本检查版本和关键文件后复用，发现残缺会停止，不会覆盖。
2. 没有引擎时手动取得完整 ZIP。以下示例假设文件在下载目录，按实际位置调整。准备脚本校验团队已验证包的 SHA256，在 `.cache` 下解压检查后放到 `third_party/cocos2d-x`。

```powershell
.\scripts\prepare.ps1 -Zip "$HOME\Downloads\cocos2d-x-4.0.zip"
```

SHA256 为 `08cb55b7f3f545c4515f608b4576e99e8457d27e6d0b5b50ccbc01acc6f61b37`。如需手动核对已有引擎的版本与关键文件，可单独运行准备脚本并省略 `-Zip`。

**构建、测试并启动**使用下方命令。省略 `-Run` 只构建和测试。脚本结束前会等待窗口关闭并检查退出码。

```powershell
.\scripts\build.ps1 -Run
```

产物在 `build/win32/Release/CoopDeckbuilder.exe`，运行时保留同目录 DLL。官方桌面预编译库是 x86，不能用 x64 目标混链。切换 VS 实例时请用新的构建目录，避免复用旧 CMake 缓存。

### 生成 Windows 试玩包

在干净的 Git 工作区运行 `.\scripts\package.ps1`。脚本会新建 `build/pkg-*` 目录，构建 Win32 Release 并运行 CTest。成功后打印构建目录、ZIP 路径和 SHA-256。成品保存在 `build/package-review/`，已有同名文件时另存。解压后按 [PLAY.txt](docs/PLAY.txt) 启动或联机，保留 DLL、资源、署名和[第三方许可](docs/THIRD_PARTY_NOTICES.txt)。

同一提交再次打包时，可用 `.\scripts\package.ps1 -FromBuild .\build\pkg-xxxxxxx-yyyyyyyy`，把示例路径换成上次输出的实际构建目录。复用时会核对 `package-tested.json` 中的完整提交号和 EXE 的 SHA-256。普通 `build/win32` 和旧版构建没有该记录，请重新运行默认打包命令。可在另一目录启动 PowerShell 后切到仓库验证相对路径。测试拒绝逻辑时只操作构建目录副本，分别移走记录、换成旧提交的记录或替换 EXE，均应在生成 ZIP 前报错。

### 已知事项

- Cocos2d-x 4.0 的空场景只清屏时曾在关闭窗口时偶发崩溃。当前场景实际绘制多层背景，修改后需验证关闭。
- 引擎有旧版 CMake 兼容性提示及 C4834、C4819、C4172 警告。部分官方预编译库引用 LIBCMT，另一些引用 MSVCRT，链接仍报告 LNK4098。保留警告，后续增加资源和模块时继续检查运行库兼容性。

## 从单场战斗到课程演示

- **单人护送**　选角、普通战、战后选牌、分支路线、首领战、结算与重开。跨战延续车况、牌组和遗物。两次离站分别获得 10 点开局车盾，第二站另有最多 6 点角色急救。
- **双人合作**　局域网建房、选角准备、共同完成一场阻击战。两人可以交替操作，全部结束后敌人才行动一次。房间模拟、真实双人核心和双机联调分别验收，见 [#15](https://github.com/glcj2726-wq/coop-deckbuilder/issues/15)。

## 课程必做项摘要

- 单机至少完成一章原创冒险，包含分支、战后选牌和首领战。联机需两台设备通过局域网合作完成至少一场战斗。
- 至少两个可玩角色，各有独立初始牌组和可演示的专属机制。至少两种普通敌人和一个首领，至少一种敌人会根据战况改变意图。
- 至少三种遗物，分别覆盖战斗开始、出牌和回合结束。至少一场战斗能同时装备多件遗物，并演示遗物与卡牌或状态的联动。

还需说明至少三项指定 C++ 特性的用途和理由，保留个人 Git 贡献和相关 AI 对话，交付源码、可执行程序、资源和文档。完整要求以课程项目说明第 1、3、4 页为准。

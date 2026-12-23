# 双人 TCP 战斗

目标是两台 Windows 电脑在局域网内完成一次合作战斗。控制台与 Cocos 窗口分开运行。两端使用同一版本，房主负责结算，客机只提交自己的操作。

## 开始游戏

按根目录 README 完成 Windows 测试构建。在仓库根目录打开两个终端，分别执行以下命令。两台电脑联机时，把 127.0.0.1 换成房主的局域网 IPv4 地址，使用 TCP 28888 端口。

```powershell
.\build\tests\src\network\Release\network_demo.exe host
.\build\tests\src\network\Release\network_demo.exe join 127.0.0.1
```

1. 看到 Lobby 后，房主按 2 选研究员，客机按 1 选工程师。也可以互换。0 清除角色，角色不能重复。
2. 等最新的 STATE 显示选角成功，各按 r 准备。两人都显示 ready 后房主按 s。若提示 stale，确认状态后重新操作。
3. P1 是房主，P2 是客机。按 1 至 9 打出手牌栏对应位置的牌，按 e 结束自己的回合。每次出牌后按新序号选择。cost 是能量消耗，damage、shield、poison 分别为伤害、护盾和中毒，train 表示列车。当前遭遇只有一个敌人，指向牌自动选择该敌人。
4. 双方结束后敌人行动一次。出现 Victory 或 Defeat 后，房主按 b 回房。保留角色，双方重新准备后可以再次开局。当前使用固定种子 2026 和默认初始牌组。
5. 按 q 退出。客机掉线后房主取消本场，清空准备状态并继续等待新客机。房主退出后客机结束，不跨连接恢复。第三人加入时显示 Room full。

## 接口与验收

- 房间先收到 HELLO 2 再发送 JOIN 2，满房时直接接收 FULL。DO、ACK、STATE 处理选角、准备和回房。战斗消息使用独立的场次和版本号。每行最多 16384 字节。
- 游戏线程创建 net::BattleLink，传入发送函数和个人更新回调。房主在 Room 开局成功后调用 start，客机由 START 确认场次。将 PLAY 或 UPDATE 交给 receive，每帧调用 pump。通过 local().play 或 endTurn 提交，waiting 时等待响应。回房或断线调用 leave，同一房间重开复用对象。
- 房主按连接绑定玩家，按场次和玩家过滤重复请求。过期操作只刷新并提示重新选择。只向客机发送其个人 Update，终局通过 Result.healthByPlayer 核对双方生命。
- 运行 ctest --test-dir build/tests -C Release -R network --output-on-failure。network.link 覆盖版本竞争、重复请求与跨局隔离，network.wire 检查编解码和个人视图。network.sync 保留原模拟规则测试。
- 双机验收时核对两端版本、轮次、车况与战果。让一方先结束，另一方继续出牌，再结束并观察敌人只行动一次。另测满房、重开和战斗中断线。

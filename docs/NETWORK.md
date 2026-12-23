# 双人 TCP 战斗

## 图形界面

在 Windows 仓库根目录执行 `.\scripts\build.ps1` 构建游戏。双机各运行一次 `.\scripts\lan.cmd`，同机调试可运行 `.\scripts\lan.cmd --pair`。也可以从程序目录直接运行 `CoopDeckbuilder.exe --lan`。默认单人模式与 `--coop-demo` 同机视角切换保持独立。

1. 房主选择「创建房间」。客机输入房主在同一局域网的 IPv4 地址，选择「加入房间」。同机可直接用 127.0.0.1。多网卡时用 ipconfig 核对实际网卡地址，连接使用 TCP 28888。
2. 一人选研究员，一人选工程师。再次点击可取消选择，换角色会清除自己的准备。双方点「准备」后由房主点「开始战斗」。
3. 点牌出牌，指向牌再点掠夺者。双方可交替操作，各自结束回合。若提示战况更新，请手动重选。当前使用种子 2026 和默认初始牌组。
4. 结算后任一人点「返回房间」，双方保留角色，重新准备开局。中途断线会取消本场，房主可以等待新队友加入。第三人加入时显示房间已满。

图形房间用 HELLO 3、JOIN 3 握手，KEY 提交选角、准备和开局等操作，ROOM 同步两席状态，BACK 通知回房。控制台有单独的房间协议，两个窗口请使用同一入口。

## 控制台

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
- 游戏线程创建 net::BattleLink，传入发送函数和个人更新回调。房主在 Room 开局成功后调用 start，客机由 START 确认场次。将 PLAY 或 UPDATE 交给 receive，每帧调用 pump。图形场景持有唯一的个人 BattleSession，发送回调把完整 Request 交给 submit，按确认的场次调用场景 enter 和 receive。仅控制台使用 link.local() 提交。等待响应时禁止重复点击。回房或断线调用 leave，同一房间重开复用对象。
- 房主按连接绑定玩家，按场次、玩家和请求号保存个人回执。完全相同的请求只向本人重放回执，同号更改参数则拒绝并提示重选。过期操作只刷新并提示重新选择。只向客机发送其个人 Update，终局通过 Result.healthByPlayer 核对双方生命。
- 运行 ctest --test-dir build/tests -C Release -R network --output-on-failure。network.link 覆盖版本竞争、重复请求与跨局隔离，network.wire 检查编解码和个人视图。network.sync 保留原模拟规则测试。
- 双机验收时核对两端版本、轮次、车况与战果。让一方先结束，另一方继续出牌，再结束并观察敌人只行动一次。另测满房、重开和战斗中断线。

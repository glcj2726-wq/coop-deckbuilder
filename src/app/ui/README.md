# 公共 UI 组件

## 手绘分层样例

在仓库根目录运行 `.\scripts\build.ps1` 后，任选一个尺寸启动。

```powershell
.\build\win32\Release\TrainSample.exe
.\build\win32\Release\TrainSample.exe --large
```

[TrainSample](../../../tests/train_sample.cpp) 使用 960×540 设计尺寸，`--large` 为 1200×720，等比显示并在上下留黑边。悬停手牌可抬起，点击查看完整效果。右侧“结束回合”仅切换两组固定展示数据，不执行出牌、回合或联网操作。

资源和[图标署名](../../../assets/train/CREDITS.md)随构建复制到可执行文件旁的 `Resources/train/`。换图请改 `assets/train/` 后重新构建。分发时一并保留该目录和运行 DLL。

在 `Skin` 设置 `compactCard = true` 使用 123×185 紧凑布局，`cardFrame` 传 2:3 透明卡框路径，`buttonImage` 传 3:1 按钮图路径（上下各约 14% 透明留白）。插画单独传给 `CardData.image`，推荐正方形。缺图时分别回退为线框、色板、占位符。短效果建议两行以内，支持自动换行，完整文案由页面传给 `Dialog`。

## 原组件样例

在仓库根目录运行 `.\scripts\build.ps1`，再执行 `.\build\win32\Release\UiSample.exe`。独立样例见 [ui_sample.cpp](../../../tests/ui_sample.cpp)。悬停右上角问号、选牌、切换数值、查看详情并关闭。正式游戏入口不加载样例。

页面目标链接 `shared_ui`，包含 `"app/ui/components.h"`，使用 UTF-8。Windows 下在 `setOpenGLView` 后调用 `view->setDesignResolutionSize(960, 540, cocos2d::ResolutionPolicy::SHOW_ALL)`，使鼠标悬停和点击坐标一致。

在场景中创建控件，以下示例的 `onChoose` 由页面提供。组件只显示传入的文本和数值，页面根据操作结果更新状态。

```cpp
using namespace railui;
auto* card = CardWidget::create({"加固车厢", "1", "目标 · 列车", "列车获得 6 点护盾。"}, onChoose);
card->setPosition(160, 270);
addChild(card);
card->setSelected(false);
```

- 常规控件以中心定位。用 `GamePanel` 容纳子节点，`GameButton` 和 `CardWidget` 可用 `setEnabled(false)` 禁用。
- 各组件创建时可传 `Skin` 更换配色和系统字体。卡图槽为 180×132，`CardData` 第五项可传资源路径。也可用 `setArtwork` 传入有尺寸且无父节点的图像节点，传空恢复占位图。图像不含文字和费用。
- `StatusBar::setValue(8, 12)` 更新进度，`IconBadge::setValue("8")` 更新角标。图标缺失时显示创建时传入的简短符号。
- 将 `Tooltip` 和 `Dialog` 加到覆盖全屏的父节点，原点在左下角。用 `setHoverHandler` 传来的世界坐标调用 `showAt`，移出时调用 `hide`。弹窗传父节点尺寸，层级高于提示和普通控件，关闭时自动移除。

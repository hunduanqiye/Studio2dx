# Animation Samples

这个目录用于验证动画时间轴能力闭环：`clip`、`keyframe`、`curve`、`event`、`canvas preview`。

## 样例文件

- `main.ui.json`

## 包含内容

- `OrbitPulse`：多节点关键帧、四种曲线、事件轨道
- `PanelToggle`：`visible/opacity` 切换关键帧与事件

## 手动验证建议

1. 打开 `res/ui/animation_samples/main.ui.json`
2. 在 `Animation` 面板切换 `Clip` 为 `OrbitPulse`
3. 将 `Frame` 设置为 `0/45/90/120/180`，分别点击 `Preview`
4. 观察：
   - `OrbitSprite` 在画布按曲线运动并旋转
   - `PulseButton` 有缩放脉冲
   - `FadePanel` 透明度变化
   - 命中事件帧时预览标签显示事件名
5. 切换到 `PanelToggle`，在 `45` 和 `90` 帧预览，验证 `visible/opacity` 状态切换

## 备注

- 动画数据只用于编辑器时间轴与画布预览。
- 运行时 `loadFromJson(path)` 静态还原时不会播放这些动画。

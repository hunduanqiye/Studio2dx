# Resolution Adapt Demo

## 项目用途

这个样例工程用于演示在当前编辑器能力下，如何搭建“可在不同屏幕比例下稳定显示”的静态 UI。

## 打开方式

1. 在编辑器中打开项目目录：`samples/ResolutionAdaptDemo`
2. 打开文档：`res/ui/adaptive_demo/main.ui.json`

## 单控件样例

项目内提供“每个控件一个独立文件”的样例集合，目录如下：

- `res/ui/control_samples/`

索引说明文件：

- `res/ui/control_samples/README.zh-CN.md`

## 图集示例

项目内提供图集 frame 浏览与拖拽赋值样例，目录如下：

- `res/ui/atlas_samples/`

索引说明文件：

- `res/ui/atlas_samples/README.zh-CN.md`

示例图集：

- `res/ui/atlas_samples/crystals.plist`
- `res/ui/atlas_samples/crystals.png`

## 组件化样例

项目内提供模板插入与实例同步样例，目录如下：

- `res/ui/template_samples/`

模板源文件位于：

- `.cocoseditor/templates/`

索引说明文件：

- `res/ui/template_samples/README.zh-CN.md`

## 动画样例

项目内提供时间轴关键帧、曲线和事件轨道样例，目录如下：

- `res/ui/animation_samples/`

索引说明文件：

- `res/ui/animation_samples/README.zh-CN.md`

## 适配演示点

- `designResolution` 设为 `1280 x 720`。
- 关键可交互区集中在中间 `SafeAreaHint` 范围内。
- 左右两侧 `Sprite` 装饰故意靠边，极端比例下允许裁切，不影响核心功能区。
- 页面包含 `Layout/ImageView/Sprite/Button/Label/ScrollView/ListView/PageView/LoadingBar/Slider/CheckBox/TextField/RichText`，可用于完整编辑器流程演示。

## 编辑器内验证建议

1. `View -> Safe Area Preview` 打开安全区参考线。
2. `View -> Design Resolution` 分别测试：
   - `1280 x 720` (16:9)
   - `1920 x 810` (21:9)
   - `1024 x 768` (4:3)
3. 观察点：
   - 核心按钮、输入框、列表和滚动内容仍在可视安全区域。
   - 两侧装饰可能被裁切或留白，但不遮挡核心交互。

## 运行时说明

`loadFromJson(path)` 只还原静态节点，不会自动切换全局分辨率；运行时宿主仍需自行设置设计分辨率策略。

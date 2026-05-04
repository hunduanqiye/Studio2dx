# JSON 数据结构草案

## 目标

本文档定义编辑器导入导出的 JSON 结构，作为 UI/场景文档数据模型、导出器和运行时解析的共同依据。

当前版本覆盖 `P0`、`MVP`、增强控件和动画时间轴的基础数据结构，不包含插件扩展、协作或自定义控件注册。

## 基础约定

- `formatVersion` 固定为 `1`
- Scene/UI 文档顶层包含 `formatVersion`、`designResolution`、`animations`、`rootNode`
- Prefab 资产顶层包含 `formatVersion`、`type = "Prefab"`、`name`、`animations`、`rootNode`
- 所有节点字段默认平铺在节点对象上，不额外嵌套 `props` 或 `data`
- 资源路径统一使用相对项目资源根目录的相对路径
- 节点坐标统一相对父节点
- 未知控件类型导入后保留原始数据并标记异常
- 已知控件遇到未知字段时先保留，不在导入阶段直接丢弃
- 文档中的字段名统一使用英文代码风格

## 顶层结构

```json
{
  "formatVersion": 1,
  "designResolution": {
    "width": 1280,
    "height": 720
  },
  "animations": [],
  "rootNode": {}
}
```

### 顶层字段

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `formatVersion` | `number` | 是 | `1` | 数据格式版本号 |
| `designResolution` | `object` | 是 | 无 | 设计分辨率 |
| `animations` | `array` | 否 | `[]` | 动画时间轴剪辑 |
| `rootNode` | `object` | 是 | 无 | 根节点定义 |

### Prefab 顶层结构

```json
{
  "formatVersion": 1,
  "type": "Prefab",
  "name": "ButtonPrefab",
  "animations": [],
  "rootNode": {}
}
```

Prefab 的 `animations` 含义与文档级 `animations` 完全一致，但归属 prefab 资产自身。将 prefab 插入 Scene/UI 时，不会自动并入宿主文档的 `animations`。

### `designResolution`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `width` | `number` | 是 | 无 | 设计宽度 |
| `height` | `number` | 是 | 无 | 设计高度 |

### `animations`

`animations` 是文档级时间轴数据。静态 UI/场景加载可忽略该字段，但编辑器必须保留并导出。

```json
[
  {
    "name": "Default",
    "fps": 60,
    "durationFrames": 120,
    "keyframes": [],
    "events": []
  }
]
```

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `name` | `string` | 是 | `"Default"` | 动画剪辑名称 |
| `fps` | `number` | 是 | `60` | 时间轴帧率 |
| `durationFrames` | `number` | 是 | `120` | 时间轴总帧数 |
| `keyframes` | `array` | 否 | `[]` | 关键帧列表 |
| `events` | `array` | 否 | `[]` | 事件轨道列表 |

`keyframes` 项结构：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `frame` | `number` | 是 | `0` | 关键帧所在帧 |
| `nodeId` | `string` | 是 | 无 | 绑定节点 ID |
| `nodeName` | `string` | 否 | `nodeId` | 记录时的节点名，便于面板显示 |
| `curve` | `string` | 否 | `"Linear"` | 到下一关键帧的插值曲线，允许 `"Linear"`、`"InSine"`、`"OutSine"`、`"InOutSine"`、`"InQuad"`、`"OutQuad"`、`"InOutQuad"`、`"InCubic"`、`"OutCubic"`、`"InOutCubic"`、`"InQuart"`、`"OutQuart"`、`"InOutQuart"`、`"InQuint"`、`"OutQuint"`、`"InOutQuint"`、`"InExpo"`、`"OutExpo"`、`"InOutExpo"`、`"InCirc"`、`"OutCirc"`、`"InOutCirc"`、`"InBack"`、`"OutBack"`、`"InOutBack"`、`"InBounce"`、`"OutBounce"`、`"InOutBounce"`、`"InElastic"`、`"OutElastic"`、`"InOutElastic"` |

`curve` 存储值统一使用 DoTween 风格英文枚举名（不带 `Ease.` 前缀）。读取到旧值（如 `"Ease In"`、`"Ease Out"`、`"Ease In Out"`）或未知字符串时，按 `"Linear"` 回退处理。
| `properties` | `object` | 是 | 无 | 关键帧属性快照 |

`properties` 当前支持：

- `x`
- `y`
- `scaleX`
- `scaleY`
- `rotation`
- `opacity`
- `visible`

同一剪辑中同一 `nodeId` 在同一 `frame` 只保留一个关键帧，重复记录时以后一次为准。

`events` 项结构：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `frame` | `number` | 是 | `0` | 事件所在帧 |
| `name` | `string` | 是 | `"event"` | 事件名称 |
| `payload` | `object` | 否 | `{}` | 事件扩展参数 |

## 通用节点结构

```json
{
  "type": "Node",
  "name": "Root",
  "id": "",
  "tag": 0,
  "transform": {
    "x": 0,
    "y": 0,
    "scaleX": 1,
    "scaleY": 1,
    "rotation": 0
  },
  "size": {
    "width": 0,
    "height": 0
  },
  "anchor": {
    "x": 0.5,
    "y": 0.5
  },
  "visible": true,
  "locked": false,
  "opacity": 255,
  "cascadeOpacityEnabled": false,
  "zOrder": 0,
  "children": [],
  "customData": {}
}
```

### 通用字段

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `type` | `string` | 是 | 无 | 节点类型 |
| `name` | `string` | 是 | `""` | 节点名称 |
| `id` | `string` | 否 | `""` | 业务标识 |
| `tag` | `number` | 否 | `0` | 整数标签 |
| `transform` | `object` | 是 | 见下表 | 位置、缩放、旋转 |
| `size` | `object` | 是 | 见下表 | 节点尺寸 |
| `anchor` | `object` | 是 | 见下表 | 锚点 |
| `visible` | `boolean` | 是 | `true` | 可见性 |
| `locked` | `boolean` | 否 | `false` | 编辑器锁定状态，运行时忽略 |
| `opacity` | `number` | 是 | `255` | 透明度，范围 `0-255` |
| `cascadeOpacityEnabled` | `boolean` | 否 | `false` | 是否把本节点透明度级联影响子节点 |
| `zOrder` | `number` | 是 | `0` | 层级顺序 |
| `children` | `array` | 是 | `[]` | 子节点列表 |
| `customData` | `object` | 否 | `{}` | 透传扩展数据 |

### `customData.templateInstance`

Prefab 插入文档后，编辑器可在节点 `customData` 中写入实例绑定信息：

```json
{
  "templateInstance": {
    "sourcePath": ".cocoseditor/templates/ButtonPrefab.prefab.json",
    "templateType": "Prefab",
    "nodeIndex": 0
  }
}
```

该字段属于编辑器 prefab 复用能力的扩展数据。运行时可以忽略；编辑器用于从 prefab 文件重新同步实例内容。

自定义控件节点会在 `customData` 中记录注册来源：

```json
{
  "customControl": true,
  "registeredType": "MyWidget"
}
```

自定义控件的节点 `type` 使用注册名；导入导出仍按未知控件保留规则处理。

脚本绑定占位会写入：

```json
{
  "scriptBinding": "MainMenu.StartButton"
}
```

该字段只声明运行时代码可查找的绑定名，不要求编辑器执行脚本。

运行时动态数据注入会写入：

```json
{
  "runtimeData": {
    "viewModel": "mainMenu"
  }
}
```

该对象由业务运行时自行解释；编辑器只负责保存和导出 JSON 对象。

### `transform`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `x` | `number` | 是 | `0` | 相对父节点 X 坐标 |
| `y` | `number` | 是 | `0` | 相对父节点 Y 坐标 |
| `scaleX` | `number` | 是 | `1` | X 方向缩放 |
| `scaleY` | `number` | 是 | `1` | Y 方向缩放 |
| `rotation` | `number` | 是 | `0` | 旋转角度 |

### `size`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `width` | `number` | 是 | `0` | 节点宽度 |
| `height` | `number` | 是 | `0` | 节点高度 |

### `anchor`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `x` | `number` | 是 | `0.5` | 锚点 X |
| `y` | `number` | 是 | `0.5` | 锚点 Y |

### `color`

```json
{
  "r": 255,
  "g": 255,
  "b": 255
}
```

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `r` | `number` | 是 | `255` | 红色通道 |
| `g` | `number` | 是 | `255` | 绿色通道 |
| `b` | `number` | 是 | `255` | 蓝色通道 |

## 控件类型第一版

### `Node`

仅使用通用字段，不包含控件专有字段。

### `Sprite`

`Sprite` 在通用字段之外支持以下专有字段：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `resource` | `string` | 是 | 无 | 图片资源路径 |
| `color` | `object` | 否 | 白色 | 节点颜色 |
| `flipX` | `boolean` | 否 | `false` | 是否水平翻转 |
| `flipY` | `boolean` | 否 | `false` | 是否垂直翻转 |

说明：

- `resource` 为空时允许导入，但运行时按缺失资源处理
- `Sprite` 不支持 `scale9Enabled`

### `ImageView`

`ImageView` 在通用字段之外支持以下专有字段：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `resource` | `string` | 是 | 无 | 图片资源路径 |
| `scale9Enabled` | `boolean` | 否 | `false` | 是否启用九宫格 |
| `capInsets` | `object` | 否 | `0` 边距 | 九宫格边距 |
| `color` | `object` | 否 | 白色 | 节点颜色 |

### `capInsets`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `left` | `number` | 是 | `0` | 左边距 |
| `top` | `number` | 是 | `0` | 上边距 |
| `right` | `number` | 是 | `0` | 右边距 |
| `bottom` | `number` | 是 | `0` | 下边距 |

说明：

- `scale9Enabled` 为 `false` 时可以省略 `capInsets`
- `scale9Enabled` 为 `true` 时应导出完整 `capInsets`

### `Button`

`Button` 在通用字段之外支持以下专有字段：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `normalResource` | `string` | 是 | 无 | 普通状态资源 |
| `pressedResource` | `string` | 否 | `normalResource` | 按下状态资源 |
| `disabledResource` | `string` | 否 | `normalResource` | 禁用状态资源 |
| `scale9Enabled` | `boolean` | 否 | `false` | 是否启用九宫格 |
| `capInsets` | `object` | 否 | `0` 边距 | 九宫格边距 |
| `titleText` | `string` | 否 | `""` | 按钮文本 |
| `titleFontName` | `string` | 否 | `""` | 标题字体路径或名称 |
| `titleFontSize` | `number` | 否 | `24` | 标题字号 |
| `titleColor` | `object` | 否 | 白色 | 标题颜色 |

说明：

- `normalResource` 是 `Button` 的唯一强制资源字段
- `pressedResource` 和 `disabledResource` 缺失时按回退规则处理
- `Button` 的文本样式只定义最小集，不在首版中支持描边、阴影

### `Label`

`Label` 在通用字段之外支持以下专有字段：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `text` | `string` | 是 | `""` | 文本内容 |
| `fontName` | `string` | 否 | `""` | 字体路径或名称 |
| `fontSize` | `number` | 否 | `24` | 字号 |
| `horizontalAlign` | `string` | 否 | `"center"` | 水平对齐 |
| `verticalAlign` | `string` | 否 | `"center"` | 垂直对齐 |
| `color` | `object` | 否 | 白色 | 文本颜色 |

`horizontalAlign` 允许值：

- `"left"`
- `"center"`
- `"right"`

`verticalAlign` 允许值：

- `"top"`
- `"center"`
- `"bottom"`

说明：

- 首版不定义自动换行和溢出模式字段
- 文本为空字符串是合法值

### `Layout`

`Layout` 在通用字段之外支持以下专有字段：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `clippingEnabled` | `boolean` | 否 | `false` | 是否裁剪子节点 |
| `backgroundResource` | `string` | 否 | `""` | 背景图资源路径 |
| `backgroundScale9Enabled` | `boolean` | 否 | `false` | 背景图是否启用九宫格 |
| `backgroundCapInsets` | `object` | 否 | `0` 边距 | 背景图九宫格边距 |
| `layoutType` | `string` | 否 | `"absolute"` | 容器布局模式 |
| `padding` | `object` | 否 | `0` 内边距 | 容器内边距 |

### `padding`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `left` | `number` | 是 | `0` | 左内边距 |
| `top` | `number` | 是 | `0` | 上内边距 |
| `right` | `number` | 是 | `0` | 右内边距 |
| `bottom` | `number` | 是 | `0` | 下内边距 |

`layoutType` 允许值：

- `"absolute"`
- `"horizontal"`
- `"vertical"`

说明：

- 首版只定义容器级 `layoutType`，不定义子节点布局参数
- `backgroundResource` 为空时表示无背景图

### `ScrollView`

`ScrollView` 在通用字段之外支持以下专有字段：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `innerSize` | `object` | 是 | 同视口尺寸 | 可滚动内容区域尺寸 |
| `direction` | `string` | 否 | `"vertical"` | 滚动方向 |
| `bounceEnabled` | `boolean` | 否 | `false` | 是否启用边界回弹 |
| `scrollBarEnabled` | `boolean` | 否 | `true` | 是否显示滚动条 |
| `clippingEnabled` | `boolean` | 否 | `true` | 是否裁剪到视口 |
| `backgroundResource` | `string` | 否 | `""` | 背景图资源路径 |
| `backgroundScale9Enabled` | `boolean` | 否 | `false` | 背景图是否启用九宫格 |
| `backgroundCapInsets` | `object` | 否 | `0` 边距 | 背景图九宫格边距 |

`innerSize` 使用与 `size` 相同的结构：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `width` | `number` | 是 | 视口宽度 | 内容区域宽度 |
| `height` | `number` | 是 | 视口高度 | 内容区域高度 |

`direction` 允许值：

- `"vertical"`
- `"horizontal"`
- `"both"`

说明：

- `size` 表示 ScrollView 视口尺寸
- `innerSize` 表示可滚动内容尺寸，通常不小于视口尺寸
- `backgroundResource` 为空时表示无背景图
- `backgroundScale9Enabled` 为 `true` 时使用 `backgroundCapInsets` 进行九宫格拉伸

### `ListView`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `direction` | `string` | 否 | `"vertical"` | 列表方向，允许 `"vertical"` / `"horizontal"` |
| `gravity` | `string` | 否 | `"center"` | 子项对齐，允许 `"left"` / `"center"` / `"right"` |
| `itemMargin` | `number` | 否 | `0` | 子项间距 |
| `bounceEnabled` | `boolean` | 否 | `false` | 是否启用边界回弹 |
| `scrollBarEnabled` | `boolean` | 否 | `true` | 是否显示滚动条 |
| `clippingEnabled` | `boolean` | 否 | `true` | 是否裁剪到视口 |

### `PageView`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `direction` | `string` | 否 | `"horizontal"` | 翻页方向，允许 `"horizontal"` / `"vertical"` |
| `pageIndex` | `number` | 否 | `0` | 初始页索引 |
| `bounceEnabled` | `boolean` | 否 | `false` | 是否启用边界回弹 |
| `indicatorEnabled` | `boolean` | 否 | `false` | 是否显示页指示器 |

### `LoadingBar`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `resource` | `string` | 是 | 无 | 进度条图片资源 |
| `percent` | `number` | 否 | `100` | 进度百分比，范围 `0-100` |
| `direction` | `string` | 否 | `"leftToRight"` | 填充方向，允许 `"leftToRight"` / `"rightToLeft"` |
| `scale9Enabled` | `boolean` | 否 | `false` | 是否启用九宫格 |
| `capInsets` | `object` | 否 | `0` 边距 | 九宫格边距 |
| `color` | `object` | 否 | 白色 | 节点颜色 |

### `Slider`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `barResource` | `string` | 否 | `""` | 滑动条背景资源 |
| `progressResource` | `string` | 否 | `""` | 进度资源 |
| `thumbResource` | `string` | 否 | `""` | 滑块资源 |
| `percent` | `number` | 否 | `50` | 当前百分比，范围 `0-100` |
| `scale9Enabled` | `boolean` | 否 | `false` | 是否启用九宫格 |
| `capInsets` | `object` | 否 | `0` 边距 | 九宫格边距 |

### `CheckBox`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `backgroundResource` | `string` | 否 | `""` | 未选中背景 |
| `backgroundSelectedResource` | `string` | 否 | `""` | 选中背景 |
| `crossResource` | `string` | 否 | `""` | 勾选标记 |
| `backgroundDisabledResource` | `string` | 否 | `""` | 禁用背景 |
| `crossDisabledResource` | `string` | 否 | `""` | 禁用勾选标记 |
| `selected` | `boolean` | 否 | `false` | 是否选中 |

### `TextField`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `text` | `string` | 否 | `""` | 初始文本 |
| `placeholder` | `string` | 否 | `"Input"` | 占位文本 |
| `fontName` | `string` | 否 | `""` | 字体路径或名称 |
| `fontSize` | `number` | 否 | `24` | 字号 |
| `color` | `object` | 否 | 白色 | 文本颜色 |
| `maxLengthEnabled` | `boolean` | 否 | `false` | 是否限制长度 |
| `maxLength` | `number` | 否 | `0` | 最大长度 |
| `passwordEnabled` | `boolean` | 否 | `false` | 是否密码输入 |

### `RichText`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `text` | `string` | 否 | `"RichText"` | 单段文本内容 |
| `fontName` | `string` | 否 | `""` | 字体路径或名称 |
| `fontSize` | `number` | 否 | `24` | 字号 |
| `color` | `object` | 否 | 白色 | 文本颜色 |

### `ParticleSystem`

| 字段 | 类型 | 必填 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `plistResource` | `string` | 否 | `""` | 粒子配置资源（建议 `.plist`） |
| `textureResource` | `string` | 否 | `""` | 粒子贴图资源（图片资源） |
| `autoRemoveOnFinish` | `boolean` | 否 | `false` | 播放结束后是否自动移除 |

## 图集帧并行字段

为保持 `formatVersion = 1` 与旧文件兼容，图集引用使用并行字段，不替换原有资源字符串字段。

- 对任一图片资源字段 `xxx`，可选新增：
- `xxxAtlas`：图集 plist 路径（相对 `resourceRoot`）
- `xxxFrame`：图集内 frame 名称（非路径）

当前支持并行图集字段的资源键：

- `resource`
- `normalResource`
- `pressedResource`
- `disabledResource`
- `backgroundResource`
- `backgroundSelectedResource`
- `crossResource`
- `backgroundDisabledResource`
- `crossDisabledResource`
- `barResource`
- `progressResource`
- `thumbResource`

运行时选择规则：

- 当 `xxxAtlas` 与 `xxxFrame` 都非空时，优先按图集帧加载。
- 否则回退到 `xxx` 直接资源路径。

## 默认值与回退规则

### 通用默认值

- 缺失 `visible` 时补为 `true`
- 缺失 `opacity` 时补为 `255`
- 缺失 `cascadeOpacityEnabled` 时补为 `false`
- 缺失 `zOrder` 时补为 `0`
- 缺失 `children` 时补为 `[]`
- 缺失 `customData` 时补为 `{}`

### 资源回退规则

- `Sprite.resource` 为空时视为资源缺失
- `ImageView.resource` 为空时视为资源缺失
- `Button.pressedResource` 缺失时回退到 `normalResource`
- `Button.disabledResource` 缺失时回退到 `normalResource`
- `Layout.backgroundResource` 为空时不创建背景图
- `ScrollView.backgroundResource` 为空时不创建背景图
- 空资源字段按缺失资源处理，但不得导致导入或运行时加载整体失败

### 导入容错规则

- 缺失非关键字段时补默认值
- 字段类型错误时记录异常，并尽量按默认值继续导入
- 遇到未知控件类型时保留原始对象并标记异常
- 遇到未知字段时保留原始字段

## 最小 UI/场景文档示例

```json
{
  "formatVersion": 1,
  "designResolution": {
    "width": 1280,
    "height": 720
  },
  "rootNode": {
    "type": "Layout",
    "name": "RootLayout",
    "id": "root",
    "tag": 0,
    "transform": {
      "x": 640,
      "y": 360,
      "scaleX": 1,
      "scaleY": 1,
      "rotation": 0
    },
    "size": {
      "width": 1280,
      "height": 720
    },
    "anchor": {
      "x": 0.5,
      "y": 0.5
    },
    "visible": true,
    "opacity": 255,
    "zOrder": 0,
    "clippingEnabled": false,
    "layoutType": "absolute",
    "padding": {
      "left": 0,
      "top": 0,
      "right": 0,
      "bottom": 0
    },
    "children": [
      {
        "type": "ImageView",
        "name": "Bg",
        "transform": {
          "x": 640,
          "y": 360,
          "scaleX": 1,
          "scaleY": 1,
          "rotation": 0
        },
        "size": {
          "width": 1280,
          "height": 720
        },
        "anchor": {
          "x": 0.5,
          "y": 0.5
        },
        "visible": true,
        "opacity": 255,
        "zOrder": 0,
        "resource": "ui/bg/home.png",
        "scale9Enabled": false,
        "children": []
      },
      {
        "type": "Label",
        "name": "Title",
        "transform": {
          "x": 640,
          "y": 620,
          "scaleX": 1,
          "scaleY": 1,
          "rotation": 0
        },
        "size": {
          "width": 300,
          "height": 60
        },
        "anchor": {
          "x": 0.5,
          "y": 0.5
        },
        "visible": true,
        "opacity": 255,
        "zOrder": 1,
        "text": "Hello",
        "fontName": "fonts/Marker Felt.ttf",
        "fontSize": 32,
        "horizontalAlign": "center",
        "verticalAlign": "center",
        "color": {
          "r": 255,
          "g": 255,
          "b": 255
        },
        "children": []
      },
      {
        "type": "Button",
        "name": "StartButton",
        "transform": {
          "x": 640,
          "y": 180,
          "scaleX": 1,
          "scaleY": 1,
          "rotation": 0
        },
        "size": {
          "width": 240,
          "height": 72
        },
        "anchor": {
          "x": 0.5,
          "y": 0.5
        },
        "visible": true,
        "opacity": 255,
        "zOrder": 2,
        "normalResource": "ui/button/start_normal.png",
        "pressedResource": "ui/button/start_pressed.png",
        "titleText": "Start",
        "titleFontSize": 28,
        "children": []
      }
    ],
    "customData": {}
  }
}
```

## 导入导出规则

### 导出

- 始终导出 `formatVersion`
- 始终导出完整节点树
- 始终导出通用字段
- 控件专有字段按控件类型导出
- 值等于默认值的字段首版仍建议导出，保证结构稳定

### 导入

- 允许旧数据缺失非关键字段
- 导入阶段优先补默认值，再进行字段校验
- 已知控件的已知字段按本文件解释
- 其余字段放入原对象中保留，供后续再次导出

## 本版不包含

- 动画播放系统和运行时 Action 系统
- 运行时组件化行为
- 自定义控件注册

## 待补问题

- `Label` 最终运行时映射到 `ui::Text` 还是 `cocos2d::Label`
- `Button` 和 `Label` 是否需要扩展描边、阴影等文本样式
- `Layout` 子节点布局参数是否进入首版
- 是否需要把颜色 alpha 独立到 `color.a`

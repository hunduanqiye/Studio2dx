# 控件规格草案

## 目标

本文档定义 Qt 版 cocos2d-x 编辑器首版支持的基础控件规格，用于统一以下内容：

- 控件在编辑器中的用途
- 控件在画布和节点树中的表现
- 控件在属性面板中的可编辑字段
- 控件导出到 JSON 时应具备的字段集合
- 控件在首版中的限制和非目标

本文档与 [json-schema.md](./json-schema.md)、[runtime-contract.md](./runtime-contract.md) 和 [interaction-spec.md](./interaction-spec.md) 配套使用：

- `json-schema.md` 定义字段结构
- `runtime-contract.md` 定义运行时还原行为
- 本文档定义控件级编辑器语义

## 首版控件集合

首版核心只覆盖以下 6 个基础控件：

- `Node`
- `Sprite`
- `ImageView`
- `Button`
- `Label`
- `Layout`

增强项当前已补充以下控件：

- `ScrollView`
- `ListView`
- `PageView`
- `LoadingBar`
- `Slider`
- `CheckBox`
- `TextField`
- `RichText`
- `ParticleSystem`

以下能力明确不在本版规格内：

- 动画系统
- 自定义控件注册
- 插件系统

## 通用规则

### 通用字段

所有控件都共享以下通用字段：

- `type`
- `name`
- `id`
- `tag`
- `transform`
- `size`
- `anchor`
- `visible`
- `locked`
- `opacity`
- `cascadeOpacityEnabled`
- `zOrder`
- `children`
- `customData`

这些字段的结构和默认值以 [json-schema.md](./json-schema.md) 为准。

### 画布与节点树

- 所有控件都必须能出现在节点树中
- 所有控件都必须支持单选、多选、删除、复制、粘贴
- 所有控件都必须支持位置、缩放、旋转、可见性和层级编辑
- 只有支持子节点的控件才允许在画布和节点树中挂接子节点

### 属性面板分组

所有控件在属性面板中统一按以下分组展示：

1. 基础信息
2. 变换
3. 显示
4. 控件专有属性
5. 扩展数据

### 默认创建规则

- 在节点树中新增控件时，若无特殊说明，默认创建在当前选中父节点下
- 若当前无选中节点，则默认创建在根节点下
- 新增控件后，默认自动选中新节点
- 资源拖到空白画布时，图片资源默认创建 `Sprite`

## `Node`

### 用途

`Node` 是最基础的容器节点，用于组织层级、承载变换和作为其他控件的父节点。

### 画布表现

- 默认没有可见内容
- 选中时通过边框或包围盒辅助显示
- 可作为对齐、分组和父子层级关系的中间节点

### 属性面板

可编辑字段：

- `name`
- `id`
- `tag`
- `transform`
- `size`
- `anchor`
- `visible`
- `locked`
- `opacity`
- `cascadeOpacityEnabled`
- `zOrder`
- `customData`

### 子节点规则

- 允许包含任意首版支持控件作为子节点

### 限制

- 不包含资源字段
- 不提供控件专有显示属性

## `Sprite`

### 用途

`Sprite` 用于承载普通图片资源，适合静态图、图标和非九宫格图片节点。

### 画布表现

- 有资源时显示对应图片
- 无资源或资源缺失时显示占位边框或缺失资源提示
- 支持直接拖拽移动和缩放

### 属性面板

通用字段之外，支持以下专有字段：

- `resource`
- `color`
- `flipX`
- `flipY`

推荐面板项：

- 图片资源选择器
- 重置为原图尺寸（`Reset To Image Size`）按钮
- 颜色选择器
- 水平翻转开关
- 垂直翻转开关

### 子节点规则

- 允许挂接子节点

### 限制

- 首版不支持九宫格
- 首版不支持混合模式、裁剪、自定义材质等高级渲染属性

## `ImageView`

### 用途

`ImageView` 用于 UI 图片控件，适合需要九宫格拉伸或明确 UI 语义的图片节点。

### 画布表现

- 有资源时显示对应图片
- 启用九宫格时，应按控件尺寸拉伸显示
- 无资源或资源缺失时显示占位提示

### 属性面板

通用字段之外，支持以下专有字段：

- `resource`
- `scale9Enabled`
- `capInsets`
- `color`

推荐面板项：

- 图片资源选择器
- 九宫格开关
- 九宫格边距输入
- 颜色选择器

### 子节点规则

- 允许挂接子节点

### 限制

- 首版不单独支持按钮态资源
- 首版不支持复杂填充模式和切片预设

## `Button`

### 用途

`Button` 用于带状态资源和标题文本的交互式按钮控件。

### 画布表现

- 默认显示普通状态资源
- 若存在标题文本，则在按钮中心显示标题
- 主资源缺失时仍保留按钮占位框

### 属性面板

通用字段之外，支持以下专有字段：

- `normalResource`
- `pressedResource`
- `disabledResource`
- `scale9Enabled`
- `capInsets`
- `titleText`
- `titleFontName`
- `titleFontSize`
- `titleColor`

推荐面板项：

- 三态资源选择器
- 九宫格开关与边距输入
- 标题文本输入
- 字体与字号设置
- 标题颜色选择

### 子节点规则

- 允许挂接子节点

### 限制

- 首版只支持普通、按下、禁用三态资源
- 首版不支持描边、阴影、描边宽度等文本特效
- 首版不定义点击事件绑定和脚本回调

## `Label`

### 用途

`Label` 用于纯文本显示，适合标题、说明文案和简单 UI 文本节点。

### 画布表现

- 默认显示 `text` 内容
- 文本为空时仍保留节点选中与布局能力
- 对齐方式应反映在画布预览中

### 属性面板

通用字段之外，支持以下专有字段：

- `text`
- `fontName`
- `fontSize`
- `horizontalAlign`
- `verticalAlign`
- `color`

推荐面板项：

- 文本输入框
- 字体选择器
- 字号输入
- 水平对齐选项
- 垂直对齐选项
- 文字颜色选择器

### 子节点规则

- 允许挂接子节点

### 限制

- 首版不支持自动换行字段
- 首版不支持富文本
- 首版不支持描边、阴影、发光等文本效果

## `Layout`

### 用途

`Layout` 是 UI 容器节点，用于承载背景、裁剪和基础布局语义。

### 画布表现

- 可作为根节点或普通容器节点
- 可显示背景图
- 可显示容器边界
- 启用裁剪时，画布预览应体现裁剪范围

### 属性面板

通用字段之外，支持以下专有字段：

- `clippingEnabled`
- `backgroundResource`
- `backgroundScale9Enabled`
- `backgroundCapInsets`
- `layoutType`
- `padding`

推荐面板项：

- 裁剪开关
- 背景图资源选择器
- 背景九宫格开关
- 背景九宫格边距输入
- 布局模式选择
- 容器内边距输入

### 子节点规则

- 允许挂接任意首版支持控件作为子节点
- 首版中常作为根节点使用

### 限制

- 首版只定义容器级 `layoutType`
- 首版不定义子节点布局参数
- 首版中 `padding` 主要作为编辑器语义和导出字段，运行时可暂不消费

## `ScrollView`

### 用途

`ScrollView` 是可滚动容器，用于静态 UI/场景中承载超出显示区域的子节点内容。

### 画布表现

- 显示视口边界和背景图
- 子节点仍按节点树层级显示和选择
- 画布中不模拟滚动交互，只展示编辑时的静态结构

### 属性面板

通用字段之外，支持以下专有字段：

- `innerSize`
- `direction`
- `bounceEnabled`
- `scrollBarEnabled`
- `clippingEnabled`
- `backgroundResource`
- `backgroundScale9Enabled`
- `backgroundCapInsets`

推荐面板项：

- 内容尺寸输入
- 滚动方向选择
- 回弹开关
- 滚动条开关
- 裁剪开关
- 背景图资源选择器
- 背景九宫格开关
- 背景九宫格边距输入

### 子节点规则

- 允许挂接任意已支持控件作为子节点

### 限制

- 当前不支持编辑初始滚动位置
- 当前不支持滚动事件绑定
- 当前不支持独立滚动条样式配置

## `ListView`

### 用途

`ListView` 是线性滚动容器，用于静态 UI/场景中按水平或垂直方向排列子项。

### 画布表现

- 画布静态预览优先贴近 runtime：子项位置按 `direction/gravity/itemMargin` 进行线性布局近似计算，而不是直接使用子项原始 transform
- `ListView` 子内容区域偏移遵循统一 inner-container 规则，与 `ScrollView/PageView` 保持一致
- 启用裁剪时，列表项可见范围按容器视口裁剪

### 属性面板

通用字段之外，支持以下专有字段：

- `direction`
- `gravity`
- `itemMargin`
- `bounceEnabled`
- `scrollBarEnabled`
- `clippingEnabled`

### 子节点规则

- 允许挂接任意已支持控件作为列表项

### 限制

- 当前不自动生成列表项模板
- 当前不定义数据绑定和运行时刷新规则

## `PageView`

### 用途

`PageView` 是分页滚动容器，用于静态 UI/场景中组织多个页面。

### 画布表现

- 画布静态预览优先贴近 runtime：页面按顺序进行横向/纵向布局并保持视口裁剪，不再只渲染单页
- `pageIndex` 在静态预览中体现当前页位置关系（包含相邻页可能露出效果）
- `indicatorEnabled == true` 且页数大于 1 时，画布显示简化分页指示器，并高亮当前页

### 属性面板

通用字段之外，支持以下专有字段：

- `direction`
- `pageIndex`
- `bounceEnabled`
- `indicatorEnabled`

### 子节点规则

- 允许挂接任意已支持控件作为页面内容

### 限制

- 当前不支持页面切换事件绑定
- 当前不支持独立指示器样式配置

## `LoadingBar`

### 用途

`LoadingBar` 用于展示静态进度条。

### 属性面板

通用字段之外，支持以下专有字段：

- `resource`
- `percent`
- `direction`
- `scale9Enabled`
- `capInsets`
- `color`

### 限制

- 当前只支持静态百分比，不包含动画填充

## `Slider`

### 用途

`Slider` 用于展示或编辑滑动条外观。

### 属性面板

通用字段之外，支持以下专有字段：

- `barResource`
- `progressResource`
- `thumbResource`
- `percent`
- `scale9Enabled`
- `capInsets`

### 限制

- 当前不定义数值回调和脚本绑定

## `CheckBox`

### 用途

`CheckBox` 用于展示勾选状态控件。

### 属性面板

通用字段之外，支持以下专有字段：

- `backgroundResource`
- `backgroundSelectedResource`
- `crossResource`
- `backgroundDisabledResource`
- `crossDisabledResource`
- `selected`

### 限制

- 当前不定义点击回调和脚本绑定

## `TextField`

### 用途

`TextField` 用于展示输入框控件的静态初始状态。

### 属性面板

通用字段之外，支持以下专有字段：

- `text`
- `placeholder`
- `fontName`
- `fontSize`
- `color`
- `maxLengthEnabled`
- `maxLength`
- `passwordEnabled`

### 限制

- 当前只保存输入框初始状态，不定义运行时输入事件处理

## `RichText`

### 用途

`RichText` 用于展示简单富文本占位。

### 属性面板

通用字段之外，支持以下专有字段：

- `text`
- `fontName`
- `fontSize`
- `color`

### 限制

- 当前只支持单段文本样式，不支持多段富文本结构

## `ParticleSystem`

### 用途

`ParticleSystem` 用于在静态 UI/场景中放置粒子效果节点。

### 属性面板

通用字段之外，支持以下专有字段：

- `plistResource`
- `textureResource`
- `autoRemoveOnFinish`

资源替换规则：

- `.plist` 资源替换写入 `plistResource`
- 图片资源替换写入 `textureResource`

### 限制

- 当前不编辑粒子参数，只引用已有粒子配置资源
- 画布中以占位信息显示粒子资源，不在编辑器内实时播放粒子效果

## 创建与替换规则

### 新增控件

- 通过节点树新增时，控件类型必须来自当前已支持控件集合
- 新增后的默认字段按 [json-schema.md](./json-schema.md) 默认值初始化
- `Sprite`、`ImageView`、`Button`、`Label` 在无专有数据时也应创建成功，再由属性面板补充字段

### 资源拖拽替换

- 图片资源拖到 `Sprite` 或 `ImageView` 上时，替换对应 `resource`
- `Sprite` 在 `size` 为 `0 x 0` 且新资源可解码为图片时，应在同一条命令内同时写入 `resource` 与图片原始尺寸
- `Sprite` 若已有非零尺寸，替换图片资源时保持现有尺寸不变
- 图片资源拖到 `Button` 上时，默认替换 `normalResource`
- 图片资源拖到 `Layout` 背景字段上时，替换 `backgroundResource`
- 不支持的替换行为必须拒绝并提示

### 图集帧引用

- 图片资源字段支持并行图集字段：`xxxAtlas`（plist）与 `xxxFrame`（frame 名）。
- 当用户改写直接图片字段 `xxx` 时，编辑器应清空对应 `xxxAtlas/xxxFrame`，避免双源冲突。
- 当用户通过图集 frame 赋值写入 `xxxAtlas/xxxFrame` 时，编辑器应同步清空直接图片字段 `xxx`，避免双源冲突。
- 支持范围覆盖 `Sprite`、`ImageView`、`Button`、`Layout`、`ScrollView`、`LoadingBar`、`Slider`、`CheckBox` 的图片资源字段。
- 节点级默认 frame 映射：
- `Sprite/ImageView/LoadingBar -> resource`
- `Button -> normalResource`
- `Layout/ScrollView/CheckBox -> backgroundResource`
- `Slider -> barResource`

## 首版默认值建议

### 新建 `Node`

- `name`: `Node`
- `size`: `0 x 0`

### 新建 `Sprite`

- `name`: `Sprite`
- `resource`: 空
- `color`: 白色

### 新建 `ImageView`

- `name`: `ImageView`
- `resource`: 空
- `scale9Enabled`: `false`

### 新建 `Button`

- `name`: `Button`
- `normalResource`: 空
- `titleText`: `""`
- `titleFontSize`: `24`

### 新建 `Label`

- `name`: `Label`
- `text`: `Label`
- `fontSize`: `24`

### 新建 `Layout`

- `name`: `Layout`
- `clippingEnabled`: `false`
- `layoutType`: `absolute`

## 验收标准

- 6 个基础控件都能在节点树中创建、选中、删除和重命名
- 6 个基础控件都能在属性面板中看到正确的通用字段和专有字段
- `Sprite`、`ImageView`、`Button`、`Label`、`Layout` 的专有字段与 [json-schema.md](./json-schema.md) 完全一致
- 资源拖拽到支持的控件或字段时，能生成正确的属性修改
- 不支持的高级能力不会被误写成首版功能

## 待补问题

- `Node` 和 `Sprite` 在画布中是否需要独立的默认占位视觉
- `Button` 标题文本是否需要单独的对齐控制
- `Layout` 背景图和纯色背景是否要在后续拆开建模

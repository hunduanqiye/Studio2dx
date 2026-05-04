# 运行时接入契约草案

## 目标

本文档定义编辑器导出的 UI/场景 JSON 如何在 cocos2d-x 运行时中被加载、还原和报错，用于约束 `loadFromJson(path)` 的第一版实现行为。

当前目标是完成静态 UI/场景节点树闭环，不覆盖动画系统、自定义控件注册、动态数据注入和增强控件的完整支持。

本文档与 [json-schema.md](./json-schema.md) 配套使用；若两者冲突，以本文件对“运行时行为”的定义为准，但字段名和控件集合必须保持一致。

## 入口接口

```cpp
cocos2d::Node* loadFromJson(const std::string& path);
cocos2d::Node* instantiatePrefab(const std::string& path);
```

### 接口职责

- 读取指定路径的 JSON 文件
- 解析顶层结构并校验 `formatVersion`
- 自动兼容 Scene/UI 文档与 Prefab 资产顶层
- 保留 `animations` 为编辑器导出数据；静态 `loadFromJson(path)` 不播放动画
- 递归创建节点树
- 应用通用属性与控件专有属性
- 返回根节点对象

### 当前约定

- 成功时返回根节点指针
- 失败时返回 `nullptr`
- 错误通过日志输出
- `loadFromJson(path)` 的 `path` 可指向编辑器导出的 Scene/UI JSON 或 Prefab JSON
- `instantiatePrefab(path)` 的 `path` 必须指向顶层 `type = "Prefab"` 的 Prefab JSON
- 调用方必须在调用前配置好 `cocos2d::FileUtils` 搜索路径，使其包含项目资源根目录

`requirements.md` 中的 `loadFromJson(path)` 在本文件中视为正式运行时入口，不再额外扩展参数。

### Prefab 实例化接口约定

- `instantiatePrefab(path)` 只接受 Prefab 顶层结构（`type = "Prefab"`）
- 成功时返回 `rootNode` 对应的实例根节点
- 失败时返回 `nullptr` 并输出结构化错误日志
- Prefab 的 `animations` 不自动播放；如需播放，调用方可结合 `createAnimationPlayer(rootNode, path)` 显式驱动

## 输入前提

运行时最小实现建立在以下前提上：

- JSON 结构符合 [json-schema.md](./json-schema.md)
- 资源路径相对项目资源根目录
- `cocos2d::FileUtils` 已包含项目资源根目录搜索路径
- `formatVersion` 当前固定支持 `1`

## 加载流程

1. 读取 JSON 文件内容
2. 解析 JSON
3. 校验顶层字段 `formatVersion` 与 `rootNode`
4. 校验 `formatVersion == 1`
5. 判定顶层资产类型（Scene/UI 或 Prefab）
6. Scene/UI 校验 `designResolution`；Prefab 不强制要求 `designResolution`
7. 忽略可选 `animations`
8. 递归解析 `rootNode`
9. 按 `type` 创建具体节点实例
10. 应用通用属性
11. 应用控件专有属性
12. 递归挂接 `children`
13. 返回根节点

### `designResolution` 处理规则

- 首版运行时只读取和校验 `designResolution`
- Scene/UI 文档必须提供合法 `designResolution`
- Prefab 顶层不要求 `designResolution`，存在时可忽略
- 是否切换 `Director` 的设计分辨率由上层宿主决定
- `loadFromJson(path)` 不直接修改全局分辨率状态

### `animations` 处理规则

- `animations` 是编辑器时间轴数据
- 第一版 `loadFromJson(path)` 只负责静态 UI/场景节点树还原，不自动创建或播放动作
- 运行时遇到 `animations` 字段必须忽略并继续加载根节点
- 后续动画运行时接入应基于同一字段扩展，不改变 `loadFromJson(path)` 的单参数入口

### 动画运行时播放器（新增）

在保持 `loadFromJson(path)` 单参数静态加载契约不变的前提下，运行时提供独立动画播放器 API：

```cpp
cocoseditor::UIAnimationPlayer* createAnimationPlayer(
    cocos2d::Node* rootNode,
    const std::string& jsonPath);
```

播放器行为：

- 不自动播放；由宿主显式调用 `play(...)`
- `play(...)` 后默认自动推进帧（播放器内部 update 驱动）
- 可通过 `setAutoAdvanceEnabled(false)` 切换为手动推进模式，再由宿主调用 `advance(dt)`
- 支持 `play/pause/resume/stop/seek`
- 支持按 `clipIndex` 或 `clipName` 播放
- 支持 `setEventCallback` 接收 `events` 轨道事件
- `seek(frame)` 仅采样属性，不触发事件回调
- 事件回调在播放跨入对应帧时触发
- `stop(true)` 恢复 base state；`stop(false)` 保留当前采样状态

首版播放属性范围：

- `x`
- `y`
- `scaleX`
- `scaleY`
- `rotation`
- `opacity`
- `visible`

## 类型映射第一版

| JSON `type` | 运行时类型 | 说明 |
| --- | --- | --- |
| `Node` | `cocos2d::Node` | 基础节点 |
| `Sprite` | `cocos2d::Sprite` | 普通图片节点 |
| `ImageView` | `cocos2d::ui::ImageView` | UI 图片控件 |
| `Button` | `cocos2d::ui::Button` | UI 按钮控件 |
| `Label` | `cocos2d::ui::Text` | UI 文本控件 |
| `Layout` | `cocos2d::ui::Layout` | UI 容器节点 |
| `ScrollView` | `cocos2d::ui::ScrollView` | UI 滚动容器 |
| `ListView` | `cocos2d::ui::ListView` | UI 列表容器 |
| `PageView` | `cocos2d::ui::PageView` | UI 分页容器 |
| `LoadingBar` | `cocos2d::ui::LoadingBar` | UI 进度条 |
| `Slider` | `cocos2d::ui::Slider` | UI 滑动条 |
| `CheckBox` | `cocos2d::ui::CheckBox` | UI 勾选框 |
| `TextField` | `cocos2d::ui::TextField` | UI 输入框 |
| `RichText` | `cocos2d::ui::RichText` | UI 富文本 |
| `ParticleSystem` | `cocos2d::ParticleSystemQuad` | 粒子节点 |

`Label` 在首版固定映射到 `cocos2d::ui::Text`，不使用 `cocos2d::Label`。这样可以与 `Button`、`ImageView`、`Layout` 保持同一套 UI 控件体系，也更符合当前编辑器定位。

## 通用属性应用规则

建议按以下顺序统一应用，减少状态覆盖问题：

1. `name`
2. `tag`
3. `visible`
4. `opacity`
5. `cascadeOpacityEnabled`
6. `zOrder`
7. `anchor`
8. `size`
9. `transform`

### 通用字段映射

| JSON 字段 | 运行时处理 |
| --- | --- |
| `name` | 映射到 `setName` |
| `id` | 首版作为可选元数据，不要求映射到原生节点属性 |
| `tag` | 映射到 `setTag` |
| `visible` | 映射到 `setVisible` |
| `locked` | 编辑器锁定状态，运行时忽略 |
| `opacity` | 映射到 `setOpacity` |
| `cascadeOpacityEnabled` | 映射到 `setCascadeOpacityEnabled`，控制对子节点的透明度级联 |
| `zOrder` | 作为添加子节点时的本地层级值 |
| `anchor` | 映射到锚点设置 |
| `size` | 对支持尺寸的节点调用对应接口 |
| `transform.x/y` | 映射到位置 |
| `transform.scaleX/scaleY` | 映射到缩放 |
| `transform.rotation` | 映射到旋转 |
| `children` | 递归创建后挂接 |
| `customData` | 运行时最小实现不消费，但不得影响加载 |

### `size` 规则

- `ui::Widget` 派生控件应先关闭 `ignoreContentAdaptWithSize`，再应用 `setContentSize`
- `Label`、`TextField`、`RichText` 等文本控件应按 `size` 同步可用文本区域
- `cocos2d::Node` 和 `cocos2d::Sprite` 不要求强制设置逻辑尺寸
- 若节点类型不支持显式尺寸，则忽略该字段但不报错

### `anchor` 规则

- 支持锚点的节点按 JSON 设置
- 不支持锚点设置的节点可忽略，不作为失败条件

## 控件专有属性第一版

### 图集帧加载规则

- 为兼容 `formatVersion = 1`，图片字段继续保留直接路径字段 `xxx`，并允许并行字段 `xxxAtlas/xxxFrame`。
- 当 `xxxAtlas` 与 `xxxFrame` 同时非空时，运行时优先按图集帧加载（`TextureResType::PLIST`）。
- 当图集帧不可用（plist 缺失、frame 不存在）时，回退尝试直接字段 `xxx`。
- 图集帧支持范围与图片字段一致：`resource`、`normalResource`、`pressedResource`、`disabledResource`、`backgroundResource`、`backgroundSelectedResource`、`crossResource`、`backgroundDisabledResource`、`crossDisabledResource`、`barResource`、`progressResource`、`thumbResource`。

### `Sprite`

需要处理以下字段：

- `resource`
- `color`
- `flipX`
- `flipY`

运行时规则：

- 使用 `resource` 创建 `cocos2d::Sprite`
- 资源缺失时创建空 `Sprite` 节点并记录错误
- `color` 映射到节点颜色
- `flipX`、`flipY` 分别映射到翻转状态

### `ImageView`

需要处理以下字段：

- `resource`
- `scale9Enabled`
- `capInsets`
- `color`

运行时规则：

- 使用 `resource` 加载图片
- `scale9Enabled == true` 时启用九宫格
- `capInsets` 只在启用九宫格时应用
- `color` 映射到节点颜色
- 资源缺失时保留 `ImageView` 实例并记录错误

### `Button`

需要处理以下字段：

- `normalResource`
- `pressedResource`
- `disabledResource`
- `scale9Enabled`
- `capInsets`
- `titleText`
- `titleFontName`
- `titleFontSize`
- `titleColor`

运行时规则：

- `normalResource` 为按钮主资源
- `pressedResource` 缺失时回退到 `normalResource`
- `disabledResource` 缺失时回退到 `normalResource`
- `scale9Enabled == true` 时启用九宫格并应用 `capInsets`
- 若存在 `titleText`，则同步设置按钮标题
- `titleFontName`、`titleFontSize`、`titleColor` 仅在标题存在时应用
- 主资源缺失时仍创建 `Button` 实例并记录错误

### `Label`

需要处理以下字段：

- `text`
- `fontName`
- `fontSize`
- `horizontalAlign`
- `verticalAlign`
- `color`

运行时规则：

- 使用 `cocos2d::ui::Text` 创建节点
- `text` 允许为空字符串
- `fontName` 为空时使用运行时默认字体
- `fontSize` 直接映射到字体大小
- `horizontalAlign` 和 `verticalAlign` 映射到文本对齐方式
- `color` 映射到文本颜色
- 字体加载失败时回退到默认字体并记录错误

### `Layout`

需要处理以下字段：

- `clippingEnabled`
- `backgroundResource`
- `backgroundScale9Enabled`
- `backgroundCapInsets`
- `layoutType`
- `padding`

运行时规则：

- `clippingEnabled` 映射到裁剪开关
- `backgroundResource` 非空时设置背景图
- `backgroundScale9Enabled == true` 时启用背景九宫格
- `backgroundCapInsets` 只在背景九宫格启用时应用
- `layoutType` 映射到 `cocos2d::ui::Layout::Type`
- `padding` 在首版中作为编辑器布局语义保留，不要求映射到运行时容器属性

`padding` 当前没有直接对应的通用 cocos2d-x 容器级属性，因此首版运行时可忽略，但不得因此报错。

### `ScrollView`

需要处理以下字段：

- `innerSize`
- `direction`
- `bounceEnabled`
- `scrollBarEnabled`
- `clippingEnabled`
- `backgroundResource`
- `backgroundScale9Enabled`
- `backgroundCapInsets`

运行时规则：

- 使用 `cocos2d::ui::ScrollView` 创建节点
- `size` 映射为视口尺寸
- `innerSize` 映射到内部容器尺寸
- `direction` 映射到 `cocos2d::ui::ScrollView::Direction`
- `bounceEnabled` 映射到回弹开关
- `scrollBarEnabled` 映射到滚动条开关
- `clippingEnabled` 映射到裁剪开关
- `backgroundResource` 非空时设置背景图
- `backgroundScale9Enabled == true` 时启用背景九宫格
- `backgroundCapInsets` 只在背景九宫格启用时应用
- 子节点继续按 JSON 层级递归挂接

### `ListView`

需要处理以下字段：

- `direction`
- `gravity`
- `itemMargin`
- `bounceEnabled`
- `scrollBarEnabled`
- `clippingEnabled`

运行时规则：

- 使用 `cocos2d::ui::ListView` 创建节点
- `direction` 映射到滚动方向
- `gravity` 映射到列表子项对齐
- `itemMargin` 映射到列表项间距
- 子节点继续按 JSON 层级递归挂接

### `PageView`

需要处理以下字段：

- `direction`
- `pageIndex`
- `bounceEnabled`
- `indicatorEnabled`

运行时规则：

- 使用 `cocos2d::ui::PageView` 创建节点
- `pageIndex` 映射到当前页索引
- 子节点继续按 JSON 层级递归挂接

### `LoadingBar`

需要处理以下字段：

- `resource`
- `percent`
- `direction`
- `scale9Enabled`
- `capInsets`
- `color`

运行时规则：

- 使用 `cocos2d::ui::LoadingBar` 创建节点
- `resource` 缺失时保留控件实例并记录错误
- `percent` 映射到进度百分比

### `Slider`

需要处理以下字段：

- `barResource`
- `progressResource`
- `thumbResource`
- `percent`
- `scale9Enabled`
- `capInsets`

运行时规则：

- 使用 `cocos2d::ui::Slider` 创建节点
- 资源字段非空时加载对应贴图
- `percent` 映射到当前百分比

### `CheckBox`

需要处理以下字段：

- `backgroundResource`
- `backgroundSelectedResource`
- `crossResource`
- `backgroundDisabledResource`
- `crossDisabledResource`
- `selected`

运行时规则：

- 使用 `cocos2d::ui::CheckBox` 创建节点
- `selected` 映射到选中状态

### `TextField`

需要处理以下字段：

- `text`
- `placeholder`
- `fontName`
- `fontSize`
- `color`
- `maxLengthEnabled`
- `maxLength`
- `passwordEnabled`

运行时规则：

- 使用 `cocos2d::ui::TextField` 创建节点
- `text` 和 `placeholder` 允许为空字符串
- 字体加载失败时回退到默认字体并记录错误

### `RichText`

需要处理以下字段：

- `text`
- `fontName`
- `fontSize`
- `color`

运行时规则：

- 使用 `cocos2d::ui::RichText` 创建节点
- 当前运行时按单段文本元素还原

### `ParticleSystem`

需要处理以下字段：

- `plistResource`
- `textureResource`
- `autoRemoveOnFinish`

运行时规则：

- 使用 `cocos2d::ParticleSystemQuad` 创建节点
- `plistResource` 缺失时保留空粒子节点并记录错误
- `textureResource` 非空时尝试加载为粒子贴图
- `autoRemoveOnFinish` 映射到自动移除开关
- 粒子创建后应触发一次重置发射，确保预览重载后立即重新发射
- 若 `plistResource` 可读取但粒子纹理仍缺失，运行时应诊断 plist 内 `textureFileName`：
  - 按 plist 文件相对路径规则解析纹理路径
  - 纹理缺失或不可解析时输出结构化错误日志
  - 节点保留，不因该错误中断页面加载

## 资源加载规则

- 所有资源路径均通过 `cocos2d::FileUtils` 搜索路径解析
- JSON 内的资源字段必须是相对项目资源根目录的相对路径
- 资源不存在时不应导致整个页面加载中断
- 资源错误必须输出日志，日志中包含节点名和资源路径

### 资源字段集合

- `Sprite.resource`
- `ImageView.resource`
- `Button.normalResource`
- `Button.pressedResource`
- `Button.disabledResource`
- `Layout.backgroundResource`
- `ScrollView.backgroundResource`
- `LoadingBar.resource`
- `Slider.barResource`
- `Slider.progressResource`
- `Slider.thumbResource`
- `CheckBox.backgroundResource`
- `CheckBox.backgroundSelectedResource`
- `CheckBox.crossResource`
- `CheckBox.backgroundDisabledResource`
- `CheckBox.crossDisabledResource`
- `TextField.fontName`
- `RichText.fontName`
- `ParticleSystem.plistResource`
- `ParticleSystem.textureResource`
- `Label.fontName`
- `Button.titleFontName`

对支持图集帧的图片字段，还允许并行字段：

- `*.xxxAtlas`（plist 路径）
- `*.xxxFrame`（frame 名称）

其中 `xxxFrame` 不是文件路径，不参与文件存在性校验；`xxxAtlas` 仍按资源路径规则校验。

对于字体字段，若路径不存在，按字体加载失败处理，而不是作为页面整体失败。

## 错误处理第一版

### 文件层错误

- 文件不存在
- 文件读取失败
- JSON 解析失败
- 顶层字段缺失
- `formatVersion` 不支持
- `rootNode` 结构非法

### 节点层错误

- `type` 未知
- 字段类型不合法
- 资源缺失
- 子节点结构错误
- 枚举值非法，例如未知 `layoutType` 或对齐值

### 默认策略

- 顶层结构错误：直接返回 `nullptr`
- `formatVersion` 不支持：直接返回 `nullptr`
- 未知控件类型：创建占位 `cocos2d::Node`，保留其 `children` 继续解析
- 非关键字段缺失：使用 [json-schema.md](./json-schema.md) 中定义的默认值继续加载
- 字段类型错误：记录错误并尽量按默认值继续加载
- 控件资源缺失：保留节点实例并输出错误
- 不支持的可选字段映射：忽略并输出调试级日志或不输出日志，但不得中断加载

## 最小日志要求

日志至少应包含以下信息：

- 错误类型
- JSON 文件路径
- 节点名称
- 节点类型
- 相关资源路径或字段名

建议日志格式至少可读到：

```text
[UIJsonLoader][Error] file=ui/home.json node=StartButton type=Button field=normalResource value=ui/button/start.png message=resource not found
```

运行时预览宿主会将标准输出与错误输出追加写入：

- `.cocoseditor/preview/runtime_preview.log`

用于排查 `[UIJsonLoader][Error]` 与 `[RuntimePreview]` 日志。

## 与编辑器的契约边界

- 编辑器负责导出结构完整、字段名一致的 JSON
- 运行时负责容错加载与节点还原
- 编辑器定义字段语义，运行时定义落地行为
- 未知字段不要求运行时立即支持，但不应影响已知字段解析
- 编辑器和运行时必须共享同一份类型命名

## 验收场景

### 场景 1：最小页面加载成功

- 能正确读取 `formatVersion`
- 能创建根 `Layout` 和基础子节点
- 能显示图片、文本和按钮标题

### 场景 2：资源缺失但页面不崩

- 图片资源缺失时仍能返回根节点
- 按钮状态图缺失时仍能创建按钮实例
- 日志中能定位具体节点和资源路径

### 场景 3：未知控件容错

- 遇到未知 `type` 时不整体失败
- 占位节点仍可继续挂接合法子节点

### 场景 4：非法 JSON

- 解析失败时返回 `nullptr`
- 日志中明确指出失败原因

### 场景 5：缺失非关键字段

- 缺失 `pressedResource` 时按钮仍可加载
- 缺失 `visible`、`opacity`、`children` 时能按默认值运行

### 场景 6：运行时不消费的字段

- `id` 缺失或存在都不影响页面显示
- `Layout.padding` 存在时不导致加载失败

### 场景 7：Prefab 加载与实例化

- `loadFromJson("*.prefab.json")` 可直接还原 `rootNode` 节点树
- `instantiatePrefab("*.prefab.json")` 可返回实例根节点
- 对非 Prefab 文件调用 `instantiatePrefab(path)` 时返回 `nullptr` 并输出错误日志

## 本版不包含

- 自定义控件注册
- 动态数据注入
- 面向脚本层的错误对象返回

## 待补问题

- `id` 是否需要在后续暴露查询接口
- `Layout.padding` 未来是否要随着子节点布局参数一起生效
- 是否需要增加结构化错误收集结果，而不仅是日志
## Runtime Preview Host Integration

- The editor runtime preview mode uses a separate executable host process (`CocosRuntimePreview`) instead of embedding cocos2d-x into the Qt editor process.
- Preview data flow is one-way: `DocumentModel -> temporary JSON snapshot -> loadFromJson(path)`. Runtime preview must not write back to the open editor document.
- The preview host sets `FileUtils` search paths (at least resource root and snapshot directory) before calling `loadFromJson(path)`.
- Runtime preview may set a frame/window size (`frameWidth`/`frameHeight`) that differs from JSON `designResolution` to simulate different device resolutions. This frame size is preview-host configuration only and is not persisted into editor JSON.
- Runtime preview host may sample and play editor `animations` data after `loadFromJson(path)` returns, for preview-only validation. This playback behavior belongs to the preview host, not the runtime loader contract.
- Runtime preview host curve sampling supports the editor baseline DoTween set: `Linear`、`InSine`、`OutSine`、`InOutSine`、`InQuad`、`OutQuad`、`InOutQuad`、`InCubic`、`OutCubic`、`InOutCubic`、`InQuart`、`OutQuart`、`InOutQuart`、`InQuint`、`OutQuint`、`InOutQuint`、`InExpo`、`OutExpo`、`InOutExpo`、`InCirc`、`OutCirc`、`InOutCirc`、`InBack`、`OutBack`、`InOutBack`、`InBounce`、`OutBounce`、`InOutBounce`、`InElastic`、`OutElastic`、`InOutElastic`.
- When runtime preview reads legacy or unknown curve strings (for example `Ease In` / `Ease Out` / `Ease In Out`), it must fall back to `Linear` instead of failing playback.
- `loadFromJson(path)` remains the runtime loading entry point and keeps the single-argument API contract in preview mode.
- Runtime preview host may create and drive `UIAnimationPlayer` after `loadFromJson(path)` returns. Loader contract remains static and single-argument.

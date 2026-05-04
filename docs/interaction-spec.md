# 交互规则草案

## 目标与适用范围

本文档定义 Qt 版 cocos2d-x 编辑器首版的交互规则，用于约束 `CanvasModule`、`HierarchyModule`、`InspectorModule`、`AssetModule` 和 `CommandModule` 的协作行为。

本文档只描述用户交互、状态变化和命令边界，不定义新的数据字段，也不修改 [json-schema.md](./json-schema.md) 和 [runtime-contract.md](./runtime-contract.md)。

首版覆盖范围包括：

- 画布交互
- 节点树交互
- 属性面板交互
- 资源拖拽与替换
- 对齐与吸附
- 快捷键
- 撤销重做

默认平台习惯为 Windows / Qt 桌面编辑器：

- 以 `Ctrl` 系快捷键为主
- 以鼠标左键进行选择和拖拽
- 以中键进行画布平移

## 交互总原则

- 文档模型是唯一真实状态源，所有编辑操作最终都必须落到 `DocumentModule`
- 画布、节点树、属性面板必须共享同一套选择状态
- 所有会修改文档的数据操作都必须通过命令层提交
- 纯显示态或导航态操作不进入撤销栈
- 非法操作不得部分提交命令
- 交互冲突时，优先保证选择状态和文档状态一致

## 选择模型

### 基本规则

- 单击节点：替换当前选择，并将该节点设为主选中节点
- `Ctrl + 单击`：若节点未被选中，则追加；若已被选中，则取消
- `Shift + 单击`：仅在节点树中用于连续范围选择；画布中不定义自由范围追加选择
- 点击空白区域：清空当前选择
- 主选中节点始终是最后一次被直接点击命中的节点

### 框选

- 框选仅在画布空白区域按下左键后开始
- 默认框选结果替换当前选择
- 按住 `Ctrl` 进行框选时，将命中结果追加到现有选择
- 框选只命中可见且未锁定的节点
- 框选命中集合以节点包围盒与选择矩形相交为准

### 多选显示

- 多选时画布高亮所有选中节点
- 多选时只强显示主选中节点的锚点
- 多选时属性面板仅显示所有选中节点共享的可编辑字段

## 画布交互

### 命中与选中

- 鼠标单击画布节点时，优先命中最上层可见节点
- 隐藏节点不参与画布命中
- 锁定节点不参与画布命中
- 多个节点重叠时，只选中命中链中最上层节点

### 拖拽移动

- 鼠标按下后，只有超过最小移动阈值才进入拖拽状态，避免误触
- 拖拽开始后，若目标节点原本未被选中，则先将其设为单选目标，再开始拖拽
- 单节点拖拽时，仅移动该节点
- 多选拖拽时，整体平移所有选中节点，保持相对位置不变
- 拖拽过程中若鼠标移出画布区域，继续保持拖拽状态，直到鼠标释放
- 一次连续拖拽只形成一条命令

### 缩放与平移

- 鼠标滚轮用于画布缩放
- 缩放基准固定为画布中心
- 中键拖拽用于画布平移
- 画布缩放和平移只影响视图，不影响文档数据
- 画布缩放和平移不进入撤销栈

### 高亮与辅助显示

- 所有选中节点都应显示选中高亮
- 主选中节点应有更强的视觉区分
- 锚点仅对主选中节点强显示
- 对齐线和吸附辅助仅在拖拽移动过程中显示

### 安全区域预览

- 安全区域预览是纯显示态开关，不修改文档数据
- 安全区域预览不进入撤销栈，也不写入导出的编辑器 JSON
- 首版不提供设备型号配置，按当前设计分辨率方向显示内置通用安全区域参考线
- 静态预览窗口应复用当前画布的安全区域预览开关状态

## 节点树交互

### 选择联动

- 节点树选择与画布选择完全联动
- 节点树中改变选择后，画布和属性面板必须同步刷新
- 画布中改变选择后，节点树必须同步定位到主选中节点

### 展开折叠

- 展开或折叠节点不改变当前选择
- 节点被折叠后，若其子节点仍被选中，选择状态保持不变

### 拖拽排序与层级调整

- 首版只支持单节点层级拖拽
- 拖拽到同一父节点下的相邻位置，视为同级重排
- 拖拽到另一节点内部，视为改父子关系
- 不允许把节点拖到自己或自己的任意后代下
- 非法拖拽目标只提示，不提交任何命令

### 重命名与删除后的选择

- 重命名进入编辑态后，回车确认，`Esc` 取消
- 删除节点后，默认选中其原同级下一个节点
- 若原同级下一个节点不存在，则选中上一个节点
- 若同级已无其他节点，则选中父节点
- 若删除的是根节点，操作应被拒绝

## 属性面板交互

### 展示规则

- 单选时显示全部通用字段和对应控件专有字段
- 多选时仅显示所有选中节点共享的可编辑字段
- 无选中节点时显示空态提示，不显示可编辑字段

### 提交规则

- 文本输入框在失焦或按下回车时提交
- 数值输入框在失焦、按下回车或点击确认控件时提交
- 滑条或拖拽式数值控件在拖动结束后形成一次命令
- 属性修改一律通过命令层提交
- `Sprite` 属性区提供“重置为原图尺寸”操作；资源不可用或不可解码时按钮禁用

### 非法输入处理

- 非法输入不直接写入文档
- 非法输入应显示校验失败状态
- 在用户修正前，保留其输入态，但不改动真实文档数据
- 改变节点 `type` 不属于首版属性面板行为

## 资源拖拽交互

### Project 面板图集 frame 浏览

- 在 Project 面板右侧资源列表支持两种内容模式：`Filesystem` 与 `AtlasFrames`。
- 在 `Filesystem` 模式双击 `.plist` 文件进入 `AtlasFrames` 模式。
- `AtlasFrames` 模式列表展示 frame 条目（`frameName + thumbnail`），并包含返回项 `..` 用于回到文件列表。
- 搜索框在 `AtlasFrames` 模式下按 frame 名称过滤结果。
- plist 解析失败或无 frame 时，列表显示明确提示信息，不影响文件系统浏览模式。

### 拖到空白画布

- 首版仅对图片资源支持拖到空白画布创建节点
- 图片资源拖到空白画布时默认创建 `Sprite`
- 创建节点的位置以当前释放点为准
- 创建动作提交为一条新增节点命令
- 若图片可解码，创建时在同一条新增节点命令中写入 `resource` 与图片原始尺寸

### 拖到已有节点

- 若目标节点支持对应资源字段，则替换对应字段
- 若目标节点不支持资源字段，则拒绝替换并提示
- 资源替换成功后只生成一条属性修改命令
- 图集 frame 从 `AtlasFrames` 列表拖到节点时，按默认字段映射写入：
- `Sprite/ImageView/LoadingBar -> resourceAtlas + resourceFrame`
- `Button -> normalResourceAtlas + normalResourceFrame`
- `Layout/ScrollView/CheckBox -> backgroundResourceAtlas + backgroundResourceFrame`
- `Slider -> barResourceAtlas + barResourceFrame`
- 图集 frame 赋值时，同步清空对应直链字段 `xxx`（例如 `resource`、`normalResource`）。
- `Sprite` 在 `size` 为 `0 x 0` 且图片可解码时，替换资源应在同一条命令中同时写入 `resource` 和 `size`
- `Sprite` 已有非零尺寸时，替换资源只修改 `resource`
- `ParticleSystem` 节点上：
- `.plist` 资源写入 `plistResource`
- 图片资源写入 `textureResource`
- 其他资源类型拒绝写入并提示

### 拖到属性面板字段

- 若目标字段是资源路径字段，则直接写入该字段
- 写入文档的路径必须始终是相对资源根目录路径
- 若资源类型与字段不兼容，则拒绝写入并提示
- 图集 frame 拖到属性面板资源输入框时，按该输入框绑定的具体字段写入 `xxxAtlas + xxxFrame`，并清空对应 `xxx`。
- `ParticleSystem.plistResource` 仅接受 `.plist`
- `ParticleSystem.textureResource` 仅接受图片资源

### 失败处理

- 资源缺失、路径非法或类型不兼容时，不修改文档
- 资源拖拽失败不得提交部分命令

## 对齐与吸附交互

### 吸附

- 吸附仅在节点拖拽移动时生效
- 吸附目标包括父节点内容区域边界和其他可见节点的对齐边
- 只有当距离小于吸附阈值时才触发吸附
- 吸附时显示对应的辅助线

### 对齐参考系

- 多选对齐和分布以当前选中节点的整体包围盒为参照
- 相对父节点对齐以父节点内容区域为参照
- 对齐操作的结果直接修改选中节点位置
- 一次对齐或分布操作记为一条命令

### 对齐类型

- 左对齐
- 右对齐
- 顶对齐
- 底对齐
- 水平居中
- 垂直居中
- 水平等间距分布
- 垂直等间距分布
- 相对父节点对齐

## 快捷键规则

首版默认快捷键如下：

- `Ctrl + Z`：撤销
- `Ctrl + Y`：重做
- `Ctrl + C`：复制当前选中节点
- `Ctrl + V`：粘贴到当前上下文
- `Delete`：删除当前选中节点
- `Ctrl + S`：保存当前文档
- `Ctrl + A`：全选当前文档可选节点

补充规则：

- 无可操作对象时，对应快捷键应无效果
- 快捷键触发的编辑行为同样必须走命令层
- 画布缩放、画布平移和节点树展开折叠不绑定撤销语义

## 撤销重做边界

### 进入命令栈的操作

- 节点新增
- 节点删除
- 节点重命名
- 节点移动
- 节点层级调整
- 属性修改
- 资源替换
- 对齐与分布
- 动画时间轴剪辑名称、帧率和总帧数修改
- 动画时间轴关键帧和事件项新增

### 不进入命令栈的操作

- 面板展开折叠
- 画布缩放
- 画布平移
- 节点树展开折叠
- 仅改变选择状态的点击和切换
- 当前时间轴帧指针移动

### 命令合并规则

- 一次连续拖拽只记一条命令
- 一次连续框选不记命令
- 文本连续输入在提交前不入栈，提交时记一条命令
- 连续滑条拖动在释放前不入栈，释放时记一条命令

### 多文档

- 选择状态按文档隔离
- 撤销栈和重做栈按文档隔离
- 切换文档不会把命令历史混在一起

## 动画时间轴交互

### 时间轴编辑

- 动画面板以文档级 `animations` 作为唯一真实状态源
- 旧文档没有 `animations` 时，面板显示一个默认剪辑，但只有用户修改后才写入文档
- 时间轴剪辑支持编辑 `name`、`fps` 和 `durationFrames`
- 当前帧用于新增关键帧或事件，本身属于视图状态，不进入撤销栈
- 新增关键帧会记录当前选中节点的 transform、opacity 和 visible 快照
- 同一剪辑中同一节点同一帧再次新增关键帧时替换旧关键帧
- 选中时间轴关键帧后，曲线下拉框应显示并可修改该关键帧的插值曲线
- 曲线下拉框提供常用 DoTween 曲线集合：`Linear`、`InSine`、`OutSine`、`InOutSine`、`InQuad`、`OutQuad`、`InOutQuad`、`InCubic`、`OutCubic`、`InOutCubic`、`InQuart`、`OutQuart`、`InOutQuart`、`InQuint`、`OutQuint`、`InOutQuint`、`InExpo`、`OutExpo`、`InOutExpo`、`InCirc`、`OutCirc`、`InOutCirc`、`InBack`、`OutBack`、`InOutBack`、`InBounce`、`OutBounce`、`InOutBounce`、`InElastic`、`OutElastic`、`InOutElastic`
- 关键帧 `curve` 读取到旧值（`Ease In`、`Ease Out`、`Ease In Out`）或未知字符串时，预览采样按 `Linear` 回退，不阻断编辑
- 动画事件记录到当前剪辑的独立事件轨道，包含 `frame`、`name` 和可扩展 `payload`
- 动画预览按当前帧采样关键帧并在画布显示临时结果，不修改文档节点数据
- 动画预览的透明度表现应与 `CocosRuntimePreview` 对齐：仅当父节点 `cascadeOpacityEnabled == true` 时，父节点 `opacity` 才级联影响子节点
- 动画曲线采样表现应与 `CocosRuntimePreview` 对齐（同一 `curve` 与帧区间得到一致插值结果）
- 时间轴数据修改必须通过命令层提交，并支持撤销重做
- `loadFromJson(path)` 的静态还原不播放时间轴动画

## 异常与冲突处理

- 命中多个重叠节点时，只选最上层节点
- 隐藏节点不可被画布选中，但允许在节点树中选中
- 锁定节点不可拖拽、不可框选命中，但允许在节点树中查看
- 非法属性输入不修改文档
- 层级拖拽到非法目标时不提交命令
- 资源拖拽失败时不提交命令
- 删除根节点、把节点拖到自己后代下等破坏结构的操作必须被拒绝

## 验收场景

### 场景 1：选择一致性

- 画布单击节点后，节点树和属性面板同步到同一节点
- `Ctrl + 单击` 追加和取消选择时，各面板状态一致
- 点击空白区域后，三处选择状态同时清空

### 场景 2：多选与框选

- 框选默认替换当前选择
- `Ctrl + 框选` 会把命中节点追加到当前选择
- 多选时仅主选中节点显示强锚点

### 场景 3：拖拽与撤销

- 单节点拖拽移动后生成一条命令
- 多选整体拖拽后，相对位置保持不变
- 撤销后所有节点回到拖拽前位置

### 场景 4：节点树层级调整

- 单节点可在节点树中完成同级重排和改父节点
- 非法目标拖拽被拒绝，文档结构不变

### 场景 5：属性编辑

- 合法输入在提交后更新文档并生成一条命令
- 非法输入显示错误但不修改文档
- 多选时只展示公共可编辑字段

### 场景 6：资源拖拽

- 图片资源拖到空白画布时默认创建 `Sprite`
- 资源拖到支持的字段时正确写入相对路径
- 资源类型不兼容时只提示，不修改文档

### 场景 7：对齐与吸附

- 左右上下对齐、居中、等距分布都以选中包围盒规则执行
- 相对父节点对齐以父节点内容区域为参照
- 吸附在拖拽结束后只生成一条移动命令

## Workspace and Menu Organization

- The top-level menus are organized by workflow: `File`, `Edit`, `Node`, `Arrange`, `View`, `Resources`, `Tools`, `Window`, and `Help`.
- Daily UI editing commands should stay in the primary workflow menus: project and document lifecycle in `File`, selection and clipboard in `Edit`, node mutations in `Node`, layout commands in `Arrange`, canvas preview/display options in `View`, and asset operations in `Resources`.
- `Static Preview` in `View` uses Qt canvas rendering and remains an editor-side visual check.
- `Quick Run Preview` in `View` exports a one-way JSON snapshot from `DocumentModule` to `.cocoseditor/preview/` and starts the standalone cocos2d-x runtime preview process.
- `Quick Run Preview` plays the currently selected animation clip in runtime preview (from frame `0`, loop enabled) using preview-host sampling, without mutating the document.
- `Runtime Preview Resolution` in `View` controls the runtime preview window/device size only. It does not modify document `designResolution` and does not write to editor JSON.
- Runtime preview launch is not a document mutation and must not enter undo/redo history.
- Low-frequency migration, build, release check, and extension entries belong in `Tools` so they do not compete with daily editing commands.
- Dock visibility and workspace reset belong in `Window`. Showing, hiding, tabbing, floating, or resetting panels is a view/workspace operation and must not enter undo history.
- The default workspace follows a Unity-style Scene layout: `Hierarchy` on the left, `Inspector` with `Components` tabbed on the right, and `Project`, `Output`, `History`, and `Animation` tabbed at the bottom. The `Project` panel is a single file browser rooted at the current project directory. User-saved workspace state takes precedence over this default layout.

## Project Panel File Operations

- The `Project` panel browses files under the project root and supports folder expansion, rename, delete, and drag-move for files/folders.
- Right-click in the `Project` panel provides `Create Scene/UI` and creates a file immediately with a default name (`NewScene.scene.json`) in the target directory.
- `Create Scene/UI` does not show a naming dialog. Users may rename after creation.
- When default names conflict, the editor auto-increments (`NewScene_1.scene.json`, `NewScene_2.scene.json`, ...).
- Right-click `Delete` and `Rename` work for both files and folders, except editor-private paths such as `.cocoseditor`.
- File-system operations in the `Project` panel do not enter document undo/redo history.
- Dragging from `Hierarchy` to `Project` creates a `*.prefab.json` file in the target directory (Unity-style prefab save flow).
- Prefab drag-save drop resolution:
  - Drop on a directory item: save to that directory.
  - Drop on a file item: save to the file's parent directory.
  - Drop on blank area: save to the current browsed directory, fallback to project root when unavailable.
- Prefab drag-save naming uses sanitized node name as base; conflicts auto-increment (`Name_1.prefab.json`, `Name_2.prefab.json`, ...).
- Multi-selection prefab drag-save only exports the primary selected node.
- Dragging `*.prefab.json` from `Project` to `Hierarchy` instantiates prefab nodes.
- Prefab drag-import drop resolution in `Hierarchy`:
  - `OnItem`: insert as child at the end of target item.
  - `Above/Below`: insert as sibling at the corresponding index.
  - Blank area: insert under `root` at the end.
- Hierarchy drag-import accepts only `*.prefab.json`; legacy `*.component.json` and `*.fragment.json` are not accepted by drag-import.

## Hierarchy Right-Click Create

- The Hierarchy context menu provides a `Create` submenu that lists all supported node types and registered custom control types.
- Right-clicking a node creates new nodes under that node. Right-clicking blank space creates under the current selection, or under `root` when nothing is selected.
- The Hierarchy top action row no longer includes an `Add` button. Node creation from this panel is done through right-click `Create`.
- Creating nodes from right-click still goes through `CommandModule` and remains undoable as add-node commands.

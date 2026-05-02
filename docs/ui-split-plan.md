# UI 拆分计划

本文档用于指导后续继续拆分 `src/ui/main_window.*`。目标不是追求一次性重构完成，而是用小步提交把 UI 代码逐步拆到职责明确、容易验证的位置。

## 当前状态

已经完成的拆分：

- `.inc` 文件中的实现已经迁移到 `.cpp`。
- 文档相关逻辑已拆到 `src/ui/main_window_document.cpp`。
- 层级面板已拆到 `src/ui/hierarchy_panel.*`。
- 属性面板容器已拆到 `src/ui/inspector_panel.*`。
- 资源面板容器已拆到 `src/ui/resource_panel.*`。
- 编辑器常用 widget helper 已拆到 `src/ui/editor_widget_helpers.h`。
- 资源面板 helper 已拆到 `src/ui/resource_panel_helpers.h`。
- inspector 控件族属性已按类型拆分到独立文件（`Label`、`Button`、`Sprite/ImageView`、`Layout/Scroll/List/Page`、`Slider/LoadingBar/CheckBox/TextField/RichText/ParticleSystem`）。
- 动画编辑中的 clip 写回与刷新逻辑已拆分（`src/ui/main_window_animation_edits.cpp`、`src/ui/main_window_animation_panel_state.cpp`）。
- 动画编辑状态与播放逻辑已收敛到 `src/ui/animation_editor_controller.*`，`MainWindow` 仅保留协调与连接。
- runtime preview 参数、快照导出、控制文件写入与进程管理已收敛到 `src/ui/runtime_preview_controller.*`。

仍然集中在 `MainWindow` 的主要职责：

- dock 创建、菜单、工具栏、状态栏和整体 UI 编排。
- 资源面板业务逻辑：扫描、预览、拖拽、上下文菜单、最近资源。
- inspector 属性构建和属性写回。
- 动画时间线、曲线、事件轨道和画布预览联动。
- component/prefab 面板和插入流程。
- runtime preview 启动、参数组装和状态反馈。

## 拆分原则

- 每次只拆一个稳定职责，保持可编译。
- 优先拆 widget 容器和纯 UI helper，再拆带状态流转的 controller。
- `MainWindow` 暂时保留顶层协调职责，不急着把所有 signal/slot 一次性移走。
- 文档数据变更仍必须走 command layer；纯视图刷新不进入 undo history。
- 不改变 JSON shape、不改变 `loadFromJson(path)` 契约、不引入新功能。
- 迁移过程中保留异常控制类型、未知字段和相对资源路径规则。
- 每次提交前用 targeted search 确认旧入口没有残留重复实现。

## 目标结构

短期目标是在 `src/ui/` 下形成以下边界：

- `main_window.*`：主窗口外壳、dock/菜单/工具栏创建、模块级协调。
- `hierarchy_panel.*`：层级树 widget 和选择信号。
- `inspector_panel.*`：属性面板滚动容器和 section 容器。
- `resource_panel.*`：资源树、预览、路径输入等资源 UI 容器。
- `animation_panel.*`：动画时间线、关键帧、曲线、事件轨道 UI 容器。
- `component_panel.*`：prefab/component 面板 UI 容器。
- `output_panel.*`：输出、日志、历史记录类 dock UI 容器。
- `resource_panel_helpers.*`：资源路径、图标、预览、菜单等低层 helper。
- `inspector_property_builders.*`：属性行、通用属性、按控件类型分组的属性构建。
- `animation_editor_controller.*`：动画编辑状态、关键帧操作和画布预览协调。
- `runtime_preview_controller.*`：runtime preview 参数、进程启动和状态处理。

如果某个文件变得过大，再按职责继续拆二级文件；不要提前创建空目录或空抽象。

## 阶段 1：继续抽低风险面板

优先拆只负责承载 widget 的面板，减少 `MainWindow` 成员数量。

1. `AnimationPanel`（已完成）
   - 迁移时间线、关键帧表、曲线面板、事件轨道相关 widget 成员。
   - 先只暴露必要 accessor 和信号，业务 slot 可暂时留在 `MainWindow`。
   - 验证：新建/选择动画、关键帧表刷新、曲线面板显示正常。

2. `ComponentPanel`
   - 迁移 prefab/component 列表、保存、插入相关 widget 成员。
   - 保持实际 document mutation 仍由原 command 流程触发。
   - 验证：保存 prefab、插入 prefab、资源路径仍为相对路径。

3. `OutputPanel` / `HistoryPanel`
   - 迁移输出日志、状态列表、undo/redo 历史展示类 widget。
   - 这类面板通常状态耦合较低，适合独立提交。
   - 验证：构建后打开窗口，日志和历史刷新没有空指针。

## 阶段 2：拆资源面板业务逻辑

资源面板已经有独立 widget 容器，下一步把散落在 `MainWindow` 的资源逻辑收拢。

建议顺序：

1. 抽 `ResourcePathService` 或保持 helper 命名，集中处理 `resourceRoot` 相对路径、绝对路径转换和合法性检查。
2. 抽资源树刷新逻辑：扫描目录、过滤文件、生成节点、保持选择。
3. 抽预览逻辑：图片预览、粒子预览占位、缺失资源提示。
4. 抽上下文菜单逻辑：复制相对路径、在系统文件夹中显示、资源插入入口。
5. 抽最近资源逻辑：记录、去重、清理失效路径。

完成标准：

- `MainWindow` 不直接拼接资源路径。
- 保存到 UI JSON 的路径仍只来自 `resourceRoot` 相对路径。
- 缺失资源只显示错误状态，不阻断页面加载。

## 阶段 3：拆 inspector 属性构建

inspector 是 `MainWindow` 中最容易继续膨胀的区域，应按属性职责拆开。

建议文件：

- `inspector_property_builders.h/.cpp`
- `inspector_common_properties.h/.cpp`
- `inspector_control_properties.h/.cpp`

建议顺序：

1. 先抽通用 row helper：label、line edit、spin box、checkbox、combo box、resource picker。
2. 再抽通用 node 属性：name、type、position、size、anchor、visible、opacity、zOrder。
3. 最后按控件族拆：Label、Button/ImageView/Sprite、Layout/Scroll/List/Page、Slider/LoadingBar/CheckBox/TextField/RichText/ParticleSystem。（已完成）

完成标准：

- 属性 UI 构建和属性写回入口清晰分离。
- 所有写回仍通过 command layer。
- unknown control type 仍能保留并显示异常状态。

## 阶段 4：拆动画编辑逻辑

动画相关功能已经超过普通面板职责，应拆出 controller 层。

建议顺序：

1. 抽纯 UI 容器 `AnimationPanel` 后，再抽 `AnimationEditorController`。
2. 把当前动画选择、关键帧选择、曲线选择、事件轨道选择收敛到 controller。
3. 把关键帧增删改、曲线编辑、事件编辑保持为 command mutation。
4. 把 canvas frame preview 作为视图状态更新，不进入 undo history。

完成标准：

- `MainWindow` 只负责连接 document/canvas/panel/controller。
- 动画数据仍保存在 `DocumentState` 的既有结构中。
- 不添加 runtime playback/action 行为。

## 阶段 5：拆 runtime preview

runtime preview 可以作为独立 controller，避免预览进程逻辑散落在窗口类。

建议职责：

- 检查当前文档是否可预览。
- 组装 preview host 参数。
- 启动和停止 preview 进程。
- 收集启动失败、资源缺失、进程退出状态。

完成标准：

- `loadFromJson(path)` 仍是单参数 API。
- preview 配置不写入 UI JSON。
- 缺失 runtime 资源时只报告错误，不影响编辑器主流程。

## 阶段 6：清理 helper 和 include

当面板和 controller 拆出后，再整理头文件和 helper。

建议检查：

- `main_window.h` 是否还暴露大量具体 widget 类型。
- `main_window_helpers.h` 是否可以继续拆成更小的主题文件。
- helper 是否可以从 header-only 迁到 `.cpp`，减少编译依赖。
- `main_window.cpp` 中 anonymous namespace 是否还承载过多业务逻辑。

完成标准：

- `main_window.h` 只保留主窗口协调需要的成员。
- 新 helper 命名能从文件名看出职责。
- 没有为单个调用点创建无意义抽象。

## 每次提交检查清单

每个拆分提交建议保持以下节奏：

1. 先用 `rg` 定位目标函数、成员和调用点。
2. 移动一个职责边界，不混入行为变更。
3. 运行构建：

   ```powershell
   .\build.ps1 -Mode Msvc -QtRoot "D:/Qt/6.9.2/msvc2022_64"
   ```

4. 看 `git diff --stat`，确认提交范围足够小。
5. 提交信息使用动词开头，例如：
   - `Extract animation panel widget`
   - `Extract resource preview helpers`
   - `Extract inspector property builders`

## 手动冒烟建议

涉及 UI 拆分时，至少手动检查：

- 新建或打开项目。
- 打开已有 UI JSON。
- 在 hierarchy 选择节点，canvas 和 inspector 同步。
- 修改一个普通属性并执行 undo/redo。
- 资源树刷新、选择、预览、拖入或绑定资源。
- 如果涉及动画，检查关键帧、曲线、事件轨道和画布预览。
- 如果涉及 prefab/component，检查保存和插入。
- 如果涉及 runtime preview，检查启动失败和成功路径。

## 停止条件

出现以下情况时应暂停拆分，先修正设计或补文档：

- 需要改变 JSON 字段含义。
- 需要绕过 command layer 才能完成属性写回。
- 需要把绝对路径写入 UI JSON。
- 拆分后 `MainWindow` 与新类互相持有过多状态，边界变得更模糊。
- 为了拆文件引入新功能或 runtime 行为。

## 推荐下一步

本轮计划中的拆分任务已全部执行完毕。后续如需继续，可转入维护型工作：按实际改动继续收缩 `main_window.h` 暴露面、将超大 helper 从 header-only 迁移到 `.cpp` 以降低编译耦合。

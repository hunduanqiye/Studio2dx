# Template Samples

这个目录用于验证组件化能力闭环：`ComponentTemplate`、`Prefab`、`NodeFragment` 的插入与同步。

## 样例文件

- `main.ui.json`：包含 4 个模板实例节点（component/prefab/fragment x2）

## 关联模板源文件

- `.cocoseditor/templates/CTAButton.component.json`
- `.cocoseditor/templates/InfoCard.prefab.json`
- `.cocoseditor/templates/QuickActions.fragment.json`

## 手动验证建议

1. 打开 `res/ui/template_samples/main.ui.json`
2. 选中 `InfoCardInstance` 并拖动到新位置
3. 修改 `CTAButton.component.json` 或 `QuickActions.fragment.json` 中的 `titleText`
4. 回到编辑器点击 Components 面板 `Sync`
5. 观察：
   - 实例内容更新为模板内容
   - 实例当前位置保持不变（`transform` 保留）
   - `customData.templateInstance` 绑定信息仍存在

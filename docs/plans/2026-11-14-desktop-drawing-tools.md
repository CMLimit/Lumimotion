# 桌面绘图工具与素材体系

目标：将现有形状和路径能力扩展成适用于桌面鼠标的绘图工作流。工具栏、绘制交互、矢量数据和渲染保持独立；保留已有工程和自动恢复。

1. 路径数据支持开放／闭合、描边颜色和宽度；开放路径不填充。图形描边与选中提示分别绘制，属性可保存、撤销。
2. 添加 SVG 文件导入和素材关联，保留矢量源文件；明确本阶段对 SVG 内部节点编辑的支持范围。
3. 工具栏纵向放置于窗口左边，同类工具使用带折角的按钮和右键菜单。画布独立处理拖拽绘制、逐点多边形、钢笔和开放／闭合路径；参考 Adobe 官方文档并满足用户指定的 Enter 闭合行为。
4. 增加矩形、椭圆、多边形、三角形和直线绘制工具，再逐步接通选择、吸管、画笔、橡皮和文字等工具。未具备实际功能的工具不伪装为可用。
5. 实现画布变换框、旋转和时间线图层控制；对锁定、分组、蒙版分别建立数据和交互，不将未实现按钮当成成品。
6. 修复属性输入点击外部不提交与失焦的问题，改进颜色选择对话框；验证输入、不同窗口大小及使用系统缩放时的交互。
7. 构建、执行项目和界面测试，在实际 Windows 窗口验证，并如实记录未完成的功能及限制。

参考：Adobe 多边形套索文档 https://helpx.adobe.com/photoshop/desktop/make-selections/get-started-selections/isolate-specific-areas-in-images-with-lasso-tool.html ，钢笔工具文档 https://helpx.adobe.com/photoshop/desktop/draw-shapes-paths/draw-lines-curves/draw-paths-with-the-pen-tool.html 。

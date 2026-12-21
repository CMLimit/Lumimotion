<img src="assets/branding/lumimotion-icon-background.png" alt="LumiMotion 图标" width="96">

# LUMIMOTION

LUMIMOTION 是一款面向 Windows 11 的桌面动画编辑器。你可以直接绘制矢量图形，也可以导入图片、视频和音频，在时间轴上制作关键帧动画，再加入镜头和视觉效果。它适合制作短动画、Meme 动画和动效片段。

LUMIMOTION 在摄像头、素材平行受游戏《A Dance of Fire and Ice》启发，学习了AE和Alight Motion的经验。在前辈的基础上优化了体验

项目处于开发预览阶段。较长工程和多视频叠层的编辑性能仍在优化。

[Windows 下载](https://github.com/CMLimit/Lumimotion/releases) · [更新日志](CHANGELOG.md) · [快速上手](#快速上手) · [从源码构建](#构建和测试) · [反馈问题](https://github.com/CMLimit/Lumimotion/issues)

## 主要功能

- **绘制与素材**。使用钢笔、画笔、几何形状和文字工具制作画面，也可以导入图片和 SVG。素材库里的条目可以直接拖到画布或时间轴。
- **时间轴与关键帧**。裁剪、拆分和跨轨移动片段，为位置、缩放、旋转、不透明度等属性添加关键帧和缓动。图层可成组整理，整体动画可用空对象和父子绑定控制，也支持沿路径运动。
- **摄像机与合成**。用透视镜头和图层深度做出视差，可为镜头动画添加景深和雾，也可在图层上使用蒙版、混合模式和运动模糊等效果。
- **音频**。导入 MP4、MOV、M4A、MP3 和 WAV，在时间轴分离视频里的音频，查看波形、标记节拍，并调节音量关键帧及渐入渐出。
- **保存与导出**。工程采用 `.luma` 格式，支持自动保存、版本恢复和带素材打包。成片可导出为 MP4，也可以输出带透明通道的 PNG 单帧或 PNG 序列。

## 下载与运行

通过 [Releases 页面](https://github.com/CMLimit/Lumimotion/releases) 获取 Windows x64 预览包，或按下文从源码构建。

- **安装版 `*-setup.exe`**。运行安装程序，在 Windows 用户账户控制（UAC）提示中授权，安装完成后从桌面快捷方式或开始菜单打开 LumiMotion。安装器会检测同一 Windows 帐户中的已有安装，并在原目录替换程序文件，保留用户工程和设置。可以在 Windows「设置 → 应用 → 已安装的应用」中卸载，卸载时会一并移除快捷方式。
- **便携版 `*-portable.zip`**。将压缩包完整解压，再打开目录中的 `lumimotion.exe`。

导入音视频或导出 MP4 时需要 `ffmpeg.exe` 和 `ffprobe.exe`。支持安装引导的版本会在缺少工具时询问是否下载，确认后将工具安装到当前用户的 LumiMotion 数据目录。也可以手动安装 FFmpeg 并将其 `bin` 目录加入 `PATH`。硬件编码选项取决于本机显卡、驱动和 FFmpeg 构建。 [Windows 版 FFmpeg 下载来源](https://ffmpeg.org/download.html#build-windows)

## 快速上手

1. 启动应用，选择 **文件 → 新建**，设置画布尺寸、帧率和时长。第一次可以用 1920 × 1080、30 FPS、5 秒练习。
2. 在左侧绘制一个图形，或按 `Ctrl+I` 导入素材。将素材拖到画布或时间轴。
3. 选中图层，在右侧属性面板点击「位置」旁的菱形，添加第一个关键帧。把播放头移到后面，再在画布上移动图形，生成第二个关键帧。按空格预览。
4. 按 `Ctrl+S` 保存 `.luma` 工程，或通过顶部的 **导出** 生成 MP4、PNG 单帧或 PNG 序列。

可以打开 [角色示例工程](test-media/character-face.luma) 练习。若要把含外部素材的工程带到另一台电脑，使用 **文件 → 打包工程与素材**。

## 构建和测试

构建环境为 Windows x64、Visual Studio 的 C++ 桌面开发工具和 Windows SDK、CMake 3.22 或更新版本、Ninja，以及 Qt 6.8 或更新版本的 MSVC x64 套件。开发环境使用 Qt 6.8.3，需包含 Qt Quick、Qt Multimedia、Qt SVG 和 Qt Test。发布包使用 MSVC v143 工具集与 Qt 6.8.3 配合构建。本机验证通过的工具集版本为 14.44。

在已加载 **MSVC v143 x64** 环境的 PowerShell 中进入仓库根目录。Visual Studio 2026 可通过 `vcvarsall.bat x64 -vcvars_ver=14.44` 选择已安装的工具集。切换工具集时使用新的 CMake 构建目录。将 `$qt` 改为本机 Qt 安装目录，然后运行以下命令。

```powershell
$qt = 'C:\Qt\6.8.3\msvc2022_64'
$env:Path = "$qt\bin;$env:Path"
cmake -S . -B build-release -G Ninja "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-release --parallel
& .\build-release\lumimotion.exe
```

运行自动化测试：

```powershell
ctest --test-dir build-release --output-on-failure
```

## 开发资料

- [详细操作指南与开发交接](develop_progress_README.md)
- [开发记录与路线图](docs/DEVELOPMENT.md)
- [测试素材与项目示例](test-media/README.md)

提交问题时，请附上程序版本或提交号、Windows 版本和复现步骤。

## 开发信息

LUMIMOTION 由[CMLimit](https://github.com/CMLimit)使用Codex进行Vibe Coding开发。

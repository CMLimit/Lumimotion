# LumiMotion 稳定性测试

`two-hour.luma` 是 1920 × 1080、30 FPS、2 小时工程。工程包含 24 个分布在时间轴首尾的场景、218 个初始图层、2 路同时播放的视频、图片与矢量图、透视摄像机和带渐入渐出的音频。测试循环会跳转到各场景，播放约 13 秒后切换场景。每轮随机新建图形、调整位置和时间范围、打关键帧并撤销重做，部分轮次还会拆分、复制和删除图层。所有随机参数由固定种子生成，方便复测。

`media/` 内的素材均由 `generate_media.py` 使用 FFmpeg 本地生成。包括透明 PNG、JPG、JPEG、BMP、GIF、ICO、SVG、WebP、TIF、TIFF、带 AAC 的 1080p H.264 MP4、静音竖屏 H.264 MOV、AAC M4A、MP3 和 PCM WAV。`media/manifest.json` 记录文件与编码信息，`imports.json` 记录编辑器的实际导入结果。当前 Qt 的 WebP/TIFF 插件位于 `qt-addons/`，由同一版本的官方 Qt 扩展包提供。

## 重跑

在 VS x64 开发命令行下配置 Release 构建。Qt 路径按本机实际安装位置填写。

```powershell
cmake -S . -B stability-test/build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DCMAKE_POLICY_DEFAULT_CMP0141=NEW -DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded -DCMAKE_PREFIX_PATH=C:/Users/CMLim/.local/devtools/Qt/6.8.3/msvc2022_64
cmake --build stability-test/build-release --target lumi_stability --parallel 6
pwsh -NoProfile -File stability-test/Run-Stability.ps1
```

需要重新生成素材时运行 `python stability-test/generate_media.py`，随后给压测脚本加 `-Prepare` 重建工程。默认时长为 7200 秒，可用 `-Seconds 90` 做短时预跑。运行时显示原生编辑器窗口，并使用 Direct3D 11。操作由编辑器的控制器驱动，可以从窗口看到工程状态。测试期间保持窗口显示可让渲染持续运行。

## 日志

每次运行在 `runs/` 下创建一个目录。原始工程可以用编辑器手动打开。运行中的修改写入当次目录下的 `working.luma`，自动保存写入该目录的 `recovery/`。

| 文件 | 用途 |
| --- | --- |
| `metrics.csv` | 每约 5 秒记录工作集、进程私有内存、CPU 时间、窗口呈现次数、事件循环延迟和播放位置 |
| `edits.csv` | 每轮编辑、保存和回读的耗时与操作结果。最新版同时记录每轮最慢的单次编辑 |
| `summary.json` | 测试完成后写入实际运行时长、图形后端、峰值、文件回读结果和计数 |
| `process.json`、`exit.json` | 进程启动及结束状态 |
| `stderr.log` | Qt 和 FFmpeg 运行日志 |
| `window-*.png` | 测试窗口抓帧，用于核对实际渲染 |

摘要里的完成状态用于核对运行和文件回读。是否有明显卡顿，以时间采样、呈现次数和每轮操作耗时为准。该工程反复切换到有素材的片段，持续覆盖视频、音频和摄像机预览。

## 2026-12-03 结果

- `runs/endurance-release/` 按用户要求在约 22 分 37 秒时停止。共完成 104 轮编辑，保留工作工程和 18 份自动保存快照。最长事件循环延迟为 10.0 秒。该次运行未达到 2 小时。
- `runs/profile-before/` 和 `runs/fixed-interface/` 使用同一工程和随机种子对照。前者前三轮触发画布模型重置 9 次、轨道模型重置 7 次。后者四轮编辑中两个模型均无全量重置，最长事件循环延迟为 1.9 秒。每轮会连续执行多次编辑，单个动作的耗时另见 `edits.csv`。
- 原始界面和修复版的 Direct3D 11 遮罩羽化测试均在同一个像素断言失败。两份结果分别记录于 `matte-before-navigation-changes.txt` 和 `native-d3d11-regression.txt`。

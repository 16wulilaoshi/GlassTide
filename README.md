<p align="center">
  <a href="assets/GlassTide.png"><img src="docs/preview/mark.png" width="112" height="112" alt="璃汐的液态玻璃水滴，内侧卷起一弯白色潮浪"></a>
</p>

<h1 align="center">璃汐 GlassTide</h1>

<p align="center"><strong>简体中文</strong> / <a href="README.en.md">English</a></p>

<p align="center">
  <strong>Windows 11 液态玻璃控制中心</strong><br>
  鼠标在任务栏的网络或音量图标上停半秒，就能切歌、调亮度、打开常用应用。
</p>

<p align="center">
  <a href="https://github.com/16wulilaoshi/GlassTide/releases/download/v0.1.0/GlassTide-win-x64.zip"><strong>下载 v0.1.0 · Windows x64 免安装版 ↓</strong></a>　·　
  <a href="https://github.com/16wulilaoshi/GlassTide/releases/tag/v0.1.0">正式版说明</a>　·　
  <a href="#快速开始">快速开始</a>　·　
  <a href="#从源码构建">构建指南</a>
</p>

<p align="center">
  <img src="docs/preview/liquid-glass.gif" width="100%" alt="两枚玻璃按钮随鼠标拖动拉伸、断开，靠近时重新融合并回弹">
</p>

<p align="center">
  <sub>水滴融合 · 黏稠档慢放演示。两块玻璃连在一起时，按钮仍可单独点击。</sub>
</p>

## 界面一览

<p align="center">
  <a href="docs/preview/control-center.png"><img src="docs/preview/control-center.png" width="32%" alt="主面板：媒体、网络、亮度、音量与快捷按钮"></a>
  <a href="docs/preview/layout-editor.png"><img src="docs/preview/layout-editor.png" width="32%" alt="布局编辑：紧凑播放器、卡片缩放手柄及撤销按钮"></a>
  <a href="docs/preview/preferences.png"><img src="docs/preview/preferences.png" width="32%" alt="交互偏好：水滴融合、液态手感、悬停和收起延迟"></a>
</p>

<p align="center"><sub>从左到右：主面板　·　自由布局　·　交互偏好　｜　点击图片查看大图</sub></p>

想试试上面的动效？打开 **＋ → 偏好**，把液态手感切到 **黏稠**。沿着两张卡片的缝隙移动鼠标，或长按一张卡片，拖近另一张再慢慢拉开。

## 快速开始

1. 下载 [Windows 11 x64 免安装包](https://github.com/16wulilaoshi/GlassTide/releases/download/v0.1.0/GlassTide-win-x64.zip)，完整解压，保持 `Atrium.exe` 和 `locales` 在同一目录。本版本未进行代码签名，下载后可[核对 SHA-256](https://github.com/16wulilaoshi/GlassTide/releases/download/v0.1.0/SHA256SUMS.txt)。
2. 先退出旧版璃汐或其他 Atrium 实例，再双击 `Atrium.exe`。无需管理员权限或 Windhawk，不替换系统任务栏，不安装驱动、字体或系统服务。
3. 悬停或单击主屏任务栏的 **网络 / 音量** 图标打开面板。默认移出半秒后收起，从图标移向面板时不会误关。按 <kbd>Win</kbd> + <kbd>A</kbd> 仍可打开系统快速设置。
4. 若全屏遮挡或任务栏定制影响定位，可左键点击托盘的「璃汐 GlassTide · 控制中心」，或再次双击同一路径的程序。右键托盘图标选择「退出璃汐 GlassTide」。程序不会添加开机启动项，退出后可直接移除软件目录。

## 个性化

| 想做什么 | 如何操作 |
| :--- | :--- |
| 添加应用和控制 | **＋ → 应用 / 系统控制**，按名称或拼音首字母搜索。到「已添加」整理或移除。 |
| 调整布局 | **长按卡片或点铅笔**，拖动卡片换位，拉右下角手柄调整尺寸。「完成」保存，「取消」放弃本次编辑。 |
| 撤销与重做 | 编辑时使用顶部箭头或 <kbd>Ctrl</kbd> + <kbd>Z</kbd> / <kbd>Ctrl</kbd> + <kbd>Y</kbd>。也可用 <kbd>Ctrl</kbd> + <kbd>Shift</kbd> + <kbd>Z</kbd> 重做，单次编辑最多保留 32 步。 |
| 缩放整个面板 | 拖动左上角手柄、按住 <kbd>Ctrl</kbd> 滚动滚轮，或使用「＋」页顶部的缩放按钮。面板会自动适配工作区。 |
| 选择水滴手感 | **＋ → 偏好**，选择轻盈、自然或黏稠。可以只在拖动时触发，也可以关闭融合。 |
| 调整开合时机 | 悬停打开可选仅点击、0.3 秒、0.5 秒或 1 秒。移出收起可选立即、0.5 秒、1 秒或手动。恢复默认偏好不会重置应用、缩放或布局。 |

<details>
<summary>查看「添加控制」界面</summary>

<p align="center">
  <img src="docs/preview/add-controls.png" width="340" alt="添加控制：搜索系统功能、选择应用和管理已添加的项目">
</p>

</details>

## 兼容性和隐私

> **从旧版升级**：璃汐保留原来的启动文件名和数据目录。退出旧版后再解压新版，仍然双击 `Atrium.exe`，原有应用、布局、缩放和偏好无需迁移。

- 默认数据目录：`%LOCALAPPDATA%\Atrium-GlassCenter-Community`。不自带任何人的应用快捷方式或配置。不要公开本机数据目录、日志、转储或带有音乐和账号信息的截图。换机器请重新添加本机应用。
- 为识别网络与音量位置，程序会查询 Explorer 的辅助功能信息并处理这两个图标的鼠标操作。应用选择器会枚举本机应用和快捷方式。亮度、无线功能及音频控制取决于系统和硬件支持。
- 媒体优先使用 Windows 系统媒体会话。播放、切歌和定位以播放器实际提供的能力为准。不支持原生会话的网易云版本可能使用窗口标题、播放器音频电平、可见播放栏和本机当前队列元数据。获取封面可能通过 HTTPS 请求网易云图片服务器。
- 社区版不含微信数据库读取器、网易云进程内存计时器或喜欢列表读取器。无系统时间线且播放器已最小化或收进托盘时，进度与拖动可能不可用；恢复播放器窗口或使用原生会话可改善兼容性。不会用虚构进度替代实际时间。
- 固定为独立控制中心模式，不替换系统任务栏，不启用自动更新、通知监听或上游桌面组件。与其他 Atrium 实例共用单实例检查，不支持并行运行。

## 从源码构建

Windows 11 x64、Visual Studio 2022（使用 C++ 的桌面开发、MSVC v143）、CMake 3.25+、包含 fxc 的 Windows SDK。建议在 VS Developer PowerShell 中打开解压后的源码根目录，使用较短的本地目录。无需安装独立的上游设置端或 GoogleTest。

```powershell
.\build.ps1 -Test
.\build\Release\Atrium.exe
```

- 构建脚本默认生成 x64 Release；可通过 `-CMake` 指定 cmake.exe 的完整路径，`-BuildDir` 指定独立构建目录。找不到 fxc 时检查 Windows SDK 的安装及 WindowsSdkVerBinPath。工具链或源码位置变更后改用新的空构建目录。
- 不传 `-Test` 则只构建主程序。测试使用临时目录、合成图形和纯逻辑，不会切歌、调整系统音量或投递真实的鼠标点击。图形测试需可用的 D3D11 WARP / DirectComposition 环境。
- 编译结果中只分发 `Release/Atrium.exe`、`Release/locales/`、许可、来源说明和使用指南；不要打包整个 build、PDB 或本地数据。
- 测试独立目录示例：`& .\build\Release\Atrium.exe --development --data-dir (Join-Path $PWD 'local-data') --control-center`。退出相同路径的程序：`& .\build\Release\Atrium.exe --exit`。
- 不想用 PowerShell 脚本时，在上述开发终端执行：

```powershell
cmake -S native -B build -G "Visual Studio 17 2022" -A x64 -DATRIUM_DEVELOPMENT=ON -DATRIUM_BUILD_TESTS=OFF
cmake --build build --config Release --target atrium_core --parallel 2
```

## 水滴效果与测试

<details>
<summary>查看圆形按钮和长条组件的渲染对照、测试方法及源码位置</summary>

![圆形按钮和长条组件的独立、融合、拉开状态](docs/fusion.png)

上图是生产 HLSL 在合成背景上的离屏测试结果，不是用户桌面。上排为圆形、下排为长条，从左到右为独立、连接、分离。可用 `-Test` 在构建目录的 `neck-proof/` 重新生成彩色图和透明度图。

| 模块 | 位置（相对 native/） |
| --- | --- |
| 双卡接触、二阶阻尼弹簧、拉伸与脱离 | core/ui/deck_droplet.h |
| 液态表面、双曲线融合轮廓、文字装饰遮罩 | core/render/shaders/glass.hlsl、core/ui/deck_neck_mask.h |
| 自由布局与编辑历史 | core/ui/deck_grid.h、core/ui/deck_history.h、core/ui/deck_editor.cpp |
| 交互偏好、悬停边界 | core/ui/deck_preferences.h、core/ui/control_deck.cpp、core/shell/quick_button.cpp |
| 离屏图形回归、网格与交互测试 | tools/neck.cpp、core/deck_items_check.cpp、core/quick_button_check.cpp |
| 设备与媒体适配 | core/ui/deck_media.cpp、core/shell/deck_player.cpp |

演示使用弹簧和隐式曲面近似液滴，不是流体仿真。测试对比了 60、120、240 Hz 的时间步进响应，不代表每台设备都能达到相同帧率。

</details>

## 反馈与贡献

[提交问题](https://github.com/16wulilaoshi/GlassTide/issues/new)时请写明 Windows 版本、显示缩放与屏幕数量、任务栏是否自动隐藏、所选手感、复现步骤和预期结果。媒体问题请说明播放器名称、版本和窗口状态，无需提供个人歌曲或日志。提交界面改动前请执行 `-Test` 并检查不同 DPI、反向拖动与取消编辑。请勿提交本机数据、未授权资源或第三方凭据。

## 来源与许可

璃汐 GlassTide 是 [Atrium Desktop v3.3.0](https://github.com/wynter-yaxley/atrium-desktop/tree/3b4d6c652678f12058641a01b257fe44728778d1) 的独立社区分支，非上游官方发行版。代码及修改按 [MIT 许可](LICENSE) 提供，保留上游版权声明。详见 [来源说明](NOTICE.md)。

界面图由社区版原生绘制代码离屏渲染，使用示例背景、网络名称和媒体信息。动图用项目的水滴算法和玻璃着色器渲染，使用模拟拖动轨迹，以 0.55 倍速展示局部效果。

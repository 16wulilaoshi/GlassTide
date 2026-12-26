# GlassCenter · Windows 玻璃控制中心

为 Windows 11 x64 设计的独立控制中心，基于 Atrium Desktop v3.3.0 改造。保留系统任务栏，不需要 Windhawk，不安装驱动、字体或常驻系统服务。此分支不是上游官方发行版。

## 快速开始

1. 完整解压 Windows x64 包，保持 `Atrium.exe` 和 `locales` 同级。先退出其他正在运行的 Atrium，再双击 `Atrium.exe`，普通用户即可使用。此预览版未签名；也可自行从源码构建。
2. 鼠标放在主屏任务栏的网络或音量图标上约半秒，或左键单击。跨过图标到面板之间的空隙不会关闭。移出整个范围半秒后收起。点击面板外仍可关闭，Win+A 仍打开系统快速设置。
3. 任务栏按钮定位依赖 Windows UI Automation，受任务栏定制、系统版本及全屏遮挡影响。定位不成功时，左键点击托盘的「Atrium · 控制中心」，或重新双击同一路径的 EXE。
4. 退出：右键托盘图标，选退出。程序不添加开机启动项。不需要时退出后移除软件目录即可；如需保留自定义内容，请先备份下方数据目录。

## 个性化

- **融合手感**：让指针沿两个相邻圆形按钮间的缝隙滑动，或者在编辑模式里拖近再拉开两张卡片。每次仅连接一对玻璃，图标、文字和点击区域不合并。
- **＋ → 偏好**：可选「悬停和拖动 / 仅拖动 / 关闭」与「轻盈 / 自然 / 黏稠」。打开延迟可选仅点击、0.3 秒、0.5 秒、1 秒；收起可选立即、0.5 秒、1 秒或手动。手动指不因移出自动关闭。恢复偏好不重置应用、缩放或布局。
- **＋ → 系统控制 / 应用**：按名称或拼音首字母搜索；在「已添加」中整理或移除。布局、应用、缩放、交互偏好分别保存在本机。
- **长按或点击铅笔**进入布局编辑。拖动卡片、拉右下角手柄调整尺寸。用顶部箭头或 Ctrl+Z、Ctrl+Y、Ctrl+Shift+Z 撤销与重做，当前编辑会话最多保留 32 步。完成保存，取消放弃草稿。
- **面板缩放**：拖动左上角手柄、Ctrl+滚轮，或通过「＋」页顶部调节。过大时自动适配工作区。

## 兼容性和隐私

- 默认数据目录：`%LOCALAPPDATA%\Atrium-GlassCenter-Community`。不自带任何人的应用快捷方式或配置。不要公开本机数据目录、日志、转储或带有音乐和账号信息的截图。换机器请重新添加本机应用。
- 为识别网络与音量位置，程序会查询 Explorer 的辅助功能信息并处理这两个图标的鼠标操作。应用选择器会枚举本机应用和快捷方式。亮度、无线功能及音频控制取决于系统和硬件支持。
- 媒体优先使用 Windows 系统媒体会话。播放、切歌和定位以播放器实际提供的能力为准。不支持原生会话的网易云版本可能使用窗口标题、播放器音频电平、可见播放栏和本机当前队列元数据。获取封面可能通过 HTTPS 请求网易云图片服务器。
- 社区版不含微信数据库读取器、网易云进程内存计时器或喜欢列表读取器。无系统时间线且播放器已最小化或收进托盘时，进度与拖动可能不可用；恢复播放器窗口或使用原生会话可改善兼容性。不会用虚构进度替代实际时间。
- 固定为独立控制中心模式，不替换系统任务栏，不启用自动更新、通知监听或上游桌面组件。与其他 Atrium 实例共用单实例检查，不支持并行运行。

使用和再分发见同包的 [MIT 许可](LICENSE) 和 [来源说明](NOTICE.md)。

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

## 反馈与贡献

提交问题请写明 Windows 版本、显示缩放与屏幕数量、任务栏是否自动隐藏、所选手感、复现步骤和预期结果。媒体问题请说明播放器名称、版本和窗口状态，无需提供个人歌曲或日志。提交界面改动前请执行 `-Test` 并检查不同 DPI、反向拖动与取消编辑。请勿提交本机数据、未授权资源或第三方凭据。

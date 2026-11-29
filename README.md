# GlassDock

GlassDock 把 Windows 11 的原生任务栏收成一排悬浮图标，让壁纸的颜色透过 Dock，并在玻璃边缘产生折射。你也可以把液体玻璃用在开始菜单、搜索、文件资源管理器和桌面右键菜单上。

[下载 Windows x64 版](https://github.com/SoyBeanMilkx/GlassDockbar/releases) · [反馈问题](https://github.com/SoyBeanMilkx/GlassDockbar/issues)

![文件资源管理器的玻璃背景透出壁纸，屏幕底部是悬浮 Dock](docs/images/explorer.jpg)

## 快速开始

1. 在发布页下载 `GlassDockbar.exe`，放到一个可写、打算长期保留的文件夹。
2. 双击打开设置，在「效果与预览」中勾选想启用的区域，点击右下角的「启用效果」。
3. 关闭设置窗口后，效果会继续运行。再次打开程序，点击「应用更改」可以更新外观，点击「停用效果」可以恢复系统外观。

只需下载这一个 EXE。首次启用时，程序会把所需模块释放到同目录的 `lib/`，设置保存在旁边的 `GlassDockbar.ini`。想在每次登录时自动启用，可在「布局与行为 → 启动」打开「添加到 Windows 启动项」。

## 效果与实拍

| 开始菜单与搜索 | 桌面右键菜单 |
| --- | --- |
| [![壁纸透过开始菜单的固定应用区](docs/images/start.jpg)](docs/images/start.jpg) | [![经典样式的桌面右键菜单及玻璃边缘](docs/images/desktop-menu.jpg)](docs/images/desktop-menu.jpg) |
| 点击开始菜单的搜索框，搜索页也会沿用玻璃背景。 | 玻璃仅用于桌面主菜单和子菜单，支持 Windows 11 默认样式和经典样式。 |

从任务栏展开隐藏图标、调节音量或查看日历时，也能看到对应面板的效果。[系统托盘](docs/images/tray.jpg) · [快捷设置](docs/images/quick-settings.jpg) · [通知与日历](docs/images/notifications.jpg)

## 调整外观

- **玻璃材质**　在「效果与预览」中选择要调整的组件，可以单独设置背景模糊、折射强度、色散和高光。想给玻璃染色，先关闭「自动跟随颜色」，再选择遮罩颜色或输入 `#RRGGBB`，并调节「颜色遮罩浓度」。[效果与预览截图](docs/images/settings-effects.jpg)
- **Dock 布局**　在「布局与行为」中调整高度、圆角和距屏幕底边的距离。宽度设为 `0` 时随内容自动调整。这里也可以选择窗口最大化时是否为 Dock 留出空间。[布局与行为截图](docs/images/settings-layout.jpg)

调整后点击「应用更改」即可在桌面看到效果。「仅保存」会把参数写入配置文件，供下次启用时使用。

## 兼容性与问题反馈

GlassDock 面向 **Windows 11 x64**。不同 Windows 内部版本的任务栏布局和系统面板可能有差异。如果某个区域显示异常，或启用、停用失败，可以导出诊断包帮助定位。

1. 打开「关于 → 问题诊断」，点击「详细记录 5 分钟」。[诊断入口截图](docs/images/settings-about.jpg)
2. 重现一次问题，然后点击「导出诊断包」。生成的 ZIP 位于程序目录的 `reports/`，可以先在本机检查内容。
3. 提交反馈时，附上 ZIP、触发问题的步骤，以及运行 `winver` 看到的 Windows 版本和内部版本号。显示异常时也可以附上截图。[提交 Issue](https://github.com/SoyBeanMilkx/GlassDockbar/issues)

## 从源码构建

以下命令使用 CMake 3.24 或更新版本、Ninja 和支持 C++20 的 x64 MinGW-w64 工具链。在 Windows 上将工具链的 `bin` 目录加入 `PATH`，从仓库根目录构建。

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target GlassDockbar
```

发布文件为 `build/dist/GlassDockbar.exe`。程序使用的第三方组件许可可在「关于 → 开源许可」中查看。

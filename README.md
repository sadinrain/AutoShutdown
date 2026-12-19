# AutoShutdown · 定时关机

轻量的 Windows 原生定时关机工具，使用 C++、Win32 和 GDI+ 构建。

[下载最新版 AutoShutdown.exe](https://github.com/sadinrain/AutoShutdown/releases/latest/download/AutoShutdown.exe) · [查看所有版本](https://github.com/sadinrain/AutoShutdown/releases)

![模拟模式界面](preview.png)

下载后双击 AutoShutdown.exe，无需安装。点击时、分、秒输入数字，或滚轮调整。选择操作并核对预计执行时间后，点击“开始定时”。

任务运行时关闭窗口会收起至托盘。右键托盘图标可延长、取消或退出。强制关闭默认禁用，开启后可能丢失未保存的工作。休眠和睡眠取决于电脑支持情况。

每日任务仅在程序持续运行时重复。退出或重启后需重新开始，登录自启动只负责打开程序。程序不会唤醒睡眠中的电脑。唤醒时若任务已过期或剩余不足一分钟，会留出一分钟提醒。配置保存在 %LOCALAPPDATA%\XYTimerShutdown.ini。

## 开发与测试

构建脚本会生成 release/定时关机.exe。发布新版本时，将该文件以 AutoShutdown.exe 为附件名上传到 GitHub Releases，确保最新版下载链接持续有效。

使用 LLVM-MinGW 20241217 MSVCRT 版，放在项目下的 llvm-mingw 开头的目录或加入 PATH。目标为 Windows 7 SP1 及以上的 x86 桌面应用。未在 Win7 实机测试。

在项目目录用 PowerShell 运行

    .\build.ps1
    .\release\定时关机.exe /demo

模拟模式不会执行电源操作。自动测试命令如下，退出码 0 表示通过，会在当前目录生成 preview.png。

    (Start-Process -FilePath .\release\定时关机.exe -ArgumentList /selftest -Wait -PassThru -WindowStyle Hidden).ExitCode

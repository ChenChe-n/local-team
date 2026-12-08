# CFS

## 构建与运行（Windows）

需要 CMake 3.25+、Visual Studio C++ 工具链、Ninja 和支持当前 `builtin-baseline` 的 vcpkg。打开 **Developer PowerShell for Visual Studio**，设置 `VCPKG_ROOT` 后执行：

```powershell
$env:VCPKG_ROOT = "<vcpkg 安装目录>"
cmake --preset windows-msvc
cmake --build --preset windows-msvc-debug
.\build\cmake\cfs.exe
```

vcpkg 根据 `vcpkg.json` 安装 Qt 6.12、FFmpeg、Asio、OpenSSL 和 SQLite 3.54.1+。配置数据库位于用户本地数据目录。构建后会复制 Windows 平台插件。

主窗口使用可伸缩布局，内容区保留为空白。左下角齿轮按钮用于展开固定宽度的设置面板；面板分类可横向滚动，设置内容可纵向滚动。常规页显示缓存路径和版本，其余页面为功能占位。

局域网聊天、好友、记忆链接和视频共享的模块边界与协议见 [architecture.md](architecture.md)。

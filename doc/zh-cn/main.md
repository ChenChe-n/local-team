# Local Team

## 构建与运行（Windows）

Windows 使用 MSVC `cl`，不使用 MinGW。需要 Visual Studio 2026 C++ 工具链、CMake 4.2+ 和 vcpkg。Windows preset 使用 Visual Studio 18 2026 生成器。`VCPKG_ROOT` 必须指向带 Git 元数据的 vcpkg 源码检出目录；仅包含可执行文件的 Scoop 安装包无法解析 `builtin-baseline`。设置 `VCPKG_ROOT` 后执行：

```powershell
$env:VCPKG_ROOT = "<vcpkg Git 检出目录>"
& "$env:VCPKG_ROOT\bootstrap-vcpkg.bat"
cmake --preset windows-msvc
cmake --build --preset windows-msvc-debug
.\build\windows-msvc\Debug\local-team.exe
```

Linux 使用 GCC，macOS 使用 Clang；分别运行 `linux-gcc` 或 `macos-clang` preset。vcpkg 根据 `vcpkg.json` 安装 Qt 6.12、FFmpeg、Asio、OpenSSL 和 SQLite 3.54.1+。无参数启动使用 `main` 账号；可用 `-u <用户名>` 或 `-user <用户名>` 选择账号。数据库、缓存、头像和背景图片分别保存在本地数据目录下的同名账号文件夹中。构建后会复制 Windows 平台插件。

应用名、可执行文件和本机数据目录统一使用 Local Team。主窗口使用可伸缩布局，内容区保留为空白；左下角齿轮按钮悬浮在内容上方。设置面板覆盖左侧全高区域，分类位于侧栏，页面可滚动。常规页显示缓存路径和版本；外观页提供 7 种主题预设、自定义主题、菜单透明度和背景图片导入；颜色编辑仅在自定义主题下显示。无自定义图片时显示柔和主题渐变。设置面板在应用内保持高不透明度以维持文字对比度。其余页面为功能占位。

外观设置规范见 [appearance.md](appearance.md)。局域网聊天、好友、记忆链接和视频共享的模块边界与协议见 [architecture.md](architecture.md)。

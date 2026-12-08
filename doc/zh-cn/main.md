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

主窗口使用可伸缩布局，内容区保留为空白。左下角齿轮按钮悬浮在内容上方；设置面板覆盖左侧全高区域，面板分类位于侧栏，设置内容可滚动。常规页显示缓存路径和版本；外观页提供浅色、深色、午夜蓝和森林绿预设，可分别调整背景、表面、强调色、文字颜色和菜单透明度，并保存到本机配置。Windows 优先使用 Acrylic 磨砂材质；系统不支持时回退到半透明背景。其余页面为功能占位。

局域网聊天、好友、记忆链接和视频共享的模块边界与协议见 [architecture.md](architecture.md)。

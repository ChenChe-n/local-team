# CFS

## 构建与运行（Windows）

需要 CMake 3.25+、Visual Studio C++ 工具链、Ninja 和 vcpkg。打开 **Developer PowerShell for Visual Studio**，设置 `VCPKG_ROOT` 后执行：

```powershell
$env:VCPKG_ROOT = "<vcpkg 安装目录>"
cmake --preset windows-msvc
cmake --build --preset windows-msvc-debug
.\build\cmake\cfs.exe
```

vcpkg 根据 `vcpkg.json` 安装 Qt Widgets。构建后会复制 Windows 平台插件；窗口目前为空白。

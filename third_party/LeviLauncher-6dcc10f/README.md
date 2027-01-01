# 第三方软件声明

## LeviLauncher / msixvc-native

ACL 在 Windows 版中内嵌了用于在启动器内解包与安装 GDK 版 Minecraft 基岩版的辅助程序 `msixvc-native.exe`（释放到 `<数据根目录>/ACL/bin/msixvc-native.exe`）。

- 来源项目：LeviLauncher（https://github.com/LiteLDev/LeviLauncher）
- 固定提交：`6dcc10f76d987435e935dd7def0840ae46b7eeda`
- 涉及目录：`cmd/msixvc-native` 及其依赖的 `internal/nativeinstall`、`internal/xbox`、`internal/xbox/winrt`、`internal/apppath`、`internal/fsx`、`internal/httpx`、`internal/processinfo`
- 许可证：GNU General Public License v3.0（全文见 `third_party/LeviLauncher-6dcc10f/COPYING`）
- 修改情况：在 `cmd/msixvc-native` 中新增 `-signin` 子命令与 `signin_windows.go`（通过可见 Win32 窗口打开微软账号选择面板并把选中的账号写入 `<cache>/wam-account.dpapi`，窗口关闭可取消），并在 `main_windows.go` 注册该参数；其余依赖源码未改动，使用 Go 工具链针对 Windows amd64 交叉编译。
- 对应源码：随源码包附带于 `third_party/LeviLauncher-6dcc10f/`，也可从上述仓库的该提交获取。

该程序遵循 GPL-3.0 分发；ACL 自身代码不受其许可证影响。

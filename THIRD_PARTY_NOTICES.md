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

## 第三方依赖

以下依赖通过锁定版本获取，不随仓库直接分发完整源码。构建时请遵守各自的许可证。

| 组件 | 版本 | 许可证 | 项目地址 |
| --- | --- | --- | --- |
| nlohmann/json | 3.11.3 | MIT | https://github.com/nlohmann/json |
| GoogleTest | 1.14.0 | BSD-3-Clause | https://github.com/google/googletest |
| Tauri | 2.x | Apache-2.0 / MIT | https://github.com/tauri-apps/tauri |
| wry | 0.x | Apache-2.0 / MIT | https://github.com/tauri-apps/wry |
| tao | 0.x | Apache-2.0 | https://github.com/tauri-apps/tao |
| Vue | 3.5.x | MIT | https://github.com/vuejs/core |
| Vite | 8.x | MIT | https://github.com/vitejs/vite |
| TypeScript | 5.9.x | Apache-2.0 | https://github.com/microsoft/TypeScript |
| pnpm | 11.x | MIT | https://github.com/pnpm/pnpm |
| pinyin-pro | 3.26.x | MIT | https://github.com/zh-lx/pinyin-pro |
| @tauri-apps/api | 2.13.x | Apache-2.0 / MIT | https://github.com/tauri-apps/tauri |
| Playwright | 1.66.x | Apache-2.0 | https://github.com/microsoft/playwright |

Rust 依赖的完整清单与版本见 `shared/shell/src-tauri/Cargo.lock`，前端依赖的完整清单与版本见 `shared/ui/pnpm-lock.yaml`。

## Fluent UI System Icons

`shared/assets/icons/fluent/` 中的 SVG 图标来自 Microsoft Fluent UI System Icons。

- 版权：Microsoft Corporation
- 许可证：MIT
- 项目地址：https://github.com/microsoft/fluentui-system-icons

## Minecraft 素材

`shared/assets/skins/`、`shared/assets/capes/`、`shared/assets/logos/` 等目录中的 Minecraft 游戏皮肤、披风和版本标志用于界面展示与启动器互操作。Minecraft 名称、标志及相关素材归 Mojang Synergies AB / Microsoft 所有，不适用本项目的 MIT 许可证。

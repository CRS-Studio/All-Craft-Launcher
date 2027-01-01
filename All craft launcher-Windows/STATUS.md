# All craft launcher-Windows

Status: 共享核心测试在 Linux 53/53 通过，Windows 启动器已用最新代码交叉编译为独立 exe 与 `WebView2Loader.dll`；Wine 测试、NSIS / MSI 安装包与真实 Windows GUI 验收待本机执行。

Windows 使用独立的 `src/bedrock_backend_windows.cpp` 与 `runtime-manifest.json`，基岩版走原生 GDK，不下载兼容层。

## 基岩版路线

- 运行方式：Windows 原生 GDK，无需兼容层；安装包由启动器从微软官方 CDN 直接下载，不跳转 Microsoft Store。
- 版本流程：先登录左上角微软正版账号，在下载页选择基岩版版本，启动器按 `GdkLinks` 官方直链清单多镜像测速并断点续传，把 `.msixvc` 安装到 ACL 版本目录并选中。
- 账号要求：仅支持微软正版账号，不提供离线启动；未登录时启动按钮拦截并引导到左上角账号面板。
- 平台要求：64 位 Windows（x86_64 / arm64）。
- 原生分支的 `runtimeAutoUpdate` 在 Windows 上不发起兼容层网络请求。

## 跨平台实现

- 核心路径统一经 UTF-8 与宽字符互转，中文目录、世界备份、日志与 Java 路径不再受系统代码页影响。
- 外部命令统一走 `cmd.exe /D /S /C` 并隐藏窗口；Java 进程启动、进程树结束、服务端日志重定向均使用 Win32 API。
- Tauri 命令把阻塞核心调用放入后台线程，OAuth 本地回调同时监听 IPv4 与 IPv6 回环地址。
- 前端统一安装路径，兼容层目录不再出现重复的 `ACL/ACL`。

## 构建与打包

1. 首次运行 `scripts\bootstrap-deps.ps1 -DepsRoot D:\works\yilai` 准备 MinGW、CMake、Ninja、Rust、Node 与 pnpm。
2. 运行 `scripts\package-release.ps1 -DepsRoot D:\works\yilai`：
   - 构建并测试 `shared/core/build/windows-native/libacl_core.a`
   - 以 GNU target 编译 Tauri 壳，静态链接 `libstdc++.a`、`libwinpthread.a`、`libgcc_eh.a`
   - 复制 `WebView2Loader.dll` 并拦截动态 MinGW 运行库依赖
   - 生成 NSIS 与 MSI 安装包、`RELEASE-INFO.txt`、`SHA256SUMS.txt` 和 `windows-x64_dist.zip` 到 `dist\`
3. 在 Windows 真机安装后检查：启动窗口、Java 版启动、微软账号登录、基岩版直装、联机大厅、皮肤库与日志目录。

## 当前环境状态

- 已安装 `g++-mingw-w64-x86-64-posix`，`shared/core/build/windows/libacl_core.a` 与测试 exe 交叉编译通过。
- 最新交叉编译产物：`shared/shell/src-tauri/target/x86_64-pc-windows-gnu/release/all-craft-launcher.exe`（28,412,507 字节，SHA-256 `1e3857637d17292080aa9a7c7e0f3435ab2c710488195770dbe7c5b3531158a3`）与同目录 `WebView2Loader.dll`（160,880 字节，SHA-256 `86545b66cdb0603bc26b626fb9ad610cb6e71f28d468f5ea66df23b03dda96d5`）。
- 启动优化同步：核心探测独立 ABI、Tauri 异步命令不占核心锁、前端懒加载分包与系统字体栈已进入 Windows 构建；首屏 CSS 369.93→56.7 kB、入口 JS 483.74→265 kB。
- 离线启动计数配置与正版提醒、更多页第三方声明、解释性文案清理、皮肤库无锁并行缩略图加载已同步；Linux 核心 54/54、前端 Playwright 46/46 通过，Linux round12 实机截图验收完成。
- `objdump -p` 确认导入表仅包含系统 DLL 与 `WebView2Loader.dll`，无 `libstdc++`、`libgcc`、`winpthread` 动态依赖。
- Windows 核心与测试程序已用 MinGW 交叉编译通过；Wine 运行待本机复验。
- Linux 核心 54/54、前端 Playwright 46/46 通过；Linux 发布包已实机启动并截图验收。
- `package-release.ps1` 尚未在真实 Windows PowerShell 中执行，NSIS/MSI 打包结果与 WebView2 界面需在本机验收；浏览器预览或 Wine 不视为 Windows 实机验收。
- round13 已同步工具诊断按需触发与开服面板选择竞态修复；核心 54/54、前端 Playwright 46/46、无注释检查通过。
- round14 已同步皮肤库内存缓存、缩略图渲染优化、工具页延迟加载与自动 Java 检测；核心 54/54、前端 Playwright 46/46、无注释检查通过。
- round15 皮肤库 3D 预览改用 Canvas 软件三维渲染，跨平台表现一致，透视立体视角恢复并保持拖动旋转、正背面与披风显示。

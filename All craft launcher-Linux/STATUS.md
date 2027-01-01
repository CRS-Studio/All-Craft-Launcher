# All craft launcher-Linux

Status: Tauri release 与 Java 版启动已在 Linux 实机验证；基岩兼容层窗口验收待完成。

实机验收（2026-12-21，Ubuntu 22.04 / X11 / llvmpipe）：

- 共享核心 54/54 测试通过，前端 Playwright E2E 45/45 通过。
- 启动速度优化：联网探测拆为独立 C ABI `acl_network_probe`，Rust `network_status` 不再占用核心互斥锁；前端初始化并行读取本地状态且不等待网络探测，非首屏页面异步分包加载；移除内置中文字体包改用系统 CJK 字体。
- 离线启动统计：成功离线启动 Java 版后累计 `offlineLaunchCount`，第 5、10 次及 20 的倍数次弹出正版提醒，20 次起提供“不再提醒”并持久化 `offlineLaunchPromptMuted`；弹窗按钮“无视 / 去看看”，后者打开 Minecraft 官方商店页面。真实启动第 5、20 次验证并截图：`../artifacts/linux-real/round11/offline-reminder.png`、`../artifacts/linux-real/round11/offline-reminder-20.png`。
- 更多页底部固定声明：“All craft launcher（ACL）是第三方启动器，与 Microsoft 和 Mojang 无关。”实机截图：`../artifacts/linux-real/round11/more-disclaimer.png`。
- 最新发布版实机验证首页正常、联网探测后台运行不阻塞启动；截取早期窗口与首页：`../artifacts/linux-real/round10/startup-early.png`、`../artifacts/linux-real/round10/home.png`。上一轮皮肤库验收截图：`../artifacts/linux-real/round9/skin-hd-preview.png`、`../artifacts/linux-real/round9/skin-filter-hd.png`。
- 启动器从空数据目录完成 Minecraft Java 26.4.1 下载安装（584.9 MB），自动下载 Java 25 运行时（java-runtime-epsilon），以离线名 Player 启动并进入单人世界，行走、跳跃、背包正常。
- 完整录屏：`../artifacts/linux-real/all-craft-launcher-linux-real-run.mp4`（1600×900 / 20 fps / 8 分 33 秒）。
- 最新发布版启动截图：`../artifacts/linux-real/latest/linux-release-home.png`。

Linux 使用独立的 `src/bedrock_backend_linux.cpp` 与 `runtime-manifest.json`，共享核心和界面仍位于 `../shared`。

基岩版路线：

- 运行方式：BedrockOnLinux 3.0.2（WineGDK / Xodus / umu，MIT）。
- 首次安装：在下载页弹出确认窗口，展示来源、许可证、下载大小与环境检查；确认后下载 AppImage 到 `ACL/cache/runtimes`，校验 SHA-256，再原子安装到 `ACL/runtimes/linux-x86_64/bedrock-on-linux-3.0.2`。
- 隔离配置：生成 `acl-bedrock-launch.sh`，设置 `BOL_HOME=<install>/data` 与 `APPIMAGE_EXTRACT_AND_RUN=1`，不修改系统 Wine。
- 启动：首次启动需登录微软正版账号；启动器调用隔离脚本，由 BedrockOnLinux 打开独立 Minecraft 窗口并下载当前版本游戏文件。
- 环境要求：x86_64 Linux、Vulkan 运行库、至少 8 GB 可用空间；不满足时在界面列出具体阻塞项。
- 自动更新：启动器读取 BedrockOnLinux 的 GitHub Releases 发布源，忽略 nightly 等非语义化标签，按版本号选择带 x86_64 AppImage 的最新正式发布；解析 SHA-256、获取精确字节数后原子写入 `ACL/runtime-latest.json`（缓存 1 小时）。已安装旧版时，应用启动后台检查以及每次启动游戏前都会自动下载校验并原子切换；新目录启用失败会恢复旧安装目录与旧启动脚本，成功后清理旧版本目录。校验失败时保留旧版本，界面显示失败原因与重试入口。
- 构建：`./scripts/build-core.sh`。
- 打包：`./scripts/package-release.sh`，调用平台核心构建与前端构建，生成 deb、AppImage、规范命名副本和 `SHA256SUMS.txt`。

## 当前发布产物

目录：`release/linux-x64/`

- `all-craft-launcher`（20,172,936 字节，SHA-256 `3659a31269ec244c537168bab33ad6bedfa7c63335b8e15bf97fc10355810644`）
- `all-craft-launcher_0.1.0_amd64.deb`（8,289,688 字节，SHA-256 `68113573d4f939df94804852318cdec630d3da9ba7f5268f4766c59d48e75ab5`）
- `all-craft-launcher_0.1.0_amd64.AppImage`（86,489,592 字节，SHA-256 `5695a0aacd96d78d36eb55d928703fe544849fed5f22684ac321ef8756ed9265`）
- `SHA256SUMS.txt`

## 当前环境状态

- 已加入 Linux 打包脚本、核心构建脚本的 Ninja 回退与 Vulkan 运行库探测回退（ldconfig 不存在时检查常见库路径）。
- 含最新 UTF-8 路径、进程启动与兼容层修复的 Linux 发布产物已重建，并在 X11 桌面真实启动截图。
- 真实 BedrockOnLinux 窗口启动与 Vulkan 实际渲染仍需要在带桌面环境的 Linux 设备上验收。

## 本轮（round12）
- 清理设置、下载、个性化、更多、好友、皮肤库、账户、联机/开服与兼容层弹窗的解释性副文案，保留离线启动提醒、第三方声明与退出登录警告。
- 皮肤库缩略图改为无锁核心 ABI 并行拉取（10 并发），实机首屏缩略图正常显示；未登录账户页居中单卡片布局；更多页移除陶瓦副标题。
- 验证：核心 54/54、前端 Playwright 46/46、无注释检查通过；Linux 发布版实机截图位于 `artifacts/linux-real/round12/`。
- round13 修复：工具诊断页不再切入即自动全量校验阻塞核心，改为点击“开始诊断”按需执行；开服面板监听版本列表加载后自动选中实例，消除已高亮但配置区显示“未选择版本”的竞态。
- round14 优化：皮肤库新增列表快照、缩略图与 3D 贴图内存缓存，回访 0.45 秒内直接显示完整列表和已加载缩略图；移除缩略图逐张触发的响应式重渲染；工具页数据延迟到切页时加载，并自动静默检测 Java 运行时；缩短页面过渡减少切页空白。
- round15 修复：皮肤库 3D 预览从易在软件渲染环境被拍平的 CSS 3D 方块改为 Canvas 2D 软件三维投影渲染，恢复带透视、侧面明暗与落影的立体视角，支持拖动 360° 旋转、正背面切换与披风渲染。

# All craft launcher-MacOS

Status: compatibility backend implemented, packaging scripts added; device acceptance pending.

macOS 使用独立的 `src/bedrock_backend_macos.cpp` 与 `runtime-manifest.json`，共享核心和界面仍位于 `../shared`。

基岩版路线：

- 运行方式：LeviLauncher 1.2.0-beta.7（MetalSharp Wine / Rosetta 2，GPL-3.0-only）。
- 首次安装：在下载页弹出确认窗口，展示来源、许可证、下载大小与环境检查；确认后下载 DMG 到 `ACL/cache/runtimes`，校验 SHA-256，再通过 `hdiutil` 只读挂载、优先用 `ditto` 复制 `.app` 到临时目录并原子移动到 `ACL/runtimes/macos-arm64/levilauncher-1.2.0-beta.7`；`ditto` 失败时回退递归复制。
- 隔离配置：生成 `acl-bedrock-launch.command`，把 `HOME`、`APPDATA`、`LOCALAPPDATA` 指向安装目录下的 `data`，不修改系统级 Wine 或其他启动器。
- 启动：首次启动需登录微软正版账号；启动器调用 `LeviLauncher launch --json`，由 MetalSharp Wine 打开 Minecraft 窗口并下载当前版本游戏文件。
- 环境要求：Apple 芯片 arm64、macOS 15 或更高版本、Rosetta 2、至少 8 GB 可用空间；Intel Mac 会明确提示不支持该路线。
- 自动更新：启动器读取 LeviLauncher 的 GitHub Releases 发布源，跳过没有 macOS arm64 DMG 的标签（不依赖可能指向旧版本的 releases/latest 重定向），按语义化版本选择最新匹配发布；写入 `ACL/runtime-latest.json`（缓存 1 小时）。已安装旧版时自动下载校验 DMG、隔离挂载并原子切换目录；新目录或启动脚本启用失败会恢复旧目录与旧脚本，成功后清理旧版本，失败时保留旧版并显示重试。
- 构建：`./scripts/build-core.sh`（必须在 macOS 上运行），Ninja 不可用时回退 Unix Makefiles，依赖默认在 `$HOME/opt/acl-yilai`，支持 `$ACL_DEPS_ROOT` 覆盖。
- 打包：`./scripts/package-release.sh`，必须满足 Darwin；arm64 用 `aarch64-apple-darwin`，Intel 用 `x86_64-apple-darwin` 并提示基岩兼容层仅 arm64；默认 ad-hoc 签名，可用 `APPLE_SIGNING_IDENTITY` 覆盖。输出 `.app`、DMG、`.app.zip` 与 `SHA256SUMS.txt`。

当前 Linux 环境已通过 macOS 计划纯函数、DMG 清单、发布资产解析与筛选、自动更新状态机、校验逻辑、隔离启动脚本与前端流程的单测/预览测试；共享核心在 Linux 50/50、Wine 下 36/36 通过。DMG 真实挂载、Gatekeeper 安全提示、MetalSharp Wine 窗口渲染以及 `build-core.sh` / `package-release.sh` 均尚未在 Apple 芯片 Mac 上实测。
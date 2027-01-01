# All Craft Launcher

All Craft Launcher（ACL）是一个 Minecraft 桌面启动器，支持 Java 版与基岩版的版本管理、安装、启动和资源下载。项目由 C++20 核心、Vue 3 界面和 Tauri 2 外壳组成，支持 Windows、Linux 与 macOS。

## 开源范围

本仓库包含启动器主体功能：

- Java 版版本目录、安装、校验、修复、启动与 Java 运行时管理
- 基岩版版本目录、下载安装、启动与兼容层管理
- 微软正版登录与离线启动
- 皮肤库、本地披风、头像与个性化设置
- 模组、整合包、光影、材质、世界与数据包管理
- Modrinth、CurseForge 等公开资源检索与下载
- 多语言界面与本地配置

以下功能不在开源范围内：

- 联机大厅、房间与好友系统
- 独立开服与服务器管理

在开源版中点击“联机”会显示“联机服务未开源”，对应的核心接口返回 `NOT_OPEN_SOURCE`。仓库不包含私有 API 地址、密钥或服务端实现。开源版更新检查不会连接私有更新服务，请前往 GitHub 仓库的 Releases 页面获取新版本。

## 目录结构

```text
All craft launcher-Windows/   Windows 平台源码与资源
All craft launcher-Linux/     Linux 平台源码与资源
All craft launcher-MacOS/     macOS 平台源码与资源
cmake/                        CMake 工具链文件
contracts/                    C ABI 接口契约
scripts/                      依赖安装、构建与打包脚本
shared/core/                  C++20 核心库
shared/ui/                    Vue 3 前端
shared/shell/                 Tauri 2 桌面外壳
shared/assets/                界面图标、Logo 与游戏外观资源
third_party/                  第三方源码与许可证
```

## 从源码构建

### 准备依赖

需要安装：

- CMake 3.22 或更高版本
- 支持 C++20 的编译器
- Ninja
- Node.js 22
- pnpm 11.7.0
- Rust stable 工具链
- 对应平台的 Tauri 2 系统依赖

Linux 可以先安装 C++ 依赖：

```bash
bash scripts/setup-deps-linux.sh
```

依赖默认安装在 `$HOME/opt/acl-yilai`，可以通过 `ACL_DEPS_ROOT` 指定其他目录。

### 构建核心

Linux：

```bash
cmake -S shared/core -B shared/core/build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build shared/core/build/linux -j$(nproc)
ctest --test-dir shared/core/build/linux --output-on-failure
```

Windows：

先在 Git Bash 或 MSYS2 中运行 `bash scripts/setup-deps-linux.sh`，然后在 PowerShell 中执行：

```powershell
$env:ACL_DEPS_ROOT = "$HOME\opt\acl-yilai"
cmake -S shared/core -B shared/core/build/windows -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build shared/core/build/windows --config Release
```

macOS：

```bash
cmake -S shared/core -B shared/core/build/macos -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build shared/core/build/macos -j$(sysctl -n hw.ncpu)
```

### 构建前端

```bash
pnpm --dir shared/ui install --frozen-lockfile
pnpm --dir shared/ui build
```

### 构建桌面外壳

Linux：

```bash
export ACL_CORE_LIB_DIR="$PWD/shared/core/build/linux"
export ACL_DEPS_ROOT="$HOME/opt/acl-yilai"
pnpm --dir shared/ui install --frozen-lockfile
pnpm --dir shared/shell install --frozen-lockfile
cargo build --manifest-path shared/shell/src-tauri/Cargo.toml --release --features custom-protocol
```

Windows 与 macOS 使用相同的 Cargo 构建命令，将 `ACL_CORE_LIB_DIR` 指向对应平台的核心构建目录即可。

## 许可证

本项目以 MIT 许可证开源，完整条款见 [LICENSE](LICENSE)。

项目内嵌或依赖的第三方组件、图标和资源，其许可证与版权信息见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

Minecraft 名称、标志及相关游戏素材归 Mojang Synergies AB / Microsoft 所有。本项目与 Mojang 或 Microsoft 没有隶属、赞助或官方关联。

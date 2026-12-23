# Adventurers

一款以五人小队、技能专精和战术编排为核心的自动战斗游戏。英雄的名字来自群友，保留原有的玩梗风格。目标平台为 Windows，日常开发也支持 Linux。

**当前版本是可交互的加点原型。** 窗口展示王者铜的五个技能槽，左键点击 `+` / `-` 分配或退还技能点，`R` 或 Reset 清空，`Esc` 退出。每个技能最多加两点，总计三点。暂用 raylib 内置英文字体和程序绘制的像素头盔。关闭后不保存，尚无战斗模拟或正式美术。

![Linux 实机加点面板](docs/preview.png)

## 构建

使用支持 C++23 的编译器、CMake 3.24+ 和 Ninja。首次配置客户端会从 GitHub 下载并校验 raylib 6.2。离线时可传入 `-DFETCHCONTENT_SOURCE_DIR_RAYLIB=本地源码绝对路径`。

### Linux

Ubuntu 24.04 的 X11 构建依赖可用以下命令安装。当前工作区已在 build 下准备好依赖并完成构建，可直接运行最后一条命令（需图形会话）。

```sh
sudo apt install build-essential cmake ninja-build libgl-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/linux
ctest --test-dir build/linux --output-on-failure
./build/linux/adventurers
```

### Windows

在装有 MSVC、Windows SDK、CMake 和 Ninja 的 x64 开发者 PowerShell 中运行。以下为预期流程，原生 Windows 尚待验证。

```powershell
cmake -S . -B build/native -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/native
ctest --test-dir build/native --output-on-failure
.\build\native\adventurers.exe
```

在 Linux 上使用 MinGW-w64 生成 Windows x64 程序：

```sh
cmake -S . -B build/win -G Ninja -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ \
  -DCMAKE_EXE_LINKER_FLAGS=-static -DCMAKE_BUILD_TYPE=Release
cmake --build build/win
```

### 仅测试核心

无需显示器、raylib 或网络。

```sh
cmake -S . -B build/core -G Ninja -DADVENTURERS_CLIENT=OFF
cmake --build build/core
ctest --test-dir build/core --output-on-failure
```

## 项目地图

| 目录 | 职责 |
| --- | --- |
| [core](core) | 纯 C++ 规则，目前只有技能点 |
| [client](client) | raylib 窗口、输入和绘制 |
| [tests](tests) | 无窗口规则测试 |
| [docs/design.md](docs/design.md) | 构筑、行动调度、战术信息与待定问题 |
| [docs/heroes.md](docs/heroes.md) | 旧版英雄、策略和数值差异 |
| [docs/engineering.md](docs/engineering.md) | 模块边界、表现层、验证顺序与旧档索引 |

旧项目保存在标签 `legacy/adventurers1`（提交 `c29b2f8`）。用 `git worktree add --detach ../Adventurers1-legacy legacy/adventurers1` 可在旁边查阅旧源码和设计图，不影响当前工作树。

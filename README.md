# Adventurers

一款以五人小队、技能专精和战术编排为核心的自动战斗游戏。英雄的名字来自群友，保留原有的玩梗风格。目标平台为 Windows，日常开发也支持 Linux。

**当前版本是静态战场预览。** 仅使用古桥遗迹与三名英雄的独立贴图，我方待机时侧身向右、露出脸部，敌方默认统一朝左下。HP、MP、AP 是等宽轨道上的示例值。尚未模拟战斗、播放动作或改变正式 5v5 设计。

![Linux 实机战场预览](docs/field-preview.png)

| 按键 | 操作 |
| --- | --- |
| 1 / 2 / 3 | 单独查看王者铜、冰棍、阳光加冰 |
| 4 / 0 | 空地图 / 返回队伍 |
| 空格（按住） | 两名冰棍互相施法，松开回到待机 |
| F（按住） | 全队切回原侧身图和水平镜像，松开恢复当前模式。可同时按空格比较施法 |
| C（按住） | 对比我方原来的自动待机朝向，松开恢复侧身 |
| V | 切换敌方统一朝左下或自动朝向，待机和施法均生效 |
| R | 队伍视图中双方同步轮换站位，按三次回到原位 |
| M / H | 切换对方队伍 / 资源条 |
| Tab | 打开或关闭[旧加点原型](docs/preview.png)，在面板内点击加减按钮，R 重置，不保存 |
| Esc | 退出 |

Windows 共享目录中直接运行 `build/win/adventurers.exe`。构建时自动复制 [assets](assets)，如需移动程序，请保留旁边的同名资源目录。预览以 1920×1080 逻辑尺寸等比缩放，非 16:9 窗口暂时留边。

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

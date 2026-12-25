# Adventurers

一款以五人小队、技能专精和战术编排为核心的自动战斗游戏。英雄的名字来自群友，保留原有的玩梗风格。目标平台为 Windows，日常开发也支持 Linux。

**进入战场后按 B 播放交手演示。** 阳光加冰突进挥刀，命中王者铜后回跳，落地前敌方冰棍开始蓄力释放寒冰箭。整段约 2.5 秒，结束后保留资源变化。伤害、HP、MP 和 AP 使用演示数据。当前三人阵型用于验证演出，正式对局仍按 5v5 设计。

**点击任意一名英雄，就能看对面的冰棍向他发射寒冰箭。** 按 I 自动演示当前阵型的六条路线。按 R 换位再按 I，可以观察冰棍在其他位置的施法效果。三种阵型共 18 种组合，每一发独立重置示例资源。

![Linux 实机战场预览](docs/field-preview.png)

| 按键 | 操作 |
| --- | --- |
| B | 播放或从头重播，自动显示双方队伍 |
| 鼠标左键 | 双方在场时点选目标，立即播放单发寒冰箭 |
| I | 自动播放六发寒冰箭，先我方后敌方，各自从上到下选择目标 |
| T | 切换阳光加冰普攻的光流插帧，默认开启。暂停时也可切换比较 |
| P | 暂停或继续演出 |
| Enter / Backspace | 跳到当前结算画面并停止连播 / 清除演出并恢复初始资源 |
| 1 / 2 / 3 | 单独查看王者铜、冰棍、阳光加冰 |
| 4 / 0 | 空地图 / 返回队伍 |
| 空格（按住） | 演出外预览两名冰棍互相施法，松开回到待机 |
| F（按住） | 演出外全队切回原侧身图和水平镜像，松开恢复当前模式。可同时按空格比较施法 |
| C（按住） | 对比我方原来的自动待机朝向，松开恢复侧身 |
| V | 切换敌方统一朝左下或自动朝向，仅影响待机和空格预览 |
| R | 队伍视图中双方同步轮换站位，按三次回到原位 |
| M / H | 切换对方队伍 / 资源条 |
| F3 | 显示游戏帧号、上一帧耗时和最近 180 帧的间隔，橙色表示超过参考帧间隔的 1.5 倍 |
| F4 | 在请求垂直同步和旧版 60 FPS 限制之间切换，切换时清空统计 |
| Tab | 打开或关闭[旧加点原型](docs/preview.png)，在面板内点击加减按钮，R 重置，不保存 |
| Esc | 退出 |

轮换站位、隐藏对方或切换到单人和空地图时会清除演出。Tab 打开加点面板期间演出暂停。伤害数字使用 [DejaVu Sans Bold Oblique](assets/fonts/DejaVu-LICENSE.txt)。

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

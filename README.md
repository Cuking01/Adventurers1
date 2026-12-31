# Adventurers

一款以最多五人的小队、技能专精和战术编排为核心的自动战斗游戏。英雄的名字来自群友，保留原有的玩梗风格。目标平台为 Windows、Linux 和 Android，目标架构为 x86-64 和 ARM64。当前优先开发 Windows 桌面端，日常开发也支持 Linux。

**直接运行 `build/win/adventurers.exe` 观看 3v3 自动战斗。** 双方各派王者铜、冰棍和阳光加冰，站位与加点不同。客户端用种子 1 跑[混编战术](simulator/mixed.cpp)。右上角显示战斗逻辑时间，演出期间暂停计时。左上角显示最近一次出手，金色菱形表示技能投入点数。技能配置从可执行文件旁的 `skills.txt` 读取，修改后重启客户端生效。

| 实战按键 | 操作 |
| --- | --- |
| F2 或顶部策略管理按钮 | 打开策略管理页，战斗演出暂停。F2 返回，Esc 逐层返回 |
| P 或空格 | 暂停 / 继续 |
| 右上角调速条 | 左键点击或拖动，在 0.25×～4× 之间按对数刻度调速。右键恢复 1×，暂停时也可调整 |
| F | 切到下一档 1、2、4 倍速，4 倍后回到原速 |
| Enter / Shift + Enter | 跳过一次行动 / 直接结算整场 |
| G | 从同一个种子重新开始实战，保留当前倍率。预览模式也可使用 |
| 0 或 Backspace | 退出实战，进入自由预览 |
| Tab | 切换独立加点原型，暂不修改本局加点 |

## 策略管理

按 F2 打开三个选项卡。

- **英雄策略**按英雄分组。点击冰棍、王者铜或阳光加冰进入各自的编排页。
- **仲裁策略**管理自定义 C++ 和 TS-like 仲裁脚本。默认仲裁直接在队伍里选择。
- **团队策略**按队伍管理。新建时先选一名英雄，点击加号补充队员。点击横排中的英雄可换位、下阵、加点、设置优先级或选用已保存的策略。每名英雄最多花三点，每项最多两点。队伍修改自动保存，也可复制、改名或删除。每队的手写脚本应使用同一种语言。

进入英雄编排页后，点击左下按钮切换方案。点击“新建策略”选择简易策略或脚本策略。简易策略从空白规则列表开始。官方预设只读，点击“复制策略”会立即保存一份独立副本并切换到它。也可以复制正在编辑的策略。列表左上角有王冠的为官方预设。自建策略和副本均可用“策略改名”立即保存新名称，规则改动仍需单独保存。拖动规则左侧手柄调序，点击卡片编辑。点击数值后直接键入替换，Enter 确认，Esc 取消。高级编辑可定义带命名参数的宏、选择集合运算和设置仲裁评分。鼠标滚轮滚动长列表。

脚本策略再选 C++ 或 TS-like。游戏会在可执行文件旁的 strategies 目录下为每份策略建立子目录（如 ice-plan-N），创建 strategy.cpp 或 strategy.ts。点击“复制路径”后用外部编辑器打开，保存后点击“重新读取”。源码预览使用等宽字体和基础语法高亮，按住 Shift 滚动鼠标滚轮可横向查看长行。单英雄脚本提供 choose，仲裁脚本提供 arbitrate。复制策略会复制当前磁盘上的入口文件。移动客户端时请带上 sdk 目录。

可删除自建策略和副本。若策略被队伍引用，需先在队伍中换用其他策略。确认删除会把磁盘上的文件或脚本目录移至 strategies/deleted，未保存的修改会丢失。

在规则页点击保存或按 Ctrl+S，将当前策略的修改保存到可执行文件旁的 strategies 目录。切换方案或返回战斗会保留本次编辑，退出程序前请保存。当前阶段验证编辑和保存，客户端战斗仍使用原生策略。

## 自由预览

**按 0 进入预览，再按 B 播放交手演示。** 阳光加冰突进挥刀，命中王者铜后回跳，落地前敌方冰棍开始蓄力释放寒冰箭。整段约 2.5 秒，结束后保留资源变化。伤害、HP、MP 和 AP 使用演示数据。默认 5v5，双方可以各自调整至 1～5 人。预览用三名英雄重复站位，缺少演出角色时由首个存活位置临时换装。

**试试减员后的冰雨术。** 双方都按从左上到右下的顺序编号。鼠标指向敌方第 3 人，按 D，等他退场后按住 Shift 左键点第 2 人。冰锥会落在第 2、3、4 格，仅第 2、4 人受到伤害。每次演出单独计算示例资源，阵亡空位会保留。

![Linux 实机战场预览](docs/field-preview.png)

| 按键 | 操作 |
| --- | --- |
| B | 播放或从头重播，自动显示双方队伍 |
| ← / →、↓ / ↑ | 分别减少 / 增加我方、敌方初始人数。人数改变时重置该队空位 |
| 左键 / 右键 | 点任一方目标，对面发动寒冰箭 / 近战突袭 |
| 中键 | 标记或取消优先出手的位置，同名英雄重复时可指定其中一名冰棍或阳光加冰 |
| Shift + 左键 | 从点击位置起释放连续三格冰雨，可选空格，到队尾截止 |
| Ctrl + 左键 | 向点击的一方释放冰棍大招，演示全体受击和眩晕 |
| D | 鼠标指向角色播放致命一击，指向空位则复活 |
| I | 寒冰箭依次射向所有存活目标，先我方施法再敌方施法 |
| T | 切换阳光加冰普攻的光流插帧，默认开启。暂停时也可切换比较 |
| P | 暂停或继续演出 |
| Enter / Backspace | 跳到当前结算画面并停止连播 / 清除演出和标记，恢复资源并全员复活 |
| 1 / 2 / 3 | 单独查看王者铜、冰棍、阳光加冰 |
| 4 / 0 | 空地图 / 返回队伍 |
| 空格（按住） | 演出外预览场上冰棍施法，松开回到待机 |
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

Windows 共享目录中直接运行 `build/win/adventurers.exe`。构建时自动复制 [assets](assets)，如需移动程序，请保留旁边的同名资源目录、`sdk` 和 `skills.txt`。预览以 1920×1080 逻辑尺寸等比缩放，非 16:9 窗口暂时留边。

## 无窗口对战

**混编 3v3** 与客户端共用阵容、技能和战术。以下分别导出同一局战报和交换阵营后批量模拟。

```powershell
.\build\win\simulator.exe --mixed --seed 1 --report match.txt
.\build\win\simulator.exe --mixed --swap --runs 1000
```

| 阵营 | 第 1 格 | 第 2 格 | 第 3 格 |
| --- | --- | --- | --- |
| 红方（我方） | 王者铜 00012 | 冰棍 00012 | 阳光加冰 10002 |
| 蓝方（敌方） | 冰棍 00111 | 王者铜 00210 | 阳光加冰 00201 |

`--mixed` 可与 `--first`、`--config`、`--swap`、`--seed`、`--runs` 等组合，使用固定编队和加点。技能名与状态提示使用 [Noto Sans CJK SC Bold 字形子集](assets/fonts/BattleSC-LICENSE.txt)。

**阳光加冰试战** 使用 `--sunshine` 指定五位加点，默认对战冰棍，传入 `--copper` 可改为对战王者铜。下面两场均为三对三，阳光加冰强化蛰伏、专精最终追猎。详见[英雄说明](docs/heroes/阳光加冰.md)。

```powershell
.\build\win\simulator.exe --sunshine 10002 --copper 00012 --size 3 --first red --seed 1 --color
.\build\win\simulator.exe --sunshine 10002 --ice 00012 --size 3 --first red --seed 1 --color
```

**王者铜对冰棍** 使用 `--legacy` 运行旧版纯队策略。默认双方各五人，同队重复限于模拟实验。第一条命令重现旧测试的王者铜先手，第二条仅在人数和法力足够时为大招预留 AP，第三条让冰棍主寒冰箭、副冰雨术。

```powershell
.\build\win\simulator.exe --legacy --first red --seed 1 --color
.\build\win\simulator.exe --legacy --first red --seed 1 --reserve-if-usable --report compare.txt
.\build\win\simulator.exe --legacy --first red --ice 00210 --runs 1000
```

`--copper` 和 `--ice` 各接受五位数字，依次为被动、普攻、三个主动技能，默认均为 `00012`。每项 0～2，合计最多三点。`--size 1` 至 `--size 5` 设置双方人数，`--swap` 交换红蓝方。未指定先手则由种子决定。见[实测战报和对照结果](docs/legacy-match.md)。

运行时从模拟器旁读取 `skills.txt`，也可用 `--config 文件路径` 指定副本。调参后重新运行即可。仓库中的[原始技能表](core/heroes/skills.txt)由 CMake 复制到构建目录，重新配置时可能覆盖本地改动。

### 机制测试

共享目录下用 PowerShell 执行以下命令。第一条在终端显示彩色战报，第二条同时保存纯文本，第三条关闭战报并汇总连续种子的结果。

```powershell
.\build\win\simulator.exe --seed 1 --color
.\build\win\simulator.exe --seed 1 --report battle.txt
.\build\win\simulator.exe --seed 1 --runs 1000
```

默认由红方荆棘守卫对战蓝方霜印术士。种子 1 可以看到致死反伤、阵亡通知和霜印回蓝。两名[测试英雄](simulator/training.cpp)只用于验证机制。图形客户端的自由预览保留演示数据。详见[战斗核心](docs/battle.md)。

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

### 仅构建核心和模拟器

无需显示器、raylib 或网络。

```sh
cmake -S . -B build/core -G Ninja -DADVENTURERS_CLIENT=OFF
cmake --build build/core
ctest --test-dir build/core --output-on-failure
./build/core/simulator --seed 1
```

### 战斗脚本

模拟器支持通过 --red-script 和 --blue-script 分别加载两个团队的 ADVM 映像，任一方可使用原生策略。编译、仲裁与日志示例见 docs/battle-sdk.md。

### 独立脚本工具链

advcc 编译 C++ 风格脚本，advtsc 编译 TypeScript 风格脚本。两者可独立于游戏构建，生成同一台 VM 能执行的 ADVM 映像。下例用模拟宿主运行一支有状态的队伍，实际游戏仍使用内置战术。构建和验证见 docs/advcc.md，宿主接入示例见 docs/advcc-host.md。

```sh
cmake -S compiler -B build/advcc -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/advcc --target advcc advcc_host advtsc
./build/advcc/advcc_host
```

也可以用五份独立状态的单英雄策略组成一支队伍。下面的两次运行分别传入满员和只保留首尾两个槽位的掩码。第二次运行直接加载已保存的程序，从初始状态开始。组合规则与 C++ 调用方式见 docs/advcc-modules.md。

```sh
./build/advcc/advcc -O2 --run --arg 31 --repeat 4 -o build/advcc/lineup.advm compiler/examples/lineup/arbiter.cpp compiler/examples/lineup/policy.cpp
./build/advcc/advcc --run --arg 17 --repeat 4 build/advcc/lineup.advm
```

TS 示例让英雄和城门共用一个受伤接口。在同一实例内执行三次，剩余生命值合计依次为 141、132、123。重新加载映像会从初始状态开始。语言差异和回收器选择见 docs/advtsc.md。

```sh
./build/advcc/advtsc -O2 -lgc16 --run --repeat 3 -o build/advcc/combat.advm compiler/examples/ts/combat.ts
./build/advcc/advtsc --run --repeat 3 build/advcc/combat.advm
```

要看一场实战里策略实际执行了多少条指令，使用根工程的 strategy_bench 和 tools/strategy-bench.py。三人及五人样本在 benchmarks/strategies。复现步骤、逐帧对照和性能测量见 docs/advcc-round3.md。

## 项目地图

| 目录 | 职责 |
| --- | --- |
| [core](core) | 纯 C++ 规则，包括技能点、阵型和无窗口战斗 |
| [simulator](simulator) | 命令行入口、测试英雄和内置战术 |
| [vm](vm) | 确定性战术虚拟机和装载校验 |
| [compiler](compiler) | advcc 和 advtsc 前端、脚本库、优化器、后端和宿主运行时 |
| [client](client) | raylib 窗口、输入和绘制 |
| [tests](tests) | 无窗口规则测试 |
| [docs/design.md](docs/design.md) | 构筑、行动调度、战术信息与待定问题 |
| [docs/combat-review.md](docs/combat-review.md) | 旧版技能与状态核对、调度推演和容器建议 |
| [docs/heroes.md](docs/heroes.md) | 英雄设计目录、旧版草稿与测试英雄 |
| [docs/engineering.md](docs/engineering.md) | 模块边界、表现层、验证顺序与旧档索引 |

旧项目保存在标签 `legacy/adventurers1`（提交 `c29b2f8`）。用 `git worktree add --detach ../Adventurers1-legacy legacy/adventurers1` 可在旁边查阅旧源码和设计图，不影响当前工作树。

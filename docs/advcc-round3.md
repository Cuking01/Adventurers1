# 第三轮工具链实测记录

计划见 docs/toolchain-plan-2027-01-01.md。代码与 SDK 基线为 6b73471。记录按北京时间。

## 环境

- 2027-01-01 01:32 开工。Linux x86-64 主机、Android ARM64 平板。保存了基线源码快照与 GCC Release 的两套编译器、归档器和脚本库。基线构建目录的 Ninja 检查无待编译项。下文列出每次对照采用的源版本及平台。
- 01:34 发现按进程组节流时 Ninja 的编译子进程另有进程组，约 26 秒构建期间部分子进程未受节流。停止构建后将队列改为统一追踪整个进程树，固定逻辑核 11，共享同一把锁。用 Ninja 启动忙循环复测约 10 秒，九个完整采样段的单核占用最高 11.42%。随后恢复交叉构建。夜间报告原生耗时须注明时钟和限速，禁止把包含排队及暂停的主机墙钟直接用作性能依据。

## 可复现对局

基准由 benchmarks/strategy_bench.cpp 承载，组队样本在 benchmarks/strategies。只计红方脚本，蓝方固定调用 mixed::choose。计时包含脚本和宿主 SYS 处理，排除战斗推进、蓝方策略和报告输出。每次重新对局都重新初始化，局内状态跨帧保留。默认种子 1，红方先行动、默认资源上限。三人阵容及加点由 simulator/mixed.cpp 提供。五人压力组在两边各追加前两名英雄，减员不移动站位。单人对局分别保留双方指定英雄。

从仓库根目录执行。诊断构建打开按线程生效的指令观察器，默认关闭。两个构建都支持独立使用已有映像，交叉构建可在主机产生映像后用 --android 选择设备。

```sh
cmake -S . -B build/study-trace -G Ninja -DCMAKE_BUILD_TYPE=Release -DADVENTURERS_CLIENT=OFF -DADVENTURERS_VM_TRACE=ON
cmake --build build/study-trace --target strategy_bench advcc advtsc advar
python3 tools/strategy-bench.py --bin build/study-trace/compiler --runner build/study-trace/strategy_bench --out build/study-first --pc
python3 tools/strategy-bench.py --bin build/study-trace/compiler --runner build/study-trace/strategy_bench --out build/study-next --pc --reference build/study-first
cmake -S . -B build/study-time -G Ninja -DCMAKE_BUILD_TYPE=Release -DADVENTURERS_CLIENT=OFF
cmake --build build/study-time --target strategy_bench
python3 tools/strategy-bench.py --images build/study-next --runner build/study-time/strategy_bench --out build/study-time/results --repeat 10
```

- --headers 指向与被测编译器匹配的脚本标准库。复测旧版要保留两种编译器、归档库和头文件快照。SDK、样本和技能配置应在两次运行间固定。--images 复用既有映像，将编译耗时移出执行比较。编译记录包含生成反汇编和映像文件的时间，受限速影响的墙钟不用于结论。
- --case ice copper sunshine mixed three five basic multi arbitration 覆盖全部样本。basic 仅有 C++，arbitration 仅有 TS。multi 和 arbitration 固定红方先行动一次，分别检测可变长参数和仲裁。其余可叠加 --seed 1 7 --first red blue。--endurance 提高双方生命上限，保留原有行动规则。--level 0 1 2 --gc 16 32 可比较编译档位与两套回收器。基线的三人 TS 策略在 -O0 下首次决策即触发 512 格栈故障，语义对照对 TS 的 -O0 显式声明 1024 格，--default-stack 可复测原边界。
- .events 保留每次 SYS 编号、全部输入输出单元及状态，含失败与缓冲区尾部。同行为对比包括双方行动、额外参数、空行动、最终各单位 HP/MP/AP 的位模式和胜负。同语言跨优化级别、GC 或修订版逐行检查。跨语言的三人及五人样本以协议有效字段比较 SYS，其他跨语言样本只比对行为。不同诊断模式的 .events 不能直接互比。脚本遇到首处差异即停止，打印两侧内容与所在位置。
- .stats 每个分布依次列出样本量、累计、中位、P95、峰值。SYS 实收费替代普通单指令的 1 点，所以总费用等于实际指令数加每次 SYS 的费用减 1。每次成功调用都核对该等式。诊断构建中 function 列为编号、栈槽、调用次数、累计自身指令数、名字。--pc 给出逐条命中量。内置回收器若保留 sweep 函数，另分组给出经过和未经过该函数的整次调用费用，不能把整次调用的费用当作纯回收时间。普通构建的 _ns 优先取线程 CPU 时钟，无此时钟才取单调墙钟。

## 分项实验

以下采用 Linux x86-64，-O2，TS 选 gc16，表格为单局决策实际执行指令数，不计初始化。每行仅与同语言的基线有差异。各版本相对基线逐次比较系统调用和战斗结果。

| 阶段 | 冰棍 1v1，107 次 | 三人，308 次 | 五人，278 次 |
|---|---:|---:|---:|
| C++ 基线 | 32,193 | 528,190 | 810,520 |
| C++ 仅更新查询结果标准库及所需前端 | 29,518 | 473,425 | 733,018 |
| TS 基线 | 77,649 | 1,446,829 | 2,496,981 |
| TS 仅省去不会触发收集的根登记 | 72,401 | 1,325,320 | 2,323,008 |
| TS 再消除相邻重复比较及掩码取反 | 70,473 | 1,280,597 | 2,256,673 |

三人 TS 基线 read 运行 7,153 次，执行 289,317 条。__ts_push 调用 15,641 次，执行 185,339 条。88cc5cb 后根登记变为 7,845 次、107,379 条，__ts_allocate 仍为 6,998 次，sweep 仍为 38 次。运行库调用、未知回调和传递到它们的直接调用都保留根。SYS 的标量缓冲区不包含引用，且当前 VM 不能被宿主重入。仍然检查每次参数求值和 SYS 的副作用。

afbeda2 把 read 中先判等、再判不等的可选参数检查按进入分支的 SSA 值折叠。比较产生全位掩码，所以整数比较后的 NOT 可以改为相反比较，必要时交换操作数。浮点有无序情形，保持原逻辑。两个 IR 测试分别比较了优化前后运行结果，含参数重排、符号位边界和 NaN。C++ 的三个样本在保持旧头文件时该项未改变动态指令数。

01:55　Android ARM64 平板已逐项复跑全部 16 个基线映像，覆盖 9 类场景。使用同一组主机产物，平板按相同种子实际执行战斗，两平台的完整事件文件一致。此项检查 VM 和游戏执行的一致性，平板本地编译另行记录。

## 单次循环

范围分析复用已有 CFG。对于只有一个入口值和一个无条件回边的单块循环，只有第一次比较进入循环、第二次比较退出才改写。判断使用 VM 的 64 位回绕语义。将入口直接连到原循环体，保留循环体之后的最后一次比较和参数，保证循环外仍能观察最终值。没有移动或复制 SYS、间接读写及潜在故障。测试覆盖反向分支、回绕、带符号边界、跳过整个循环、失效地址和执行零次或两次的反例。

首个版本在缩小测试上生效，三套 C++ 映像动态费用不变。单独截取范围分析前的 IR，看到源语言布尔值额外经过 NEG 把掩码规范为 0 或 1。允许比较后紧跟仅用于分支的 NEG 或 MOV 后，原库的 game::detail::read 单格拷贝消去计数器和回边。冰棍、三人、五人的总指令数分别为 30,897、501,801 和 773,657，三人减少 26,389。三个 TS 样本没有变化。

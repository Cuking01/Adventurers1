# 把有状态的策略嵌入 C++ 宿主

compiler/examples/host.cpp 实现了 docs/cpp-script.md 开头的验收场景。脚本和模拟头文件都嵌在示例中，可以独立于游戏运行。示例只验证编译器和虚拟机的接入方式，正式游戏 API 仍未定稿。

## 运行

在仓库根目录使用 CMake 和支持 C++23 的编译器构建。

~~~sh
cmake -S compiler -B build/advcc -DCMAKE_BUILD_TYPE=Release
cmake --build build/advcc --config Release --target advcc_host
./build/advcc/advcc_host
~~~

使用 Visual Studio 多配置生成器时，运行 build/advcc/Release/advcc_host.exe。加上 `--check` 可以静默自检。两种模式都会按 O0、O1、O2 各跑一次，遇到不符合预期的行为会返回非零退出码。

## 从输出看实例状态

每行的 A、B 代表从同一份 ADVM 映像创建的两个独立实例。方括号记录脚本中 Tracker 的状态。构造函数把 last 和 changes 设为 −1 和 0，随后 init 观察开局目标。

| 实例 | 阶段 | 查询结果 | last | changes | 行动 |
|---|---|---:|---:|---:|---|
| A | 初始化 | 3 | 3 | 1 | |
| A | 决策 1 | 3 | 3 | 1 | 攻击 3 |
| A | 决策 2 | 5 | 5 | 2 | 攻击 5 |
| B | 初始化 | 0 | 0 | 1 | |
| B | 决策 1 | 0 | 0 | 1 | 攻击 0 |
| A | 决策 3 | −1 | 5 | 2 | 等待 |
| B | 决策 2 | 7 | 7 | 2 | 攻击 7 |

B 开始运行后，A 仍然记得上一次攻击的目标 5。B 用目标 0 验证了零号目标也能被选中。各优化级别都校验调用顺序、参数、脚本状态和返回行动。输出中的指令数表示映像里静态保存的指令总数，不能据此推算一次决策的费用。

## 接入时要注意的约定

- **编译脚本时**，makeImage 通过 CompileOptions.include 只提供 test_sdk，并用 CompileOptions.systems 描述系统调用签名。编译完成后，示例用内存流写出 ADVM，再读回并检查入口签名。只负责执行的进程可以直接加载已有映像。
- **绑定系统调用时**，Team::bindings 按编译时的顺序提供宿主回调，每项声明参数单元数、返回单元数和调用成本。脚本的 int 是 64 位有符号整数，VM 用无符号 Word 搬运位模式。示例用一个单元返回 Action，非负值代表攻击目标编号，−1 代表等待。宿主拿到行动后仍需按实际规则验证。
- **每份持久策略需要一个独立的 Instance**。先调用 initialize，之后每次更新目标快照并调用 run。重复 initialize 不会重跑构造函数。测试钩子 inspect 允许宿主核对字段，避免依赖编译器分配的全局地址。回调捕获的宿主对象需要活到实例停止使用这些回调为止。
- **宿主负责检查调用阶段**。first_enemy 只允许在初始化阶段调用，weakest_enemy、wait、attack 只允许在决策阶段调用。回调拒绝请求会触发系统调用故障。初始化失败后实例不可继续决策。决策失败时不要读取旧结果。checkPhases 用两条故意越过阶段边界的脚本验证这些限制。
- **只有无副作用且不会失败的查询才适合标记 stable**，还须保证不读取脚本内存、同次执行中同参同结果。示例中的目标查询只读当前快照，但调用本身会记录跟踪信息，还可能因阶段不符而失败，所以保留 stable=false。

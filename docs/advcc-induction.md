# O2 的固定次数循环

compiler/src/licm.cpp 在完成循环不变量外提后，复用支配关系和更新过的定义位置，检查形如 `for (i = L; i < N; ++i)` 的循环。两项优化共享 licm 统计项，O0 和 O1 不调用它们。

## 适用条件

循环头有一条外部入边和一条回边。条件成立后进入只有一个前驱的循环体。可以直接自增后跳回循环头，也可以先判断是否提前退出，继续时进入独立的自增块。自增块只允许从此循环体进入。L 和 N 为 IR 中的常量，满足 0 ≤ L < N，比较用 ULT 或 SLT。SLT 还要求 N 的最高位为零。比较结果只用于分支，下一轮的 i 只用于回边传参。

- 从零开始且没有提前退出，只有比较和自增读取 i 时，把初值换为 N，改成每轮减一，直接根据非零值分支。引入比较跳转后，原来的比较和条件跳转也可合为一条指令。此时倒数循环少读一个比较操作数，两种写法的指令费用相同。
- 循环体额外计算一次 `k*i` 时，直接让循环参数依次取 `k*L, k*(L+1), …`，每轮省一次乘法。常量左移也可匹配，按 VM 规则先对移位量取低六位。
- 循环体额外计算一次 `base+k*i` 指针时，用指针本身作为循环参数。base 必须在进入循环前就可用，入口必须无条件跳入循环，且原计划循环次数至少为 4。若 L 非零或可能提前退出，则要求至少为 8。进入前计算一次终点，循环内每轮省一次 ADD 或 IMAD。

检测使用次数时包含所有可达指令、终结符和边实参。外部还需要原始下标、多个地址分别读取原始下标、动态上界、多个汇入自增块的路径等情形保留原循环。匹配后复用派生值的 SSA 编号，循环头参数总数不变。新增的步长和上界常量可能使 IR 计数上升，VM 将它们直接编码为立即数。

## 溢出与故障

原计数器从 L 加到 N，最后一次自增仍在相应比较的正数范围内。缩放时只接受正步长，先检查 `k <= UINT64_MAX / (N-L)`。下标为 t 时的参数值与终点均按 VM 的 64 位模运算计算。当 `t < N` 时，两者之差 `(N-t)*k` 在 1 到 UINT64_MAX 之间，即使加上 base 时发生回绕，两者仍不相等。因此用 NE 判断是否到达终点。比如 N 为 8 且 k 为 2 的 62 次方时，t = 4 时就会和终点重合，这种情况必须跳过。

终点只用于比较。没有新增解引用，也不移动原有读写、SYS、调用或可能故障的算术。预算充足时，故障前的可见副作用与原程序一致。不同优化档的预算消耗会变化，预算耗尽的时点也可能变化。

## 复测

基线为 5b9c861，只替换循环优化实现。下表记录 Linux x86-64、GCC 13.3 Release 的 O2 数据。前三项来自 compiler/tests/corpus/induction/score.cpp，最后一项来自现有基准。

| 入口 | 静态 VM 指令 | 单次预算 | 入口栈槽 |
| --- | ---: | ---: | ---: |
| mix | 10 → 9 | 87 → 70 | 6 → 5 |
| packed | 12 → 11 | 119 → 103 | 6 → 6 |
| walk | 31 → 31 | 73 → 69 | 24 → 23 |
| indexed | 33 → 32 | 220 → 204 | 16 → 16 |

同一台 Ryzen 5 7600X 上固定逻辑核，前后版本交替各运行六次 advcc_bench。indexed 每次决策的中位耗时从 1,118 ns 降到 962 ns，编译耗时中位数从 117.5 μs 变为 120.2 μs。编译测量区间重叠，后台另有构建与测试，耗时仅供参考。其余 11 个基准的静态条数和决策预算均未变化。

```sh
cmake --build build/advcc --target advcc advcc_licm_test advcc_bench
build/advcc/advcc_licm_test
build/advcc/advcc_bench --check
for entry in mix packed walk
do
    build/advcc/advcc -O2 --entry "$entry" --stats --run --arg 123 --arg 456 compiler/tests/corpus/induction/score.cpp
    build/advcc/advcc -O2 --entry "$entry" -S compiler/tests/corpus/induction/score.cpp
done
python3 compiler/tests/differential.py --advcc build/advcc/advcc --suite induction --ubsan --cxx g++ --cxx clang++
```

compiler/tests/licm_test.cpp 直接构造 IR，验证有符号与无符号上界、移位掩码、乘积边界、指针回绕、循环外观察和并行边传参。故障用例核对无效地址和第三次除零前的 SYS 次数及全局写入。compiler/tests/corpus/induction/boundaries.cpp 从 C++17 源码覆盖与溢出有关的反例。

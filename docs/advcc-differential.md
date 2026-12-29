# 策略程序差分测试

compiler/tests/strategy_differential.py 生成小型 C++17 策略，在同一实例上连续决策，用 GCC 或 Clang 的 UBSan 构建作为参照。每次决策都单独比较原生结果与 advcc 的 O0、O1、O2 输出。原有 compiler/tests/differential.py 继续负责固定语料和较短的算术表达式。

## 运行

在仓库根目录执行，按实际构建位置调整 advcc 路径。需要 Python 3.9 以上版本和至少一个可链接 UBSan 运行库的原生 C++ 编译器。原生参照程序在宿主机直接执行，脚本只编译自己生成的代码。

```sh
python3 -B compiler/tests/strategy_differential.py --advcc build/advcc/advcc --cxx g++
```

默认从种子 0xad00 开始，依次生成 16 个程序，每个连续运行 32 次。重复传入 `--cxx` 可以同时对照多套编译器。以下命令扩大覆盖范围并保留出错样本。

```sh
python3 -B compiler/tests/strategy_differential.py \
    --advcc build/advcc/advcc --cxx g++ --cxx clang++ \
    --seed 0 --generated 2048 --inputs 128 --batch-size 32 \
    --keep-going --save-failures build/strategy-failures
```

每个原生编译器把同批程序放在独立命名空间里，一次编译、链接及运行。每个程序拥有自己的类型和全局状态。advcc 对每个程序的每档优化只编译一次，随后用 `--repeat` 连续调用。改变 `--batch-size` 不会改变单个种子对应的源码或输入序列。

## 覆盖范围

种子决定程序结构、队伍容量、评分表达式、初始状态和输入序列。结构按种子除以 16 的余数轮换，其余部分用独立的 Python 随机数实例生成。

| 余数 | 结构 | 重点 |
| --- | --- | --- |
| 0–3 | known、table、closure、object | 确定的回调目标、动态回调表、可变捕获、类的调用运算符 |
| 4–7 | sort、switch、recursion、cooldown | 活跃位置插入排序、循环中切换回调、参数交换与尾递归、持久冷却数组 |
| 8–11 | dispatch、scope、snapshot、window | 多继承虚调、循环中途退出时的析构、对象数组按值捕获、模板视图和成员模板 |
| 12–15 | adjacent、rules、alias、nested | 相邻位置及空位、无捕获闭包转函数指针、动态下标可能别名、返回带引用捕获的闭包 |

开头三次输入分别使用全零、全一和仅最高位为一的值，后续按轮次生成新值。上次决策的结果参与下次输入。每轮用异或、乘奇数和加轮次更新一个 64 位状态，完整输出该状态。在先前状态和本轮输入相同时，不同的策略结果会得到不同的输出。

参与回绕的计算使用 `unsigned long long`，原生驱动在编译期验证它恰有 64 个值位。普通除数和移位量分别保证非零和小于 64。另有专门的短路条件，只有前置检查通过才会执行可能越界的移位、除法或取余。队伍容量在 3 到 7 之间，实际人数在 1 到容量之间，数组初始化后才使用。引用捕获只在被引用对象存活期间调用。

## 定位差异

失败日志给出程序的种子和从零开始的首个差异轮次。例如第 11 轮出现差异时，从相同初始状态执行 12 次即可复现。下列命令以种子 42 为例。

```sh
python3 -B compiler/tests/strategy_differential.py --seed 42 --emit > build/strategy-42.cpp
python3 -B compiler/tests/strategy_differential.py --seed 42 --generated 1 --inputs 12 \
    --advcc build/advcc/advcc --cxx g++ --cxx clang++
build/advcc/advcc -O2 --run --repeat 12 build/strategy-42.cpp
```

`--native-only` 可以单独检查生成程序和原生参照。原生批次用 `#line` 将诊断映射到各个种子的文件名。若原生构建或 UBSan 运行失败，当前批次没有可靠的参照，脚本停止并按 `--save-failures` 保存原生驱动。若 advcc 报错或结果不同，保存对应的单个程序，可用 `--keep-going` 继续检查后续种子。

在 203dd12 加回调和自尾递归优化的独立 Release 构建上，用 Python 3.12、GCC 13.3 和 Clang 18.1 验证两批程序。种子 0 到 2047 每个运行 128 次，种子 0xad00 起的 512 个程序每个运行 256 次。共 393216 个决策位置，三档输出均与两套原生参照一致。UBSan 只能检查实际运行路径上的部分未定义行为，生成规则仍需独立审查。

## 多重别名和有副作用的条件

compiler/tests/alias_differential.py 复用同一套编译、执行、比较和失败样本保存逻辑。默认 32 份程序各运行 32 步。指定 `--seed N --emit` 可以单独检查一个样本。下列命令扩大到 4096 个种子。

```sh
python3 -B compiler/tests/alias_differential.py \
    --advcc build/advcc/advcc --cxx g++ --cxx clang++ \
    --seed 0 --generated 4096 --inputs 128 --batch-size 16 \
    --keep-going --save-failures build/alias-failures
```

每个程序遍历两张可能重合的表，内层循环可以继续、跳出或提前返回。多个指针和引用可能同时指向一个单元。回调可以写入该单元、修改全局状态、切换另一个指针的指向，或改变下次调用的目标。每步将两张表、当前选中单元和回调留下的状态一起折入结果，再让结果参与下一步。

种子除以 16 的余数决定回调形式。每 32 个连续种子各覆盖一遍普通条件和带写入的短路条件，后者会在 `&&`、`||` 和条件运算符中调用回调。分支是否执行、后续读取用到修改前还是修改后的值都会影响结果。

| 余数 | 关注点 |
| --- | --- |
| 0–3 | 固定或动态回调、捕获并更换函数指针、在回调前后读取全局指针 |
| 4–7 | 重叠的表、析构写回、交换指针表中的位置、闭包在两次调用间改变指向 |
| 8–11 | 二维数组、整行数组的指针和引用、从尾后地址向前索引、成员函数指针 |
| 12–15 | 跨次更换回调、条件左值、局部数组下标、虚派发 |

表宽在 2 到 6 之间。指针运算、顺序比较和求差都限制在同一数组内，允许计算尾后位置但不读取。跨次保存的数据指针始终指向全局数组。带写入的调用和可能读取同一单元的运算通过语句、短路条件或条件运算符明确求值次序。回绕计算用无符号 64 位值，余数运算保证除数非零，移位量限制在 0 到 63。

具备原生 UBSan 的构建会注册 CTest 项 advcc_alias_differential。以 5d778e4 加自尾递归复查改动的独立 Release 构建执行上面的命令，524288 个决策位置在三档优化下均与 GCC 和 Clang 的 UBSan 参照一致。另用 Clang ASan 和 UBSan 构建编译器，复查前 64 个种子各 64 次。种子 0 到 31 在 Linux 和 MinGW 交叉编译的 Windows 工具上生成的同档 ADVM 逐字节一致，连续决策 128 次的结果与重新加载后相同。

## 在 Android 批量验证连续决策

strategy_differential.py、alias_differential.py 和 union_differential.py 共用同一入口。先构建 Android 版 advcc_corpus。给出 --android-dir 时，在设备编译、链接并执行，主机只负责生成输入和检查结果。无需在设备上安装 Python，也不调用主机版编译器。每个策略只编译一次，O0、O1、O2 分别链接、建立实例和初始化。每档的全部决策都在同一个实例里连续运行。每个决策单独核对返回值，区别于只比最终值或总和。

~~~sh
cmake --build build/android/arm64-v8a --target advcc_corpus
for group in strategy alias union; do
    python3 -B compiler/tests/${group}_differential.py \
        --android-dir build/android/arm64-v8a --device-output build/${group}-arm.json \
        --seed 0xB700 --generated 1024 --inputs 128 --timeout 360
done
~~~

--timeout 在设备模式下用于整批 VM 编译与执行。报告只在三档都通过后写入，保存每个种子的源码摘要、决策序列、每档指令数、最大帧、初始化和逐次决策费用。检查时将工具输出的有符号 64 位结果还原为无符号字。一次设备运行失败时，按提示的种子和 --inputs 复现，也可用 --emit 输出该份源码。

完成采集后，可以断开设备。--device-results 只编译原生对照。可复核全部或部分种子，调用次数需与采集时相同。脚本拒绝缺失、过期和格式不符的数据。三组报告不可互换。

~~~sh
for group in strategy alias union; do
    python3 -B compiler/tests/${group}_differential.py \
        --device-results build/${group}-arm.json --cxx g++ --cxx clang++ \
        --seed 0xB700 --generated 16 --inputs 128 --timeout 360
done
~~~

底层 advcc_corpus LIST --repeat N 的记录顺序依次为清单行、优化级、决策序号。每行五个十进制数，依次为返回值、静态指令数、最大帧、初始化费用、本次决策费用。省略 --repeat 时每档只运行一次。--artifacts DIR 仍只写每个翻译单元的一个对象和三份映像。

### 对比执行费用

compiler/bench/corpus_costs.py 同时读取固定语料和连续策略报告。--levels 1 2 在同一份报告里比较 O1 和 O2。--baseline 比较两次构建的同一优化等级。两次构建的策略源码、栈大小、调用次数和每步返回值都要对应。--common 可只比较种子和源码一致的交集。

~~~sh
python3 compiler/bench/corpus_costs.py build/alias-arm.json --levels 1 2
python3 compiler/bench/corpus_costs.py build/alias-new.json --baseline build/alias-arm.json \
  --top 5 --fail-on-regression
~~~

decision_cost 按每个程序的全部决策求和，peak_decision 先取每个程序的最大费用，再汇总。individual decisions 逐个比较相同种子、相同序号的决策，序号从零开始。即使总量和峰值没增加，单次调用费用增加也能触发 --fail-on-regression。以不同优化级别比较时，静态条数、帧长和执行费用可能各有增减。

### 二进制浮点连续决策

compiler/tests/float_differential.py 复用上述采集与复查方法，此外会用 Python binary64 参考计算逐次检查 64 位返回值。在有 UBSan 的宿主上通过 advcc_float_differential 运行小组。参考编译显式使用 -fno-fast-math -ffp-contract=off，保持乘法与加法各自舍入。生成源码仅用脚本内建及对应的 GCC、Clang 内建，不依赖游戏或额外头文件。

每个程序轮流执行四个表达式，直接返回对应结果的位模式或整数计算值。每八个对齐的种子覆盖全部 32 项。默认 256 次决策的前 128 次遍历固定边界，随后按种子构造有限数。覆盖正负零、次正规数、半整数两侧、2⁵²、舍入、整型转换、开方与非融合乘加。无穷和携带不同载荷的静默 NaN 只参与位操作、分类、选择与比较，避免依赖宿主 NaN 算术结果的载荷。另见 tests/vm_float_test.cpp 对 VM 专用语义的检查。

~~~sh
python3 -B compiler/tests/float_differential.py --advcc build/advcc/advcc --cxx g++ --cxx clang++
python3 -B compiler/tests/float_differential.py --android-dir build/android/arm64-v8a \
  --seed 0xAD00 --generated 1024 --device-output build/float-arm.json --timeout 180
python3 -B compiler/tests/float_differential.py --device-results build/float-arm.json \
  --seed 0xAD00 --generated 16 --cxx g++ --cxx clang++
~~~

### 浮点余数

compiler/tests/remainder_differential.py 通过同一批处理入口对照 std::fmod 的每个结果。Python 将两个有限数换为同一分母的整数，直接对绝对值取余并恢复符号。原生程序在有效输入上用系统数学库，无效输入约定为规范 NaN，避开不同平台的域错误处理。测试同时检查零的符号。每逢种子为 16 的倍数，前 1024 个输入遍历 32 个边界值的笛卡尔积。其他输入包括极端指数差、相近数、整数、次正规数和任意 64 位模式。

带头文件的生成程序会将 compiler/stdlib 一并推送，桌面 advcc 也显式使用这份目录。结果文件的源码校验包括标准库文件树，复查时应使用完全相同的头文件版本。

~~~sh
python3 -B compiler/tests/remainder_differential.py --advcc build/advcc/advcc --cxx g++ --cxx clang++
python3 -B compiler/tests/remainder_differential.py --android-dir build/android/arm64-v8a \
  --seed 0xAD00 --generated 64 --inputs 4096 --device-output build/mod-arm.json --timeout 180
python3 -B compiler/tests/remainder_differential.py --device-results build/mod-arm.json \
  --seed 0xAD00 --generated 8 --inputs 4096 --cxx g++ --cxx clang++
~~~

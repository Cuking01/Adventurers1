# advcc 第三轮，查询结果的析构与比较

## 运行开销

基线取 6b73471，保持公共优化器、SDK 和策略源码不变。Linux x86-64 下分别用基线编译器和基线头、新前端和基线头、新前端和新头编译。前两种组合生成的五份 VM 映像逐字节相同。表中记录 `-O2` 静态指令数。

| 策略 | 基线 | 仅更新前端 | 同时更新标准库 |
|---|---:|---:|---:|
| 冰棍、王者铜、阳光加冰各自搭配默认仲裁器 | 232 | 232 | 208 |
| sdk/examples/team.cpp | 250 | 250 | 224 |
| tests/multi_action.adv.cpp | 346 | 346 | 314 |

三个英雄分别使用 tests/ice_template.cpp 作为入口，配合 sdk/templates 下对应的英雄文件与 arbiter.cpp。运行 `advcc -O2 -Isdk -S tests/ice_template.cpp sdk/templates/ice.cpp sdk/templates/arbiter.cpp` 可查看冰棍的反汇编。比较不同版本的头可显式指定 `-nostdinc++ -I<标准库目录>`，新头需要认识新内建的前端。

基线中，标量结果的析构函数还要间接读取成功标志。短路分支上的临时对象还需记录是否已经构造。现在这些清理动作在前端生成 IR 之前就可以省去，三个模板中 game::Team::select 从 23 个栈槽降到 22 个。此处无需假设任意间接读取都安全，也不依赖 SYS 的副作用标注。

compiler/tests/corpus/optional 和 compiler/tests/corpus/expected 原有 41 个用例在三个优化级别的输出均与基线 `-O2` 一致。按每个程序执行一次入口累加，`-O2` 映像总指令数从 5837 降至 5158，决策总费用从 6477 降至 6020。个例有小幅反向变化，如 expected/in_place.cpp 从 78 增至 79。该汇总只描述语料开销，实战收益需用完整对局另外测量。

## 语义与验证

- `std::is_trivially_destructible` 及其变量模板先检查可析构性，再检查析构是否平凡。处理引用、有界数组、基类、成员、联合体、虚析构和访问权限。类外才给出 `= default` 的析构属于用户提供的定义，若该定义会被隐式删除则在定义处报错。
- `optional<T>` 仅在 T 需要非平凡析构时由存储基类负责清理。`expected<T, E>` 对值和错误一起判断，`expected<void, E>` 沿用可选错误的存储方式。显式重置、切换分支和重建仍执行原有生命周期操作。没有增加 VM 单元，也没有承诺平凡复制。
- `expected` 支持结果之间、与值或 `unexpected` 之间的相等和不等比较，允许不同的值类型或错误类型。先检查分支，仅比较生效的一侧。两个成功的 void 结果相等。反向比较和不等使用现有运算符重写。
- 新增 type_traits/trivial_destruction.cpp、expected/destruction.cpp 和 expected/equality.cpp。三档 advcc 输出均与 GCC 13 原生头、GCC 13 和 Clang 18 脚本头一致。传统编译器开启 UBSan。Clang 18 配套系统头没有启用原生 expected，类型特征用例另跑了 Clang 原生头。
- expected/requirements.cpp 新增五个非法比较，加上类外默认析构被删除的情形，均与 GCC 的拒绝结果一致。另跑了三档可选值和查询结果的全部十二个脚本诊断。

## 复查隐式析构

生成派生类或聚合的隐式析构时，访问权限属于当前正在析构的类。过去直接内联展开，沿用了外层调用者的权限。外部函数销毁带有 protected 析构基类的派生对象可能报错，反过来，某个成员类型的自身方法也可能成功销毁一个本该被拒绝的聚合。现在隐式析构和隐式复制共用同一个作用域保护，进入子对象时逐层切换，退出后恢复。

compiler/tests/corpus/destruction/access.cpp 覆盖基类、私有析构的友元成员、数组逆序清理和嵌套作用域。GCC 13、Clang 18 各用原生头和脚本头启用 UBSan，结果与 advcc 三档一致。compiler/tests/diagnostics_test.cpp 补充了调用者权限和退出作用域后权限都不能泄漏的反例。原有 lifetime、special_members、inheritance、destruction 四组 27 个用例三档输出与基线一致，`-O2` 总指令数和总费用不变。

compiler/tests/corpus/expected/queries.cpp 用固定种子在四个查询槽之间做 96 次切换，覆盖空值、错误、值为零的成功结果、复制、重置、原位重建和反向比较。三档输出均为 776467，与前述 GCC 原生头和两种编译器的脚本头对照一致。

## optional 的异构比较

先前 optional<int>{3} 和 optional<double>{3.5} 相等，换一下左右操作数结果又不同。原来的同类型参数触发了隐式转换，先把 3.5 转成 3。现在按两个操作数各自的类型参与比较。比较表达式需要存在，结果需要能隐式转换到 bool。空值排在有值之前，两个有值的对象直接调用原比较，不通过取反推导浮点的大小关系。修正了用本库作为原生头文件时，常量空对象因未激活存储未初始化而被拒绝的问题。

新增 compiler/tests/corpus/optional/comparison.cpp 和 compiler/tests/corpus/optional/comparison_constraints.cpp。覆盖左右方向、标量、nullopt、嵌套对象、NaN、空值短路和不可比较的载荷。GCC 13、Clang 18 的原生头和脚本头均开启 UBSan，两例各自返回 42，与 advcc 的三档执行一致。

与 57810f3 的 3,133 个共同用例相比，变化只出现在 optional/scalars.cpp 和 optional/reverse.cpp。-O0 两例费用共增加 28，-O1 增加 17，-O2 前者从 91 降到 87，后者保持 65。72 个实战组合的映像、汇编和轨迹，以及三个库归档均逐字节一致。

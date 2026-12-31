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

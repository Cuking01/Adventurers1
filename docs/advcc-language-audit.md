# C++ 前端语言复查

2026-12-30，基于 docs/cpp-script.md 与 docs/toolchain-plan-2026-12-29.md。这里记录语言能力及有执行结果的样例。标准库实现按各自接口文档追踪。未列出的标准规则没有逐条验证。

## 新增和补足

| 范围 | 旧行为与处理 | 最小复查入口 |
|---|---|---|
| 位域、空成员 | 原来只有普通字段和空基类优化。新增位域打包、读改写、初始化、常量求值及空成员地址冲突检测 | docs/advcc-bit-fields.md |
| 函数签名模板 | 原来无法从 R(A...) 直接推导返回和形参。补足函数、函数指针、函数引用、内层成员模板展开外层包 | compiler/tests/corpus/packs/member_thunk.cpp |
| 包后形参 | 函数模板可在模板参数包之后推导类型、数组长度和模板名，补入默认值并检查依赖整组实参的 SFINAE 条件 | compiler/tests/corpus/packs/tail_deduction.cpp、compiler/tests/corpus/packs/tail_sfinae.cpp |
| 类内别名推导 | 构造函数的隐式指引在具体类内读取私有和依赖类型别名。直接引用类模板形参的别名也参与推导。候选指引仅在解析形参需要时实例化结果的类定义 | compiler/tests/corpus/ctad/class_alias.cpp、compiler/tests/corpus/ctad/unused_candidate.cpp |
| 模板模板形参 | 替换时实参数量与传入的类模板或别名模板不匹配，会移除相应候选。类体中的错误仍正常报告 | compiler/tests/corpus/template_template/arity_substitution.cpp |
| 带声明符的类定义 | 命名类定义后可以接变量、数组、指针和类成员的声明，复用常规声明列表的解析 | compiler/tests/corpus/objects/record_variables.cpp |
| 局部类 | 支持块作用域中的具名类、前置声明、构造、私有访问和函数模板内的局部类型。成员函数和默认成员初始化器可使用类定义处可见的静态局部变量，不能隐式捕获自动变量 | compiler/tests/corpus/objects/local_class.cpp、compiler/tests/corpus/objects/local_templates.cpp、compiler/tests/corpus/objects/local_bindings.cpp、compiler/tests/corpus/objects/local_register.cpp |
| typedef 类型定义 | 支持具名类和直接给出首个类型别名的匿名类。跨翻译单元以首个直接别名识别匿名类型，局部类则保留单元内身份 | compiler/tests/corpus/objects/typedef_classes.cpp、compiler/tests/archive.py |
| 枚举和存储说明符 | 枚举定义后可以声明对象和别名。匿名枚举紧跟的直接 typedef 名在跨单元链接时保持一致。支持 const static 等顺序 | compiler/tests/corpus/objects/enum_objects.cpp、compiler/tests/corpus/objects/enum_typedef.cpp、compiler/tests/corpus/globals/const_static.cpp、compiler/tests/archive.py |
| 丢弃值的常量表达式 | 显式转为 void 的操作数仍会执行，保留副作用。条件表达式中只有实际执行的 __adv_trap 会阻止常量求值 | compiler/tests/corpus/constants/discarded.cpp |
| 未读取值的常量表达式 | 运行时局部数组可以通过常量求值调用 std::size，固定大小的类对象也可以在不读数据的前提下提供大小 | compiler/tests/corpus/constants/local_array.cpp、compiler/tests/corpus/constants/local_parameter.cpp |
| 别名模板推导 | 支持固定参数、换序、作用域内的默认实参和约束过滤。脚本容器覆盖 vector、set 和 map | docs/advcc-templates.md |
| 成员类型与签名 | 布局前确定数据成员的 decltype。若某个成员的返回类型要查询另一类尚未处理的重载，按声明顺序先补齐该组签名 | compiler/tests/corpus/decltype/field_layout.cpp、compiler/tests/corpus/decltype/pending_operator.cpp、compiler/tests/corpus/decltype/pending_overloads.cpp、compiler/tests/corpus/tree/reverse_lookup.cpp |
| 右值引用重载 | const T& 与 T&& 同时接收可构造 T 的列表时出现歧义。可直接绑定临时对象的右值引用优先 | compiler/tests/corpus/overloads/list_temporary.cpp |
| 数组引用重载 | 直接绑定数组时错误地偏好先退化再增加元素 const 的指针候选 | compiler/tests/corpus/clang_sema/array_reference.cpp |
| 多层指针引用 | 指针经过安全的多层限定转换后，引用仍需观察原地址的写入。补足函数返回、成员、常量求值及重载中的处理 | compiler/tests/corpus/overloads/reference_qualification.cpp、compiler/tests/trait_differential.py |
| 聚合初始化 | 过去只支持数组的部分省略花括号形式。现在可以递归跨基类、普通字段及数组匹配，保留整对象转换 | compiler/tests/corpus/clang_sema/braces.cpp |
| 头文件中的 inline | 未用函数体的外部引用也会报链接错误。保留前端诊断，按可达关系激活 inline 定义和私有闭包依赖 | compiler/tests/archive.py |
| 简单 RTTI | 新增静态及多态对象的 typeid、type_info 和 type_index。含跨翻译单元合并，覆盖构造与析构期的动态类型 | docs/advcc-rtti.md |
| 构造模板推导 | 类模板直接构造函数可以带自己的模板参数、默认实参和参数包。区分转发引用和类参数形成的右值引用 | compiler/tests/corpus/ctad/ctor_forwarding.cpp |
| 返回类型和可调用性 | 查询带多条语句的 Lambda 会分析局部变量、结构化绑定、循环变量及各返回语句。mutable 闭包不能经 const 对象调用 | compiler/tests/corpus/type_traits/invocable_statements.cpp、compiler/tests/corpus/type_traits/invocable_scopes.cpp |
| 概念名和声明符 | 可见概念名不再占用普通形参或模板形参的名字，保留受约束的 auto 声明 | compiler/tests/corpus/constraints/shadow_parameter.cpp |
| 函数声明顺序 | 延迟处理函数体曾让后写的重载改变先前调用。现在保存普通查找可见的声明，对依赖调用补充 ADL，区分类内完整查找、依赖基类和隐藏友元 | compiler/tests/corpus/namespaces、compiler/tests/corpus/sfinae/lookup_order.cpp、compiler/tests/corpus/constraints/lookup_order.cpp |
| 模板成员参与查找 | 类模板中未显式写 this 的字段、成员调用和静态函数的依赖返回值都参与判断。探查推导候选时只读声明，避免实例化未选中的类 | compiler/tests/corpus/namespaces/member_dependency.cpp、compiler/tests/corpus/views/movement_forward.cpp、compiler/tests/corpus/ctad/unused_alias_candidate.cpp |
| 转换函数模板取址 | 传给已知签名的形参时等待成员指针目标。候选中另有无关签名时可以先提取共同目标，之后正常做基类成员指针转换 | compiler/tests/corpus/conversion_addresses/template_overloaded_argument.cpp |

## 对照语言清单

以下路径都相对 compiler/tests/corpus。分档按本轮开发优先级，表格列出代表性用例及仍有意保留的限制。

| 优先级 | 状态 | 语言部分 | 复查入口 |
|---|---|---|---|
| P1 | 可用 | C++17 的 constexpr 函数、静态断言、结构化绑定、构造和复制、初始化列表寿命 | constants、constant_bindings、constant_copies、initializer_list |
| P1 | 可用 | C++17 参数包、指引与隐式类模板推导、重载和引用、匿名命名空间 | packs、ctad、overloads、namespaces |
| P1 | 部分支持 | 依赖名查找和模板约束偏序。复杂嵌套类型的依赖性、实例化点和深层模式匹配有边界 | namespaces、sfinae、constraints、template_template |
| P2 | 可用 | C++20 条件 explicit、指定初始化器、缩写模板、constinit、默认相等比较、范围 for 初始化 | modern/conditional_template.cpp、modern/union_designated.cpp、modern/abbreviated.cpp、modern/constinit_order.cpp、modern/comparisons.cpp、modern/range_init.cpp |
| P2 | 部分支持 | C++20 结构化类模板实参及跨单元对象同一性。支持字符串推导。暂未处理指针、联合体和闭包 | modern/class_argument.cpp、modern/class_argument_nested.cpp、compiler/tests/archive.py |
| P2 | 可用 | C++23 静态调用与下标、多维下标、范围 for 临时对象、if consteval | cpp23/static_operators.cpp、cpp23/multidimensional.cpp、cpp23/range_conditional.cpp、cpp23/goto_consteval.cpp |
| P3 | 部分支持 | 具名联合体允许用户管理非平凡成员的生命周期。暂未提供匿名联合体 | unions、constant_unions |
| P3 | 部分支持 | 三路比较、相等重写和反向候选统一排名。内建运算仍在无可行重载时尝试 | modern/three_way.cpp、modern/rewrite_rank.cpp、docs/advcc-comparisons.md |
| P3 | 部分支持 | 显式对象成员、操作符与递归 Lambda。暂不混合同名的显式与隐式对象重载 | cpp23/explicit_*.cpp、docs/advcc-explicit-object.md |

原计划中将用户给出的推导指引和列表初始化隐藏数组列为后续能力，现有实现均有覆盖。docs/cpp-script.md 已同步这两处。复杂指引和生命周期的具体限制仍以相应的专项文档为准。

## 已有行为的交叉验证

名字查找专项用 GCC 13 和 Clang 18 对照了 114 个本地短例。修复前的快照有 55 个返回值不符、10 个误收和 6 个误拒。修复后这批用例的返回值和接受情况全部一致。用例刻意集中在声明顺序、依赖实参、类成员和运算符查找，不能据此估算一般程序的出错率。仓库保留了 16 个合并后的差分程序和 7 条负诊断。可从 compiler/tests/corpus/namespaces、compiler/tests/corpus/modern/operator_lookup.cpp、compiler/tests/corpus/sfinae/lookup_order.cpp、compiler/tests/corpus/constraints/lookup_order.cpp 和 compiler/tests/diagnostics_test.cpp 复查。

平板全量回归发现两个转换函数模板取址和一个隐式成员访问的误拒。另一个组合 read(get()) 还能编译，但调用了较早的重载。修正后 Linux 三档与 GCC 13、Clang 18 的参考结果一致。对 26 个局部探针，两个原生编译器在 25 个上一致，advcc 的 O2 与这些结果吻合。余下一项通过 this 显式取固定类型字段，GCC 13 选择定义点重载，Clang 18 和 advcc 选择实例化点重载。

直接用派生类名取得继承的转换模板地址时，GCC 13 接受的一个例子被 Clang 18 拒绝。对照用例用基类名取址，目标形参仍是派生类成员指针。无明确签名的转换模板取址、多个互异的目标签名和复杂的两阶段查找不在这组保证内。

compiler/tests/corpus/clang_sema 从 LLVM 18.1.8 的 Clang 语义用例改写而来，收录 23 个 C++17 源文件，保留上游文件名、用例名和许可证路径。用 GCC 13、Clang 18 的未定义行为检查与 advcc 的 O0、O1、O2 三档比较返回值。带预期失败注释的原始文件不能整份当作运行时回归，因此保留参与判断的类型和重载关系，另外构造可观察的返回值。上游的短整数、volatile、异常、虚基类和可变参数相关分支超出方言范围。

- 临时对象。检查 operator-> 产生的代理在完整表达式结束前存活且只析构一次。检查默认构造实参在两次调用之间不复用对象，类型删除复制构造也可通过。
- 闭包和绑定。通过嵌套闭包分别引用和复制可变成员，核对按值捕获数组、复制 *this 和按引用展开不可复制的对象。后者使用 C++20，单独放在 compiler/tests/corpus/modern/pack_capture_ref.cpp。
- 特殊成员。核对含 const 子对象和引用成员的隐式默认构造是否可用。原有 compiler/tests/corpus/special_members 继续覆盖移动抑制、委托、基类和数组成员的赋值。
- 结构化类实参。对照括号和花括号聚合初始化推导的类型与值，也检查只有匿名位域的形参对象地址。见 compiler/tests/corpus/modern/nttp_aggregate.cpp 和 compiler/tests/corpus/modern/nttp_unnamed.cpp。
- 参数包及重载。嵌套 initializer_list 的包展开可忽略空子列表，保留已推导出来的异构元素类型。基类指针的限定转换排在直接绑定之后。

compiler/tests/trait_differential.py 另有两组按需运行的类型检查。选项 --bindings-only 对照 1869 个绑定查询与 917 组重载。选项 --special-members-only 将 41 种类分别用作独立对象、基类、普通成员、数组元素和 const 成员，检查 1845 个构造、赋值、析构和聚合查询。两组均已用 --check-headers 同时核对 GCC 13 与 Clang 18 的原生头、脚本头以及 advcc 的静态断言。

### 枚举前置声明

enum class Action; 与 enum struct Action; 默认采用 int。普通枚举需要写出底层类型，如 enum Rank : unsigned;。声明后即可获取大小、存储对象、进行显式转换和重载选择。using enum 要等到完整定义可见。完整定义可在同一作用域补充，也可以在外层命名空间用限定名定义已声明的成员。跨单元的表示与枚举项检查见 docs/advcc-link.md。用例位于 compiler/tests/corpus/enum_forward、compiler/tests/object_test.cpp 和 compiler/tests/archive.py。

## 尚有限制和取舍

- 部分支持。完整模板两阶段查找、任意层次声明符、深层约束偏序和复杂嵌套推导指引仍有限制。构造失败时可优先显式给出模板实参。见 docs/advcc-templates.md、docs/advcc-sfinae.md 和 docs/advcc-constraints.md。
- 局部类和闭包采用翻译单元内的类型身份。要跨单元传递对象或比较类型标识，建议将具名类定义在共享头文件中。匿名类的 typedef 首个声明符必须直接命名该类型，不能只声明指针或数组别名。
- 有意排除。暂不提供虚基类、通用 dynamic_cast、throw、try、catch、noexcept、C 风格变长参数、线程局部存储和宿主汇编。整数宽度、字符、对齐、指针和故障处理均按脚本 VM 的规则解释。
- 不同于原生实现。GCC 13 配合 UBSan 会拒绝在 static_assert 中比较两个不同类型的 type_info 地址。本轮把同一类型的 constexpr 相等判断保留在三方用例中，不同类型的运行时比较同样三方执行，编译期不等判断单独放在 compiler/tests/archive.py。

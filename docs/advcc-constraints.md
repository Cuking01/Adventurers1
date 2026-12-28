# advcc 的模板约束

## 具名概念

```cpp
#include <concepts>

template<class T> concept MutableRank = requires(T& x) {
    { x.rank } -> std::same_as<int&>;
    { x.rank + 1 } -> std::integral;
};
```

命名空间中的 concept 定义接受类型参数、非类型参数、默认实参和参数包。概念标识的结果是 bool 纯右值，没有变量存储。复合要求将 decltype((表达式)) 插到概念实参的第一位，所以上例能区分可修改的 int 字段和临时计算结果。

约束中的 &&、|| 在替换前分解，左边已确定结果时，右边的类型和表达式不会实例化。折叠表达式仍按脚本现有的包展开规则处理。不能特化概念，直接递归也会报错。

脚本头 concepts 目前覆盖以下类型和表达式检查。

| 类别 | 概念 |
| --- | --- |
| 类型与转换 | same_as、derived_from、convertible_to、common_reference_with、common_with、assignable_from |
| 数值 | integral、signed_integral、unsigned_integral、floating_point |
| 构造与析构 | destructible、constructible_from、default_initializable、move_constructible、copy_constructible |
| 对象 | swappable、swappable_with、movable、copyable、semiregular、regular |
| 比较 | equality_comparable、equality_comparable_with、totally_ordered、totally_ordered_with |
| 调用与比较器 | invocable、regular_invocable、predicate、relation、equivalence_relation、strict_weak_order |

继承转换只检查脚本类型系统支持的 const 修饰。脚本没有可抛出的析构函数，destructible 使用 is_destructible。编译器只验证语法、表达式和类型，等价关系、严格弱序、转换的语义一致性等仍由调用方保证。函数引用在表达式类型查询时保留左值身份，作为标量参与比较时退化为函数指针。不要依赖不同函数地址之间的顺序。

`common_reference_with<T, U>` 要求交换参数后得到同一公共类型，且两边都能转换过去。`common_with` 还检查公共值类型、只读引用及二者之间的转换。赋值概念 `assignable_from<L, R>` 要求 L 是左值引用，左右的只读引用满足公共引用约束，且赋值结果类型恰好是 L。一个只提供 `Receiver& operator=(int)` 的独立类型可以从整数赋值，仍可能因缺少公共引用而不满足这个概念。

`<concepts>` 提供 `std::ranges::swap`。对类和枚举，先按实参关联的命名空间查找 swap。同长的内建数组逐元素交换，支持多维数组。其余情况要求两个同类型左值可以通过移动构造与赋值交换。脚本没有异常，不检查 noexcept。`swappable<T>` 检查两个 T 左值，`swappable_with<T, U>` 检查公共引用、两个参数自身和相互交换的四种调用，并保留传入的值类别。因而 `swappable<int>` 和 `swappable_with<int&, int&>` 成立，`swappable_with<int, int>` 不成立。

`movable` 检查对象类型、移动构造、从自身值赋值和交换。`copyable` 另外检查复制构造及从不同引用类别赋值。

`default_initializable` 同时检查 `T{}` 和无初始化器的 `::new T`。两者只做类型检查，不分配内存。比如 const int 可以用花括号初始化，但不能省略初始化器。`semiregular` 要求可复制且可默认初始化，`regular` 还要求可以判断相等。例子见 compiler/tests/corpus/constraints/regular.cpp。

## 受约束的形参

```cpp
template<std::integral T> struct Score { T value; };
template<std::integral auto N> constexpr int cost = N + 1;
constexpr int add(std::integral auto x, std::same_as<int> auto y) {
    return x + y;
}
auto total = [](std::integral auto... n) { return (0 + ... + n); };
```

类型形参、以 auto 声明的非类型模板形参、简写的函数参数和泛型 Lambda 均可带类型约束。概念的第一个实参是推导出来的类型，后续实参来自写出的列表。参数包按逻辑与折叠，空包满足条件。按声明顺序检查显式模板形参上的约束、模板头子句、简写形参上的约束和函数后置子句。泛型 Lambda 可同时有显式模板头和形参约束。

## 变量和返回值的占位类型

```cpp
constexpr std::integral auto start = 7;
std::same_as<const int> auto* address = &start;
std::same_as<const int&> decltype(auto) alias = (start);
auto scale = [](std::integral auto n) -> std::integral auto { return 3 * n; };
```

全局变量、静态成员、局部变量、范围循环变量和函数或 Lambda 的返回值可使用带约束的 auto 和 decltype(auto)。返回值约束允许写在前面或尾置返回类型上。先做推导，再用占位符本身代表的类型检查概念。上例中 address 的约束检查 const int，alias 保留左值引用。转发引用 auto&& 绑定左值时，概念检查的类型也包含左值引用。

变量和返回值的约束失败会在推导时诊断。按实参类型排除重载请约束形参或使用 requires。结构化绑定不支持占位符约束。

## 候选筛选与偏序

```cpp
template<class T> int rate(T) { return 1; }
template<class T> requires std::integral<T>
int rate(T) { return 2; }
template<class T>
int rate(T) requires std::signed_integral<T> { return 3; }
```

普通的函数模板在绑定参数后检查模板头的前置 requires 子句。函数签名中的后置子句还可以引用形参。约束失败时剔除这个候选，其他候选仍可参与选择。函数体中的错误继续报告。类模板即使只用作指针目标也要满足约束，偏特化还要用自己的推导结果检查相应约束。别名模板和变量模板也接受前置子句。

- 重载排序先考虑隐式转换和参数模式。两种模式相互匹配时，优先选择严格包含另一方要求的版本。上例对 double、unsigned 和 int 分别返回 1、2、3。
- 具名概念展开后保留原始表达式的身份和模板参数映射。相同文字在两个独立声明中产生的原子约束互不等同。对两个表达式分别重复写 sizeof(T) > 0 无法建立偏序，建议把公共条件放进同一个具名概念。
- 内部以析取范式记录约束。若左侧每个合取项都包含右侧某个合取项的全部原子，左侧蕴含右侧。只有单向成立时才用来打破平局。分配律可能造成指数增长，规范化最多保留 128 个候选项，合取展开还有单独的原子和映射大小限制。
- 参数映射按词法替换，尚未对任意依赖表达式、别名和包进行完整的标准等价性检查。推导指引支持前置子句，后置子句、约束模板模板形参和完整的约束重声明诊断仍有限制。别名形参由 decltype 得出时，先用其他形参进行推导，再将实际参数与具体签名匹配。

## 类模板的成员

类模板的普通成员、静态成员、调用运算符和构造函数可以带后置子句。实例化时先筛选声明，未满足的成员不解析函数体。满足的同形重载在调用时比较约束。取已有非模板成员的地址时，按照 GCC 13、Clang 18 和 Clang 21 的 C++20 行为，多个签名相同的可用函数仍会报歧义。

即使子句不满足，用户声明的构造函数仍然阻止自动生成默认构造函数。复制或移动构造与赋值也要保留相应的声明信息。例如只在 T 为整数时才允许复制的类型，对 double 不会重新生成隐式复制。

目前约束成员需要在类内定义。虚函数不接受约束。析构和非模板转换函数的约束尚未实现，前端会给出诊断。

## requires 表达式

区间迭代、选择评分器和访问可选的对象成员都需要检测表达式是否合法。原有类型替换和未求值检查可以复用，因而先在这些场景引入 C++20 的 requires 表达式。闭包、重载和库代码仍走同一前端和 VM 后端。

```cpp
template<class T> constexpr bool readable = requires(const T& x) {
    typename T::Key;
    x.score();
    { x.score() + 1 };
    requires (T::enabled > 0);
};

template<class T> constexpr int score(const T& x) {
    if constexpr (readable<T>) return x.score();
    else return 0;
}
```

- 括号内的局部形参只有类型和名字，没有存储、构造或析构。它们可以出现在类型检查中，不能提供运行时的值。形参不允许默认实参。
- 简单要求检测表达式是否成立，类型要求检查具名类型，带花括号的复合要求按表达式的实际值类别检查。嵌套要求的结果须为布尔常量。
- 要求逐条检查。遇到第一个替换失败或不满足的嵌套要求就停止，后续要求不会再触发模板实例化。没有执行被检测的操作，也不生成相应的 VM 指令。
- 在模板内，直接由类型替换引起的失败可以使表达式得到 false。语法错误、模板展开限制、实例化其他定义时的错误仍会报告。非模板作用域中的非法操作也会报错。
- 检查复用 decltype、构造和赋值特征的实现。列表窄化覆盖标量、普通字段、数组元素和普通构造形参，花括号省略、指定初始化与嵌套列表的完整诊断仍有边界。禁止 noexcept 要求，其他标准约束规则尚未全部覆盖。

## 验证

compiler/tests/corpus/constraints 覆盖名字查找、访问控制、无副作用查询、短路、构造、赋值和嵌套要求。compiler/tests/trait_differential.py 还将 65 种操作和 30 种类型组合。GCC 13 和 Clang 18 对数组类型的单实参函数式转换有分歧，双宿主对照排除这一组。另有 11 种条件两两组合，按 8 组字段构造 440 次重载，对照适用性、唯一选择和歧义。另有 1649 组标准库概念查询，按宿主头、脚本头和 advcc 三种路径比对。

```sh
python3 compiler/tests/trait_differential.py --advcc build/advcc/advcc --cxx g++ --cxx clang++ --check-headers
python3 compiler/tests/differential.py --advcc build/advcc/advcc --suite constraints --cxx g++ --cxx clang++ --check-headers --ubsan
```

### 条件表达式与类型查询

检测 `cond ? a : b` 时，两个类之间不能转换、双向转换产生歧义、所需转换被删除、基类不允许访问或基类子对象不唯一，均可令要求不满足。普通指针和成员指针的比较也验证基类路径。派生对象按值转换为基类时保留目标的 const 限定，能够直接绑定的同类值类别则保留引用。

compiler/tests/corpus/constraints/conditional.cpp 同时验证目标类型和运行时写回。GCC 13 和 Clang 18 对派生类纯右值同基类将亡值组合的结果类别有分歧。当前选择 GCC 13 的基类将亡值，双宿主测试用双方都是将亡值的组合。

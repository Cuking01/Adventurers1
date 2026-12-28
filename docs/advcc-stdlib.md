# advcc 脚本库

头文件位于 compiler/stdlib。它们面向以 64 位单元寻址的脚本，独立于游戏 SDK。文件中只有源码，功能可用性取决于当前前端和宿主。下表记录实现范围，不能直接当作特性通过清单。包含解析器需要将此目录加入尖括号头文件的搜索范围。

## 头文件

| 头 | 接口 | 边界 |
|---|---|---|
| new | 普通与数组分配、释放、容量查询 | 显式包含时启用脚本库实现，默认在固定数据区预留 512 格，见 docs/advcc-allocator.md |
| cstddef | size_t、ptrdiff_t、nullptr_t | 计量脚本单元数和元素距离，提供 nullptr 的类型 |
| cstdint | int64_t、uint64_t、intptr_t、uintptr_t | 在 VM 上对应 int、unsigned，不提供窄整数 |
| array | array、size、max_size、empty、front、back、下标、data、迭代器、fill 和 swap | 定长聚合，支持零长度，访问不检查边界 |
| expected | expected<T,E>、expected<void,E>、unexpected、unexpect | 内联存储错误或结果，错误分支访问 value() 会触发 VM trap 4，见 docs/advcc-expected.md |
| optional | 可选值、空值、原位构造、复制、移动、重置、交换 | 自带存储，无堆依赖。空 value() 会触发 VM trap 3，见 docs/advcc-optional.md |
| span | 固定与动态长度的视图、构造、访问、切片 | 无所有权，两个 VM 单元，见 docs/advcc-views.md |
| type_traits | integral_constant、类型判断与变换、数组维度、条件类型 | 覆盖脚本可表达的类型，暂无完整 SFINAE |
| functional | invoke、invoke_r、ref、cref、mem_fn、bind_front、bind_back、identity、not_fn 和透明运算对象 | 绑定器按值保存对象，见 docs/advcc-functional.md |
| initializer_list | initializer_list、size、begin、end | 只读元素视图。列表背后的数组由编译器建立并管理寿命 |
| iterator | begin、end、size、data、empty、distance、advance、next、prev | 支持内建数组、std::array、std::span 和 std::initializer_list。自定义容器可直接调用成员函数 |
| utility | pair、make_pair、swap、move、forward、exchange、as_const、cmp 系列、in_range 和整数序列 | 支持按类型转发、仅可移动对象的交换。make_pair 对普通参数取衰变类型，对引用包装器保留引用 |
| algorithm | min、max、列表版 minmax、clamp、min_element、max_element、查找和计数、谓词、复制填充、变换、反转、排序和二分查找 | 最值及截断操作可接收比较器。列表版要求非空，见 docs/advcc-list-deduction.md。排序使用适合小数组的稳定插入排序，详见 docs/advcc-algorithms.md |
| numeric | iota、accumulate、inner_product、partial_sum、adjacent_difference | 从左到右依次执行。累加和内积允许自定义二元运算，累积量的类型由初值决定 |
| limits | numeric_limits 的类型属性、精度与指数范围、边界值、舍入误差、无穷与 NaN | 支持 int64_t、uint64_t、bool、double 及相应 const 类型。对其余类型只提供值为 false 的 is_specialized |
| cmath | sqrt、fabs、isnan、isinf、isfinite | binary64。要求编译器提供同名的 `__adv_` 内建函数 |
| bit | has_single_bit、popcount、bit_width、countl_zero、countr_zero、rotl、rotr | C++20 选取项，固定以 64 位无符号字为输入。循环按普通脚本指令计费 |

算法使用左闭右开区间。查找或选择最值时，空区间或未找到元素会返回尾迭代器。多个元素并列最优时保留最先出现者，适合用站位顺序裁定平分。min、max 和 clamp 返回输入引用，参数含临时值时应立即复制结果。传给 clamp 的上下界必须按比较器顺序排列。

```cpp
#include <algorithm>
#include <array>

int main() {
    std::array<int, 4> hp{71, 14, 14, 65};
    auto target = std::min_element(hp.begin(), hp.end());
    return static_cast<int>(target - hp.begin());
}
```

这里返回 1，两个血量相同的目标选中前一个。

列表初始化中的 `auto a = {3}` 推导为 `std::initializer_list<int>`，`auto b{3}` 推导为 int。列表按值传递时只复制首地址和元素数。复制列表不会延长元素寿命。局部声明直接绑定的数组保留到声明所在作用域结束。直接传给函数的花括号列表保留到这次调用所在的完整表达式结束，函数需要长期保存元素时应复制元素本身。

accumulate 和 inner_product 遇到空区间时返回初值。inner_product 的第二个区间要至少和第一个区间一样长。用浮点数打分时传入 `0.0` 作为初值，可以保留每一步的小数部分。

对 double，`min()` 是最小正规正数，`lowest()` 是最小有限值，`denorm_min()` 是最小非零正数。后者等于 `min() * epsilon()`，在二进制表示中只有末位为 1。epsilon 是 1 与比它大的下一个可表示数之差。round_error 返回 0.5。infinity 和 quiet_NaN 分别使用 `__adv_inf()` 和 `__adv_nan()`。对整数和 bool，这四个函数和 denorm_min 都返回零值。

`digits` 是有效二进制位数。`digits10` 分别为有符号整数 18、无符号整数 19、bool 0 和 double 15。double 的 `max_digits10` 为 17。指数边界及 const 特化的回归见 compiler/tests/corpus/bit/limit_properties.cpp。

## 类型和数组

`std::type_identity_t<T>` 保持原类型。函数模板可以把它用在无需参与推导的形参上。`std::add_const_t<T>` 添加顶层 const。`std::add_pointer_t<T>` 去掉引用后再添加指针。`std::add_lvalue_reference_t<T>` 和 `std::add_rvalue_reference_t<T>` 遵循引用折叠规则，遇到 void 或 const void 时保留原类型。

`std::is_null_pointer_v<T>` 检查类型是否为 `std::nullptr_t` 或带 const 的同一类型，和指针当前是否为空无关。`std::is_fundamental_v<T>` 包括算术类型、void 和空指针字面量类型。`is_signed_v` 和 `is_unsigned_v` 仅对算术类型判定符号，double 属于有符号类型，bool 属于无符号类型，枚举和指针两者均为假。

`std::rank_v<T>` 给出内建数组的维数，`std::extent_v<T, I>` 返回从 0 开始的第 I 维长度。未知长度和越界维度都返回 0。可用 `std::is_bounded_array_v<T>` 和 `std::is_unbounded_array_v<T>` 区分最外维的长度是否已知。`std::remove_extent_t<T>` 剥去最外维，`std::remove_all_extents_t<T>` 剥去全部维度。若传入的是数组引用，先使用 `remove_reference_t` 取得数组类型。

```cpp
#include <type_traits>

using Grid = const int[][5];
static_assert(std::rank_v<Grid> == 2);
static_assert(std::extent_v<Grid> == 0);
static_assert(std::extent_v<Grid, 1> == 5);
static_assert(std::is_same_v<std::remove_all_extents_t<Grid>, const int>);
```

类和枚举可用 is_class、is_enum、underlying_type、is_base_of、is_empty、is_final、is_abstract、is_polymorphic、has_virtual_destructor 和 is_aggregate。is_base_of 判断继承关系，包含非公开和有歧义的基类。判断抽象类时，编译器会逐个基类检查仍未实现的纯虚函数，不依赖运行期虚表。is_aggregate 采用 C++20 关于用户声明的构造函数的规则。源码还没有 union，is_union 对当前可表示的类型都返回 false。普通枚举未写底层类型时使用方言的 int，跨编译器比较时建议显式指定。

is_scoped_enum 区分作用域枚举和可隐式转换为底层整数的普通枚举。utility 的 std::to_underlying 保留枚举声明的有符号或无符号底层类型。std::is_convertible 的覆盖范围见 docs/advcc-sfinae.md。

is_object、is_scalar 和 is_compound 组合基本的类型分类。conjunction、disjunction 和 negation 可把多个条件合成一个类型。前两项在第一个决定结果的条件处停止，保留该条件的 value 和其他成员，不会要求后续类型也定义 value。

相关用例位于 compiler/tests/corpus/type_traits 和 compiler/tests/corpus/modern/type_identity.cpp。尚未覆盖 volatile 或独立带 CV 和引用限定的函数类型。

## 验证与移植

compiler/tests/corpus/stdlib、compiler/tests/corpus/numeric_library、compiler/tests/corpus/initializer_list 下的样例和 compiler/tests/corpus/library/array.cpp 可以使用 GCC、Clang 的标准库和脚本头文件分别编译。后者使用 `-nostdinc++ -Icompiler/stdlib`，只在独立测试环境中使用，不要让宿主编译器将这些头文件和系统 C++ 头文件混合。选择 `-std=c++17`，涉及 bit 的样例使用 `-std=c++20`。

原生对照时，cstddef 和 cstdint 使用编译器给出的本机类型，cmath 和 limits 使用本机内建操作。脚本端预定义 `__ADVCC__`，切换到单元模型和 VM 内建操作。测试不依赖主机 int 与 VM int 等宽。整数上下限与位操作的原生对照使用 std::int64_t 或 std::uint64_t，避免标准库按较窄整数的位数计算。最终仍需用 advcc 实际编译执行，核对每个优化级别的结果。


差分程序默认与原生系统库比较。启用 `--check-headers` 会额外使用每个原生编译器单独编译直接引用脚本头的用例。涉及宿主分配运算符的 allocation、allocator 组单独验证。CMake 的 advcc_differential 已开启这项核对。

## 构造能力探测

`std::is_constructible<T, Args...>` 按直接初始化选择构造函数，保留 explicit、参数值类别、继承路径、访问控制、删除的构造和析构、默认参数与模板候选。可使用 `is_default_constructible`、`is_copy_constructible`、`is_move_constructible` 及对应的 `_v`。探测无需执行构造函数或成员初始值。聚合体按 C++20 括号初始化判断，数组必须有已知上限。选择用户定义的函数时只检查声明和参数转换，无法据此证明函数体或依赖的默认实参能通过编译。

compiler/tests/trait_differential.py 默认检查 1918 组直接构造与特殊成员查询。可用以下命令同时比较原生和脚本头。

```sh
python3 compiler/tests/trait_differential.py --advcc build/advcc/advcc --cxx g++ --cxx clang++ --check-headers
```

原始 1932 组有 14 组不适合作为共同判据。Clang 18 在一个聚合基类与私有继承组合上崩溃。GCC 13 和 Clang 18 对其余 13 组结论不同。涉及引用绑定时，当前方言在这三组显式转换上与 GCC 13 一致，另十组聚合临时对象与 Clang 18 一致，均未计入交叉验证。

另有 122 组类之间的转换和构造检查，覆盖按值、只读与可写左值引用、右值引用、显式转换函数以及禁用复制的类。额外排除了两个宿主对显式转换与临时引用绑定结论不同的 6 组。

## 赋值和析构

`is_assignable<T, U>`、`is_copy_assignable<T>`、`is_move_assignable<T>` 和 `is_destructible<T>` 都可通过 `_v` 直接取布尔值。赋值运算的左操作数保留类型和值类别，通常查询 `is_assignable_v<Item&, Source>`。默认赋值会检查成员数组、引用和只读字段。隐式析构在所属类的访问上下文中检查子对象，引用本身不销毁所指对象。

compiler/tests/trait_differential.py 还检查 1890 组赋值和析构类型组合，连同原有构造检查和类之间 122 组转换和构造检查，共 3930 组。正例见 compiler/tests/corpus/type_traits/assignable.cpp、compiler/tests/corpus/type_traits/destructible.cpp。复杂的转换链及隐式特殊成员与自定义模板同时竞争时的完整排序尚未覆盖。

## 更新状态与整数边界

用 `int old = std::exchange(cursor.slot, next);` 既能更新当前槽位，也能保留上一次的值。对仅可移动的记录，会移动旧值并转发新值。用 `std::as_const(cursor)` 取得只读视图，不能传入临时对象。内建数组可以用 `std::swap` 逐元素交换，元素类型的自定义交换函数参与查找。

当 `slot` 用 -1 表示没有目标而 `count` 是无符号数时，可以写 `std::in_range<unsigned>(slot) && std::cmp_less(slot, count)`。第一项排除负数，第二项检查上界。单用 `cmp_less` 时 -1 确实小于任何无符号值。六个 cmp 比较函数和 in_range 只接收脚本的有符号或无符号整数，不接受 bool、char、浮点或枚举。枚举可以先通过 `std::to_underlying` 转换。

用例见 compiler/tests/corpus/modern/comparisons.cpp、exchange.cpp、swap_arrays.cpp 和 compiler/tests/targets/selection.cpp。

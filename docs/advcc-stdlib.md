# advcc 脚本库

脚本库面向以 64 位单元寻址的策略程序，独立于游戏 SDK。源文件在 compiler/stdlib。命令行驱动默认搜索脚本头，`-I` 可以添加自己的目录，`-nostdinc++` 关闭默认目录。嵌入编译器时，由宿主用 Include 回调提供脚本头，见 docs/advcc-host.md。

## 公开头

本轮接口缺口、与上游用例的对照和复测范围见 docs/advcc-stdlib-audit.md。

下表列出脚本可以直接包含的头。每个头只提供常用接口的子集。表中的名字省略了 `std::` 前缀。

| 头 | 常用接口 | 使用条件与示例 |
|---|---|---|
| algorithm | 最值、筛选与计数、序列查找、复制、变换、排序、二分查找、堆、排列、归并、集合运算和 ranges 折叠 | 针对小数组选择算法和估算开销，见 docs/advcc-algorithms.md。列表版最值要求非空，见 docs/advcc-list-deduction.md |
| any | 可复制类型的单值存储、make_any 和 any_cast | 查询与故障约定见 docs/advcc-any.md |
| array | array、元素访问、迭代器、fill、swap、get 和 to_array | 允许零长度，下标不检查边界。to_array 接收一维数组 |
| bit | bit_cast、位计数、位宽、bit_floor、bit_ceil、循环移位 | 以 64 位字为单位。bit_cast 只支持脚本整数和 double，见 docs/advcc-bit.md |
| bitset | 定长位集合、单个位访问、计数、移位、逻辑运算和整数转换 | 支持跨字操作，见 docs/advcc-bitset.md |
| charconv | from_chars、to_chars 和结果类型 | 在指定字符区间读写整数，见 docs/advcc-charconv.md |
| cmath | sqrt、fabs、浮点分类、signbit、copysign、trunc、floor、ceil、round | 使用 binary64，见 docs/advcc-bit.md |
| compare | 强序、弱序、偏序、is_eq 等判断、compare_three_way 及其结果类型 | 见 docs/advcc-comparisons.md |
| concepts | 类型关系、算术类别、派生、转换和调用约束 | 覆盖脚本类型和表达式可以检查的部分，见 docs/advcc-constraints.md |
| cstddef | size_t、ptrdiff_t、nullptr_t | 描述单元数、元素间距和 nullptr 的类型 |
| cstdint | int64_t、uint64_t、intptr_t、uintptr_t | 在 VM 上对应 int、unsigned，不提供窄整数 |
| cstring、string.h | 内存复制、移动、填充、比较和零结尾字符串操作 | 按 64 位单元计数，见 docs/advcc-cstring.md |
| deque | 分段存储、两端插入与移除、随机访问 | 两端扩展时元素地址保持不变，见 docs/advcc-adapters.md |
| expected | expected<T,E>、expected<void,E>、unexpected、unexpect | 内联存储错误或结果，错误分支访问 value() 会触发 VM trap 4，见 docs/advcc-expected.md |
| functional | invoke、invoke_r、ref、cref、mem_fn、bind_front、bind_back、identity、not_fn、透明运算对象、hash、function_ref、function 和 move_only_function | 绑定和回调所有权见 docs/advcc-functional.md 和 docs/advcc-callables.md |
| initializer_list | initializer_list、size、begin、end | 只读元素视图。列表背后的数组由编译器建立并管理寿命 |
| inplace_vector | 内联定容、动态长度、try_emplace_back、try_push_back | 容器自身无需堆，见 docs/advcc-vector.md |
| iterator | begin、end、size、ssize、data、empty、distance、advance、next、prev、迭代器特征、反向、移动和插入迭代器 | 支持内建数组、initializer_list 和提供对应成员的容器或视图。指针及其反向迭代器可直接偏移，普通前向迭代器可逐项前进，见 docs/advcc-views.md 和 docs/advcc-range-editing.md |
| limits | numeric_limits 的类型属性、精度、边界值、舍入误差、无穷与 NaN | 支持 int64_t、uint64_t、bool、double 及相应 const 类型 |
| map | 唯一键有序映射、try_emplace、insert_or_assign | 紧凑红黑树布局限制见 docs/advcc-tree.md |
| memory | addressof、to_address、construct_at、destroy_at、未初始化存储算法、default_delete、unique_ptr、make_unique、make_unique_for_overwrite | 支持数组和自定义删除器，见 docs/advcc-ownership.md |
| new | 普通与数组分配、释放、容量查询 | 默认用 -lnew 链接脚本库实现，使用固定栈之后的堆区，见 docs/advcc-allocator.md |
| numeric | gcd、lcm、midpoint、iota、ranges::iota、accumulate、inner_product、reduce、transform_reduce、partial_sum、adjacent_difference 及四种 scan | 从左向右累积。与宿主比较 reduce 结果时要允许重新排列和分组，见 docs/advcc-algorithms.md |
| optional | 可选值、空值、原位构造、复制、移动、重置、交换 | 自带存储，无堆依赖。空值访问 value() 会触发 VM trap 3，见 docs/advcc-optional.md |
| queue | queue、priority_queue | 默认使用 deque 与 vector，见 docs/advcc-adapters.md |
| random | uniform_random_bit_generator | sample 和 shuffle 由调用方传入随机源，见 docs/advcc-algorithms.md |
| ranges | 正反向端点、data、size、ssize、empty、distance、advance、next、prev、subrange、迭代器类型、悬垂标记、views 和 to | 查询、输出、惰性变换和容器收集见 docs/advcc-range-queries.md、docs/advcc-range-editing.md、docs/advcc-lazy-views.md 和 docs/advcc-range-containers.md |
| set | 唯一键有序集合、边界查找和反向迭代 | 节点保留一个链接单元，见 docs/advcc-tree.md |
| span | 固定与动态长度的视图、构造、访问、切片 | 无所有权，两个 VM 单元，见 docs/advcc-views.md |
| stack | 后进先出容器适配器 | 默认使用 deque，见 docs/advcc-adapters.md |
| string | 连续可写字符串、追加、替换、查找和整数转文本 | 每个单元一个 Unicode 标量，见 docs/advcc-string.md |
| string_view | 只读文字视图、切片、比较、查找和前后缀判断 | 按 Unicode 标量计数，不延长底层数组寿命，见 docs/advcc-string-view.md |
| system_error | errc | 只提供 charconv 用到的三个错误名，errc{} 表示成功 |
| tuple | tuple、get、make_tuple、tie、forward_as_tuple、tuple_cat、apply、make_from_tuple | 引用元素不会延长实参寿命，见 docs/advcc-tuple.md |
| typeinfo、typeindex | type_info 标识和可复制的 type_index 键 | 跨翻译单元身份与多态查询见 docs/advcc-rtti.md |
| type_traits | integral_constant、类型判断与变换、数组维度、公共类型与引用、条件类型、构造、赋值与交换检查、调用结果推导 | 反映脚本类型系统。构造、转换和可调用性检查有各自的适用范围，见下文 |
| unordered_map | 唯一键哈希映射 | 可定制散列与等价判断，见 docs/advcc-hash.md |
| unordered_set | 唯一键哈希集合 | 重建目录时保留元素地址，见 docs/advcc-hash.md |
| utility | pair、make_pair、swap、move、forward、exchange、as_const、cmp 系列、in_range、to_underlying 和整数序列 | 支持仅可移动对象的交换。make_pair 对普通参数取衰变类型，对引用包装器保留引用 |
| variant | variant、monostate、get、get_if、holds_alternative、visit 和比较 | 候选类型内联存储，支持多对象访问。按值构造要求精确匹配，见 docs/advcc-variant.md |
| vector | 动态扩容、插入、移除、复制、移动和连续迭代 | 使用全局分配运算符，见 docs/advcc-vector.md |

vector、set、map 可以从列表、迭代器区间和 from_range 的输入推导元素或键值类型。vector 也能从填充值推导。推导规则和自定义比较器的限制见 docs/advcc-templates.md。

## 故障码

advcc 生成的检查和脚本库用 TRAP 结束当前实例。表中只列 C++ 前端和库约定的编号。脚本自己也能调用 __adv_trap，排查时应结合故障指令位置判断。脚本的未检查访问不保证产生表中的故障。

| 编号 | 触发条件 |
|---|---|
| 0 | 非 void 函数执行到末尾，缺少返回值。返回 int 的 main 允许隐式返回 0。 |
| 1 | 递归进入尚未完成的局部静态对象初始化。 |
| 2 | 分配失败、数组长度或初值数量不合法、容器容量越界，或原位构造地址为空。 |
| 3 | 对空 optional 调用 value()。 |
| 4 | 对失败的 expected 调用 value()。 |
| 5 | bitset 的受检位置越界。 |
| 6 | bitset 转换到整数时第 64 位及以上有置位。 |
| 7 | variant 的受检访问与当前候选不符。 |
| 8 | min、max 或 minmax 的初始化列表为空。 |
| 9 | 受检元素或字符串位置越界、map 或 unordered_map 的 at() 未命中，或哈希容器装载因子无效。 |
| 11 | 程序用到紧凑红黑树且初始化时 VM 内存超过 2²¹ 个单元。 |
| 12 | 调用空 function 或 move_only_function，或用空函数指针创建 function_ref。 |
| 13 | typeid 解引用空的多态对象指针。 |
| 14 | any_cast 的值或引用形式未找到所请求的类型，包含空 any。指针形式返回空指针。 |

## 部署与验证

名称以 `__adv_` 开头的私有头随公开头一同安装，仅供脚本库内部使用。分发时保留整个目录。宿主程序编译使用安装前缀下的 include，脚本编译使用 share/advcc/include，两个目录要分开。

在仓库根目录用本机工具链验证部署。

```sh
cmake -S compiler -B build/advcc -DBUILD_TESTING=ON
cmake --build build/advcc --target advcc advcc_runtime
ctest --test-dir build/advcc -R '^advcc_installed$' --output-on-failure --no-tests=error
```

compiler/tests/installed.cmake 安装 advcc 组件后整体移动安装目录。在同一新位置，先用命令行工具直接编译并运行含 `<algorithm>` 的脚本，检查编译期断言和运行结果，再用 CMake 导出的宿主库构建并运行 compiler/examples/embedded。这个测试只在本机构建时注册。

## 选择目标与数值边界

算法使用左闭右开区间。查找或选择最值时，空区间或未找到元素会返回尾迭代器。min_element 和 max_element 在并列时保留最先出现者，适合用站位顺序裁定平分。双参数 min、max 和三参数 clamp 返回输入引用，参数含临时值时应立即复制结果。传给 clamp 的上下界必须按比较器顺序排列。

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

类和枚举可用 is_class、is_enum、underlying_type、is_base_of、is_empty、is_final、is_abstract、is_polymorphic、has_virtual_destructor 和 is_aggregate。is_base_of 判断继承关系，包含非公开和有歧义的基类。判断抽象类时，编译器会逐个基类检查仍未实现的纯虚函数，不依赖运行期虚表。is_aggregate 采用 C++20 关于用户声明的构造函数的规则。具名联合体可用 is_union 识别，is_class、is_empty 和同类型的 is_base_of 对联合体都返回 false。见 docs/advcc-unions.md。普通枚举未写底层类型时使用方言的 int，跨编译器比较时建议显式指定。

is_scoped_enum 区分作用域枚举和可隐式转换为底层整数的普通枚举。utility 的 std::to_underlying 保留枚举声明的有符号或无符号底层类型。std::is_convertible 的覆盖范围见 docs/advcc-sfinae.md。

is_object、is_scalar 和 is_compound 组合基本的类型分类。conjunction、disjunction 和 negation 可把多个条件合成一个类型。前两项在第一个决定结果的条件处停止，保留该条件的 value 和其他成员，不会要求后续类型也定义 value。

`common_type_t` 先将数组、函数和引用衰变，再推导公共值类型。`common_reference_t` 优先保留引用。例如对 `int(&)[3]` 和 `const int(&)[3]`，前者得到 `const int*`，后者得到 `const int(&)[3]`。混合左值和临时值时应检查具体结果，公共引用特征也可能给出一个值类型。使用引用不会延长参数的生存期。

两个特征都从左到右合并多项。任一步无法合并时没有 type 成员，可用 void_t 或 requires 探测。自定义类型可以特化 common_type，或为 basic_common_reference 提供两个去掉限定的类型和用于恢复 const 与引用类别的别名模板。完整例子见 compiler/tests/corpus/constraints/common_custom.cpp。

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

## 赋值、交换和析构

`is_assignable<T, U>`、`is_copy_assignable<T>`、`is_move_assignable<T>` 和 `is_destructible<T>` 都可通过 `_v` 直接取布尔值。赋值运算的左操作数保留类型和值类别，通常查询 `is_assignable_v<Item&, Source>`。默认赋值会检查成员数组、引用和只读字段。隐式析构在所属类的访问上下文中检查子对象，引用本身不销毁所指对象。

`is_swappable_v<T>` 检查两个 T 左值能否交换。`is_swappable_with_v<T, U>` 保留各自的值类别，要求两个方向的调用都成立。两者都考虑 `std::swap` 和通过实参关联的命名空间找到的重载。C++20 的 `std::ranges::swap` 另有移动交换的后备规则，见 docs/advcc-constraints.md。

同类型 pair 和 tuple 按元素检查复制与移动赋值，引用元素会写入被引用的对象。array、pair 与 tuple 的交换优先使用元素的自定义 swap。零长度 array 不要求元素可交换。相关用例见 compiler/tests/corpus/type_traits/swappable.cpp 和 compiler/tests/corpus/constraints/swap_elements.cpp。

compiler/tests/trait_differential.py 还检查 1890 组赋值和析构类型组合，连同原有构造检查和类之间 122 组转换和构造检查，共 3930 组。正例见 compiler/tests/corpus/type_traits/assignable.cpp、compiler/tests/corpus/type_traits/destructible.cpp。复杂的转换链及隐式特殊成员与自定义模板同时竞争时的完整排序尚未覆盖。

## 更新状态与整数边界

用 `int old = std::exchange(cursor.slot, next);` 既能更新当前槽位，也能保留上一次的值。对仅可移动的记录，会移动旧值并转发新值。用 `std::as_const(cursor)` 取得只读视图，不能传入临时对象。内建数组可以用 `std::swap` 逐元素交换，元素类型的自定义交换函数参与查找。

当 `slot` 用 -1 表示没有目标而 `count` 是无符号数时，可以写 `std::in_range<unsigned>(slot) && std::cmp_less(slot, count)`。第一项排除负数，第二项检查上界。单用 `cmp_less` 时 -1 确实小于任何无符号值。六个 cmp 比较函数和 in_range 只接收脚本的有符号或无符号整数，不接受 bool、char、浮点或枚举。枚举可以先通过 `std::to_underlying` 转换。

用例见 compiler/tests/corpus/modern/comparisons.cpp、exchange.cpp、swap_arrays.cpp 和 compiler/tests/targets/selection.cpp。

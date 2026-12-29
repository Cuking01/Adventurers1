# 脚本库的元组

脚本可以用 `std::tuple` 返回几个不同类型的值，用结构化绑定拆开，或用 `std::apply` 把它们作为一次调用的参数。元组的元素直接存放在对象中，元组本身不申请堆空间。

```cpp
#include <tuple>

int main() {
    auto candidate = std::make_tuple(2, 6, true);
    auto& [priority, cost, ready] = candidate;
    if (priority > 0 && ready) --cost;

    int mana = 10;
    auto score = [&](int rank, int mp, bool enabled) {
        return enabled && mp <= mana ? rank * 100 - mp : 0;
    };
    return std::apply(score, candidate);
}
```

## 接口

| 头文件 | 接口 |
| --- | --- |
| `<tuple>` | 空元组与非空元组，构造、复制、移动、赋值、交换、逐元素相等比较和 C++17 字典序比较 |
| `<tuple>` | `make_tuple`、`tie`、`ignore`、`forward_as_tuple`、`tuple_cat`、`apply`、`make_from_tuple` |
| `<utility>` | `pair` 的构造、转换、引用赋值、交换、比较、`first_type` 和 `second_type`，元组协议的公共声明 |
| `<array>` | 下标访问、交换、相等和字典序比较、空数组大小查询、从内建数组构造的 `to_array` |
| `<type_traits>` | `decay` 和 `decay_t`，用于普通对象、引用、定长数组和函数 |

包含对应类型的头文件后，`std::tuple_size<T>::value`、`std::tuple_size_v<T>`、`std::tuple_element<I, T>::type`、`std::tuple_element_t<I, T>` 和 `std::get<I>(t)` 可用于 `tuple`、`pair`、`array`。下标从零开始，越界会在编译时报告错误。`std::get<T>(t)` 只适用于 `tuple` 和 `pair`，元素声明中必须恰有一个类型与 T 相同。

`std::tuple t(p)` 对二元组 p 推导出两个对应元素。`std::make_tuple(p)` 则把 p 整体存作一个元素。推导普通实参时，`make_tuple` 会去掉引用与顶层 const，把数组和函数转成指针。保存指针的元组不会延长数组的生命周期。传入 `<functional>` 的 `std::ref(x)` 或 `std::cref(x)` 时，`make_tuple` 会保存引用元素，详见 docs/advcc-functional.md。

`std::tie(a, b)` 保存左值引用。对它赋值会修改 a 和 b，也可以指定 `std::ignore` 丢弃某个值。引用元组的交换作用在被引用的对象上。`const` 元组中的普通元素只读，引用元素保留其引用目标的可写性。`std::forward_as_tuple` 还可以保存右值引用，适合直接把参数交给另一次调用。临时对象在完整表达式结束后可能失效。

## 组合参数

`std::tuple_cat` 将每个输入的直接元素依次放入结果元组。它同时接受 `tuple`、`pair` 和 `array`，可以混用。空输入贡献零项，嵌套在元素中的元组仍是一个元素。

```cpp
#include <array>
#include <tuple>
#include <utility>

int main() {
    int mana = 12;
    std::pair target{3, true};
    std::array costs{4, 5};
    auto action = std::tuple_cat(target, costs, std::tie(mana));
    return std::apply([](int slot, bool ready, int a, int b, int& pool) {
        if (!ready || pool < a + b) return 0;
        pool -= a + b;
        return slot;
    }, action);
}
```

这里 `action` 保存站位、就绪标记和两个消耗值的副本，最后一项引用原来的法力变量。调用结束后 `mana` 剩余 3。输入对象本身是左值时，普通元素会复制到结果中。可以用 `std::move` 传入含有仅能移动的元素的对象。实现会在编译期定位每个元素所属的输入和下标，直接构造最终元组，不创建逐步拼接的中间元组。

`std::pair` 的两个字段都可以是引用。赋值和交换会修改被引用的对象，引用仍绑定在原位置。比较两个同类型的 `pair` 时先比较 first，等价时再比较 second。可利用这一点将分数和站位组成排序键。数组也按下标顺序作字典序比较。

`std::to_array` 从一维内建数组推导长度并移除元素的顶层 const，传入左值时逐个复制，传入右值时逐个移动。传入字符串字面量会保留最后的零。也可以直接从花括号列表推导长度，如 `std::to_array<int>({3, 6, 7})`。元素与长度的推导规则见 docs/advcc-list-deduction.md。

## 不同元素类型之间的转换

脚本按 C++17 检查 pair 到 pair、tuple 到 tuple 以及 pair 到双元素 tuple 的转换。先检查数量，再逐项检查能否构造或赋值。某个元素必须显式构造时，整个转换构造也要求显式调用。单元素 tuple 若可以直接用输入对象构造自己的元素，会把它整体保存。否则才尝试拆开输入元组。

```cpp
struct Price {
    int value;
    explicit Price(int n) : value(n) {}
};
using Offer = std::pair<int, int>;
using Cost = std::tuple<int, Price>;
static_assert(std::is_constructible_v<Cost, Offer>);
static_assert(!std::is_convertible_v<Offer, Cost>);
```

按元素解包时，左值和 const 右值通过 const 引用读取。可变右值优先尝试移动。如果某个元素不能这样构造，整个输入回退到 const 引用。被引用的对象保留原本的可写性。例如 `const std::pair<int&, int&>` 可以初始化 `std::tuple<int&, int&>`，后者写入时仍会修改原来的两个整数。

类型查询无法保证引用的有效期。引用元素应绑定到寿命足够长的对象。即使 C++17 下的 is_constructible 为真，把整数转换成 double 引用也可能留下指向转换临时量的引用。需要类型转换时优先按值存储。

## 使用边界

- `apply` 调用 `std::invoke`，支持函数、函数指针、Lambda、可调用对象、数据成员指针和成员函数指针。常量求值已覆盖普通值元组的组合、简单 Lambda 调用和引用元素赋值。复杂对象中的自定义复制和赋值仍可能被拒绝。
- 暂无分配器构造和 `piecewise_construct`。默认构造、多个独立实参的直接构造仍未实现全部条件显式和约束。脚本类型没有 volatile 限定，也不检查异常规范。
- 存储采用递归的 `head` 与 `tail`，编译器的结构化绑定依赖此布局。元素访问使用公开的 `get`。布局、大小和构造顺序不与宿主标准库绑定。较长的同类数据建议用 `array`，以节省模板实例和下标访问开销。

## 验证

compiler/tests/corpus/tuple/convert_types.cpp 覆盖数量、const 与引用成员。convert_move.cpp 检查仅移动的元素和整组回退。convert_explicit.cpp 检查显式转换和单元素封装。

`compiler/tests/corpus/tuple` 用 C++17 比较 GCC 与 Clang 的宿主库、脚本头和 advcc 的三个优化档。`compiler/tests/corpus/modern` 中另有 C++20 的数组转换、元组常量赋值和交换组合。命令行测试额外检查越界、重复或缺失的类型和只读写入的编译期诊断。

```sh
python3 compiler/tests/differential.py --advcc build/advcc/advcc --suite tuple --suite modern --cxx g++ --cxx clang++ --check-headers --ubsan
python3 compiler/tests/cli.py --advcc build/advcc/advcc
```

## 自定义结构化绑定

脚本可以只公开部分字段，或指定解构顺序。下面的结果包含内部标记，对外按目标、评分的顺序解构。

```cpp
#include <tuple>

struct Evaluation {
    int internal, score, target;
    template<std::size_t I> constexpr int& get() & {
        if constexpr (I == 0) return target;
        else return score;
    }
};

namespace std {
template<> struct tuple_size<Evaluation> : integral_constant<size_t, 2> {};
template<size_t I> struct tuple_element<I, Evaluation> { using type = int; };
}

int main() {
    Evaluation e{9, 7, 3};
    auto& [target, score] = e;
    score += target;
    return e.score;
}
```

编译器先检查 std::tuple_size 的常量 value。有该值就按元素数量和 std::tuple_element<I, T>::type 处理。数量不符、元素类型缺失或访问器不可用都会报错。没有该值的普通类仍按数据成员绑定。内建数组以及脚本库中的 array、pair、tuple 保留直接访问存储的实现。

首个模板参数为非类型参数的成员 get 优先，其余情况仅按实参相关查找选择自由函数 get<I>。例如可把后者放在 Evaluation 所在的命名空间中。上例的成员只有左值版本，可用于 auto& 和绑定到左值的 auto&&。按值解构时先初始化一个隐藏对象，再以将亡值调用 get，需要提供相应重载。const 绑定还需要匹配只读对象。

按声明顺序逐个求值 get，每个名字本身是左值。decltype(name) 保留 tuple_element 指定的类型，包括引用元素，decltype((name)) 则取表达式类型。get 返回的纯右值可以延长到绑定所在作用域结束。运行时与常量求值共用 compiler/src/cpp/bindings.cpp。该协议用于结构化绑定，标准库的 apply 和 tuple_cat 仍要求各自支持的输入类型。

可运行用例在 compiler/tests/corpus/constant_bindings/custom_*.cpp 和 compiler/tests/corpus/tuple/custom_*.cpp。

## 命名空间中的结构化绑定

可以将跨决策状态拆出多个名字。下面两个名字指向同一个全局数组内的不同位置。

~~~cpp
int status[2] = {9, 3};
auto& [hp, energy] = status;

int decide() {
    hp -= energy;
    return status[0];
}
~~~

在同一实例连续调用两次得到 6 和 3。换成按值绑定会先复制整个数组，随后对 hp 的写入只改变副本。命名空间、匿名命名空间和嵌套名字查找按普通全局对象处理。对象文件使用命名空间和有序的绑定名字标识隐藏对象，同一组外部定义重复出现会在链接时报告错误。别的翻译单元可以通过原对象或访问函数共享它，不能将每个名字当成独立的 extern 变量导入。

普通成员、位域、内建数组和脚本库的 array、pair、tuple 直接投影到隐藏对象。自定义 get 在声明初始化时按顺序各调用一次，保存每个调用返回的引用，必要时把临时对象的存储延长到实例结束。后续读取和类型查询都不会重新执行 get。绑定到引用成员保留引用声明类型，mutable 和 const 的访问规则延续到对应成员。

编译期可以查询元素类型和大小。取得按值绑定的静态子对象地址也允许作为常量指针初始化，行为与 Clang 18 相同。GCC 13 拒绝后一种写法，因此单独放在 compiler/tests/archive.py。不能在常量表达式中读取运行期状态或调用自定义 get 去重建全局引用。声明本身仍不支持 constexpr、inline、extern 或函数内的 static 结构化绑定。

运行与费用检查见 compiler/tests/corpus/global_bindings、compiler/tests/codegen.py。原样上游的 cpp1z/decomp13.C、cpp1z/decomp26.C 和 cpp1z/decomp58.C 通过 compiler/tests/gcc_compile.py 复查声明和诊断。advcc 采用自己的符号编码，不检查 GCC 的汇编标签。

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

## 使用边界

- `apply` 调用 `std::invoke`，支持函数、函数指针、Lambda、可调用对象、数据成员指针和成员函数指针。常量求值已覆盖普通值元组的组合、简单 Lambda 调用和引用元素赋值。复杂对象中的自定义复制和赋值仍可能被拒绝。
- 暂无分配器构造和 `piecewise_construct`。构造及赋值只提供常用重载，未复现全部条件显式、约束和异常规范。脚本类型没有 volatile 限定。
- 存储采用递归的 `head` 与 `tail`，编译器的结构化绑定依赖此布局。元素访问使用公开的 `get`。布局、大小和构造顺序不与宿主标准库绑定。较长的同类数据建议用 `array`，以节省模板实例和下标访问开销。

## 验证

`compiler/tests/corpus/tuple` 用 C++17 比较 GCC 与 Clang 的宿主库、脚本头和 advcc 的三个优化档。`compiler/tests/corpus/modern` 中另有 C++20 的数组转换、元组常量赋值和交换组合。命令行测试额外检查越界、重复或缺失的类型和只读写入的编译期诊断。

```sh
python3 compiler/tests/differential.py --advcc build/advcc/advcc --suite tuple --suite modern --cxx g++ --cxx clang++ --check-headers --ubsan
python3 compiler/tests/cli.py --advcc build/advcc/advcc
```

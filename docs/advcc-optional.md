# advcc 可选值

`<optional>` 提供 `std::optional<T>`。例如查找目标时，0 是合法站位，没找到可以直接返回 `std::nullopt`。

~~~cpp
#include <optional>

std::optional<int> first_alive(const int* hp, int count) {
    for (int i = 0; i < count; ++i)
        if (hp[i] > 0) return i;
    return std::nullopt;
}

int main() {
    int hp[] = {9, 0, 4};
    if (auto target = first_alive(hp, 3)) hp[*target] = 0;
    return first_alive(hp, 3).value_or(-1);
}
~~~

这段程序返回 2。第一次找到的站位为 0，`if (target)` 仍为真。布尔转换和 `has_value()` 只检查是否已构造 T，即使其中保存的是 false 或空指针。

## 对象和存储

VM 内一个 optional 占用 `1 + sizeof(T)` 个单元，分别保存有值标志和 T 的内联存储。空值不调用 T 的构造函数。包含此头文件无需启用脚本堆。

- 默认构造或传入 `std::nullopt` 得到空值。传入一个值会构造 T，也可以用 `std::in_place`、`emplace` 和 `std::make_optional<T>` 原位构造。这些接口按参数包转发构造实参，保留左值引用和右值。单个实参还可用 `std::make_optional(value)` 推导类型。
- 原位构造支持以 `std::initializer_list` 为首个参数的构造函数，例如 `std::make_optional<Hits>({1, 3}, 2)` 和 `result.emplace({2, 4}, 3)`。传入花括号时由元素推导类型，要求非空且类型一致。空列表可以写成 `std::initializer_list<int>{}`。构造时复制列表视图，不复制元素。临时列表的元素在完整表达式结束时销毁。见 compiler/tests/corpus/optional/list_inputs.cpp。
- `std::optional<int> x` 初始为空，`std::make_optional<int>()` 则持有 0。空参数包会对 T 进行值初始化，适合直接构造不可复制、不可移动的类型。
- `emplace` 先析构旧值，再在原位构造新值并返回引用。调用 `reset()`、赋值 `std::nullopt` 或正常离开作用域都会销毁仍然存在的值。旧值销毁后不要继续使用它的指针或引用。
- 支持同类型 optional 的复制、移动、赋值和 `swap`。赋值时双方都有值就执行 T 的赋值，目标为空时构造新值。移动后，原 optional 仍保留有值标志，内部对象处于 T 定义的移动后状态。
- 交换双方都有值时按实参相关查找调用元素的 swap，一方为空时移动构造并清空原位置。非成员 std::swap 要求 T 可移动构造且可交换，允许删除移动赋值。用例见 compiler/tests/corpus/optional/adl_swap.cpp。

## 访问和边界

`*x` 和 `x->member` 要求 x 有值。`x.value()` 访问空值会触发 VM trap 3 并终止本次执行。需要默认值时使用 `x.value_or(fallback)`，调用前会求值 fallback。脚本库不抛出 C++ 异常。

`*x` 和 `x.value()` 都保留 x 的 const 属性和左右值类别。对非 const 的 x，`auto item = std::move(x).value()` 从已有对象移动构造 item，`std::move(x).value_or(backup)` 在有值时也可以移动。左值或 const 对象调用 `value_or` 时复制已有值。取出右值引用本身不销毁或清空 x。不要在临时 optional 销毁后继续使用指向其内部的引用。

两个同类型的 optional 可以比较相等或不等。与 std::nullopt 或同类型的值比较时，左右两种顺序均可，若值类型有同名成员运算符，优先使用 optional 在左的写法。给已有对象赋其他类型的值时，建议显式构造 T 或使用 `emplace`。未完整实现标准库的条件显式构造和全部重载约束。

## 按需调用与组合

可以串联三种 C++23 操作。它们通过 `std::invoke` 调用函数对象、Lambda 或成员函数指针。只执行命中分支的回调，回调实参保留原值的 const 属性和左右值类别。

| 操作 | 有值 | 空值 |
| --- | --- | --- |
| `transform(f)` | 用 `f(value)` 直接构造新 optional 中的对象 | 保持为空 |
| `and_then(f)` | 直接返回 `f(value)` 得到的 optional | 返回同类型的空 optional |
| `or_else(f)` | 复制或移动现有 optional | 无参数调用 f，返回类型必须与原 optional 一致 |

假设 `find_slot()` 和 `reserve()` 都返回 `std::optional<int>`。下面的代码只在找到位置时尝试预留，仅在查找或预留失败时尝试备用站位。

~~~cpp
auto chosen = find_slot()
    .and_then([](int slot) { return reserve(slot); })
    .or_else([] { return reserve(0); });
auto displayed = chosen.transform([](int slot) { return slot + 1; });
~~~

`transform` 的输出必须可作为 optional 的值，不能是 void 或引用。回调返回 optional 时，`transform` 会保留嵌套层次，`and_then` 直接采用该结果。仅可移动的值参与 `or_else` 时，应对非 const 右值调用，以便成功分支移动已有对象。

实现位于 compiler/stdlib/optional，C++17 差分用例位于 compiler/tests/corpus/optional，链式用例位于 compiler/tests/corpus/cpp23/optional_*.cpp。原生脚本头检查使用与 T 对齐的字节存储及私有的定位构造参数，独立于宿主标准库的实现。

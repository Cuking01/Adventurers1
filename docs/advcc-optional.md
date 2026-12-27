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
- `std::optional<int> x` 初始为空，`std::make_optional<int>()` 则持有 0。空参数包会对 T 进行值初始化，适合直接构造不可复制、不可移动的类型。
- `emplace` 先析构旧值，再在原位构造新值并返回引用。调用 `reset()`、赋值 `std::nullopt` 或正常离开作用域都会销毁仍然存在的值。旧值销毁后不要继续使用它的指针或引用。
- 支持同类型 optional 的复制、移动、赋值和 `swap`。双方都有值时执行 T 的赋值，目标为空时构造新值。移动后，原 optional 仍保留有值标志，内部对象处于 T 定义的移动后状态。

## 访问和边界

`*x` 和 `x->member` 要求 x 有值。`x.value()` 访问空值会触发 VM trap 3 并终止本次执行。需要默认值时使用 `x.value_or(fallback)`，调用前会求值 fallback。脚本库不抛出 C++ 异常。

两个同类型的 optional 可以比较相等或不等。与 std::nullopt 或同类型的值比较时，左右两种顺序均可，若值类型有同名成员运算符，优先使用 optional 在左的写法。给已有对象赋其他类型的值时，建议显式构造 T 或使用 `emplace`。未完整实现标准库的条件显式构造、约束和右值限定访问重载。取出仅可移动的值时，可先检查是否有值，再用 `std::move(*x)`。

实现位于 compiler/stdlib/optional，C++17 差分用例位于 compiler/tests/corpus/optional。原生脚本头检查使用与 T 对齐的字节存储及私有的定位构造参数，独立于宿主标准库的实现。

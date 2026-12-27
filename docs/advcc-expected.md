# advcc 的成功值与错误值

需要说明失败原因时，可以用 `<expected>` 中的 `std::expected<T, E>` 返回成功值 T 或错误值 E。两个类型可以相同。下例用成功值表示目标位置，错误值 1 表示没有候选位，2 表示全部阵亡。

~~~cpp
#include <expected>

std::expected<int, int> select_target(const int* hp, int size) {
    if (size <= 0) return std::unexpected<int>(1);
    for (int i = 0; i < size; ++i)
        if (hp[i] > 0) return i;
    return std::unexpected<int>(2);
}

int main() {
    int hp[] = {10, 0};
    auto target = select_target(hp, 2);
    if (target) hp[*target] = 0;
    auto next = select_target(hp, 2);
    if (!next) return -next.error();
    return *next;
}
~~~

程序第一次选中站位 0，第二次失败，最终返回 -2。`has_value()` 和条件判断检查当前分支。成功值为 0、false 或空指针时仍然表示成功。

## 构造和访问

- 默认构造会对 T 进行值初始化。可直接传值或用 `std::in_place` 和构造实参创建成功对象。用 `std::unexpected<E>(error)` 返回错误，或用 `std::unexpect` 和构造实参直接构造错误对象。也可以用 `std::unexpected(error)` 从实参推导错误类型。
- 在成功分支用 `*x` 或 `x->member`，在失败分支用 `x.error()`。这些访问要求调用方已判断分支。`x.value_or(fallback)` 在失败时返回默认值，调用前仍会求值 fallback。
- `x.error_or(fallback)` 在失败时返回错误，在成功时返回备用错误值。它也支持 `expected<void, E>`，调用前同样会求值 fallback。
- `x.value()` 在失败时触发 VM trap 4，本次执行中止。要恢复或记录错误信息，应先检查分支并读取 E。脚本库不抛出 C++ 异常。
- 只需报告操作是否成功时，可以用 `std::expected<void, E>`。默认构造或返回 `{}` 表示成功。失败时仍然保存错误 E，`emplace()` 会销毁错误并恢复成功。

非 void 的 `value()` 与 `operator*`、所有版本的 `error()` 均提供 `&`、`const&`、`&&` 和 `const&&` 重载，包括 `unexpected<E>::error()`。通过非 const 右值调用 `value_or` 或 `error_or` 可移动原对象中的值或错误。若按引用读取临时结果，引用不得超过原对象的生命周期。

## 链式处理

以下操作只调用命中分支的回调。成功与失败的实参均保留原结果的 const 属性和左右值类别。对 `expected<void, E>`，成功回调不接收参数。

| 操作 | 成功时 | 失败时 |
| --- | --- | --- |
| `transform(f)` | 将回调结果直接构造为新值，允许返回 void | 传递原错误 |
| `and_then(f)` | 返回回调产生的 `expected<U, E>` | 传递原错误 |
| `transform_error(f)` | 传递原值 | 用回调结果构造新的错误类型 |
| `or_else(f)` | 传递原值 | 返回回调产生的 `expected<T, G>` |

下例接续前面的 `select_target`，仅在成功时把站位转为显示编号。错误码 2 会触发备用处理，其他错误继续向调用方传递。

~~~cpp
auto displayed = select_target(hp, 2)
    .transform([](int slot) { return slot + 1; })
    .or_else([](int code) -> std::expected<int, int> {
        if (code == 2) return 0;
        return std::unexpected<int>(code);
    });
~~~

`transform` 和 `transform_error` 支持回调直接返回不可移动的对象。未调用回调的分支仍要能传递原值或错误。对于仅可移动的对象，可以用 `std::move(x).and_then(f)` 等写法允许移动该分支。原对象仍保留成功或失败标志。

## 存储和生命周期

非 void 版本只构造当前分支的对象。VM 内占用一个标志单元和一段可容纳较大对象的内联存储，总计 `1 + max(sizeof(T), sizeof(E))` 个单元。void 版本用一个 `std::optional<E>` 保存错误，占用 `1 + sizeof(E)` 个单元。两者都无需启用脚本堆。

同类型结果之间支持复制和移动。当前分支相同时，赋值会调用该对象的赋值操作。切换分支或调用 `emplace` 时，先析构原对象，再构造新对象。`emplace` 总是构造成功分支。销毁原对象后不要继续使用指向它的指针或引用。移动后原结果保留分支，内部对象处于其自身规定的移动后状态。

脚本库提供 C++23 常用子集。当前未完整实现所有跨类型转换约束和异常处理。与原生 C++ 共用代码时，`emplace` 需要选择不抛异常的构造函数。

实现位于 compiler/stdlib/expected，回归程序位于 compiler/tests/corpus/expected。原生标准库不提供 `std::expected` 时，差分工具会报告这一点，并使用脚本头验证该编译器。

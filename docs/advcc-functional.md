# 脚本中的可调用对象和引用

`<functional>` 支持把函数、Lambda 和带 `operator()` 的对象交给算法。算法常会复制传入的对象。需要在调用后查看同一份状态时，可以传 `std::ref`。

```cpp
#include <algorithm>
#include <functional>

struct Ready {
    int cost;
    int checks;

    bool operator()(int mana) {
        ++checks;
        return mana >= cost;
    }
};

int main() {
    int mana[] = {3, 4, 9, 2};
    Ready ready{4, 0};
    auto blocked = std::not_fn(std::ref(ready));
    int count = int(std::count_if(mana, mana + 4, blocked));
    return 10 * ready.checks + count;
}
```

上例中共检查四次，两个元素不满足条件，返回 42。

## 引用和生命周期

- `std::reference_wrapper<T>` 保存指向现有对象的指针，`get()` 和到 `T&` 的隐式转换访问原对象。给包装器赋另一个左值会改变指向。要修改当前目标，使用 `wrapper.get() = value`。
- `std::ref(x)` 保留 x 的可写性，`std::cref(x)` 只提供只读访问。`const auto r = std::ref(x)` 限制 r 自身重新绑定，仍可以修改可写的 x。重复调用 `ref` 和 `cref` 会沿用包装器里的引用。
- 包装器不延长目标的生命周期。直接包装临时对象或把它赋给包装器会在编译期报错。使用者仍要保证原对象存活，例如不能在函数返回后继续引用其局部变量。
- `std::make_pair` 和 `std::make_tuple` 把引用包装器展开成引用元素，普通实参按值保存。用 `std::pair p{std::ref(x), 1}` 直接推导类型，会保留包装器对象。
- `<memory>` 提供 `std::addressof(x)`，可以取得真实指针并保留 const 限定。它绕开类型自定义的 `operator&`。脚本使用内建的 `__adv_addressof`，宿主脚本头验证使用 GCC 或 Clang 内建操作。

## 调用和运算

`std::invoke(f, args...)` 转发参数并保留返回引用。`std::not_fn(f)` 保存 f 的值并对调用结果取反。若 f 来自 `std::ref`，它保存引用包装器。

下列运算对象都支持指定类型或使用透明特化。例如 `std::plus<int>{}(2, 3.5)` 先把参数转换为 int，得到 5。`std::plus<>{}(2, 3.5)` 使用原始类型计算，得到 5.5。

| 类别 | `std` 中提供的模板 |
| --- | --- |
| 算术 | `plus`、`minus`、`multiplies`、`divides`、`modulus`、`negate` |
| 比较 | `equal_to`、`not_equal_to`、`less`、`less_equal`、`greater`、`greater_equal` |
| 逻辑 | `logical_and`、`logical_or`、`logical_not` |
| 位运算 | `bit_and`、`bit_or`、`bit_xor`、`bit_not` |

逻辑仿函数的实参在进入调用前已经求值。有短路需求时直接写 `&&` 或 `||`。比较不同对象地址时，排序结果不适合作为跨平台的决策依据。

## 范围与验证

这组接口通过模板展开，包装器本身无需动态分配。当前没有 `std::function`、成员指针调用和 `std::bind`。未实现完整的约束及条件异常规范。`not_fn` 将内部对象按左值调用，支持可写和只读两种调用方式。

`compiler/tests/corpus/functional` 包含 C++17 正例和由 `compiler/tests/cli.py` 启用的负例，覆盖临时对象、只读写入、重载取址和引用重绑。

```sh
python3 compiler/tests/differential.py --advcc build/advcc/advcc --suite functional --suite tuple --cxx g++ --cxx clang++ --check-headers --ubsan
python3 compiler/tests/cli.py --advcc build/advcc/advcc
```

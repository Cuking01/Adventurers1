# 作为实参的模板

可以把类模板或别名模板本身传给另一个模板。下面的 `Round` 接收存储模板和元素类型，在内部组合为 `Store<T>`。`read` 则从实参类型中一起推导模板名和元素类型。

```cpp
template<class T> struct Slot { T value; };
template<template<class> class Store, class T>
struct Round { Store<T> score; };

template<template<class> class Store, class T>
constexpr T read(const Store<T>& cell) { return cell.value; }

int main() {
    Round<Slot, int> r{{7}};
    return read(r.score);
}
```

## 匹配与推导

- 裸模板名 `Slot`、类型 `Slot<int>` 和值 `7` 属于不同种类的模板实参。匹配时会逐层核对类型、非类型、模板形参和末尾参数包。内层形参列表可以继续嵌套，`class` 与 `typename` 均可用于模板模板形参。
- 可传入 `std::array` 等带固定长度参数的模板。形参若为 `template<class, std::size_t> class Store`，使用时需要写 `Store<int, 3>`。名称与非类型实参类型遵循脚本已有的类型规则。
- 实参模板多出的固定参数需要有默认值，或者能被形参包接收。通过形参调用时，先使用形参列表上可见的默认值。例如 `template<class = int> class Store` 中的 `Store<>` 先补成 `Store<int>`，不要求实参模板也声明这个默认值。
- 可以通过 `Owner::template Item` 等限定名传入成员模板，也可使用 `template<template<class> class... Stores>`，展开 `Stores<int>...`。函数推导、类模板推导指引和偏特化都可绑定模板名。其他条件相同的常见模式中，`Slot<T>` 优先于 `C<T>`，再优先于单独的 `T`。
- 省略模板实参时，从已实例化的类型推导出实际类模板。若需要保留某一别名模板，显式传入它。简单的标识、指针和类模板别名支持继续推导元素类型，不做任意别名表达式的反向求解。

## 边界与移植

模板作为实参时以声明身份区分。即使 `template<class T> using Alias = Slot<T>;` 仅转发，`Wrapper<Alias>` 和 `Wrapper<Slot>` 在 advcc 中仍可区分。这与本次测试的 Clang 18 一致，GCC 13 在这种情况下可能合并两个实例。单独使用 `Alias<int>` 与 `Slot<int>` 始终是同一类型。多余参数带默认值的宽松匹配在部分 Clang 版本需要启用 `-frelaxed-template-template-args`。

内层形参可以使用之前的内层类型形参，如 `template<class V, V...> class Seq`。暂不支持 `template<class T, template<T> class C>` 中把外层形参作为内层非类型形参的声明类型。参数包沿用当前必须位于形参列表末尾的限制。跨模块接口用限定模板名记录身份，暂不导出以嵌套成员模板为实参的类型。

可运行样例位于 compiler/tests/corpus/template_template/。诊断与链接签名测试分别位于 compiler/tests/diagnostics_test.cpp 和 compiler/tests/object_test.cpp。

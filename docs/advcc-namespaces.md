# advcc 的命名空间与参数依赖查找

脚本可把同一命名空间拆到多个头文件和定义块里。每个翻译单元按限定名保存声明，重新打开时保留已有的命名空间别名、`using` 和内联关系。支持 C++17 的 `namespace sim::board`、`inline namespace v1`，也接受 C++20 的 `namespace sim::inline v1::board`。同一父作用域下重复的匿名命名空间共享声明。

```cpp
namespace battle {
inline namespace v1 {
struct Actor { int hp; };
constexpr int score(Actor t) { return t.hp; }
}
}
namespace tactics {
template<class T> constexpr int score(T) { return 1; }
template<class T> constexpr int run(T t) {
    return score(t) * 10 + (score)(t);
}
}
static_assert(tactics::run(battle::Actor{8}) == 81);
int main() { return tactics::run(battle::v1::Actor{4}); }
```

这里 `score(t)` 同时匹配当前命名空间的模板和实参所属命名空间提供的普通函数，重载决议优先选中后者。`(score)(t)` 对函数名加了括号，只走普通查找。限定调用 `tactics::score(t)` 也只走普通查找。

## 名称和重载

- `using a::f, b::f` 引入声明时可见的重载，在后续定义块仍然有效。之后新加的同名重载不会自动进入这组候选。已引入函数的前置声明可以在后面补定义。
- `using namespace a` 查找时会访问目标空间，允许看见在指令之后、使用之前加入的声明。更内层的同名声明可以遮蔽外层声明。循环或多条路径引入同一声明不会重复产生候选。
- `outer::f` 会一并检查 `outer` 的内联子命名空间。同名函数参与重载，同名且不同的对象或类型会产生歧义诊断。`::name` 从全局作用域开始。
- 有目标类型的取址按该签名筛选普通函数和模板，不基于参数类型追加查找。`f<>` 即使模板实参为空也只选择模板。

## 参数依赖查找（ADL）

未限定的函数调用可根据实参关联的类、基类、外层类、枚举、模板类型实参和函数参数等找到候选。内联命名空间与其父级、同一父级的其他内联空间互相关联。查找会看见这些空间中的 `using a::f`，同时忽略 `using namespace a`。C++20 的 `f<3>(obj)` 可在只有 ADL 可见模板时使用。

前端按翻译单元保存名字，模板体在实例化时解析。涉及声明时序的复杂两阶段查找、跨翻译单元的可见性与完整的友元注入没有覆盖。建议把模板依赖的普通声明放在模板定义之前。

正例位于 compiler/tests/corpus/namespaces 和 compiler/tests/corpus/modern/ns_*.cpp，歧义与错误用法的回归位于 compiler/tests/diagnostics_test.cpp。

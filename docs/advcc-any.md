# advcc 的 std::any

`<any>` 可以保留一个可复制的值。适合调用方和提供方提前约好实际类型、存储位置需要容纳不同类型的场合。类型集合固定时，使用 variant 能在编译期检查各个候选的处理逻辑。

```cpp
#include <any>

struct Score { int value; };

int decide() {
    std::any item = Score{20};
    if (auto p = std::any_cast<Score>(&item)) p->value += 22;
    return std::any_cast<const Score&>(item).value;
}
```

- 默认构造得到空对象。has_value() 查询是否有值，type() 返回类型标识，空对象对应 typeid(void)。类型标识规则见 docs/advcc-rtti.md。
- 可以从值、in_place_type 或 make_any 构造，也可用 emplace 替换内容。原位构造和 make_any 支持初始化列表。传入值按 decay_t 保存。传入数组会保存指向首元素的指针，调用方需要保证数组仍然存活。
- 复制创建独立的值，移动转移存储。reset() 释放当前内容并清空对象，swap() 交换内容。替换和销毁后不能继续访问此前得到的指针或引用。
- 传入 any 指针时，any_cast<T> 精确匹配保存的类型，忽略所请求类型的顶层 cv 限定。不执行数值转换或基类转换。空指针、空对象和类型不符都会返回空指针。
- 传入 any 对象时，any_cast<T> 按 T 返回值或引用。转换出错触发 TRAP 14。传入右值可以移动其中的值，any 本身仍然持有该类型。

每个对象在 VM 中占四个单元。三个单元用于值或堆指针，一个单元用于管理函数。较大的值走全局标量 new 和 delete，可用 -lnew 或程序自定义分配器。存储和类型查询与 std::function 共享，见 docs/advcc-callables.md。

验证位于 compiler/tests/corpus/ownership/any.cpp、compiler/tests/corpus/ownership/any_lifetime.cpp、compiler/tests/corpus/ownership/replaced.cpp、compiler/tests/targets/erased_failure.cpp 和 compiler/tests/targets/erased_identity。

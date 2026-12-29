# advcc 独占所有权

`<memory>` 提供 `std::unique_ptr<T, D>`、`std::unique_ptr<T[], D>`、`std::default_delete`、`std::make_unique`、`std::make_unique_for_overwrite` 和 `std::addressof`。分配方式沿用 docs/advcc-allocator.md。正常使用可链接 `-lnew`，也能用程序提供的全局分配运算符。

```cpp
#include <memory>
#include <utility>

int decide() {
    auto scores = std::make_unique<int[]>(5);
    scores[3] = 42;
    auto saved = std::move(scores);
    return saved[3];
}
```

默认删除器利用空基类优化。普通独占指针在 VM 中只占一个地址单元。支持有状态的函数对象、删除器左值引用和函数指针。指针默认使用元素的普通地址，暂不支持删除器自定义的 pointer 类型。

- 允许移动，禁止复制。移动赋值先用原删除器释放被替换的对象，再接管来源删除器。函数指针删除器需要在构造时提供。
- `release()` 仅转移地址，调用者负责后续释放。`reset()` 替换所有权并销毁旧对象，不要将自己已拥有的地址直接交回。
- 标量转换要求指针可转换，按基类地址进行调整。用基类默认删除器释放派生对象时要有虚析构。数组转换只允许相同元素类型的合法限定转换。
- 比较使用持有的指针，支持与 `nullptr` 比较。`std::hash` 与 `get()` 的指针散列一致。可直接将独占指针用于 `set` 和 `unordered_set` 的键。
- `make_unique` 值初始化对象或数组。`make_unique_for_overwrite` 执行默认初始化，读取普通标量前应先写入。
- 仅在实际执行析构时释放。VM 故障不会展开调用栈，脚本实例结束也不执行全局析构。

覆盖用例位于 compiler/tests/corpus/ownership。

## 原始存储区

`std::to_address` 接受普通对象指针，也能沿 `operator->` 取地址。用全局分配函数获取足够的存储空间后，可以调用 `std::construct_at` 原位构造对象，配对调用 `std::destroy_at` 析构，再将原地址交回同一个分配器。构造和析构都不会替调用方分配或释放这段空间。定长数组支持无参构造和逐元素析构。

批量操作包含 `uninitialized_copy`、`uninitialized_move`、`uninitialized_fill`、`uninitialized_default_construct`、`uninitialized_value_construct`、`destroy` 和对应的 `_n` 版本。目标区间必须有足够的未初始化空间。移动后源对象仍然存活。标量的默认初始化不承诺初值，值初始化才清零。VM 故障直接结束实例，因此不尝试异常回滚。

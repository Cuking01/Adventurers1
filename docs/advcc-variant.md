# 脚本库的 std::variant

`#include <variant>` 提供运行时的互斥候选值。策略可以直接返回不同形状的决定。例如把等待、使用技能和本轮无建议放在同一个类型里。

```cpp
#include <variant>

struct Wait { int ticks; };
struct Use { int ability; int target; };
using Plan = std::variant<std::monostate, Wait, Use>;

int choose(int slot) {
    Plan plan;
    if (slot < 0) plan = Wait{2};
    else if (slot < 5) plan = Use{3, slot};
    if (const auto* use = std::get_if<Use>(&plan)) return use->target;
    return -1;
}
```

## 候选与构造

- 模板接受非空类型列表，主要面向 2～4 种候选。支持数值、指针、普通记录及能按需构造、赋值、销毁的类。引用、数组、void 和顶层 const 类型不可用。需要引用时可传指针或 `std::reference_wrapper`。
- 默认构造对第 0 个类型做值初始化。可以把 `std::monostate` 放在开头表示空状态。它是一个真实候选，索引为 0，也需要访问器处理。
- 直接传值构造或赋值时，`std::decay_t<U>` 必须精确匹配一个候选。脚本不实现标准库完整的转换排序。需要数值转换时显式转换，或用 `std::in_place_type<T>`、`std::in_place_index<I>` 传构造实参。类型是否重复按脚本类型判定，例如脚本中的 `long long` 和 `int` 为同一类型。
- `emplace<T>(args...)` 和 `emplace<I>(args...)` 先销毁旧值，再原地构造并返回新值的引用。实参应当在旧对象销毁后依然有效。赋值到相同索引时调用该候选的赋值操作。复制或移动整个 variant 时按活跃索引分派，移动不重置来源的索引。
- 只构造和销毁当前活跃的对象。候选无需全部可默认构造。使用复制或移动操作时，所有候选都应具备对应的操作。访问器、析构和原地构造依赖候选的实际代码，前端无法提前模拟完整的标准类型特征。

## 读取与访问

| 接口 | 语义 |
| --- | --- |
| `index()`、`std::holds_alternative<T>(v)` | 读取当前索引或检查活跃类型 |
| `std::get<I>(v)`、`std::get<T>(v)` | 返回引用，保留 const 和左右值类别。活跃索引不符会触发 VM 故障码 7 |
| `std::get_if<I>(&v)`、`std::get_if<T>(&v)` | 返回指针。若传入空指针或索引不符，返回空指针 |
| `std::visit(visitor, v)` | 单个 variant，转发访问器和值，以 `std::invoke` 调用一次。所有候选的返回类型和值类别必须一致，允许 void 或引用 |
| `std::variant_size_v<V>`、`std::variant_alternative_t<I, V>` | 编译期的候选数量及指定索引类型，也可使用对应的类模板 |

重复类型按索引区分。按类型访问要求该类型恰好出现一次。替换或销毁候选后，之前取得的指针和引用不再可用。脚本没有异常恢复，正常构造后 `valueless_by_exception()` 返回假。错误不会转换为可捕获的 `bad_variant_access`。

暂不提供多 variant 联合访问、显式返回类型的 `visit<R>`、variant 间比较、哈希、专用 swap 和常量表达式中的构造与访问。

## 存储与计费

对象本身使用一个索引单元和所有候选中最大的 `sizeof(T)` 个单元。无需堆分配，候选自身的内存申请另计。令 K 为候选数量。索引查询和已知类型的访问耗时为 O(1)，销毁、按活跃索引复制和访问器分派的额外开销为 O(K)。

compiler/tests/corpus/variant/dispatch.cpp 中的 `Plan` 占 3 个 VM 单元。下表是基于 bf002fd 的一次本地计费，包含入口、候选切换、访问器和作用域退出时的析构。构造方案与优化器变化会影响具体数字。

| evaluate 参数 | 分支 | -O0 | -O1 | -O2 |
| ---: | --- | ---: | ---: | ---: |
| 8 | 保留 monostate | 155 | 135 | 41 |
| -1 | 切换到 Wait | 251 | 221 | 69 |
| 3 | 切换到 Use | 291 | 254 | 79 |

```sh
advcc -O2 --entry evaluate --arg 3 --stats --run compiler/tests/corpus/variant/dispatch.cpp
python3 compiler/tests/differential.py --advcc build/advcc/advcc --suite variant --check-headers --ubsan --cxx g++ --cxx clang++
```

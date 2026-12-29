# advcc 回调对象

`<functional>` 提供三种运行时可替换目标的回调。形参和返回值写为 `R(Args...)`。首版支持无 cv 和引用限定的签名。

| 类型 | 保存内容 | 复制 | 适用场合 |
| --- | --- | --- | --- |
| std::function_ref | 借用对象的地址或普通函数指针，另存调用入口，共两格 | 共享目标 | 同步调用、遍历和筛选 |
| std::function | 拥有目标，附带调用和管理入口 | 复制目标 | 需要复制的策略或谓词 |
| std::move_only_function | 拥有目标，附带调用和管理入口 | 只能移动 | 捕获 unique_ptr、队列存储任务 |

```cpp
#include <functional>
#include <memory>

int apply(std::function_ref<int(int)> op, int value) {
    return op(value);
}

int choose() {
    int bonus = 5;
    auto score = [bonus](int hp) { return hp + bonus; };
    std::move_only_function<int()> task =
        [p = std::make_unique<int>(8)] { return *p; };
    return apply(score, task());
}
```

借用对象必须活到最后一次调用结束。临时 lambda 可以直接传给同步函数，保存后下一条语句再使用就可能悬空。普通函数指针按值保存。要在拥有型包装中显式共享同一个对象，可以传入 std::ref。

两个拥有型包装都占五格。能移动或复制并且不超过三格的目标直接存入包装。更大的目标或既不能移动也不能复制的对象单独分配，由全局 operator new/delete 管理。后者可传 std::in_place_type 给 move_only_function 原地构造。只有用到动态分配的代码才需要 -lnew 或自行提供分配运算符。

function_ref 的构造允许借用临时闭包，但必须在临时对象销毁前完成调用。后续赋值只接受另一份同类型包装或普通函数指针，避免把临时闭包的地址存到下一条语句。

未限定的 move_only_function 签名要求目标既能按左值调用，也能按右值调用。原地构造支持 initializer_list 加后续实参，可以存放连移动构造都被删除的目标。仅提供左值调用运算符的对象仍可由 function 持有。

允许空的拥有型包装，可用布尔上下文或与 nullptr 比较来检测。调用空包装和用空函数指针构造 function_ref 会触发 TRAP 12。包装调用复用 std::invoke_r 的成员访问、引用返回和 void 规则。暂不提供函数签名推导或 function_ref 的非类型模板参数绑定。

用例位于 compiler/tests/corpus/erasure。contracts.cpp 检查非法赋值和原地构造约束，storage.cpp 交替放入含 const 成员的小对象与堆对象，并用当前目标给自身赋值。原生编译器未提供 C++26 function_ref 时，借用用例通过 std::function 配合 std::ref 对照调用结果。

std::function::target_type() 返回存储类型的标识，空包装返回 typeid(void)。target<T>() 查询实际目标，类型不匹配时返回空指针。包装函数指针时 T 应为指针类型，得到的是指向该指针的地址。重置、替换或销毁包装后不要再访问旧目标。move_only_function 和 function_ref 无目标查询接口。

查询复用目标的管理函数，包装对象大小和每次调用的分派路径保持不变。compiler/bench/stdlib/costs.py 的 callback 样例在加入查询前后，各组均创建一次包装并调用 32 次。固定使用提交 f0a6da6 的 advcc 和 -O2 时，function 从 601 增至 603，move_only_function 从 602 增至 603，function_ref 保持 568。

补上赋值与原地构造约束、区分未初始化槽位与活对象之后，使用 5eea463 对应的工具链执行同一个 -O2 样例。修改前后的输出完全相同，function 和 move_only_function 各消耗 602。

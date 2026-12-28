# advcc 脚本堆

默认库 libnew.a 接管各 VM 实例的栈后空间，为编译器处理 new 和 delete 提供底层存储。分配、释放和查询均在 VM 中执行，按普通脚本指令计费。实例初始化后，多次决策共享同一个堆。

## 使用方式

普通 new / delete 和 new[] / delete[] 已隐式声明。使用默认实现时把 `-lnew` 放在使用它的对象和库之后。只包含声明不占用池空间。分配器依靠普通脚本函数和全局单元工作，VM 实例的内存容量固定。若编译期已知的数组长度容不下初值，编译器直接报错。请求超出索引范围、动态长度不足、剩余容量不足或分配器返回空指针时，普通 new 触发 trap 2，实例永久失效。delete 可以接收值为空的对象指针。数组形式会逆序析构。通过次要基类指针 delete 需要虚析构函数，释放前调整回完整对象的起始地址。

```cpp
#include <new>
struct Slot {
    int score = 2;
};

int decide(int count) {
    auto p = new Slot[count];
    int total = 0;
    for (int i = 0; i < count; ++i)
        total += p[i].score;
    delete[] p;
    return total;
}
```

在自有存储上使用 `new (p) T(args...)` 只调用构造过程，无需包含脚本堆头文件。调用方保证区域可写、大小合适，并负责显式析构与管理存储。placement new[] 也不附加长度字段。当前不支持类专属分配、带大小的释放、nothrow 形参或异常。

## 链接与替换

~~~sh
build/advcc/advcc -O2 --run compiler/tests/corpus/allocation/scalars.cpp -lnew
~~~

默认情况下，`<new>` 提供显式声明和堆查询接口。compiler/lib 下的四个全局运算符和 heap.cpp 各自编成独立的归档成员。默认数组版本转发给对应的标量运算符。玩家可以只提供一对标量运算符，并链接 `-lnew` 取得数组转发函数。只有依赖默认堆的成员或脚本引用堆接口时才抽取 heap.o。缺少实际调用的定义时链接失败。用自己的 .cpp 或库定义用到的全局运算符即可完全替换，省略 -lnew。参数中的大小按 VM 单元计数，数组分配已计入长度单元。数组释放接收含长度单元的原始地址。

~~~cpp
void* operator new(unsigned);
void* operator new[](unsigned);
void operator delete(void*);
void operator delete[](void*);
~~~

以下容量查询和直接分配接口属于内置实现。自定义库只需实现脚本实际引用的接口。

## 接口

| 入口 | 约定 |
|---|---|
| `__adv_heap::allocate(unsigned cells)` | 返回至少能容纳 cells 个单元的区域起点。零按一个单元处理。没有合适的连续空间时返回 nullptr |
| `__adv_heap::deallocate(void* storage)` | 释放由 allocate 返回且尚未释放的区域。传入 nullptr 时无操作 |
| `__adv_heap::available()` | 当前所有空闲块的可分配载荷之和 |
| `__adv_heap::largest_available()` | 当前单次分配能申请的最大载荷。无可用空间时返回零 |

直接调用默认 `::operator new(n)` 或 `::operator new[](n)` 只申请原始存储，失败时返回 nullptr。玩家可以检查结果后自行 placement new，随后显式析构并调用配对的释放函数。编译器负责处理普通 new 分配失败时的 VM 故障，以及对象的构造、析构和数组长度。释放时须传入原始起点，不能传入数组内部地址或重复释放。分配器不检查无效释放，不会清零复用区域。写入前不要读取载荷。

## 容量

兼容已有脚本，在首次包含头文件前显式定义 ADVCC_HEAP_CELLS 会引入头文件中的 inline 实现，此时无需 -lnew。各文件应使用相同的配置。取值为非负整数，低于 3 时禁用堆且不预留数组。修改容量需要重新编译脚本。

```cpp
#define ADVCC_HEAP_CELLS 32
#include <new>

int main() {
    auto data = static_cast<unsigned*>(__adv_heap::allocate(3));
    if (!data) return -1;
    data[0] = 5;
    int score = data[0] + 2;
    __adv_heap::deallocate(data);
    return score;
}
```

默认库在初始化时读取 VM 元数据单元 7 和 8，缓存堆首地址和长度。ADVCC_HEAP_CELLS 此时为运行期表达式。默认 8192 格内存扣除 64 格保留区、512 格栈和分配器的两个全局单元后，若无其他全局变量，堆有 7614 格，首次最多可分配 7612 格。堆不足 3 格时不写入管理数据，可用容量为零。显式设置 --stack-words 可调整栈与堆的分界。

- 第 0 格保存空闲链表的头偏移。每个块的第一格保存块末端偏移，指向该块之后的位置。空闲块借用第一格载荷存后继偏移。数组长度表示链尾。
- 初始单块载荷为总格数减 2，上述布局为 7612 格。单格申请最多同时保留 3806 个。编译器为 new[] 另在载荷起始处保存一格数组长度，默认空堆最多容纳 7611 格元素数据。动态长度计算还需由编译器检查乘加是否溢出。
- 每次申请从低地址开始，遇到足够大的空闲块就从前端分配。剩余空间至少有两格才拆成新的空闲块，单独余下的一格会随原块一起释放。
- 释放时按地址插回链表，同时合并两侧相邻的空闲块。合并会回收多余的块头。若两个各有三格载荷的空闲块被已用块隔开，available 返回 6，largest_available 只返回 3。

有 F 个空闲块时，分配、释放和两项查询的最坏时间均为 O(F)，辅助空间为 O(1)。预算中断仍遵守 docs/strategy-vm.md 中已写入数据保留的规则。分配及后续对象构造没有事务回滚，执行中断可能留下未释放的区域。

## 回归

compiler/tests/corpus/allocator 中的用例让 GCC、Clang 和 advcc 使用同一个分配器。原生测试按 unsigned 数组元素计数，指针差也以元素为单位，不要求宿主 unsigned 与脚本单元等宽。

```sh
python3 compiler/tests/differential.py --suite allocator --advcc build/advcc/advcc --cxx g++ --cxx clang++ --ubsan
build/advcc/advcc -O2 --run --stats compiler/tests/corpus/allocator/mixed.cpp
build/advcc/advcc -O2 --run --repeat 3 compiler/tests/corpus/allocator/global.cpp
```

混合用例在 41 格内存中执行 96 次操作，校验仍在使用的载荷并在最终释放后检查可用空间。全局初始化用例同一实例连续三次输出 10、13、16，可检查缓存是否跨决策保留。

## 类型查询和数组别名

`requires { ::new T; }`、`requires { delete p; }` 和 decltype 只检查类型与初始化，不调用脚本分配器，不需要包含 <new>。在实际执行的常量表达式中，new 与 delete 仍会报错。默认初始化必须单独检查，例如可以值初始化 const int，却不能直接写 `new const int`。单个对象分配本身不需要销毁结果，数组还要能销毁已构造的元素。

`using Row = int[4]` 后，`new Row` 分配四个 int 并返回 int*，调用方使用 `delete[]`。再定义 `using Grid = Row[2]` 时，`new Grid` 的结果为 Row*。普通数组别名和多维数组共享长度单元、布局以及逆序析构逻辑。

使用花括号初始化时，`new Row[1]{1, 2}` 会把两个初值放入同一行，其余两个元素补零。`new Row[]{{1}, 2, 3}` 由分组后的行数推导出两行。若首维是运行期参数，也按分组后的行数检查容量，检查通过才求值各项初值。placement new[] 使用相同规则。

compiler/tests/corpus/allocation/array_alias.cpp 验证数组分配、逆序析构和多维数组下标。compiler/tests/corpus/constraints/allocation.cpp 检查默认初始化、删除的构造和析构、数组及无副作用的类型查询。

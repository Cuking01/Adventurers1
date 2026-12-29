# advcc 双端队列和容器适配器

队列和栈默认使用 std::deque，优先队列默认使用 std::vector 和 std::less。适配器保留底层容器参数，可替换优先队列比较器。容器沿用全局分配运算符，编译时链接 -lnew 或提供自己的分配实现。

```cpp
#include <queue>
#include <stack>

int choose() {
    std::queue<int> tasks;
    tasks.push(3);
    tasks.push(7);
    std::priority_queue<int, std::vector<int>, std::greater<int>> ready;
    while (!tasks.empty()) {
        ready.push(tasks.front());
        tasks.pop();
    }
    return ready.top();
}
```

## 分段存储

deque 的目录按 2 的幂次扩展，初次分配容纳 4 块。每块按需分配。元素大小不超过 2 格时每块存 8 个元素，不超过 8 格时存 4 个，更大的元素单独占一块。首尾移除使块变空时立即释放该块。clear 保留目录，shrink_to_fit 可以缩小或释放目录。

首尾插入分摊常数时间。扩展或重排目录只移动块指针，既有元素的地址保持不变。首尾插入后需要重新获取迭代器。双端迭代器保存目录、掩码和逻辑下标，支持随机访问和反向遍历。连续内存需求仍可用 vector 或 inplace_vector。

中间单个插入与区间删除搬动靠近端点的一段。批量插入先在末尾构造，再旋转至目标位置。at 越界触发 TRAP 9。空容器上的 front、back、top、pop 和越界下标由调用者避免。

优先队列构造时批量建堆，后续 push、emplace 与 pop 分别用 push_heap 和 pop_heap 维护堆序。stack、queue 和 priority_queue 支持 from_range 构造和 push_range。优先队列批量追加后重新建堆一次。范围输入和推导示例见 docs/advcc-range-containers.md。首版没有 Allocator 参数。

deque 可从迭代器对和初始化列表推导元素类型。stack 和 queue 可从已构造的容器或输入迭代器对推导。priority_queue 支持同时传入比较器和容器，也可传入迭代器对及可选的比较器与容器。迭代器的元素类型由 iterator_traits 给出。

## 验证

用例位于 compiler/tests/corpus/adapters 及 compiler/tests/corpus/llvm 的 *_deduce.cpp。steps.cpp 逐步对照定长数组，检查从两端增删、反复绕回和缩小目录的结果。可按需增加步数。

```sh
build/advcc/advcc -O2 --run --budget 1000000000 -DDEQUE_STEPS=5000 \
    compiler/tests/corpus/adapters/steps.cpp -lnew
```

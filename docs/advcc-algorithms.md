# advcc 脚本算法

compiler/stdlib/algorithm 和 compiler/stdlib/numeric 提供适合小队策略的算法。接口位于 std，传入内建数组的元素指针或 std::array 的迭代器。区间采用左闭右开形式 `[first, last)`，长度记为 n。

## 按预算选取行动

如果所有行动价值相同、消耗非负，可以先按消耗排序，计算每个前缀的总开销，再二分找出预算允许的最大数量。

```cpp
#include <algorithm>
#include <numeric>

int main() {
    int costs[] = {2, 7, 3, 6};
    int* end = costs + 4;
    std::sort(costs, end);
    std::partial_sum(costs, end, costs);
    return static_cast<int>(std::upper_bound(costs, end, 8) - costs);
}
```

排序并原地求和后，数组为 2、5、11、18。第一个大于 8 的元素位于下标 2，因此可以选两次行动。允许负消耗时，前缀和可能不再有序。

## 接口与开销

下表假定一次比较、回调和元素移动的成本固定。第二段区间或模式的长度记为 m。脚本中的循环、对象操作和回调均消耗 VM 指令预算。

| 接口 | 行为 | 时间 |
|---|---|---|
| sort | 短序列插入排序，长序列可回退到堆排序 | 有序或严格逆序 O(n)，最坏 O(n log n) |
| stable_sort | 保留等价项的相对次序，长序列原地分段合并 | 有序或严格逆序 O(n)，最坏 O(n log² n) |
| is_sorted、is_sorted_until | 检查是否有序，后者返回第一个比前项更靠前的位置或 last | 最多 n−1 次比较，空区间零次 |
| min、max、minmax 的非空列表重载 | 返回最值的副本。min 和 max 取第一个等价项，minmax 取首个最小项和末个最大项。空列表触发 VM trap 8 | O(n) |
| minmax_element | 一次找出第一个最小项和最后一个最大项，空区间返回两个 last | 成对比较，非空时最多 ⌊3(n−1)/2⌋ 次 |
| partial_sort | 选出前 k 项并按顺序放在开头，尾部顺序未指定 | k > 0 时 O(n log(k+1))，k = 0 时 O(1) |
| partial_sort_copy | 将最优的前 k 项排序后写入独立的输出区间，返回输出的逻辑终点。k 为输出容量 | k > 0 时 O(n log(min(n,k)+1))，k = 0 时 O(1) |
| make_heap | 在原区间内建堆，默认把最大项放到开头 | O(n) |
| push_heap、pop_heap | 把新增尾项纳入堆、把堆顶移到区间尾项 | O(log n) |
| sort_heap | 把已有的堆原地排成有序序列 | O(n log n) |
| is_heap、is_heap_until | 检查堆或找到首个违反堆序的子节点 | O(n) |
| nth_element | 将指定位置放上完整排序时的等价项，两侧组内顺序未指定 | 平均 O(n)，最坏 O(n log n) |
| lower_bound、upper_bound | 分别返回第一个不排在键之前的位置、第一个排在键之后的位置 | O(log n) |
| equal_range | 在有序区间中返回与键等价的整个子区间。找不到时两个迭代器指向同一个插入位置 | O(log n) |
| binary_search | 检查是否存在与键等价的元素 | O(log n) |
| adjacent_find | 找出第一对匹配的相邻元素，返回前一个元素的位置 | 最多 n−1 次比较，空区间零次 |
| find_first_of | 从输入起点找出第一个匹配任一候选的元素 | 最多 n×m 次比较 |
| search、find_end | 在输入中找出第一段、最后一段匹配模式的连续序列 | 0 < m ≤ n 时最多 m×(n−m+1) 次比较 |
| search_n | 找到连续满足条件的指定数量的元素。数量非正时返回起点 | 最多 n 次比较 |
| mismatch | 返回两段区间首次不匹配的位置，全部匹配到较短区间的末尾时返回相应终点 | 两个终点都给定时最多 min(n, m) 次比较 |
| lexicographical_compare | 按字典序比较两个区间。共同前缀相等时较短者在前 | 最多 2×min(n, m) 次比较 |
| any_of、all_of、none_of | 依次测试谓词，得到答案即停止。空区间依次返回 false、true、true | 最多 n 次调用 |
| copy、copy_if | 依原顺序输出全部或满足条件的元素，返回输出尾迭代器 | O(n) |
| remove、remove_if | 保序移除等于给定值或符合谓词的项，返回新的逻辑终点 | n 次比较或谓词调用 |
| unique | 每段连续等价项保留第一项，返回新的逻辑终点 | 非空时 n−1 次比较 |
| partition、stable_partition | 符合谓词的项移到前面，返回分界位置。后者保持两组各自的相对顺序 | 均调用谓词 n 次，前者 O(n)，后者最坏 O(n log n) |
| partition_copy | 将两组保序写入两个输出区间，返回两个输出终点 | O(n) |
| is_partitioned、partition_point | 检查区间是否已分组、在已分组区间中二分查找分界 | 分别为 O(n)、O(log n) |
| fill、fill_n | 用给定值填充区间或指定数量的元素。fill_n 返回填充后的尾迭代器，数量非正时直接返回起点 | O(n) |
| transform | 支持一元映射和两个区间的逐项组合，返回输出尾迭代器 | O(n) |
| reverse | 原地反转，奇数长度的中间元素保持原位 | 向下取整的 n/2 次交换 |
| rotate | 将 middle 及之后的部分移到开头，返回原前段在新排列中的起点 | O(n) |
| next_permutation、prev_permutation | 原地生成字典序的下一种、上一种排列，越过端点时复位并返回 false | 每次 O(n) |
| is_permutation | 检查两段序列的元素与重复次数是否都相同 | 顺序一致时 O(n)，最坏 O(n²) |
| merge | 按比较规则保序合并两个有序区间，等价项中左侧在前 | O(n+m) |
| inplace_merge | 在原区间内稳定合并相邻的两段有序记录 | 最坏 O(n log n)，调用栈深度 O(log n) |
| includes | 检查右侧的每种元素在左侧是否都有足够数量 | O(n+m) |
| set_union、set_intersection、set_difference、set_symmetric_difference | 按等价项的重复次数生成并集、交集、差集或对称差集，返回输出终点 | O(n+m) |
| reduce | 把一段区间归约为一个值。默认相加，省略初值时用元素类型的值初始化结果 | O(n) |
| transform_reduce | 先映射元素或配对计算，再归约为一个值。两段区间的默认运算为乘积求和 | O(n) |
| partial_sum | 依次输出前缀累积值，默认相加。累积量使用输入元素类型 | O(n) |
| adjacent_difference | 先复制首项，之后输出当前项减前项。自定义运算按当前项、前项传参 | O(n) |
| inclusive_scan、exclusive_scan | 输出包含当前项、排除当前项的前缀累积值，后者必须提供初值 | O(n) |
| transform_inclusive_scan、transform_exclusive_scan | 先逐项映射，再按上述规则累积，省去中间数组 | O(n) |

数值头文件还提供 iota、accumulate 和 inner_product，已有接口与其他脚本库边界见 docs/advcc-stdlib.md。

## 排序和查找

32 项以内的序列使用插入排序，只额外保留一个待插入元素。长序列先检查有序和严格逆序，严格逆序可以直接翻转。如果相邻元素间只有一两处逆序，先检查交换一对元素能否在保持稳定性的同时恢复有序，否则尝试限制总移动量的插入排序。少量相邻逆序也可能需要大量移动，例如将两个已经排好序的半区对调。达到移动上限后仍可切换到通用排序。只需最优目标时，可直接使用 min_element 或 max_element。

一般情况下，长序列的 sort 使用原地堆排序。平分时要保留站位顺序，请显式调用 stable_sort。它先分别排好每段 16 项的初始序列，逐步翻倍合并宽度，合并时只递归处理较小的子问题。两个接口都不依赖堆分配。低优化档或使用大型元素时，稳定排序可能需要调高程序栈，实测费用见 docs/advcc-stdlib-costs.md。compiler/tests/corpus/algorithms/ranking.cpp 展示了捕获目标距离的泛型比较器。

比较器 `less(a, b)` 表示 a 严格排在 b 之前。两个方向都为假时视为等价。比较器要满足严格弱序，同一轮计算中排序依据应保持不变。分数可能为 NaN 时先规定这类分数排在何处。二分查找须使用与排序一致的顺序。异构键查找时，lower_bound 调用 `less(元素, 键)`，upper_bound 调用 `less(键, 元素)`，binary_search 和 equal_range 需要两种调用均可用。

## 在行动记录中查找

给定一段技能编号记录，可以用 `find_end` 查最近一次出现特定组合的位置。查找会考虑相互重叠的匹配。

```cpp
#include <algorithm>

int main() {
    int history[] = {2, 1, 3, 1, 3, 1};
    int pattern[] = {1, 3, 1};
    auto end = history + 6;
    auto found = std::find_end(history, end, pattern, pattern + 3);
    return found == end ? -1 : int(found - history);
}
```

组合的起点分别为 1 和 3，`find_end` 返回后一处，换成 `search` 则返回前一处。非空模式找不到时，两者都返回输入终点。空模式用 `search` 得到输入起点，用 `find_end` 得到输入终点。以上完整入口用 2f9ba04 的编译器和当前脚本头运行，-O0、-O1、-O2 分别消耗 388、226、141 条指令。

默认匹配使用 `==`。也可以传入谓词 `matches(记录, 模式元素)`，例如按技能编号查找含有多个字段的行动。待查元素类型可以和记录不同，见 compiler/tests/corpus/algorithms/search_events.cpp。`search(first, last, searcher)` 支持自定义查找器，它以两个迭代器为参数，返回匹配区间。这个重载的复杂度取决于查找器本身。

`mismatch` 支持为两个区间分别传入起点和终点，或只为第二段传入起点。后一种写法要求第二段至少有 n 个元素。两者都可在末尾追加二元谓词。见 compiler/tests/corpus/algorithms/mismatch.cpp。

## 从候选集合中选前几项

需要排好序的前 k 项时，调用 `partial_sort(first, first + k, last)`。它将前 k 个位置作为堆，每发现更优项就替换堆顶，最后对堆排序。只关心第 k 项或分界时，可用 `nth_element(first, first + k - 1, last)`，这里 k 从 1 开始。它将元素分成严格更优、等价和严格更差三组，只处理仍含目标位置的一组。连续分割超过对数层数时改用堆选，长度不超过 8 时直接插入排序。

如果原始候选需要复用，`partial_sort_copy(first, last, out, out_end)` 只借用输出区间前部建堆，保持输入不变。输入和输出不要重叠。若有 n 项候选、输出容量为 k，返回值为 `out + min(n, k)`。见 compiler/tests/corpus/algorithms/heap_copy.cpp。

这几种选择都不保证同分项的相对顺序。若必须选定同一个角色，在比较器中用站位或唯一编号打破平局。调用 nth_element 后，左侧每项都不劣于目标项，右侧每项都不优于目标项。传入 last 作为目标位置时无需选取任何项。

下面的脚本在 16 个值里找第三小的值。保留其他代码，将中间一行替换为表中调用，三种方式均得到 2。

```cpp
#include <algorithm>
int main() {
    int values[] = {9, 3, 6, 4, 9, 2, 8, 5, 3, 8, 7, 0, 3, 2, 4, 1};
    std::nth_element(values, values + 2, values + 16);
    return values[2];
}
```

| 调用 | -O0 | -O1 | -O2 |
|---|---:|---:|---:|
| std::sort(values, values + 16) | 3,192 | 2,139 | 924 |
| std::partial_sort(values, values + 3, values + 16) | 1,460 | 917 | 392 |
| std::nth_element(values, values + 2, values + 16) | 1,237 | 907 | 340 |

表中为使用 2f9ba04 的编译器和当前脚本头运行 `advcc --run --stats` 得到的完整入口执行费用。数据顺序、回调、元素布局和编译器版本都会影响结果。队伍较小时，已排序的输入可能更适合插入排序。

## 用投影重排名单

已明确要改动候选列表时，可以把数据成员指针传给 `std::ranges::partial_sort`。下面选出生命值最低的两个单位，结果为 24。只读取排好序的两个位置。

~~~cpp
#include <algorithm>

struct Actor { int id, hp; };

int main() {
    Actor team[] = {{1, 45}, {2, 18}, {3, 83}, {4, 31}, {5, 60}};
    std::ranges::partial_sort(team, team + 2, {}, &Actor::hp);
    return 10 * team[0].id + team[1].id;
}
~~~

- `std::ranges::sort`、`stable_sort`、`partial_sort` 和 `nth_element` 共用普通版本的排序或选取算法。支持传整个区间或分别传迭代器和哨兵。后两者还需在首个参数后传分界迭代器。比较器和投影可选，默认用小于比较和原值。
- 投影遵循 `std::invoke` 的调用规则。可以取字段、调用只读成员函数，或传递普通可调用对象。投影会按比较需要重复执行，昂贵的评分宜预先计算。
- 四个入口都返回末尾迭代器，临时所有者的结果为 `std::ranges::dangling`。要求可写的元素引用和随机访问。不同类型的哨兵可能需要先走一遍区间。传入只读 span 对象可以修改它引用的可写元素，不能通过 `span<const T>` 修改元素。
- 只有 stable_sort 保证维持同分者的相对顺序。若选取边界有同分者且要固定名单，比较时还需检查次要排序键。用例见 compiler/tests/corpus/modern/ranges_selection*.cpp。

## 反复选取下一项行动

当队伍持续新增行动、每次只需取出一项时，可以在固定容量数组内维护一个堆。用 `make_heap(first, last, less)` 初始化，之后每次操作使用同一排序规则。默认规则让最大项在堆顶。要让最早的事件排在堆顶，可以让 `less(a, b)` 在 a 晚于 b 时返回真，再用事件编号处理同时发生的事件。

- 加入行动时，先检查数组还有空间，把新值写到原终点，将终点向后移动一格，再调用 `push_heap(first, last, less)`。除了新增尾项，原来的部分必须已经是堆。
- 取出行动前要确保堆非空。调用 `pop_heap(first, last, less)` 后执行 `--last`。此时 `*last` 保存刚刚取出的值，`[first, last)` 仍然是堆。两个操作都只移动元素，脚本需要自己记录当前终点。
- 修改了仍在堆内的优先级时，可重新调用 `make_heap`。检查时，`is_heap_until` 返回第一个满足 `less(父项, 子项)` 的子节点，全部满足堆序时返回终点。
- 需要一次读出全部有序结果时可调用 `sort_heap`。默认最大堆会排成升序。如果接着用作堆，要先恢复堆序。

堆内部的具体排列以及同优先级项目的先后顺序可能因实现而异。完整的事件队列示例见 compiler/tests/corpus/algorithms/heap_orders.cpp，按外部表查询优先级的例子见 compiler/tests/corpus/algorithms/heap_reference.cpp。

这六个接口也支持 `std::ranges` 写法。可以传整个区间或首迭代器和哨兵，也可以追加比较器和投影。例如从任务表取出最早到期的一项。

~~~cpp
#include <algorithm>

struct Task { int id, tick; };

int main() {
    Task queue[] = {{1, 8}, {2, 3}, {3, 6}};
    auto later = std::ranges::greater{};
    std::ranges::make_heap(queue, later, &Task::tick);
    auto last = std::ranges::pop_heap(queue, later, &Task::tick);
    --last;
    return last->id;
}
~~~

结果是 2。make_heap、push_heap、pop_heap 和 sort_heap 都返回传入区间的原终点。带独立哨兵时可能需要额外遍历以获取终点。频繁插入或弹出时，适合直接传入同类型的首尾迭代器。只读区间也能使用 is_heap 和 is_heap_until。用例见 compiler/tests/corpus/modern/ranges_heap*.cpp。

## 枚举行动顺序

从最小的排列开始，在每次循环中评估当前顺序，再用 `next_permutation` 生成下一种。若起始顺序未排序，会从当前顺序继续，遇到最后一种后恢复到最小排列并返回 false。`prev_permutation` 反向遍历。比较器判为等价的元素互换时不会形成一种新的排列。

```cpp
#include <algorithm>
int main() {
    int slots[] = {0, 1, 2, 3, 4};
    int count = 0;
    do {
        ++count;
    } while (std::next_permutation(slots, slots + 5));
    return count;
}
```

5 个不同站位共有 120 种排列。这个入口只计数，使用 2f9ba04 的编译器和当前脚本头，-O0、-O1、-O2 分别消耗 21,338、14,242、6,647 条指令。实际策略还要为每次评分预留预算，站位数增加时排列数按阶乘增长。

只在意两组选择是否相同、允许顺序不同，可以调用 `is_permutation`，无需真的枚举。它保留重复次数，接受两段完整区间，也接受只传第二段起点的写法，后者要求第二段至少有 n 个元素。自定义二元谓词必须给出等价关系。

## 合并有序记录

`merge`、`includes` 和四种集合运算要求两个输入区间按同一规则排序。写入结果时要准备独立且容量足够的输出区间。若某个键在两段输入中各有 a、b 次，输出数量如下。

| 操作 | 数量 | 如何选择记录 |
|---|---:|---|
| merge | a+b | 左侧全部，接着右侧全部 |
| set_union | max(a,b) | 左侧全部，接着右侧超出 a 的尾部 |
| set_intersection | min(a,b) | 左侧起始的配对项 |
| set_difference | max(a−b, 0) | 左侧未配对的尾部 |
| set_symmetric_difference | `abs(a−b)` | 数量更多一侧未配对的尾部 |

同一时刻的行动需要全部保留时用 `merge`。若要从队伍记录中扣除已失效的站位编号，可以用 `set_difference`。两侧可以使用不同类型，比较器需要支持这两个类型之间的双向比较。见 compiler/tests/corpus/algorithms/ordered_merge.cpp 和 compiler/tests/corpus/algorithms/set_records.cpp。

两支队伍的记录已相邻存放时，可用 `inplace_merge(first, middle, last, earlier)` 合并。左右两段 `[first, middle)` 和 `[middle, last)` 都要按 `earlier` 排序。合并后同一时刻左段行动仍在右段之前，每段内部的相对次序也保持不变。见 compiler/tests/corpus/algorithms/inplace_merge.cpp。

脚本库在两段已衔接有序时直接返回。其他情况下，按较长一段的中点分割，在另一段二分查找切口，旋转中间两块后分别归并。单项可直接插入。整个过程不分配堆内存，也不需要另备输出数组。

## 过滤、分组与累积

remove 和 unique 只压缩有效前缀，数组实际长度和对象寿命不变。后续操作应使用返回的终点。尾部对象可能被移走，不要读取其值。按值移除时，如果值来自待处理数组，先复制到独立变量，避免重排期间比较基准被覆盖。unique 只比较相邻的等价项，需要全局去重时可先按同一规则排序。

原地分组使用 partition，若组内还要沿用原站位顺序则用 stable_partition。后者递归处理左右半段，通过 rotate 将左侧未命中后缀与右侧命中前缀交换。递归占用 O(log n) 层 VM 栈。旋转按置换环移动，只临时保存一个元素。上述筛选和排序算法本身不申请动态内存，原地重排支持只有移动操作的元素。

例如消耗依次为 2、3、4，已有消耗为 5。以 5 为初值、加法为运算，exclusive_scan 生成每次行动之前的值 5、7、10，inclusive_scan 则生成行动之后的值 7、10、14。脚本库按从左到右的顺序累积，原生标准库允许其他分组方式。需要在两者间逐值比较时，选择能结合且不会溢出的运算，浮点加法的舍入可能随分组方式不同。

## 先过滤再选取

`std::ranges::partition` 和 `std::ranges::stable_partition` 把满足谓词的元素放到前面，返回后半段的 subrange。结果的 begin 就是分界位置。下例先排除生命值为零的槽位，随后只在存活部分中选择生命值最低的两个单位。返回 45。

~~~cpp
#include <algorithm>
#include <ranges>

struct Actor { int id, hp; };

int main() {
    Actor team[] = {{1, 0}, {2, 9}, {3, 0}, {4, 3}, {5, 8}};
    auto alive = [](int hp) { return hp > 0; };
    auto removed = std::ranges::partition(team, alive, &Actor::hp);
    auto active = std::ranges::subrange(team + 0, removed.begin());
    if (active.size() < 2) return 0;
    std::ranges::partial_sort(active, active.begin() + 2, {}, &Actor::hp);
    return team[0].id * 10 + team[1].id;
}
~~~

- 普通分组支持前向迭代器。稳定分组要求随机访问，保留两组内部的相对顺序。两个入口都修改原区间，传入临时所有者时返回 dangling。
- `std::ranges::is_partitioned` 检查是否已经按谓词分组。`std::ranges::partition_point` 对已分组的区间二分查找分界。全部符合时返回终点，全部不符合时返回起点。查找只需对数次谓词调用，非随机访问的迭代器可能需要线性次递增。
- 接口可以接受整个区间，或分别给出首迭代器和哨兵。谓词后可传投影。用例见 compiler/tests/corpus/modern/ranges_partition*.cpp。

## 汇总队伍状态

只需要一个总分时，`std::transform_reduce` 可以边读边算，省去存放中间结果的数组。例如对五个目标分别计算穿过护甲的伤害。

~~~cpp
#include <functional>
#include <numeric>

int main() {
    int incoming[] = {8, 3, 2, 7, 4};
    int armor[] = {1, 4, 3, 5, 2};
    return std::transform_reduce(incoming, incoming + 5, armor, 0, std::plus<>{},
                                 [](int hit, int guard) { return hit > guard ? hit - guard : 0; });
}
~~~

结果是 11。只使用一个输入区间时，在初值和归约运算之后传入一元映射函数。无需映射可以用 `std::reduce(first, last)`、`std::reduce(first, last, init)` 或 `std::reduce(first, last, init, combine)`。空区间直接返回初值。省略初值时优先使用迭代器的 value_type，没有此成员则取解引用后去除引用和 const 的类型。

脚本按输入顺序累积，运算结果须能赋给累积量。原生标准库允许重新排列和分组。需要交叉验证时，采用满足结合律和交换律的运算，避免溢出或依赖回调次序。若顺序有意义，用 `accumulate` 或 `inner_product`。用例见 compiler/tests/corpus/algorithms/reductions.cpp、compiler/tests/corpus/modern/reduce_empty.cpp 和 compiler/tests/corpus/modern/reduce_iterator.cpp。

## 方言边界

- 排序、原地合并、稳定分组和堆需要移动构造、移动赋值和相应的迭代器操作。只交换元素的 reverse、swap_ranges、next_permutation 和 partition 支持不能赋值但能交换的元素。交换时通过实参相关查找选取元素自己的 swap，并保留 std::swap 作为后备。迭代器解引用需要返回可交换的左值，尚未支持一般的代理引用和迭代器自己的 iter_swap 定制。
- 调用者保证输出缓冲区足够长，二元 transform、二元 transform_reduce 和 inner_product 的第二个区间至少有 n 个元素。copy 的输出起点不得位于输入区间内，copy_if 使用互不重叠的区间。
- partition_copy 要求输入和两个输出区间互不重叠。transform、partial_sum、adjacent_difference 及四种 scan 支持从输入起点原地写回，空区间直接返回输出起点。
- 当前按顺序执行，未提供并行执行策略。已列出的 ranges 重排、分组和堆接口可用，查询接口见 docs/advcc-range-queries.md。模板声明中的 constexpr 对常量求值的支持仍受前端限制。

## 整数周期和中点

`<numeric>` 的 gcd 和 lcm 接收 bool 以外的整数，结果类型取两个参数的 common_type_t。负数按幅值处理，gcd(0, 0) 为 0，任意参数为 0 时 lcm 为 0。调用者应保证两个幅值和结果都可用公共类型表示。lcm 会先除以最大公约数再相乘，避免结果可以表示但中间乘积溢出的情况。

midpoint 可处理整数、double 或同一个数组中的两个对象指针。整数结果向第一个参数取整，因此 midpoint(1, 4) 为 2，交换参数得到 3。数组指针也按这个方向取整。对浮点数会按大小选择计算顺序，避免两个大数相加溢出或两个非正规数先分别减半丢失精度。语义见 C++ 草案的 [gcd](https://eel.is/c++draft/numeric.ops.gcd)、[lcm](https://eel.is/c++draft/numeric.ops.lcm) 和 [midpoint](https://eel.is/c++draft/numeric.ops.midpoint)。

对应验证位于 compiler/tests/corpus/llvm 的 gcd.cpp、lcm.cpp、midpoint_integer.cpp、midpoint_pointer.cpp 和 compiler/tests/corpus/modern/midpoint.cpp。

## 按固定顺序归约

`<algorithm>` 提供 C++23 的 std::ranges::fold_left、fold_left_first、fold_left_with_iter、fold_left_first_with_iter、fold_right 和 fold_right_last。用初值 100 和减法处理 10、4、2，左折叠计算 ((100 - 10) - 4) - 2，得到 84。右折叠计算 10 - (4 - (2 - 100))，得到 -92。右折叠要求能反向遍历。

- 给定初值时，第一次操作接收原始初值，后续使用操作的结果类型。初值可以只支持移动。空输入返回转换成结果类型的初值。
- 用第一个或最后一个元素作为初值时，返回 optional。空输入没有值，非空输入只调用 n - 1 次操作。
- 名称以 with_iter 结尾的版本还返回输入位置，分别用 in 和 value 访问。不可借用的临时区间返回 dangling。
- `<numeric>` 中的 std::ranges::iota 将依次递增的值写到输出。结果的 out 是末尾位置，value 是下一个可写值。生成惰性序列可直接使用 std::views::iota。

验证用例位于 compiler/tests/corpus/range_reductions，覆盖不同初值类型、空输入、只移动值、非公共哨兵、惰性视图和常量求值。操作费用见 docs/advcc-stdlib-costs.md。

## 显式随机源

algorithm 提供 sample、shuffle 及对应的 ranges 版本。random 提供 uniform_random_bit_generator 约束，调用方传入随机源，算法本身没有全局种子或游戏系统调用。随机源的 min 和 max 应为常量表达式，返回类型与调用结果相同，结果为无符号整数。算法依赖每次调用在该闭区间内提供均匀随机数。类型检查只能验证接口。

- shuffle 对随机访问范围从后向前逐项交换。ranges 版返回末尾迭代器，临时且不可借用的范围返回 dangling。
- sample 写出至多 n 个元素，返回写入位置之后的迭代器。输入与输出应分离。前向输入按原顺序输出，允许 back_inserter。单遍输入直接把随机访问输出区当作蓄水池，可能覆盖前面已写入的位置。自定义单遍输入要声明 input_iterator_tag 类别。
- 范围为空、洗牌元素不足两个、请求零项、前向输入全部选中时，当前实现无需取随机数。随机源可取值的个数不能被目标区间长度整除时会丢弃随机源末尾不完整的一组再重试。随机源取值太少时，用多次调用组成一个下标。随机源可以覆盖完整的 uint64_t 区间，内部用宽度 0 表示 2⁶⁴ 个可能的值。
- 具体下标映射和随机源调用次数属于实现细节。策略需要重现已有对局时保留原程序映像和初始随机状态。调用方传入的随机源若始终给出被拒绝的值，执行可能耗尽指令预算。

compiler/tests/corpus/algorithms/sample_index.cpp 在脚本头下检查完整 64 位区间、非零下界、两点随机源、拒绝重抽和位宽边界。compiler/tests/corpus/llvm/ranges_random.cpp 以 libc++ 用例检查生成器约束。跨标准库对照检查选中元素、有效范围和排列，不逐项比较不同实现的随机序列。

## 验证

在仓库根目录运行。命令用系统标准库建立 GCC 和 Clang 基线，再以脚本头文件重新编译，和 advcc 的三档优化对照。对于未指定组内顺序的接口，测试核对分界、选中值和元素集合。

```sh
python3 compiler/tests/differential.py --suite algorithms --suite modern --advcc build/advcc/advcc --cxx g++ --cxx clang++ --ubsan --check-headers
```

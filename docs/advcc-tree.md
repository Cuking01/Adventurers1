# advcc 紧凑有序关联容器

`<set>` 和 `<map>` 提供唯一键的红黑树容器，允许自定义比较器。节点通过全局标量分配和释放运算符管理，可用 `-lnew` 或自定义运算符。与 vector 一样没有 Allocator 模板参数。

```cpp
#include <map>
int decide() {
    std::map<int, int> weights{{1, 20}, {3, 10}};
    weights[1] += 12;
    return weights.at(1) + weights.lower_bound(2)->second;
}
```

## 存储与遍历

- 从低到高依次存放左孩子、右孩子、父节点三个 21 位绝对地址和 1 位颜色。0 表示空链接。VM 节点占用一个链接单元加一个元素，不含全局分配器元数据。原生头文件对照测试改用宿主完整指针。
- 支持最多 2²¹ 个单元的 VM 配置。链接器通过 std::__adv_requires_compact_tree 标记识别需要此约束的映像，内存总量超限触发 TRAP 11。空树也会压缩表头自身的地址，因此标记放在表头构造路径上。链接器仅为可达构造路径生成一次启动检查，单独声明类型、持有空指针或保留未引用函数无需检查。大地址版本暂未提供。
- 表头缓存根、最小及最大节点。双向迭代器仅保存一个节点地址。删除两个孩子的节点时移植后继，不赋值覆盖键，其他元素的地址保持不变。clear 使用父链接执行无递归的后序遍历。
- 支持插入、删除、边界与区间查询、正反遍历、关系比较和 erase_if。map 还提供下标、at、try_emplace 和 insert_or_assign。at 查不到键触发 TRAP 9。try_emplace 重复键时不构造新值。
- 比较器提供 is_transparent 类型时，find、count、contains、lower_bound、upper_bound 和 equal_range 可以直接接收另一种查询类型。用 std::less<> 的 string 集合可用 string_view 查找，不必先构造临时字符串。key_comp 和 value_comp 分别比较键和容器元素。
- merge 按接收方的比较器转移节点，保留元素地址，冲突键仍在来源容器内。两个容器可以使用不同的比较器。
- insert 和 emplace_hint，以及 map 的 try_emplace 和 insert_or_assign 接受提示位置，目前仍按普通插入查找。暂无多重键容器和节点句柄。

## 验证

compiler/tests/compact_tree.py 在三档优化下分别运行 2²¹ 和 2²¹＋1 格的映像，检查跨单元去重、初始化之前的故障、局部和全局空树以及未使用的类型与函数。测试还从同一静态库分别选取普通成员和通过函数指针调用的树成员，验证只有后者需要检查。边界用例通过自定义分配器把第一个节点的值放在内存最后一格，再验证旋转和删除之后的位置与释放配对。

compiler/tests/corpus/tree 覆盖值寿命、不可移动值、字符串键、状态比较器和旋转后的迭代。state.cpp 在升序和降序两棵非空树间交换内容，然后移动构造并移动赋值，检查顺序和节点地址。可扩大不变量测试规模，校验双向遍历、黑高、父链和节点颜色。读取内部链接的检查只在 advcc 中执行。

```sh
python3 compiler/tests/compact_tree.py --advcc build/advcc/advcc --advar build/advcc/advar
build/advcc/advcc -O2 --run --stack-words 4096 --budget 100000000 \
    -DTREE_STEPS=1000 -DTREE_KEYS=47 compiler/tests/corpus/tree/invariants.cpp -lnew
```

节点访问的反汇编、容器费用及替换分配测试见 docs/advcc-stdlib-costs.md。

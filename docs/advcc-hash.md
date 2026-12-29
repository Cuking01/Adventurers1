# advcc 哈希容器

`<unordered_set>` 和 `<unordered_map>` 提供唯一键哈希容器，可替换散列函数和等价谓词。使用全局分配运算符，不带 Allocator 参数。

```cpp
#include <string>
#include <unordered_map>

int decide() {
    std::unordered_map<std::string, int> score;
    score["A"] = 20;
    score.try_emplace("A", 100);
    score["B"] = 22;
    return score.at("A") + score.at("B");
}
```

整数、枚举、指针、double、string 及 string_view 有默认散列函数。两个浮点零共用散列码。同样的字符串和视图使用相同散列码，包括内嵌零。自定义类型可以特化 std::hash 或传入散列函数对象。等价键必须产生相同散列码。

## 结构

节点缓存一次混合后的散列码和一个后继指针。全部节点组成单向链，每个桶占其中一段。非空桶记录首节点的前驱，换入另一组存储时要修正第一段的前驱。遍历与元素数量成正比，预留许多空桶不会增加遍历步数。

- 目录按 2 的幂分配。首次插入创建目录，最大负载因子默认为 1。reserve 按目标元素数预留，rehash 按桶数重建并满足当前元素的负载限制。
- 重建目录时只重新链接节点。原有迭代器可能失效，指针和引用仍然指向原来的对象。遍历顺序不承诺与宿主实现一致。
- 交换和移动时，散列函数、等价谓词和最大负载因子随目录和节点一起转移。compiler/tests/corpus/hash/state.cpp 让两个容器采用不同的取模规则，验证转移之后查询等价键、重建目录、插入重复键与删除的结果。
- 支持桶内迭代、查找、插入、删除、erase_if 及相等比较。unordered_map 还提供下标、at、try_emplace 与 insert_or_assign。at 查不到键或设置非法负载因子时触发 TRAP 9。
- 散列函数和等价谓词都提供 is_transparent 类型时，find、count、contains 和 equal_range 可以直接接收另一种查询类型。两种表示应使用一致的等价规则和散列结果。用 string_view 查询 string 键的示例见 compiler/tests/corpus/hash/transparent.cpp。
- merge 复用被转移的节点，并根据接收方的散列函数和等价谓词重新判断冲突、计算散列码。冲突键留在来源容器内。若容量不足，接收方会扩充目录。
- insert 和 emplace_hint，以及 unordered_map 的 try_emplace 和 insert_or_assign 接受提示位置，目前仍按普通插入查找。暂无多重键容器和节点句柄。

用例位于 compiler/tests/corpus/hash。下面的测试用刻意聚集的键交替执行插入、删除和目录重建，并逐步对照固定数组。

```sh
build/advcc/advcc -O2 --run --stack-words 4096 --budget 100000000 \
    -DHASH_STEPS=1000 -DHASH_KEYS=47 compiler/tests/corpus/hash/steps.cpp -lnew
```

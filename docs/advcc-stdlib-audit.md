# advcc 标准库接口复查

复查面向 docs/toolchain-plan-2026-12-29.md 的 P1 与 P2。以独立脚本、可替换分配器、可组合容器和库算法为主，选择 libc++ llvmorg-18.1.8 里能直接检验这些行为的样例。来源路径、许可和各项改写见 compiler/tests/corpus/llvm/README.md。上游的大型迭代器矩阵、分配器特化和异常路径没有完整运行。

## 可用范围和缺口

| 组件 | 通过用例确认的要点 | 保留的差异与影响 |
|---|---|---|
| 独占指针 | 标量和数组删除、带状态和引用的删除器、交换、跨类型指针排序、散列、放入有序和哈希容器 | 删除器不能指定自定义地址表示。比较使用 C++17 规则，转换到公共指针类型后比较。 |
| 字符串 | 自身区间重叠、插入返回位置、反向迭代器、嵌入零、带起止位置的替换、erase_if | 按 Unicode 标量存储。首版仅支持 char，未实现短字符串缓冲、字符特征模板和浮点格式化。 |
| set、map | 唯一键、透明查询、条件插入、双向迭代、跨比较器转移节点、拒绝重复键、连续删除后的红黑树性质 | 不提供多重键和节点句柄。直接用 merge 转移时已有键保留在来源中。带自定义比较器的类型推导只支持列表构造。 |
| unordered_map、unordered_set | 冲突桶、重建目录、稳定元素地址、跨散列函数转移和自定义相等比较 | 只提供唯一键，需要显式写出键等类型。迭代顺序依赖散列和目录，不应与其他实现逐项对照。 |
| vector、deque、stack、queue、priority_queue | 双端环绕、范围插入删除、容器拷贝、from_range 构造、push_range、按比较器和输入迭代器推导类型 | vector 也可从填充值或列表推导元素。各容器都省略 Allocator 参数。 |
| function、function_ref、move_only_function | 借用和持有、成员调用、原位对象、大对象堆分配、目标类型查询、跨模块返回 | function 支持 target 和 target_type。签名需显式给出，未覆盖带 cv 和引用限定的调用运算符签名。 |
| any 与类型标识 | 空值、指针和引用查询、移动出对象、跨翻译单元类型相等、错误转换故障 | 暂不支持 dynamic_cast。类型标识不包含可显示的类型名，也不适合作为跨映像持久编号。 |
| 数值处理 | 公共类型的整数公约数和公倍数、整数极值中点、数组指针取整、浮点最大值与非正规数 | gcd、lcm 的输入幅值和结果要能用返回类型表示。 |
| 算法与 ranges | 投影、输出位置和借用结果、部分排序、稳定归并、单遍筛选、采样、洗牌、左右折叠和常用惰性视图 | 对自定义迭代器和视图的约束检查有简化。未覆盖任意第三方 view_interface、所有定制点和 C++23 视图全集。采样和洗牌要求调用方提供随机源。 |

## 取舍

- 全部容器沿用全局分配函数。测试可用用户替换的函数，检查重复插入不分配、释放配对和转移节点时没有额外分配。紧凑树的地址检查以及操作费用见 docs/advcc-tree.md 和 docs/advcc-stdlib-costs.md。
- libc++ 的 map 提取与节点插入用例还要求安全地修改已脱离容器的键。当前节点持有 pair<const Key, T>，直接去掉 const 后写入会破坏对象模型。完整支持还需要解决只可移动键、句柄所有权和失败插回。先保留已验证的 merge 路径。
- 共享所有权和弱引用仍待具体脚本需求。异常、线程和容器专用 Allocator 保持排除。受检故障码见 docs/advcc-stdlib.md。
- 主机的 char 使用字节，VM 的 char 占一个单元。宿主交叉验证只对照在两种模型中有相同定义的结果，Unicode 标量布局和紧凑节点宽度等约束在 VM 上单独检查。

## 外部用例如何影响实现

- unique.ptr.special 的跨类型比较暴露了多继承情况下的指针偏移。对照放在 compiler/tests/corpus/algorithms/owner_order.cpp，以 C++17 编译。较新标准引入指针三路比较路径，不能用来直接判定这个 C++17 行为。
- string_insert 和 string_replace 需要区间、列表和显式长度重载。新增了重叠和反向来源的专门用例，并检查包含零字符的比较。
- 函数目标查询、any_cast 的测试覆盖对象和函数指针、空值、错误类型、引用别名以及是否复制。查询类型复用现有管理函数，未扩大 function 实例。
- 容器推导测试让 stack、queue 从别名改为实际类，继续复用同一个适配器实现。priority_queue 保留比较器和容器类型，deque 的迭代器对可以推导元素类型。
- ranges::partial_sort_copy 的输入、输出可以是两种记录。新增分别投影两类记录、输出为空和临时区间的验证。fold_left_first 的额外开销和修正见 docs/advcc-stdlib-costs.md。
- 范围构造、追加与收集验证了已有容量、空输入、移动迭代器和批量操作前已有元素的地址稳定性。支持范围和模板实参推导边界见 docs/advcc-range-containers.md。

## 元素交换与查找顺序

复查 variant/scheduling.cpp 时发现，限定调用 std::swap 会错过定义算法后才声明的重载。改为允许实参相关查找，保留通用交换作为后备。optional 和 unexpected 的成员交换也支持元素类型自己的重载。迭代器交换允许两个不同的左值类型。用例覆盖不能移动赋值的 variant 备选项、只能交换的对象、非公共哨兵和异构区间。

Linux 上 6 个新增用例与原 scheduling.cpp 已通过 advcc 三档、GCC 13 和 Clang 18 的 UBSan 对照，并分别检查了脚本头。此处 Clang 搭配的系统头没有启用 std::expected，该项仅使用 GCC 提供原生结果。

## 收尾抽查

2026-12-30 的 Linux 定向测试使用含 de26020 的前端和配套 libnew.a。以下各项通过 -O0、-O1、-O2。表中的双头对照指 GCC 13、Clang 18 各自使用宿主标准库和脚本头编译运行，并启用 UBSan。

| 入口 | 检查结果 |
|---|---|
| compiler/tests/compact_tree.py | 从同一归档只取普通成员时允许大内存。用全局函数指针引用树成员时，在 2²¹＋1 格触发一次初始化故障。2²¹ 格时自定义分配器能让节点使用最后一格，通过旋转、删除和释放检查。 |
| compiler/tests/corpus/tree/state.cpp、compiler/tests/corpus/hash/state.cpp | 双头对照一致。非空容器交换、移动构造和赋值后，比较器、散列、等价关系、负载限制和节点地址保持配套。 |
| compiler/tests/corpus/ownership/replaced.cpp | 双头对照一致。脚本中分别检查标量与数组分配和释放配对。另一次 -O2 验证未链接 -lnew 时也能独立执行。 |
| compiler/tests/targets/container_bounds.cpp | 单独验证 cli.py 新增的映像重载用例。每档一个正常输入和十一个故障输入，覆盖 at、非法负载因子、字符串和散列表的容量上限。 |
| compiler/tests/corpus/range_containers/nested_owner.cpp | 双头对照一致。修复了嵌套收集复制仅可移动视图的问题，保留了对常量引用的支持。 |

该轮抽查只覆盖这些入口，跨设备全量结果另见 docs/advcc-round2.md。若未来允许 2²¹ 格以上的有序容器，可另提供宽链接实现，保留现有紧凑版的启动检查与节点费用。扩充其他接口时优先用实际策略中的用例确认需求和资源开销。

## 复测

compiler/tests/differential.py 支持逐组比对本机标准库、本机编译器加载脚本头、advcc 的 -O0、-O1 和 -O2。可按需重复传入 --suite，库相关的组包括 ownership、string、tree、hash、adapters、erasure、algorithms、range_algorithms、range_reductions、range_containers、numeric_library 和 llvm。下面命令要求本机有相应编译器，advcc 及其配套库已构建并可在 PATH 中找到。

```sh
python3 compiler/tests/differential.py --advcc advcc --cxx g++ --cxx clang++ \
    --suite llvm --check-headers --ubsan
```

另有 compiler/tests/cli.py 覆盖存盘映像、跨翻译单元边界和受检故障。编译器和库发生变更后应重建配套的对象和归档，避免复用旧映像。

# advcc 标准库操作费用

## 复现

从仓库根目录运行，编译器应配套同一版 libnew.a。程序使用仓库内 compiler/stdlib 下的头文件，输出制表符分列的表格。默认只测 O2，指定 `--case set --case links` 可以只跑部分程序。

```sh
python3 compiler/bench/stdlib/costs.py build/advcc/advcc --check-links --opt 0 --opt 1 --opt 2
build/advcc/advcc -O2 --run compiler/tests/corpus/ownership/replaced.cpp -lnew
```

cost 是一次入口执行的 VM 费用，包含阶段选择、循环和结果汇总。cost_each 按该阶段处理的元素数平摊。每次调用只执行一个阶段，同一容器跨调用保留。取种子 7，栈 2048 格，每次调用上限 5000000。init 单独列出。表中费用用于比较代码生成，实际毫秒数还取决于指令组合、处理器和解释器。

以下为 2026-12-30 开发快照，编译器使用 ADVO 0.0.6 和 d78648c 的优化器，早于 70bd3b7 的比较跳转合并。标准库采用 7f820e6 的紧凑链接字段掩码和字符串单字符追加路径。后续版本请重新测量。

## 关联容器

O2 下依次插入 32 个互异的偶数键，按相同顺序查找，再查找相邻的奇数。重复插入和遍历各 32 次，隔一个删一个，随后对原始 32 个键再尝试插入，最后清空。map 用 try_emplace 插入。表内费用均为该批总数。

| 容器 | 插入 | 命中 | 未命中 | 重复插入 | 遍历 | 删除 16 个 | 回填 | 清空 | 占用格数 | 清空后保留格数 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| set | 9215 | 1727 | 2078 | 3526 | 904 | 4843 | 5468 | 2896 | 96 | 0 |
| map | 9471 | 1727 | 2078 | 3686 | 904 | 4843 | 5676 | 2896 | 128 | 0 |
| unordered_set | 7315 | 1761 | 2027 | 1915 | 187 | 2816 | 3671 | 2419 | 165 | 35 |
| unordered_map | 7095 | 1761 | 2027 | 2171 | 187 | 2782 | 3690 | 2260 | 196 | 35 |

占用量取装入 32 项前后 `__adv_heap::available()` 的差，包含分配器开销和空闲块拆分影响。每个 set 节点用 2 格，每个 map 节点用 3 格，分配器另用 1 格记录块边界。哈希容器保留桶表。所有容器和空对象交换并析构后，都要恢复初始可用空间。

compiler/tests/corpus/ownership/replaced.cpp 替换脚本的全局分配和释放运算符，分别给 new 与 new[] 的活动块打标记，检查重复键未重新分配、delete 与 delete[] 各自配对、释放没有重复、离开作用域后没有残留。成功时返回 42，可去掉 -lnew 再运行验证独立性。

### 链接单元的指令

packed.cpp 使用实际节点读写接口，读写互不相同的非零地址和颜色。每次只改一个字段，并校验整个结果。地址仅用于打包，不解引用。`--check-links` 要求 O2 的地址读写包含目标位运算，且连同返回在内不超过 3 条已执行指令。

| 操作 | 旧头文件 | 更新后 |
|---|---|---|
| 读左孩子 | AND MOV RET | AND MOV RET |
| 读右孩子或父节点 | SHR AND MOV RET | BFE MOV RET |
| 写左孩子 | MOV LOP3 RET | BFI RET |
| 写右孩子或父节点 | MOV SHL SHL LOP3 RET | BFI RET |
| 读颜色 | SHR NE NEG MOV RET | SHR NE NEG MOV RET |
| 写颜色 | NE NEG BFI RET | NE NEG BFI RET |

优化前，set 的建表费用为 9980，map 为 10236，两者的查找命中、遍历和删除费用分别为 1867、1042、5278。地址范围仍只由映像启动时检查。对写入值显式保留低 21 位，便于优化器识别整个位插入表达式。编译器在 ed40f29 支持静态常量按值折叠后，库将 7f820e6 的枚举掩码恢复为 static constexpr。相同优化器下 8 个字段探针和 set、map 的全部测量结果一致。可以用旧头文件进行同编译器对照。

```sh
mkdir -p build/stdlib-before
git show 52d34d0:compiler/stdlib/__adv_tree > build/stdlib-before/__adv_tree
git show 52d34d0:compiler/stdlib/string > build/stdlib-before/string
python3 compiler/bench/stdlib/costs.py build/advcc/advcc -I build/stdlib-before \
    --case set --case map --case links --case string
```

## 顺序容器

O2 下从空容器开始追加 32 个元素，按固定顺序访问每个下标，再顺序遍历。弹出末尾 16 个并补回。中间删除和中间插入各一次处理 8 个元素。表中格数仅计堆占用，inplace_vector 的内嵌存储随全局对象分配。

| 容器 | 追加 | 下标 | 遍历 | 弹出 | 回填 | 中间删除 | 中间插入 | 清空 | 占用格数 | 清空后保留格数 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| vector | 2220 | 244 | 152 | 70 | 285 | 185 | 392 | 127 | 43 | 43 |
| inplace_vector | 555 | 244 | 152 | 70 | 285 | 179 | 386 | 95 | 0 | 0 |
| deque | 1777 | 660 | 594 | 702 | 853 | 940 | 1335 | 1354 | 42 | 6 |
| string | 2031 | 244 | 151 | 118 | 253 | 180 | 201 | 27 | 44 | 44 |

单字符 push_back 可直接写入字符并更新末尾零。此前共用一般的区间替换逻辑，追加 32 次和回填 16 次分别需要 3641 和 1165。

## 调用方式

每个阶段都对同一组 32 个整数计算三倍加种子并求和，校验结果为 1808。包括包装对象的创建和销毁。捕获只使用一个整数，能放进拥有型函数的本地存储。

| O2 | 直接循环 | lambda | bind_front | function_ref | function | move_only_function | transform 视图 | ranges::for_each |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 总费用 | 176 | 183 | 387 | 605 | 672 | 674 | 201 | 279 |

## 中长序列排序

另用带 ed40f29 常量折叠、未启用 70bd3b7 比较跳转合并的同一版编译器复测了排序。旧头文件取 f1bda7c。每种输入分别通过准备、排序、校验三次调用完成。只报告排序阶段费用，检查中位位置、全序和加权和。脚本库的稳定性另由 stable_growth、stable_rotated 和 stable_swapped 三组差分用例检查。

| O2 输入 | 长度 | 旧 sort | 新 sort | 新 stable_sort |
|---|---:|---:|---:|---:|
| 已有序 | 16 | 119 | 123 | 124 |
| 置换 | 16 | 725 | 729 | 730 |
| 置换 | 64 | 11222 | 7106 | 8587 |
| 已有序 | 192 | 1178 | 1180 | 1180 |
| 严格逆序 | 192 | 184156 | 2135 | 2135 |
| 置换 | 192 | 92104 | 28321 | 39767 |
| 重复键 | 192 | 75057 | 24466 | 32616 |
| 交换远端一对元素 | 192 | 5137 | 1209 | 1209 |

短序列保留插入排序，路径选择会多用数条指令。长序列的堆排序和原地稳定合并对常规无序输入更省预算。稳定排序在 O0 下的深层函数调用可能超出默认栈和单次预算，本基准显式扩大两者。`--check-sort` 仅在 O2 检查 192 项的费用上限，常规置换和重复键不超过 60000，严格逆序不超过 5500，已有序和单次交换不超过 3500。

```sh
python3 compiler/bench/stdlib/costs.py build/advcc/advcc --check-sort --case sort --case stable_sort
mkdir -p build/sort-before
git show f1bda7c:compiler/stdlib/algorithm > build/sort-before/algorithm
python3 compiler/bench/stdlib/costs.py build/advcc/advcc -I build/sort-before --case sort --case stable_sort
```

## 整数折叠

compiler/bench/stdlib/fold.cpp 首次用 ranges::iota 写入 1 到 32，后续每个入口将 32 项求和并加入初值 7，结果均为 535。固定包含 9ce2805 的 advcc 构建，使用 -O2，费用如下。

| 操作 | 总费用 |
|---|---:|
| 手写循环 | 106 |
| accumulate | 107 |
| fold_left | 134 |
| fold_left_with_iter | 129 |
| fold_right | 121 |
| fold_left_first | 188 |
| fold_right_last | 143 |

fold_left_first 在循环内反复解引用 optional 时费用为 540。把引用移到循环外降至 385。改为局部值累加、最后构造 optional，降至 188。下面的检查以同一映像中手写循环费用的两倍为回归上限，适用于这个整数用例。

```sh
python3 compiler/bench/stdlib/costs.py build/advcc/advcc --case fold --check-fold --opt 2
```

## 首个匹配位置

compiler/bench/stdlib/prefix.cpp 用 0 至 31 的数组构造 filter，筛选大于 17 的值。首次决策读取一次 begin，第二次决策在新建的视图上读取八次。两次结果分别为 18、144，初始化费用为 130。

```sh
build/advcc/advcc -nostdinc++ -Icompiler/stdlib -O2 --run --stats --repeat 2 --arg 17 -o build/prefix.advm compiler/bench/stdlib/prefix.cpp -lnew
```

同一版编译器和输入下，只替换视图相关的头文件。测量使用含 de26020 的前端。

| 定位方式 | 一次 | 八次 |
|---|---:|---:|
| 每次重新找首项，8286463 | 107 | 737 |
| 可随机访问时缓存偏移，a6cc33d | 129 | 318 |
| 前向迭代器缓存位置 | 121 | 240 |

缓存会为每个视图保存一个迭代器和一个有效标记。这个用例中，只读取一次的费用增加 14，重复读取八次的总费用减少 497。节点迭代器的缓存和单遍输入的行为分别由 compiler/tests/corpus/range_algorithms/v_cache_nodes.cpp 和 compiler/tests/corpus/range_algorithms/v_input.cpp 检查。

## 最大公约数和区间旋转

固定 bff465c 的 Android ARM64 编译器，仅切换脚本头。辗转相除交替更新两个余数，省去交换两个变量的临时槽和复制。随机访问的 rotate 由两段长度的最大公约数确定循环数。每轮最后一个位置是起点加右段长度，不必再计算绕回起点的源位置。指针直接移动，分段迭代器保留下标。直接复制迭代器的试验版会使 deque 的 O2 费用从 6400 增至 7033。

| 语料 | O0 前后 | O1 前后 | O2 前后 |
| --- | ---: | ---: | ---: |
| algorithms/rotate.cpp | 52556→49189 | 18686→17661 | 16653→14803 |
| adapters/rotate.cpp | 16931→16706 | 9207→9088 | 6400→6285 |
| constant_pointers/rotate.cpp | 24857→24100 | 11958→11596 | 7377→7141 |
| llvm/gcd.cpp | 2000→1745 | 839→671 | 572→404 |
| llvm/lcm.cpp | 1643→1456 | 726→603 | 458→371 |

设备三档运行 2036 例。在改动前后共有的 2034 例中，O2 决策费用合计 713953→710921，O1 为 1389847→1388017。两档各有 11 例减少，没有执行费用增加的用例。O2 静态条数合计增加 6 条，gcd 和 lcm 的测试程序分别增加 5 条、8 条。表中两项新增语料也单独回测了旧头文件。五项表内用例加上 algorithms/move_select.cpp、algorithms/stable_partition.cpp 另经 GCC 13 和 Clang 18、两套头文件与 UBSan 对照。

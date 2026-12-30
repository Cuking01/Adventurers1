# advtsc 开发记录

## 当前状态与复验

advtsc 接受一个根模块，按引用读取依赖，输出可重链的 ADVO 或可直接运行的 ADVM。用户 C++ 与 TS 程序分别构建。托管运行时由 advcc 编译，随 advtsc 构建产生两种 GC 库。下文按开发顺序保留记录，早期限制和费用以较新的对应章节为准。

在 C++ 宿主中直接编译 TS 的示例见 compiler/examples/embedded/managed.cpp。安装可选的 advcc::ts 目标、链接 GC 库和读取返回值的步骤见 docs/advcc-host.md。

在仓库根目录使用独立构建。CMake 配置时如能找到 Python、tsc 和 Node，会同时注册命令行回归与独立的 TypeScript 对照。对照使用严格检查和 ES2020 目标，标准库类型使用 ES2023。

```sh
cmake -S compiler -B build/advcc -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build/advcc --target advtsc
ctest --test-dir build/advcc -R '^advtsc_' --output-on-failure
```

| 后续任务 | 入口 |
| --- | --- |
| 修改语法、类型和收窄 | compiler/src/ts/parser.cpp、compiler/src/ts/types.cpp、compiler/src/ts/flow.cpp |
| 修改引用存活、视图和调用约定 | compiler/src/ts/lower.cpp、compiler/src/ts/managed.cpp、compiler/src/ts/layout.cpp、compiler/src/ts/closures.cpp |
| 替换库和检查 ABI | compiler/src/ts/runtime.cpp、compiler/lib/ts_gc.cpp、compiler/lib/ts/collections.ts |
| 跑正例、拒绝案例和跨平台对照 | compiler/tests/ts/cases.py、compiler/tests/ts/rejected.py、compiler/tests/ts/check.py、compiler/tests/ts/differential.py、tools/test-advcc-targets.py |

主要边界仍是静态对象布局和可验证的类型收窄。没有动态属性、任意类型断言、完整交叉类型或任意条件类型。原地读写字段和调用签名必须保持实际槽位含义，部分 tsc 允许的转换也会拒绝。数组是稠密存储，越界下标触发故障，字符串按 Unicode 标量索引。Map 和 Set 使用线性查找。直接遍历会看到元素变化，显式 keys、values 和 entries 仍返回数组快照。优化以静态布局、循环内复用和可确定目标的直接调用为主，尚未做按所有调用点专门生成函数副本的全程序特化。

## 2026-12-29　标量程序与模块

独立的词法、语法和类型检查器把模块图降到公共 IR，沿用整程序优化、链接器、VM 后端和映像执行器。

在仓库根目录使用独立工具链的构建目录运行以下命令。

```sh
cmake --build build/advcc --target advtsc
build/advcc/advtsc -c compiler/examples/ts/lineup.ts -o build/advcc/team.o
build/advcc/advtsc -O2 build/advcc/team.o -o build/advcc/team.advm
build/advcc/advtsc --run --arg 25 --repeat 3 build/advcc/team.advm
```

示例连续输出 17、18、19。默认入口优先选择 decide，其次 main。顶层代码按依赖顺序执行一次，然后调用无参数的 void init()。导入使用具名导出和可选别名，先按当前文件的相对路径查找，再搜索 -I。拒绝循环导入。--emit-ir 查看 IR，-S 查看 VM 指令，--stats 查看实际费用。构建工具链时分别安装 advcc 和 advtsc 组件。

### 初始支持边界

- let 与 const 必须带初值。支持块作用域、函数、递归、if、for、while、do、break、continue、短路逻辑和条件表达式。函数参数要求类型标注，递归返回值需显式标注。
- number 是 binary64。未指定整数上下文时数字字面量默认为 number，整数上下文允许直接写整数常量。i64 和 u64 的运算遵循 VM 整数规则。混用有符号与无符号时显式转换，整数可提升为 number。整数与浮点转换可用 i64(x)、u64(x)、number(x)，位运算按 64 位执行。
- boolean 内部以全零或全一表示。数值条件中 ±0 与 NaN 为假。逻辑表达式保留所选操作数。相等运算不提供 JavaScript 的宽松字符串转换。
- compiler/tests/ts/check.py 覆盖 O0/O1/O2 的结果、导入、一次初始化、重复执行、预算、诊断和从对象文件重载后生成等价映像。公共子集还可与 tsc 对照。

## 2026-12-29　托管对象和结构化接口

```sh
build/advcc/advtsc -c compiler/examples/ts/combat.ts -o build/advcc/combat.o
build/advcc/advtsc -O2 --run --repeat 3 build/advcc/combat.o -lgc16
build/advcc/advtsc -O2 --run --words 70000 build/advcc/combat.o -lgc32
```

同一份对象可链接不同的运行时库。示例中两种字段顺序的目标共用 Damageable 接口，接口转换保留底层对象身份。连续运行输出 141、132、123。默认只在有托管依赖时引入 libgc16.a。需要更多单元时显式选用 libgc32.a。紧凑版拒绝超过 65536 格的内存配置，在初始化时触发 TRAP 16。托管分配失败会先收集并重试，最终不足时触发 TRAP 2。

- 支持对象字面量、字段读写、具名接口的结构化兼容、接口继承、跨模块导入和接口之间的转换。接口引用由对象地址和不可变布局表地址组成，GC 仅追踪第一格。布局表记录字段偏移，仅在发生动态转换时补发目标表索引。可写字段要求类型一致，拒绝从只读到可写。可变数组的元素类型不协变。
- 数组用稳定句柄保存长度、容量和后备块地址，支持字面量、new Array<T>(n)、length、索引和 push。长度初始化要求元素允许零值，避免制造无效引用。越界或小数下标触发 TRAP 17，浮点转无符号整数超出范围时先发生转换故障。复合赋值期间若右侧令数组扩容，写回前重新取得后备块。
- gc.collect() 显式触发一次收集，返回本轮回收的总单元数（含头部），也可由分配失败触发。编译器插入根链和运行时函数调用，成本计入当前 VM 预算。单独的标量程序不引入托管分配或 GC。
- 编译器按作用域在每个需要保护引用的函数中分配固定根区，保护求值中的临时结果。所有含根函数的正常返回点均摘链，初始化阶段注册的全局根持续生效。描述符记录重复存储的步长和引用位置，普通整数和布局表均不会被误扫。
- compiler/lib/ts_gc.cpp 由 advcc 编译，使用非递归、非移动的标记清扫。空闲块合并和标记工作链复用头部，16 位布局占一格，32 位布局占两格。两者向前端暴露相同的有效数据地址。单个堆由运行时独占。
- compiler/tests/ts/gc.cpp 独立验证循环图、根帧和分配失败后的复用。compiler/tests/ts/check.py 另测 O0/O1/O2、跨地址宽度重链、收集期间的临时引用和边界。compiler/tests/ts/differential.py 用 tsc 的严格检查和 Node 执行示例中的公共子集。

## 2026-12-29　类、继承和方法派发

```sh
build/advcc/advtsc -O2 --run --repeat 2 --stats compiler/examples/ts/inheritance.ts
python3 -B compiler/tests/ts/check.py build/advcc/advtsc --advcc build/advcc/advcc
python3 -B compiler/tests/ts/differential.py build/advcc/advtsc
```

示例两次输出 66。最后一项测试需本机有 tsc 和 node，CMake 仅在检测到两者时注册。

- 支持 public 字段、readonly、构造参数属性、字段初值、this、单继承、implements、override 和 super。派生类显式构造函数首句必须是 super(...)，省略构造函数时转发基类参数。标量字段默认零值，非空对象字段必须有初始化或在构造函数顶层明确写入。构造过程回调或全局初始化提前读取非空引用会触发 TRAP 18。
- 类引用占一个 VM 单元。派生类保留基类的字段偏移和方法槽。类到接口使用结构化匹配，接口中的方法槽映射到实际虚表，不复制对象。super、已知新建实例和没有派生覆盖的方法使用直接调用，其余经 VM 间接调用。方法参数与返回值允许后文列出的安全变型，类到类赋值只允许沿继承链向上转换。
- 后续已加入 private、protected 和 getter，暂无静态成员、setter、抽象类、装饰器和方法重载。

## 2026-12-29　字符串和数值库

```sh
build/advcc/advtsc --run --stats compiler/examples/ts/labels.ts
```

示例遍历字符串和数组，输出 49。支持 for...of 遍历数组与字符串。序列表达式只求值一次，每次迭代重新读长度。字符串按 Unicode 标量索引，每格一个字符，允许内嵌零。源文件使用 UTF-8，识别双引号或单引号、常用转义、十六进制、Unicode 和合法代理对，拒绝孤立代理项。对非 BMP 字符，length、charCodeAt、比较、切片与索引按标量计算，和 JS 的 UTF-16 码元规则有区别。字符串不可写，索引越界按数组规则故障，charAt 和 charCodeAt 则返回空串和 NaN。

- 支持同类型字符串的 +、+=、相等和字典序比较，length、slice、substring、charAt、charCodeAt、indexOf、includes、startsWith、endsWith 和单个标量的 String.fromCodePoint。暂不做隐式数值格式化、插值和正则表达式。字面量静态共享，拼接和切片的结果由托管库分配或复用。
- 支持 Math.abs、sqrt、min、max、floor、ceil、trunc、round、PI、E、SQRT2，Number.isNaN、isFinite、isInteger，NaN 与 Infinity。min/max 显式传播 NaN，round 恰好半整数时向正无穷舍入。浮点 % 与脚本 std::fmod 共用 binary64 实现。余数取被除数的符号，整除可得到负零。除数为零、被除数无穷或任一操作数为 NaN 时返回规范 NaN。有限数对无穷取余返回原值。两个非负整数落入 uint64_t 范围且除数非零时可直接用整数余数，其他情况按有效位分段约减。指数相差很大时仍会多花 VM 预算。
- 两个归档都包含独立的 ts_math.o 与 ts_text.o，链接时按需提取。只使用浮点余数或舍入的程序无需引入回收器。

Math.imul(x, y) 和 Math.clz32(x) 的参数与结果都是 number。这两个接口沿用 JavaScript 的 32 位含义。先向零截断并保留低 32 位，非有限数视为零。imul 返回乘积低 32 位对应的有符号数，clz32 对零返回 32。普通 i64、u64 位运算仍使用 64 位。

编译器在浮点域中先减去 2³² 的整数倍，保证后面的 F2I 只看到可表示的值。乘法后用 SBFE 做符号扩展，计数时对零扩展的值执行 CLZ 并减去 32。验证见 compiler/tests/ts/bitmath.ts。

## 2026-12-29　闭包、回调和只读视图

```sh
build/advcc/advtsc -O2 --run --repeat 3 compiler/examples/ts/callbacks.ts
build/advcc/advtsc -O2 --run compiler/examples/ts/views.ts
```

第一个示例输出 22、44、66，第二个输出 47。

- 函数可以作为参数、结果、对象字段和数组元素。支持箭头函数、具名函数值、嵌套捕获、参数类型的上下文推断，以及在方法中捕获 this。具名函数直接调用保留原签名，作为值使用时共享静态包装器。每次创建箭头函数都得到独立身份。
- 被捕获且可能重新赋值的绑定放在堆上，多个闭包共享该绑定。跨多层函数时传递堆地址，无需保留外层栈帧。普通局部变量不受影响。for 循环的 let 在递增前建立下一轮绑定，for...of 每轮重新绑定。回调方法和传出的闭包都走相同的 VM 间接调用与 GC 约定。
- 数组增加 map、filter、reduce、some、every、findIndex 和 forEach。reduce 的无初值形式见后续条目。按需接收元素、下标和原数组。遍历以开始时的长度为限，每次调用前重新读取后备块，回调内允许 push、修改元素和收集垃圾。
- 支持 readonly T[] 与 ReadonlyArray<T>。可写数组仍不协变。只读视图在引用元素符合结构化接口或类继承关系时可协变，与原数组共用句柄。接口元素的只读视图额外保存一格信息，区分每个元素一格的具体数组和每个元素两格的异构接口数组。读取时转换到目标接口。视图只限制槽位的写入，元素对象本身仍遵循各自的 readonly 约束。
- 函数值按完整签名及槽位兼容性检查，尚无函数重载、显式 this 参数或绑定方法抽取。普通对象可用箭头函数字段，接口方法需要实现类提供。
- compiler/examples/ts/functions.ts 演示匿名和具名 function 表达式。函数名只在表达式内部可见，允许递归调用和闭包捕获。递归需要明确的返回类型，可由上下文提供。普通 function 表达式不支持动态 this，方法内可用箭头函数捕获 this。

## 2026-12-30　严格空值与类型收窄

```sh
build/advcc/advtsc --run --repeat 3 compiler/examples/ts/nullable.ts
```

示例每次输出 35。支持 type 别名、内联对象类型、跨模块别名、可选字段、T | null、T | undefined 及两者并用。对象字面量按上下文为省略的可选字段保留槽位，运行期不动态增删属性。已有对象缺少目标槽位时仍拒绝转换。pop 和 find 返回元素或 undefined。数组初始化可用 undefined 占位，不能以空地址伪造非空引用。

- 引用直接以 0 表示 undefined、全一表示 null。普通引用、接口和只读视图增加可空性后宽度不变。可空标量每项两格，分别存完整的标量值和独立标记。空值标记不占堆对象，不误扫普通数据。pop 清空已移除元素的引用。
- ??、?.、可选索引和可选调用短路求值。严格比较区分两个空值，宽松相等把 null 和 undefined 视为相同。支持在条件、条件表达式、逻辑短路、循环和提前返回后按绑定收窄。字段和数组元素建议先读到局部变量再收窄。
- 使用后缀 ! 时验证实际值。闭包通过共享绑定使收窄结论失效时也会重新检查，防止按错误布局访问，失败触发 TRAP 20。as 仍然要求可赋值，不提供任意对象重解释。
- 数组无稀疏槽。回调缩短原数组时遍历止于仍存在的元素，map 也只返回实际处理的元素。

## 2026-12-30　联合、判别字段和 switch

```sh
build/advcc/advtsc --run compiler/examples/ts/union.ts
build/advcc/advtsc --run compiler/examples/ts/switch.ts
```

示例分别输出 9 和 26。支持不同类型的联合、字符串字面量类型、typeof、判别联合、异构数组推断和 switch。switch 的被比较表达式只执行一次，按源码顺序测试 case，允许贯穿、break 与跳到外层循环的 continue。各分支有独立局部作用域。需要返回值时建议写明 default 并让每个非空分支明确返回。

- 联合按 typeof 或字符串字面量判别字段收窄。各分支都具备的同类型字段可直接读写，任一分支为只读时禁止写入。不同布局分别取得地址，引用原对象。
- 异构值存储标签和所选类型的实际表示。各类型共用确定的模块内标签，变宽到含全部原分支的新联合时可复用原值。精确描述符只标记托管地址。收窄重新检查标签，避免调用改变共享绑定后把同一对象按其他类型读取。普通 T | null | undefined 仍走无装箱方案。
- 一个联合最多 64 个非空分支。尚无完整交叉类型、通用映射类型、条件类型、数字字面量判别或任意谓词推导。联合的算术操作需要先收窄。比较大联合和反复装箱会增加 VM 费用，性能敏感处可使用一致类型的数组或接口视图。

## 2026-12-30　泛型

```sh
build/advcc/advtsc -O2 --run compiler/examples/ts/generics.ts
```

示例跨模块实例化泛型类、接口、别名、函数和闭包，输出 46。支持显式类型实参、常见的函数和构造参数推断、extends 约束、依赖前面参数的默认类型、嵌套数组、递归对象和基类参数替换。map 和 reduce 也接受显式结果类型。

- 前端按最终类型组合专门化，重复使用相同组合时共享实现。类型参数直接替换成具体类型，不通过字符串回查调用者提供的类型。导入泛型内部的普通名称仍在定义模块中解析。不同实例独立选择值宽度、对象描述符和原生 VM 运算。
- 推断先检查一般实参，再以已知类型补全箭头参数和回调结果。遇到多个候选时采用保守匹配，可显式写出类型。暂不支持用户泛型方法、泛型箭头声明、高阶泛型值、参数包或 TypeScript 的全部条件推断。模板体在实例化时检查，未实例化的代码仅完成语法解析。
- 每个模块图限制 1024 个泛型实例，嵌套展开深度最多 64 层。递归引用先登记类型身份，再生成字段和方法。调用形成的新实例即使属于已访问过的导入模块，也会在生成 IR 前检查完成。

## 2026-12-30　Map、Set、元组和集合遍历

```sh
build/advcc/advtsc --run --stats compiler/examples/ts/collections.ts
build/advcc/advtsc -O0 --stack-words 1536 --run compiler/examples/ts/collections.ts
```

两条命令均输出 42。集合示例在 -O0 下的深层调用会超出默认 512 格栈。测试针对这类未优化用例显式声明 1536 格，-O1 和 -O2 继续使用默认栈。编译器没有修改 VM 的默认布局。

- compiler/lib/ts/collections.ts 是通过普通 TS 前端编译的泛型代码。CMake 构建时嵌入工具，无需运行时搜索源码。实例按需生成，依靠现有托管对象、数组、闭包和回收器。代码可单独审阅，安装时也保留源码。
- Map 提供 size、get、set、has、delete、clear、keys、values、entries、forEach。Set 提供 size、add、has、delete、clear、keys、values、entries、forEach。按插入顺序遍历，按对象身份或字符串内容查找，同一类型的 NaN 互相匹配，正负零视作同一键。使用线性表，适合小集合。删除回收引用，按需压缩空槽。forEach 允许边遍历边删除、清空或追加。
- keys、values 和 entries 返回新数组。直接 for...of 集合的行为已更新，见下文的集合遍历。初始化可传适配的数组，Map 可从第一个键值元组推断类型。无初值时推荐显式写明类型参数。
- 支持有类型上下文的固定长度元组、只读元组、常量索引、数组和元组的一层解构、类的 private 字段与方法、只读 getter、具名函数和方法的尾部可选参数。具有函数类型上下文的箭头可省略后续形参，返回 void 的回调可忽略表达式结果。

### 链接前裁剪

从根模块的所有可选标量入口和模块顶层初始化出发，只为可达函数生成 IR、运行时引用和布局表。虚派发保留所有同名候选方法。仅在实际取得具名函数值时生成包装器。compiler/tests/ts/check.py 同时验证 O0 下未用类方法消失、--entry 仍可选其他入口、顶层函数值和动态方法正常执行。

在相同的本机开发版后端与运行库上，compiler/examples/ts/collections.ts 的 -O2 静态指令从 2684 降到 1856，全局单元从 75 降到 42，决策费用从 8674 降到 8671。这里主要节省映像容量，费用会随公共优化器与运行库版本变化。

## 2026-12-30　GC 压力回归

compiler/tests/ts/check.py 对同一份对象文件分别链接 gc16 和 gc32，在三个优化等级重新加载映像。compiler/tests/ts/roots.ts 用 4096 格总空间和 1536 格栈覆盖递归、跨实参求值、接口与联合、回调替换正在访问的元素、连续执行的闭包环境、主动收集、分配触发收集及预算不足。正常结果依次为 42、43、44。独立 JS 对照中的 gc.collect() 为空操作，只比较可见状态。

compiler/tests/ts/high.ts 先分配 65536 格后备区，强制数组句柄及后续引用进入 16 位范围之外，回收后继续读取。compiler/tests/ts/gc.cpp 另外直接测试 512 节点环、两处非相邻空闲块、跨块查找、精确复用、尾部一格和清扫合并整堆。可用下列命令单独运行跨实参压力案例。

```sh
build/advcc/advtsc -O2 compiler/tests/ts/roots.ts -lgc32 --run --repeat 3 --words 4096 --stack-words 1536 --budget 3000000
```

## 2026-12-30　结构化访问优化

用户模块的托管对象均来自同一编译单元内可达的对象字面量或构造表达式。前端检查所有与目标视图兼容的对象类型，只有字段偏移一致时才改用固定偏移，所有可能的接收者具有相同方法实现时才改为直接调用。即使经过基类形参，也要计入实际分配的派生类。只读接口数组另外检查底层元素步长是否唯一，保留单格、双格混合情况下的运行时分派。

compiler/examples/ts/uniform.ts 的 -O2 决策费用在相同开发版后端上从 6679 降至 6099，静态指令从 509 降至 487，输出仍为 850。views.ts、inheritance.ts 和 combat.ts 的费用与结果保持不变。compiler/tests/ts/check.py 还检查未优化 IR 中单实现不再间接调用，并验证有覆盖方法、异构布局和混合步长时仍正确。

## 2026-12-30　语法与类型边界复查

compiler/tests/ts/rejected.py 保存 24 个须拒绝的语法与语义样例。compiler/tests/ts/check.py 检查 advtsc 诊断，compiler/tests/ts/differential.py 分批验证严格模式 tsc 对每份源码也给出诊断。按源码分别判断，避免一处语法错误使其余样例的语义检查被跳过。

- 修正局部遮蔽时错误读取外层同名值、保留字声明、重复字段、无块的词法声明、旧式八进制、混写 ?? 与逻辑运算、类型别名当作构造函数、构造函数被同名值遮蔽等误接受。局部 undefined 可正常遮蔽，属性名仍允许保留字。
- switch 区分贯穿、返回和条件 break。循环区分至少执行一次与可能不执行的路径。支持赋值后联合分支收窄、继承构造函数的可选形参和极值十进制浮点字面量。
- 当前仍有意采用更保守的规则。派生类显式构造函数只允许在首句调用一次 super()，只读字段禁止转成可写别名。闭包也要求捕获时绑定已声明。常量分支的不可达诊断和流分析尚未完全对齐 tsc。

## 2026-12-30　Test262 集合对照

compiler/tests/ts/corpus/test262/README.md 记录 11 份上游用例的路径、Git blob、改编范围与许可。两份独立程序分别覆盖 Map 和 Set 的插入、替换、NaN 键、重复值、链式操作以及回调内删除和重新追加。固定结果与 tsc、Node 两种检查均覆盖 O0/O1/O2。

追加的回调取倒数检查发现首个键为 -0 时，旧实现虽然正确去重，遍历却返回了负零。现在在新建表项时对键执行规范化。值不受影响，联合类型的原始负零也不被原地改写。compiler/lib/ts/collections.ts 中的 __tsCanonicalKey 仅在该内建模块中可用。

## 2026-12-30　数组区间操作

compiler/examples/ts/arrays.ts 依次插入、删除、重叠拷贝、反向、取头、头部追加、填充、切片和查找，每次输出 42。未优化时此例建议用 --stack-words 1536，-O1 和 -O2 使用默认配置。公共子集对照增加 ES2022 的类型声明，用于 Array.at。

- Array 新增 at、indexOf、lastIndexOf、includes、slice、splice、shift、unshift、reverse、copyWithin 和 fill。位置参数按数值截断，支持负索引、NaN 和无穷边界。at 越界返回 undefined，方括号越界仍故障。includes 可找到 NaN，indexOf 与 lastIndexOf 保留严格相等规则。
- 只读视图允许查找和切片，切片按实际元素布局读出并生成可写新数组。修改类方法先求值所有参数，再取得当前长度。移动区间允许重叠。缩短后清除尾部失效引用，避免 GC 误保活。
- compiler/tests/ts/corpus/test262/README.md 增加 21 份上游数组案例的 Git blob 和改编说明。copy.ts、lookup.ts 检查负索引、参数边界、相等规则和返回身份。显式 undefined 替代稀疏数组的空洞，尚无动态接收者或隐式对象转换。
- 类型检查拆分至 compiler/src/ts/check.cpp、compiler/src/ts/calls.cpp 与 compiler/src/ts/flow.cpp，区分表达式、方法签名和控制流。

## 2026-12-30　闭包捕获布局

检查完全部函数后，只有实际被重新赋值的捕获绑定需要共享可写存储。其余绑定直接复制进闭包环境，值为对象时仍保留原对象身份。多层捕获对接口、可空标量和只读视图保留完整两格表示，扫描表只追踪托管地址。循环中可能重新赋值的 let 仍按迭代建立独立绑定。

compiler/examples/ts/captures.ts 三次运行依次输出 36、72、108。相同本机开发版后端的 -O2 单次决策费用从 535 降至 291，callbacks.ts 从 4506 降至 4377，collections.ts 从 8673 降至 8542。views.ts 和 arrays.ts 费用未变。

## 2026-12-30　稳定排序与逆向回调

compiler/examples/ts/ordering.ts 以不同字段布局的对象演示按优先级稳定排序、逆向查找与折叠，输出 42。-O0 可指定 --stack-words 1536 --budget 500000。差分测试新增 ES2023 类型声明，要求 Node 提供 Array.toSorted、findLast 和 findLastIndex。

- sort 与 toSorted 的稳定归并排序在 compiler/lib/ts/collections.ts 中实现。排序前复制元素序列，比较器可分配、收集或修改原数组。相等及比较结果 NaN 保持原相对顺序。undefined 放在最后并跳过比较器。sort 写回原数组并返回原句柄，toSorted 总是产生独立数组。
- 默认比较仅支持 string，采用项目的 Unicode 标量顺序。其他元素要求显式比较器，避免隐含 JS 数值转字符串规则。比较器须遵守通常的排序一致性，调用次数与调用次序由实现决定。
- 新增 findLast、findLastIndex、reduceRight。reduce 与 reduceRight 均可省略初值，这时用第一个或最后一个元素作为起始累积值，空数组触发 TRAP 21。

## 2026-12-30　跨模块状态与共享用例

模块支持 export const、export let、具名导入及重命名、只执行初始化的 import "./module"。依赖只初始化一次。读取导入值直接访问定义模块的绑定，保留更新结果和对象身份。导入者不能给绑定重新赋值，仍可按类型修改对象成员。compiler/examples/ts/live.ts 经两条路径导入同一状态，三次输出 42、43、44。暂不支持循环导入和星号再导出。

compiler/tests/ts/cases.py 统一记录每个正例的路径、参数值、逐次期望结果、预算、三个优化级别的栈大小以及总内存。栈大小 0 表示沿用默认值。compiler/tests/ts/differential.py 先单独核对 Node 输出与记录，然后将每一份 VM 结果直接与 Node 结果比较。该清单也供其他目标平台运行器使用。

## 2026-12-30　对象与嵌套解构

支持 let、const、导出声明和 for...of 中的对象与数组解构、成员重命名、嵌套模式和默认表达式。对象与 getter 均只求值一次。只有值为 undefined 时才求默认表达式，null、零和空字符串保留原值。未提供计算属性名或对既有变量的解构赋值。compiler/examples/ts/patterns.ts 每次输出 42。

## 2026-12-30　默认参数与可选调用

新增示例 compiler/examples/ts/defaults.ts。函数、方法、构造器和箭头函数都可以使用默认参数。缺省和传入 undefined 时，进入函数后按形参顺序求值。参数可以引用已经初始化的前项，读取自身或后项会报错。派生类的构造器默认值不能在 super() 之前读取 this。数字、字符串和布尔字面量可省略类型，其余默认表达式需要显式参数类型。

函数值保存最少实参个数。可选参数和末尾默认参数都允许省略，但后面还有必需参数时要显式传入 undefined 占位。函数类型支持 (n?: number) => number，调用时补齐缺失的槽位。数组解构中带默认值的元素使用 at 的越界语义，数组过短时启用默认值。

## 2026-12-30　立即回调优化

compiler/examples/ts/immediate.ts 验证数组方法中的具名函数、返回接口、立即调用以及从内部传出闭包。只对调用位置直接出现的函数使用已知入口。立即调用的箭头不产生可观察的函数对象，捕获环境可以保留在调用者栈上。所有引用都继续由外层活动绑定或仍然存活的环境持有。返回的闭包照常复制不可变数据或共享堆上的可变绑定。函数变量和可被用户代码保留的回调仍使用间接调用。

在同一版公共后端上用 -O2、4096 格内存、1536 格栈和 3000000 预算测试，取首次决策费用。callbacks.ts 从 4377 降至 3541，静态指令从 815 条减到 728 条。arrays.ts 从 2415 降至 2220，roots.ts 从 79993 降至 78571，只有逃逸闭包的 captures.ts 保持 291。不同后端版本的绝对费用可能变化。

## 2026-12-30　运行时判断与分支合流

新增 Array.isArray、Object.is、Math.sign、Number.isSafeInteger 和常用 Math、Number 常量。Array.isArray 识别数组和元组，在正反分支中排除不可能的联合成员。Number.isNaN、isFinite、isInteger 和 isSafeInteger 接受不同类型的值，不把字符串或空值隐式转换为数。Object.is 区分正负零，两个 NaN 相等，引用按对象身份比较。

compiler/examples/ts/predicates.ts 同时验证连续提前返回的分支。合流时保留两侧可能类型的并集，可以避免在短路求值后重新引入先前已经排除的成员。

## 2026-12-30　成员访问的类型收窄

类型检查按实际绑定和字段链识别同一处访问，支持常规字段、嵌套成员和常量元组索引。重新赋值会清除该位置与下级字段的收窄信息。getter 和动态下标不作这一推断。通过别名或外部函数修改后，类型判断可能过期。运行时仍按声明类型读出完整值，再检查空值标记和联合标签。失效的收窄触发 TRAP 20。循环入口对可写字段保留保守规则。

## 2026-12-30　TypeScript 编译器语料

compiler/tests/ts/corpus/typescript/README.md 列出 Microsoft TypeScript v5.9.3 中 15 个不同的上游文件、Git blob、许可及改动范围。三个可执行程序覆盖成员与函数收窄、判别联合、循环、switch、解构、默认参数和泛型继承。三个独立反例检查泛型参数冲突、不兼容的派生属性和错误的空值判断。包括之前的 Test262 和自有示例，当前对照总计 28 个可执行程序和 36 个拒绝案例。

## 2026-12-30　数组展开与单层平铺

compiler/examples/ts/spread.ts 验证数组字面量中的 ...、解构末尾的剩余数组、Array.from、concat、flat 和 flatMap。展开与 Array.from 可接收数组、只读视图、元组和字符串。字面量在下一项表达式求值前复制当前展开项，concat 在所有参数求值之后复制各项。两者都浅拷贝，元素引用保持对象身份。

flat 只处理一层嵌套数组，flatMap 要求回调返回数组。暂未提供自定义深度、任意迭代器协议和函数实参的通用展开。

## 2026-12-30　对象复制与字面量检查

compiler/examples/ts/literals.ts 演示对象展开、as const 和 satisfies。对象展开复制静态类型中声明的公开数据字段。它保留求值次序和最后一次写入的值，覆盖类型不同时只写入最终布局。方法、getter、私有字段和接口隐藏的属性不复制。可选槽位缺失和显式 undefined 使用相同表示，因此可选展开项覆盖已有属性时报错。

as const 让内嵌的对象字段与元组只读，字符串保留字面量类型。未提供数字或布尔字面量类型，也不提供含动态展开的只读元组推断。satisfies 验证可赋值性并保留原始具体类型。把窄字面量复制到可写宽字段时可显式标注接收类型，保持可写字段的双向兼容要求。

## 2026-12-30　instanceof 与类身份

compiler/examples/ts/classguard.ts 检查基类、派生类、结构化视图、联合和 Array。右侧使用类名或 Array。接口没有运行时构造器，不能作为右操作数。同一泛型类的不同实例化共享构造器身份。暂不提供自定义 Symbol.hasInstance、第一类构造器或完整交叉类型收窄。

只有实际使用 instanceof 类检查的程序才为每个被查询的构造器分配一位，按 64 位成组放在静态虚表之前。接口布局表标明底层是否有类对象头，避免把匿名对象的首个字段当成虚表。每个对象本身不扩大，也不改 VM。测试覆盖 68 个检查目标、通过基类或接口获得的派生类、别名修改后的失效判断以及 TypeScript 上游两个附加案例。

## 2026-12-30　短路赋值与状态序列对照

compiler/examples/ts/logical.ts 覆盖 ??=、||=、&&=、可空对象与不同类型的短路结果。写入位置的接收者和下标只求值一次，右侧实际执行时才写回。数组若在此期间扩容，写回前重新取得后备块。?? 和逻辑运算允许两边类型不同，必要时产生联合类型。仅在条件上下文使用时直接返回真值，省去装箱。

compiler/tests/ts/sequence.ts 使用三个固定起点，每次决策生成 128 步数组操作，检查每步可见结果和内容。compiler/tests/ts/numbers.ts 覆盖正负零、舍入中点及相邻值、极小与极大有限数、无穷和 NaN。两个程序都在严格 tsc 通过后运行 Node，再与三个优化级别的 VM 逐次比较。固定结果、预算和栈大小见 compiler/tests/ts/cases.py。

## 2026-12-30　形参解构和对象剩余字段

compiler/examples/ts/binding.ts 演示对象、数组解构与参数默认值。普通函数、构造函数、泛型函数和箭头回调可以直接解构参数。每个参数仍占用原来的传参位置，按从左到右的顺序绑定成员，再求后续参数的默认值。参数本身不能同时标记可选，允许给整个参数提供默认值。构造函数参数属性和接口方法签名仍使用普通参数名。

对象剩余字段复制静态可见的公开数据，排除已经提取的键。复制规则与对象展开相同。覆盖了重命名、嵌套、名称冲突、先引用后绑定和提取后继续访问已排除成员的检查。

## 2026-12-30　批量复制与字符串操作

数组字面量中唯一的末尾展开、数组剩余绑定、Array.from 和 concat 先取得所需长度，再一次分配并按目标元素布局写入。其余展开仍在下一个表达式求值前完成复制，避免后续参数修改前面已经展开的数据。Map 与 Set 沿用快照式遍历。在同一后端及 -O2、1536 格栈上，compiler/examples/ts/spread.ts 决策费用从 11209 降至 9035，compiler/tests/ts/sequence.ts 首次决策从 317846 降至 311115。结果与修改前及 Node 相同。

compiler/examples/ts/textops.ts 演示 String.at、codePointAt、lastIndexOf、trim、trimStart、trimEnd、repeat 和字符串数组 join。字符串仍按 Unicode 标量索引。at 支持负索引，codePointAt 接受绝对位置，二者越界返回 undefined。去空白按 ECMAScript 的空白与换行字符集合处理，不随主机区域改变。repeat 次数截断后为负数或无穷时触发 TRAP 22，结果超过运行时可分配范围时触发 TRAP 2。join 接受字符串或空值元素，空值只贡献分隔位置。数值和对象没有隐式字符串转换。

更新工具链时应一并重建 libgc16.a 与 libgc32.a，两者都包含新增的字符串操作。

## 2026-12-30　剩余参数

compiler/examples/ts/rest.ts 展示函数、泛型、类、继承构造函数、接口方法和函数值中的剩余参数。最后一项 ...values: T[] 接收新数组。对应实参可以包含多个展开，展开内容在后续表达式求值前读取。剩余参数可以是只读数组，也可立即解构。默认参数和可选参数可以位于它之前。

调用约定仍是固定参数个数，尾部由前端按数组字面量构造。函数值和方法按签名区分普通数组参数与剩余参数。暂未支持把展开用于填充普通位置参数、把元组类型用作剩余参数类型或把剩余参数回调直接传给数组原生遍历方法。没有任何实参可供推断时可写出泛型类型参数。

## 2026-12-30　可选链条件收窄

compiler/examples/ts/chain.ts 展示嵌套可选链、空值、判别字段和 typeof。只有在条件排除了短路返回 undefined 的可能时，才沿链条把接收者收窄为非空类型。例如 x?.field !== null 仍允许 x 缺失，x?.field === null 才能据此确认 x 存在。

可选调用的实参或下标表达式可能根本不执行，后续代码只能沿用跳过与执行两条路径都成立的类型结论。与同时可能为 null 和 undefined 的变量做严格不等比较，也不再错误地排除两种空值。

## 2026-12-30　原生库中的变长实参

compiler/examples/ts/varargs.ts 覆盖 Math.min、Math.max、Array.push、unshift 和 splice 中的展开。splice 只在前两个位置实参之后接收展开。数值极值按源顺序读完每段后再求值后续表达式，无需先构造实参数组，同时保持 NaN 和正负零规则。单次 push 展开固定读取原长度，自身追加也能正确处理。需要移动旧内容的 unshift 和 splice 则先保存参数快照。

## 2026-12-30　循环中的接口访问

对于当前函数中从未重新赋值的局部接收者，若在循环中访问字段或虚方法，则在建立绑定时计算所需的字段地址和动态调用目标。原始对象仍由正常根槽保护。对象不会移动，布局表及方法表不可变，字段内容仍然每次重新读取。全局变量、通过闭包重新绑定的值、需要运行时收窄的接收者继续逐次检查。

compiler/examples/ts/invariant.ts 在字段顺序与虚方法槽均不同的两个类上执行循环。在相同开发版后端与 -O2 下，决策费用从 5452 降至 4278。compiler/examples/ts/uniform.ts 从 6099 降至 5524。views、combat、callbacks、spread、logical、rest 和 varargs 的静态指令数与决策费用均未变化。另测循环内触发 GC、闭包更换接收者、局部变量逐次初始化与外部修改可见性。

## 2026-12-30　Array.from 映射

compiler/examples/ts/from.ts 覆盖带映射函数的 Array.from、显式泛型、数值 length 对象、元组、字符串、Set 和回调期间的数组增删。普通数组遵循迭代器的动态长度，每次回调后重新读取长度与后备块。带映射函数的 Map、Set 遍历也会看到后续修改。只含 length 的对象没有动态下标，元素为 undefined，适合用索引构造初值。暂不提供 thisArg 或自定义迭代器协议。

## 2026-12-30　静态键和工具类型

compiler/examples/ts/utility.ts 演示 keyof、T[K]、T[number]、元组常量索引类型以及工具类型组合。对象可以声明带引号的属性名，也能通过常量字符串下标读写、调用和解构。转义后的键与相同的 Unicode 标识符对应同一个字段。运行时按既有静态字段布局访问，暂不提供任意计算属性。

- Record 只接受有限字符串键集合。Readonly 支持对象、数组和元组。Partial、Required、Pick、Omit 可以组合，映射到普通数据接口。选择方法、任意索引签名、复杂递归映射和完整条件类型仍不支持。可写别名沿用严格字段布局要求，建议用类型标注为带可选字段的字面量保留实际槽位。
- 支持有限联合上的 Extract、Exclude、NonNullable，以及已知函数类型的 ReturnType 和定长 Parameters。空结果需要 never，当前会给出诊断。未提供类型位置的通用 typeof 查询。所有工具类型只参与编译，不增加 VM 运行库入口。

## 2026-12-30　持久对象图回归

compiler/tests/ts/graph.ts 维护两种类实例组成的异构接口数组。节点可被替换、互相引用，旧节点仍可能由闭包或其他节点持有。每次决策执行 64 次由固定整数序列选择的操作并多次收集。严格 tsc 与 Node 连续三次得到 914087953、386381318、83865656。在 4096 格内存、1536 格栈上，同一对象重新链接两套 GC 库，三个优化级别的结果均相同。

## 2026-12-30　模块边界和仅类型导入

compiler/examples/ts/forward.ts 将另一个模块的默认函数作为 decide 导出，连续输出 42、43、44。支持具名和默认导入、别名、本地导出列表、具名再导出、import type、export type 以及列表内的 type 修饰符。export default 表达式保留当时的计算结果，通过 export { x as default } 转发的变量则持续反映原绑定的更新。仍未提供命名空间导入、动态导入、星号再导出和循环依赖。

仅类型依赖会检查源码，不触发顶层初始化、根注册或生成入口。普通导入保持显式运行时依赖，不根据后续使用情况自动擦除。若同一模块也被运行时代码依赖，按实际运行时依赖的首次到达次序初始化一次。仅类型导入的类不能用于 new、instanceof 或继承。可供宿主调用的标量函数允许再导出。ADVO 的函数符号与函数编号一一对应，额外入口名称使用简单转发函数，脚本内部仍然共用原实现。

## 2026-12-30　上游编译器回归扩充

compiler/tests/ts/corpus/typescript/README.md 新增 8 份 Microsoft TypeScript v5.9.3 上游来源与改编说明。params.ts 覆盖剩余形参、泛型对象剩余字段和回调解构。keys.ts 对照 keyof 上下文、只读复制和派生类数组视图。缺失必选参数、Pick 排除的属性及反向数组变型作为独立拒绝例运行。

## 2026-12-30　解构与闭包的根存活检查

compiler/tests/ts/retention.ts 在两种对象头和三个优化等级下检查实际回收的格数。解构来源、默认值的暂存引用在读取完毕后清除，包括模块顶层和参数解构。用户声明的变量仍按词法作用域保留，离开代码块、break 和 continue 都会撤销对应的根。

compiler/tests/ts/escape.ts 对照 Node，覆盖实参求值期间替换接口接收者、闭包交替读写、复合赋值只计算一次接收者，以及 for 头部解构产生的多个独立捕获。for 更新式和 do-while 测试的赋值不能提前收窄第一次进入循环体时的类型。当前共享集合含 49 个可执行程序、80 个拒绝案例，另有只适用于 VM 的回收计数和故障用例。

## 2026-12-30　接口方法、继承和初始化顺序

compiler/examples/ts/dispatch.ts 验证异构接口数组、getter 与方法派发，以及离开方法后由箭头函数持有原接收者。super 可调用基类方法或读取 getter，不能读取实例字段。在嵌套箭头函数中，super 仍指向声明方法时的基类，调用沿用原对象。

参数属性在普通字段初始化前写入，派生类先执行 super()，与本项目 tsc 对照的 ES2020 输出顺序一致。字段初始化可访问 this 上的属性，不能直接访问构造函数参数或局部变量。接口多继承中同名字段和方法冲突会被拒绝。switch 的无括号子句共享绑定名，跨子句使用可能绕过初始化的值会被拒绝。需要重用局部名时可在每个子句内使用独立代码块。

## 2026-12-30　跨层控制流

支持语句标签、break label 和 continue label。continue 只能指向仍在当前函数内的外层循环。条件分支、switch 和循环在检查返回路径时保留转移目标。跳出多层作用域会清除沿途的临时根，继续 for-of 时不会再次求值集合表达式。

compiler/tests/ts/corpus/typescript/loops.ts 和 compiler/tests/ts/rejected.py 补充 7 个 Microsoft TypeScript v5.9.3 的上游来源，覆盖普通函数与箭头函数的循环捕获、continue 进入递增式、嵌套调用和构造参数默认值。compiler/tests/ts/retention.ts 增加跨 switch 与两层循环的真实回收计数检查。

## 2026-12-30　只读字段与签名变型

compiler/examples/ts/variance.ts 覆盖只读字段、只读数组和元组、类方法覆盖、接口派发与函数参数。允许在槽位表示和含义一致时扩大读取类型。例如只读 Base 字段可查看 Child 字段，方法可以接收更宽的参数类型、返回更窄的结果类型。可写字段仍要求类型一致。两种布局表、需要新增存在标记的标量、需要装箱的联合等不能靠相同槽位直接读成另一类型。需要额外适配时请使用显式函数或新建对象。

## 2026-12-30　推断过滤条件的类型

compiler/examples/ts/filter.ts 演示用判别字段、空值比较、typeof、instanceof 过滤不同布局的元素。单参数函数或箭头直接返回可识别的完整测试时，条件分支、filter、find 和 findLast 会使用相应的收窄结果。常量绑定可以保留该判定。显式标注返回 boolean、改写参数或额外筛选数值大小时，仍按普通布尔回调处理。

过滤时按结果类型建立数组步长和 GC 描述符。比如从联合中取出接口后，每项由装箱地址变为对象和布局表两格。从可空数值中去掉空值后，每项只需一格。查找成功的分支在输出保存完毕后才释放当前项的根。

## 2026-12-30　可核对的类型谓词

支持普通函数、函数表达式和箭头函数在返回位置声明 x is T。限定单个形参，函数体需要能直接推出目标类型。支持把测试先保存到一个局部常量，或把同一参数传给已有谓词。对象引用的 !! 可以排除空值，数值的 !! 同时排除了零和 NaN，不能据此声明判定所有数值。暂不支持任意断言、方法谓词和谓词签名类型。

compiler/tests/ts/corpus/typescript/refine.ts 及正反测试补入 5 份上游用例，涵盖 filter、find、只读条件表达式和结构化实参。当前严格 tsc 与 Node 对照集合共 54 个可执行程序、100 个拒绝案例。

## 2026-12-30　无需收集的调用链

生成所有函数后，沿直接调用的反向边传播可能触发收集的标记。运行库调用、间接调用和系统调用均保守标记。不能触发收集的递归调用组可以使用普通局部槽，交给后端提升。全局根仍然在初始化时注册。静态字面量、具名函数和不会被重新赋值的同类型绑定减少重复保护，可能被后续实参替换的绑定仍单独保活。

用同一开发版后端、-O2、1536 格栈和 4096 格总内存比较 12 个程序，首次决策结果均一致。combat.ts 的决策费用从 268 降至 83，uniform.ts 从 5524 降至 2106，invariant.ts 从 4278 降至 1641，graph.ts 从 213854 降至 193182。另测递归中发生收集且调用者持有已被替换的全局旧值，两种收集器都能保留该引用。

## 2026-12-30　跨编译器的指令生成顺序

闭包捕获、临时根清理、元组展开、过滤和数组搬移的多个实参会各自追加 IR。分开求值后，宿主 C++ 编译器选择的实参顺序不再影响这些操作。用 GCC 13 和 Clang 18 分别编译 TS 前端，复用相同的开发版驱动、链接器、库和 VM，对照 54 个程序，ADVO 逐字节差异从 22 个降至 0 个。另把 callbacks、filter、graph 分别按 -O0、-O1、-O2 链接，9 个 ADVM 均逐字节一致，连续三次决策的结果和费用一致。这组实验只隔离前端生成顺序，未混用不同版本的库。

类型检查合并控制流时按绑定和字段的声明序号处理。此前两个变量分别以正反顺序收窄到同一组联合成员，宿主的内存分配地址会影响首次建立的联合顺序，进而改变分支生成。在不改被测函数的情况下把前一函数的无关声明从 0 增至 99 个，被测函数的 IR 从两种变为一种。日常测试选取其中 9 组复查。

## 2026-12-30　组合类型谓词

已验证的单参数条件现在支持组合 !、&& 和 ||。编译时各访问一次左右分支，在短路路径合并处保留共同的类型信息。compiler/tests/ts/paths.ts 覆盖取反、联合子集、空值、判别字段和过滤后收集。严格 tsc 和 Node 对照增加到 55 个可执行程序。

## 2026-12-30　可空元素的只读接口数组

把 readonly T[] 视为 readonly (T | null | undefined)[] 时保留原先的步长和布局表信息。T 为接口时，底层可能是单格类引用数组，也可能是双格的异构数组。读取空值时跳过布局表转换。此前先把类数组传为只读接口数组，再放宽空值限制，会丢失步长，三个优化级别都能复现非法地址故障。compiler/tests/ts/maybeview.ts 覆盖两种存储、接口继承、切片和过滤、变更原数组及 GC。严格 tsc、Node 对照共 56 个程序。

## 2026-12-30　分配和标记开销

空闲链只存已用区域内的空洞。仍按地址从前向后取第一个可容纳的空洞，否则从堆尾连续分配。清扫时若末尾有连续死亡块就回退堆顶。运行库另外记录本局历史最高堆顶，利用 VM 建立实例时保证的数据区全零，只为已使用过的部分清零。测试把存在旧对象、旧块头的区域与未写过的内存一起申请，再整堆写满、回收和重新申请。两种布局都逐格检查零值。

标记无外向引用的对象时直接置位。每一项恰好有一个引用的布局只需一层循环。以上调整只涉及收集器库。用同一开发版后端、-O2 和 4096 格内存，比较连续三次决策的总费用，紧凑版 roots.ts 降低 20.9%，escape.ts 降低 28.5%，callbacks.ts 降低 30.8%，graph.ts 降低 1.9%。宽版对应降幅为 20.0%、26.6%、31.0%、1.6%。在 70000 格内存下，宽版 high.ts 的 65536 项数值数组初始化费用从 328468 降至 509。代价包括两个全局单元，以及在这些紧凑版样例中增加约 63 条静态指令。这些数字是 VM 计费，未测墙钟时间。

## 2026-12-30　接口数组与跨调用引用的组合回归

compiler/tests/ts/aliasing.ts 用同一个闭包轮换具体类、可空类和异构接口数组。前一个实参持有旧数组，后一个实参会替换捕获的绑定并触发显式和隐式收集。测试继续调用上一次保存的闭包，对切片和过滤结果执行虚方法，核对连续六次决策的结果。

命令行回归先编译一份 ADVO，再按三个优化级别和两套库生成六个映像。每个映像分别在 3072、4096 和较大的内存配置下执行，紧凑版上限测 65536 格，宽版测 70000 格。18 种配置的结果与 Node 对照值一致。拒绝额外布局转换等本工具特有的诊断单独放在命令行回归中。

## 2026-12-30　别名写入后的再次检查

compiler/tests/ts/recheck.ts 覆盖只读视图、闭包和共享字段。调用可能改变先前已检查的值。再次判断空值、真假、typeof、instanceof、数组类型或联合判别字段时，读取当前存储的值。可选调用只求值一次接收者，接收者为空时跳过实参。允许完整存储类型的形参也可以接收更新后的值。

若字段在声明的基类、接口或所有联合分支上都有相同的公开数据类型，重新判断时会按当前对象查找它的实际位置。私有字段、getter 和存储类型不同的同名字段不参与这种转换。

直接读取特定分支的字段、传给窄类型形参或使用后缀 ! 时仍检查实际布局。?. 可以跳过新的空值。如果接收者已换成另一种非空布局，读取旧分支专有字段仍触发 TRAP 20。收窄分析不推断任意回调的写集。可选链结果需要在后续重新判断时可以保存在 const 临时量中，使用 let 时建议显式标注包含 undefined 的类型。

共享清单包含 58 个可执行程序和 106 个严格 tsc 与 advtsc 共同拒绝的程序。recheck.ts 在三个优化级别、两套收集器和 4096、8192 格内存下均连续输出三次 42，与 Node 一致。

## 2026-12-30　可空形参和仅类型导入

compiler/tests/ts/type-only.ts 含故意无法正常执行的模块初始化。recheck.ts 只导入其中的类型，在空接收者上跳过方法和 getter，同时通过该模块声明的接口调用本地对象的方法。仅通过类型依赖可见的类不会分配运行时函数编号。若同一模块经另一条值依赖加载，则正常生成并调用这些方法。

export default Name 支持已声明或导入的类标识符、接口和类型别名。只经 import type 引入的类再次默认导出后仍然只能作为类型。若接口与普通变量同名，则同时导出接口和这一刻的变量值。后续对变量的修改不会改变该默认值。

## 2026-12-30　回收块的重用

收集器只需清零新对象中曾经分配过的负载单元。当前实现将这段范围按八格分组，尾部逐格处理，不越过相邻存活对象的头部。空闲链、标记链共用的字段在初次分配和清扫存活对象时都归零。宽头还保留一格填充标记，扫描引用时排除填充。

compiler/tests/ts/gc.cpp 的 recycled 入口逐个测试 1 到 33 格的负载。原块多出一格时，紧凑版保留空闲头，宽版保留填充。用旧指针污染这格后，检查新负载全零、相邻对象的自引用完好、无根对象按预期回收。两种布局都检查连续两次调用，避免只覆盖 VM 初始清零后的状态。

## 2026-12-30　数组的复制与替换

可写数组与 readonly 数组均提供 toReversed、toSpliced、with。与已有的 toSorted 一样，返回独立的可写数组。各自的元素槽独立，槽内指向的对象仍共享身份。具体类数组经只读接口视图复制时，按原步长读取，再按目标元素布局写入。toSpliced 支持插入项展开，包括把接收数组展开到自身的副本里。

with 的相对下标向零截断，负数从尾部计数，NaN 取零。越界时触发 VM 故障码 17，对照 Node 的 RangeError。toSpliced 和 splice 至少传起点，省略删除数量时一直删除到尾部，显式传 undefined 时删除零项。有插入项时按严格 TypeScript 重载要求传入数值删除数量。lastIndexOf 的起点省略时从尾部搜索，显式传 undefined 时从下标零开始。slice、fill、copyWithin、indexOf 和 includes 的可选位置也接受 number | undefined。

对照环境需要 Node 实现以上 ES2023 方法。compiler/tests/ts/corpus/test262/README.md 记录本组 17 份上游输入及许可。compiler/tests/ts/copy-views.ts 检查视图、实参改变接收数组长度和回收期间的别名。compiler/tests/ts/copy-sequence.ts 在同一个实例上连续生成不同的操作序列，每次执行 80 步，返回滚动校验值。

## 2026-12-30　集合遍历期间修改元素

直接对 Map 或 Set 使用 for...of，或者在 Array.from 中传入集合和映射函数时，按插入顺序访问仍然存在的行。访问前被删除的行跳过。原键更新保持顺序，删除后重新插入移到末尾。clear 后新加入的元素也会被访问。回调不断向末尾追加元素可能耗尽预算。显式调用 keys()、values()、entries() 得到的是本库的数组副本，暂未提供独立的迭代器对象。

遍历使用 compiler/lib/ts/collections.ts 中的计数和延迟压缩逻辑。循环保存集合与行数组的引用，每步重新读取长度和数组后备存储。嵌套循环、带标签跳转和 return 按实际离开的循环逆序结束遍历。最后一次退出才能压缩，压缩可能触发 GC，因此返回的托管对象必须保持有根。实现入口在 compiler/src/ts/library.cpp、compiler/src/ts/lower.cpp 和 compiler/src/ts/callbacks.cpp。

Map 的普通 [key, value] 解构可以直接从当前行读两个字段。若接收整个键值对、有默认值或嵌套模式，先构造独立元组，避免默认值中的代码修改正在读取的行。Array.from 先求值集合与回调，再以当前 size 预分配结果。已访问的元素个数单独计数，删除造成的空洞不会占用输出下标。

compiler/tests/ts/corpus/test262/iterator.ts 记录了六个上游输入的改编。compiler/tests/ts/iteration.ts、iterator-map.ts、iterator-exit.ts、iterator-sequence.ts 分别覆盖短路退出和快照、回调实参及返回接口、受限堆中的循环清理和可重复的随机编辑。后者的状态在同一 VM 实例中持续更新。

## 2026-12-30　类成员的访问权限

字段、构造形参属性、方法、getter 和构造函数支持 public、protected、private。派生类可通过自身或后代类型的接收者访问基类的 protected 成员。通过基类类型或兄弟类型的普通变量访问会报错。super 按词法上下文检查，嵌套箭头函数保留外围类的访问资格。同一个泛型类的不同类型实参不会创建新的权限边界。

方法覆盖可以放宽访问权限。private 方法不允许被覆盖。隐式构造函数沿用基类构造函数的权限，private 构造函数禁止派生。只有公共成员参与结构化接口、keyof、映射类型和对象展开。所有访问检查都在前端进行，运行时对象无需额外字段。

compiler/examples/ts/access.ts 演示派生类开放方法、受保护 getter 和带回收的闭包。compiler/tests/ts/visibility.py 枚举声明位置、接收者类型、覆盖、super 和构造权限。在检测到 tsc 时由 advtsc_visibility 运行，也可单独在主机或平板复核。

~~~bash
python3 -B compiler/tests/ts/visibility.py --advtsc build/advcc/advtsc
python3 -B compiler/tests/ts/visibility.py --android-dir build/android/arm64-v8a
~~~

## 2026-12-30　字符串拆分、填充与替换

compiler/tests/ts/text-edit.ts 包含与严格 TypeScript 和 Node 共用的样例。所有索引、长度和填充单位沿用 Unicode 标量。含非 BMP 字符及内嵌零的 VM 边界检查在 compiler/tests/ts/check.py。

- split 接收字符串分隔符和可选的数量上限。上限按 ToUint32 处理，省略或 undefined 时取 0xffffffff。空分隔符按单个标量拆分。非空分隔符保留开头、相邻和末尾的空片段。先统计字段数，再一次分配数组后备区。填充时由运行时为数组句柄挂根，因此每次分配字符串触发的 GC 也能追踪已填字段。
- padStart 和 padEnd 默认补空格，最后一次重复可以截断。空填充字符串不分配，目标长度超过可分配范围且确实需要填充时触发内存故障。
- replace 和 replaceAll 仅接受字符串搜索项和字符串替换项。按不重叠的匹配从左到右处理。空搜索项可以命中首尾边界。替换项支持 $$、$&、美元符加反引号和美元符加单引号，分别表示美元符、匹配部分、原串前缀和原串后缀。没有捕获组，$1 等留作字面量。暂不提供正则表达式和替换回调。

三组操作分别放在 ts_split.o、ts_pad.o 和 ts_replace.o 中，由 libgc16.a 和 libgc32.a 按需提供。使用这些方法的程序需要匹配的新版运行库。未调用新方法的程序在 O0 下也不会因此引入三组函数。

## 2026-12-30　多项声明与 for 循环

同一条 let 或 const 可以声明多个变量，适用于模块导出、普通语句和 for 初始化。每项可独立标注类型或解构。所有名字先进入当前词法作用域，再从左到右求值和初始化。后项可以使用前项，提前读取后项会报错，即使外层有同名变量。每项都需要初值，只有 for-of 允许用单个名字或单个解构模式接收迭代值。

普通 for 的更新子句可用逗号分隔多个表达式。循环体正常结束或执行指向本轮循环的 continue 后，依次求值各项并保留各自的短路行为。break 会跳过更新。此处的逗号不扩展为通用逗号运算符。

for 初始化中的 let 被闭包捕获时，第一轮从初始化环境复制绑定。以后每轮在更新前复制。初始化中创建的闭包可继续观察初始化环境，循环体中的闭包保留当轮绑定，更新中创建的闭包与下一轮循环体共享绑定。

compiler/tests/ts/declarations.ts 和 compiler/tests/ts/declarations-state.ts 对照严格 TypeScript 和 Node 检查声明顺序、模块绑定、循环捕获和回收。连续三次决策应得到 42、43、44。

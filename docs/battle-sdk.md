# 战斗脚本 SDK

## 编译和运行

在仓库根目录使用启用工具链的构建。下例让红方使用 C++，蓝方使用 TS-like。两支队伍分别编译，使用同一个 SYS 协议。

```sh
cmake -S . -B build/script-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DADVENTURERS_CLIENT=OFF
cmake --build build/script-release --target simulator advcc advtsc
build/script-release/compiler/advcc -O2 -Isdk sdk/examples/mixed.cpp -o build/red.advm
build/script-release/compiler/advtsc -O2 sdk/examples/mixed.ts -o build/blue.advm
build/script-release/simulator --mixed --red-script build/red.advm --blue-script build/blue.advm --seed 1
```

省略一侧脚本则由原生策略控制。模拟器默认使用种子 1 做复验，新随机对局用 `--seed random`。脚本入口为无参 decide，返回值不传递决策。C++ 提议和仲裁无需链接 -lnew。调试大型未优化脚本可加 `--stack-words 1024`。TS-like 的示例在固定帧主动回收，防止大量临时对象在一次决策中集中回收。

```sh
build/script-release/compiler/advtsc -O2 sdk/examples/inspect.ts -o build/inspect.advm
build/script-release/simulator --mixed --first red --red-script build/inspect.advm --script-log
```

调试日志战后写往标准错误，每队每局最多收集 65536 个载荷单元。独立于战报，容量不足时整条丢弃。日志开关不改变返回值、预算或战斗结果。

## 提议、仲裁和提交

- 团队入口可以直接调用技能的 cast。单英雄策略调用 skill.propose 或 action.propose，成功后返回只含 priority 和 score 的 ProposalRank。等待时不写槽，C++ 返回空初始化的评分，TS-like 可返回 undefined。示例见 sdk/examples/team.cpp 和 sdk/examples/inspect.ts。
- 仅在 decide 期间可访问己方英雄的提议槽。propose（0x504）按 cast 的规则检查并立即复制，失败保留原值。hasProposal（0x505）检查槽位，clearProposal（0x506）可反复清空，commit（0x507）从已有提议复制最终行动，空槽返回 NoProposal。后三项只需传入英雄编号。成功提交后仍可编辑提议，最终行动独立锁定。每次决策结束清空全部提议，重演只保存最终决策。
- 默认 Team.select 按槽位调用每个已配置的存活英雄一次，忽略空槽。依次比较紧急程度 priority 降序、玩家指定的 order 升序、附加评分 score 降序、阵型槽位升序。非有限评分按零处理。C++ 返回胜者编号或 game::none，TS-like 返回 Hero 或 undefined，调用方决定何时 commit。同队函数共享 VM，每个策略只写自身提议且不直接提交属于编写约定。
- canTarget 检查目标规则，canCast 检查完整合法性。reason 给出拒绝分类，cost 返回这次行动的 AP、MP 和 CD。冷却时长以秒计，lastCast、expires 和 tick 以逻辑帧计。未施放或没有猎物使用全 1，合法的第 0 帧和第 0 槽仍为零。
- 每次决策首个合法提交立即复制到宿主。失败可重试，重复成功提交的尝试返回 AlreadySubmitted。脚本正常结束才结算，之后的脚本故障会丢弃提议并判负。初始化不允许提交。未提交等同等待。

### 变长参数

检查、查询实际消耗、提议和直接提交共用 `[actor, skill, aim, extra...]`。aim 为相对单位编号或位置，无目标时 SDK 使用全 1。SYS 的 count 包含头部，额外参数数目由实际长度确定。普通行动的 C++ 临时缓冲区只有三个栈单元。

C++ 用 `skill.withParams(aim, wire, cells)` 借用调用者的缓冲区，cells 包括前三个头部单元，参数从 wire[3] 开始。每次调用恢复头部，查询结果可覆盖头部。缓冲区须在使用这个 Action 时有效，提议成功后即可复用。TS-like 用 `skill.action(aim, words)`，仅传额外参数。额外字段按技能协议编码成 64 位值，不得在行动中保存脚本指针。核心 Skill::acceptExtra 负责检查长度和取值，默认只接受空数组。涉及目标、资源和战场状态的限制由技能规则处理。专属 Accessor 负责把具体参数打包。新技能若引入其他单位参数，须在宿主解码时按视角校验和转换。宿主 Action 拥有额外数组，重演按值保存，不依赖脚本堆。测试见 tests/multi_action.adv.cpp、tests/multi_action.ts 和 tests/battle_sdk_test.cpp。

## 查询与计费

- 编号见 sdk/adv/protocol.hpp。UnitId 低 4 位是槽位，位 32 表示敌方，其余保留位必须为零。阵亡保留槽位。英雄类型编号不同于单位编号。脚本 SkillId 使用每英雄八槽的编号，宿主映射到现有核心编号。
- C++ 常规数值查询返回 expected，引用出参形式失败时保持原值。TS-like 可缺省的查询返回 undefined，谓词返回 boolean，提交返回状态码。显式查询失败与数值零不同。不要用未检查的 value() 访问失败结果。
- roster 和 buffs 成功时返回数量及连续编号。C++ Hero::buffs 的调用者需为首部额外留一个单元。BuffId 为本局全局编号，0 表示无实例。过期、驱散后旧编号失效，刷新或叠层保留编号。has 表示持有效果，是否实际限制目标由 canTarget 判断。
- debug 的首个单元为参数数量，之后每 32 个参数使用一个描述单元，低位优先，每个类型占 2 位。0 为长度加内联 Unicode 标量，1 为有符号整数，2 为无符号整数，3 为 binary64。单条最多 4096 单元。
- 费用使用固定的整数公式，成功和失败走同一计费路径。Linux x86-64 Release 初测普通 SYS 约 285 ns，ADD 约 2.9 ns，基础费用暂取 96。枚举按容量每四单元加 1，日志按单元数和描述量加收，属性和行动检查按行动者身上的 Buff 数量加收，变长参数按单元加收。具体公式见 simulator/hero_queries.cpp。可构建 battle_sys_bench 重新测量。平台实测不改变运行时费用。

## 适用范围

当前只接入无窗口模拟器，桌面客户端仍使用原生策略。三名英雄已有专属 SDK，能用公共查询表达的内容复用公共 SYS。阳光加冰的潜能和猎物需要专属 SYS。预留的技能专属和事件编号只在确实出现额外语义时注册。当前没有通用定时事件枚举器、脚本编辑器或自动组合界面。按决策重演保存在内存中，尚未定义跨版本的战斗存档格式。

# Einstein Chess 项目开发注意事项

本项目是《计算概论》课程的大作业。开发采用 vibe coding，由 AI 编写和修改代码，我通过阅读、运行和复盘参与。如果一段代码只能靠逐行讲解才能看懂，先把实现写得更直接。作业的功能、运行环境和提交要求以 [课程要求](requirements.pdf) 为准。

## 代码写法

- 使用 C++，可以用 STL。优先选常见的数组、`std::vector`、`std::string`、`struct`、普通函数和循环。例如，棋盘尺寸固定时，二维数组就能直接表达行和列。
- 优先让代码顺着游戏流程读下来。用清楚的英文命名，如 `rollDie`、`getLegalMoves`、`currentPlayer`。条件、计算和状态更新较多时，分成容易检查的几步。
- 在一段逻辑有明确职责，或同一条规则确实需要复用时，再提取函数。保持 `main` 的回合流程容易追踪，棋盘更新和合法走法判断集中在游戏规则代码中。
- 用熟悉的语法表达逻辑。自定义模板、复杂的继承层次和难读的链式调用会增加阅读成本，常规功能优先用普通函数和简单的数据结构实现。
- 文件名、目录名和代码注释使用英文。README、开发大纲、规则说明等文档的正文使用中文，代码标识符和命令保留原样。
- 定义 Python 函数时，必须为每个参数和返回值写类型注解。有默认值的参数也要标注。没有返回值时写 `-> None`。

### 注释

- 每个 C++ 函数的注释和每个 Python 函数的文档字符串都以一句简短的英文开头，概括函数的整体功能。C++ 的公开函数也在头文件的声明处说明调用约定，方便调用时查阅。
- 说明返回值的含义，尤其是 `false`、`0` 或 `std::nullopt` 在该函数中表示什么。函数读写终端或文件时，指出读写的内容及来源或去向。函数通过引用参数写入结果或修改状态时，说明会更新哪些数据。必要时写明调用前提。
- 为每个主要功能块添加必要的英文注释。遇到需要解释的实现，简要说明关键规则或原因，例如续局时怎样沿用已掷出的点数。循环递增等直观操作由代码本身表达。

## 坐标约定

- 面向玩家显示的位置统一写作 `(x, y)`。`x` 为列，从左到右递增。`y` 为行，从上到下递增。两者均从 1 开始，左上角为 `(1, 1)`。
- 棋盘左上角标 `y\x`，左侧显示 `y`，上方显示 `x`。
- 程序内部使用 `row` 和 `col` 分别记录行索引和列索引，两者均从 0 开始。通过 `board[row][col]` 访问棋盘，对应的界面坐标为 `(col + 1, row + 1)`。

## 开发顺序

1. **从可运行的开局开始。** 先确定棋盘表示和坐标约定，显示一个合法开局。
2. **验证一个回合。** 实现掷骰、选子、生成合法走法、移动和吃子。可以用固定棋局和骰值逐项检查，再接入随机掷骰。
3. **完成一局游戏。** 串起输入、回合切换和胜负判断，从开局实际走到终局。当前阶段应做好必要的检查，例如避免棋盘索引越界，并在改变棋盘前确认走法合法。
4. **加入电脑策略。** 先让电脑从合法走法中随机选择，得到可运行的基线，再按课程目标加入局面评价或搜索。电脑与玩家共用合法走法生成逻辑，便于核对双方遵守同一套规则。
5. **按实际需要完善。** 核心功能跑通后，再补充更全面的输入处理、边界用例和性能优化。每次改进对应一个具体问题，例如读到非数字输入后，玩家能重新输入。

## 文件安排

初期在项目根目录维护少量源码和文档。电脑策略或测试确实增多时，再补充相应文件或目录。

| 文件或目录 | 用途 |
| --- | --- |
| `main.cpp` | 终端版入口、主菜单和回合流程 |
| `gui_main.cpp` | 图形版入口，负责页面切换、选色与布阵、对弈操作 |
| `gui_board.h`、`gui_board.cpp` | 对弈棋盘与存档预览共用的棋盘绘制、坐标换算和按钮绘制 |
| `gui_saves.h`、`gui_saves.cpp` | 图形版存档列表、棋盘预览、存档操作和确认流程 |
| `gui_replay.h`、`gui_replay.cpp` | 图形版复盘，逐步显示历史棋盘、骰点和走法 |
| `botzone.cpp` | Botzone 独立入口，读取裁判请求并输出 JSON 应答 |
| `console.h`、`console.cpp` | 棋盘与走法显示、终端输入校验 |
| `game.h`、`game.cpp` | 棋盘与走法的数据定义、游戏规则和状态更新 |
| `ai.h`、`ai.cpp` | 电脑选步策略和局面评分 |
| `local_game.h`、`local_game.cpp` | 本地对局状态、创建新局、掷骰、走棋和悔棋 |
| `save.h`、`save.cpp` | 本地对局存档及 AI 工具的局面读取 |
| `match.cpp` | 电脑策略自动对局和统计 |
| `policy.h`、`policy.cpp` | 读取 MLP 和 CNN 权重、编码局面并选步 |
| `network.h`、`network.cpp` | 编码棋子坐标、读取网络层参数和执行全连接层 |
| `value.h`、`value.cpp` | 读取价值模型权重并评估掷骰前局面 |
| `value-search.h`、`value-search.cpp` | 价值网络的限时迭代加深与候选走法评分 |
| [tests/search.cpp](../tests/search.cpp) | 手工核对单个局面的各候选走法分数 |
| `training/` | 导出、读取训练样本并训练策略或价值网络 |
| `models/` | 保存选定的模型检查点与 C++ 推理权重 |
| `build.ps1` | 默认编译终端版，可选 `-Gui`、`-Match`、`-Search`、`-Sample` 或 `-Rollout` |
| [`README.md`](../README.md) | 项目简介、快速开始和文档索引 |
| `guideline.md`、`rules.md` | 中文进度大纲和棋局规则，各自按需维护 |
| [experiment-results.md](experiment-results.md) | 对局评测设置、复现命令和实验结果 |
| `build/` | 需要集中存放可执行文件等编译产物时使用 |

## 价值模型训练与对弈

用 `-Match` 编译自动对局工具。`--export-value` 记录每盘棋的掷骰前局面，终局后为这些局面写入对局编号、棋盘、行动方和最终胜方。同一个策略与自己对弈时只运行一轮。划分数据集时分别生成整局，使用不同的种子和不重叠的对局编号。

```powershell
.\build.ps1 -Match
$python = "$env:USERPROFILE\anaconda3\envs\einstein-ai\python.exe"
$out = 'build/value-model'
New-Item -ItemType Directory -Force $out | Out-Null
.\build\Einstein-match.exe search3 search3 1600 66101 --export-value "$out/train.jsonl" 0
.\build\Einstein-match.exe search3 search3 400 66102 --export-value "$out/validation.jsonl" 1600
& $python -B training/train-value.py "$out/train.jsonl" "$out/validation.jsonl" models/value-selfplay-v1
.\build\Einstein-match.exe value3=models/value-selfplay-v1.txt search3 600 66104
```

训练程序根据验证集交叉熵选取检查点，输出 `.pt` 和相应的 C++ 文本权重 `.txt`。`value3` 表示用模型评价三步搜索的非终局叶子，可以修改数字以比较其他深度。掷骰前价值统一按待行动方编码。搜索内部按根节点的视角比较和传播分数，因此另一方行动时要对预测值取反。终局直接由规则模块判定。

### 价值网络的限时迭代加深

`value-time<毫秒>=<权重路径>` 从深度 1 开始逐层搜索，当前走子算第 1 手。内部棋盘按编号记录棋子位置，在不同骰点之间复用同一枚棋子的最优走法，并用有固定容量的置换表缓存完整评估。到达单步时限后返回最近一轮已完成的走法。如果所有候选已搜至终局，就提前结束。第 1 层也来不及完成时，优先选一步获胜的走法，否则取第一条合法走法。

`value-time<毫秒>-def=<权重路径>` 在同样的定时搜索前应用一步防御：若我方没有立即获胜走法，且存在能避免对手下一步一步取胜（到达目标角或吃光我方棋子）的合法根走法，则只在安全候选中搜索；所有走法都不安全或都安全时不改变原搜索。对局工具的选步日志会记录威胁统计和过滤是否触发。

```powershell
.\build.ps1 -Match
.\build\Einstein-match.exe 'value-time50=models/value-selfplay-v1.txt' value3=models/value-selfplay-v1.txt 20 66120
```

对局统计报告平均和最大完成深度、因用完搜索预算而中止加深的次数，以及未完成第 1 层而使用后备走法的次数。搜索预算从进入限时搜索开始计时。换色对局仍使用相同的开局和骰序，机器负载可能改变每手完成的深度。

单局面工具接受与固定深度工具相同的输入格式。可以给它更长的预算，或用末尾可选参数限制最大搜索深度，方便检查固定深度下的结果。

```powershell
.\build.ps1 -Search
$position = @'
1 1 1
1 2 3 0 0
4 5 0 0 0
6 0 0 0 -1
0 0 0 -2 -3
0 0 -4 -5 -6
'@
$position | .\build\Einstein-search.exe --value-time 2000 models/value-selfplay-v1.txt
```

限时模式在 `best` 后输出 `depth <完成深度> timed-out <0或1>`，随后为每个候选走法输出 `move` 行。所有候选分数来自同一轮完整搜索，范围为 `[-100, 100]`，以根节点行动方为视角。若之后要将分数转换成对手掷骰前局面的胜率标签，可对非终局后继使用 `(100 - score) / 200`。深度为 0 时只有后备走法，候选分数为空。

#### 剪枝与候选排序

`Einstein-match` 的 `value-time` 和 `hand-time` 都使用 `MoveOnly` 模式，分别用价值网络和手写评价函数给非终局叶子打分。`MoveOnly` 返回选中的走法、完成深度和超时状态，`scores` 留空。单局面工具 `Einstein-search --value-time` 使用默认的 `FullScores` 模式，计算最近一轮已完成搜索中每条候选走法的精确分数。两种模式均在 [`value-search.cpp`](../value-search.cpp) 中实现。

- **一步获胜剪枝。** 根节点按合法走法的原始顺序检查，找到能到达目标角或吃掉对手最后一枚棋子的走法就直接返回。展开掷骰节点时，若某枚棋子有一步获胜的走法，它的最优分数就是上限 `+100`，可以跳过这枚棋子的其余走法。这条规则也用于更深的掷骰节点。
- **根节点下一层的期望下界剪枝。** 试走一条根候选后，轮到对手掷骰。对手每枚棋子的当前最高分从 `-100` 开始，随已搜索走法的分数更新。对每个骰点取可动棋子的当前最高分，再对六个骰点等权平均，得到对手期望分的下界 `L`。随着更多走法被搜索，`L` 只会升高，因此这条根候选的分数至多为 `-L`。设 `B` 为本轮中原始顺序在这条候选之前、且已经算出精确分数的候选的最高分。如果 `L > -B + 1e-9`，就停止搜索这条候选。用原始顺序限定 `B`，是为了保留原有的浮点容差和平分处理规则。剪枝返回的下界带有标记，最终选步与置换表只使用精确分数。
- **根候选排序。** 深度 1 使用合法走法的原始顺序。从深度 2 开始，上一轮选中的走法先搜，其余按上一轮的精确分数从高到低搜索，没有精确分数的排在最后。同分或同样缺分时按原始顺序搜索。一轮完成后，`chooseSearchMove` 按原始顺序比较本轮算出的精确分数，沿用原来的浮点容差规则。
- **对手候选排序。** 对每条根候选产生的掷骰节点，先搜索可被更多骰点选中的棋子，覆盖数相同时先搜编号较小的棋子。同一枚棋子的合法走法依次优先考虑先前迭代为它记录的最佳落点、吃对手棋子的走法、斜走。这样更有机会提早抬高对手的期望下界。期望下界剪枝和这组排序只在根节点下一层使用。

本轮所有根候选都已算出精确分数或触发下界剪枝后，才更新选中的走法。超时中断时，仍使用最近一轮已完成的结果。

### 固定深度对照与奇偶效应

2026-12-07，用 `build/depth-fixed-control/Einstein-match-fixed.exe` 和同一组 `models/value-selfplay-v1.txt` 权重比较不同深度。每手直接搜索到指定深度，遇到终局即停止展开，搜索无时间上限。补充实验的三组对照共用种子 `67531`，每组使用 100 套随机开局和骰序，每套交换红蓝再打一局，共 200 局。逐步日志记录的完成深度均与设定一致，超时和回退均为 0。

| 深度对照 | 深层方胜局 | 深层方执红 / 执蓝胜局（各 100 局） | 深层方胜率（95% CI） | 配对检验 `p` | 浅层 / 深层平均单步耗时 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 3 → 4 | 104 / 200 | 48 / 56 | 52.0%（46.5%–57.5%） | 0.585 | 0.83 / 2.88 ms |
| 4 → 5 | 125 / 200 | 63 / 62 | 62.5%（56.0%–69.0%） | 0.00062 | 4.05 / 29.94 ms |
| 5 → 6 | 99 / 200 | 50 / 49 | 49.5%（42.5%–56.5%） | 1.000 | 37.50 / 417.23 ms |

置信区间以换色后的两局为一对进行自助重采样。精确双侧符号检验比较深层方双胜与双负的对数，三组分别为 17 比 13、38 比 13、25 比 26。原始日志及逐局、逐步 CSV 位于 `build/depth-fixed-control/extra-67531-20261207-192015/`。

先前用种子 `67522` 做的固定深度对照每组只有 24 局。7 层对 6 层赢了 16 局，8 层对 7 层赢了 10 局，8 层对 6 层赢了 13 局。前两组的方向与 4 → 5、5 → 6 的结果一致，但样本较小。更早的 800 ms 深度上限对照位于 `build/depth-cap-control/`。当时不少选步在到达深度上限之前就因预算用完而停止，因此那个实验比较的是不同深度上限下的限时策略。

- **棋力。** 4 → 5 的深层方胜率比 3 → 4 高 10.5 个百分点，比 5 → 6 高 13.0 个百分点。当前最明确的结果是 5 层强于 4 层。3 → 4 的点估计略有提升，5 → 6 接近五五开。整体方向支持奇偶效应的猜想，证据仍集中于这组权重和已测深度。
- **可能机制。** 当前走子算第 1 手。偶数层加到奇数层时，多展开根节点一方的一手。奇数层加到偶数层时，多展开对手的一手。两种深度下，非终局叶子的待行动方不同。有限深度下的叶点评估误差可能随截断位置改变，因此相邻深度的棋力收益可以不同。本次对弈只检验了棋力差异，机制仍待检验。
- **基线选择。** 固定 5 层可作为当前棋力基线。5 → 6 的平均单步耗时增加到 11.1 倍，6 层第 95 百分位为 1.92 秒，1,703 次选步中有 253 次超过 1 秒（14.9%）。这些耗时来自并行运行的固定深度实验。要评估带剪枝和候选排序的 `value-time`，需用该版本实测预算内的完成深度分布和对弈表现。

## 本地编译与运行

在项目根目录的 PowerShell 中执行以下命令。`build.ps1` 默认调用 `g++` 编译终端版 `build/Einstein-chess.exe`。

```powershell
.\build.ps1
.\build\Einstein-chess.exe
```

终端版和图形版的默认电脑都使用 `search3`，即包含当前走法在内的三步 Expectiminimax。掷骰后，在终端的选步界面输入 `H` 或 `hint`，可以查看同一策略给出的建议。程序会显示编号、棋子和起止坐标。输入建议的编号即可采纳，也可以选其他编号。

对局中可以在掷骰前、选择走法时，以及胜负刚显示时按 `U` 悔棋。每次回到上一次玩家走棋前，撤销随后发生的电脑走棋，并用当时的骰点重新选择走法。可以连续悔棋，直到用完本局的悔棋记录。

按 `M` 回菜单后选择继续，仍可使用原有的悔棋记录。读入新格式的存档后，也能撤销存档前的玩家走棋。悔棋后的复盘会沿着重新走出的路线继续。

终局菜单中，按 `S` 新建或覆盖存档，按 `R` 直接复盘，按 `U` 悔棋。复盘从第一步走棋前的棋盘开始。按回车或 `N` 前进一步，按 `P` 后退一步，按 `M` 返回。每步显示行动方、骰点、走法和落子后的棋盘。

脚本会自己创建 `build/` 目录；如果游戏正在运行，先结束进程，避免 Windows 锁住 exe 导致链接失败；编译失败时保留上一次的可执行文件。`-static` 将 MinGW 运行库链接进可执行文件，运行时无需在 `PATH` 中查找这些库。

- 主菜单选 `3` 存盘，再选 `1` 新建存档或 `2` 覆盖已有存档。新建使用第一个空闲编号。覆盖时先选编号并查看目标存档预览，再按 `Y` 确认，按 `N` 或回车取消。如果当前棋局来自列表中的一份存档，在选择编号时可以直接按回车选中原档。即使另存了一份，原档仍是默认覆盖目标。
- 主菜单选 `4` 查看存档列表。列表按最后保存时间从新到旧排列，显示编号、本地时间、玩家阵营以及已结束对局的胜方。输入编号后可预览棋盘、行动方和骰子状态或胜方，按 `Y` 确认，按 `N` 或回车取消。确认后继续未结束的对局，或打开已结束对局的复盘。
- 主菜单选 `5` 删除存档。输入编号后预览目标，再按 `Y` 永久删除，按 `N` 或回车取消。损坏的存档也可按编号删除。其他存档保留原编号，空出的编号可供下次新建使用。删除当前棋局的来源存档后，仍可继续当前棋局或另存。
- 主菜单选 `6` 复盘存档，未结束和已结束的对局都可以查看。
- 主菜单选 `7` 退出程序。

存档位于程序工作目录的 `save/` 下，文件名为 `save1.txt`、`save2.txt` 等。

程序读取首行为 `EinsteinChessReplay1` 或 `EinsteinChessReplay2` 的存档。文件记录起始棋盘、当前随机数引擎状态，以及每步的骰点和走法。玩家落子的记录还包含悔棋用的随机数状态。读档时根据走法重建各步棋盘。

### 编译时为什么要换一个 PATH

终端激活 Conda 后，提示符前会多出 `(base)`，此时 Conda 把 `anaconda3\Library\mingw-w64\bin` 排到 `PATH` 最前面。该目录里的 `libstdc++-6.dll` 和 `libwinpthread-1.dll` 与 MSYS2 的版本不兼容，编译器的子工具加载后直接退出，症状是退出码为 1 却没有任何报错。因此脚本编译时只用「编译器自己的 `bin` 加系统目录」组成 `PATH`，编译结束再还原；检测到这类冲突目录时会打印一行警告。

不用脚本时可以自己调整 `PATH`，或者先退出 Conda 环境：

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;$env:PATH"
g++ -std=c++17 -Wall -Wextra -Wpedantic -static main.cpp console.cpp local_game.cpp game.cpp ai.cpp save.cpp -o build/Einstein-chess.exe
```

测试时可用 `.\build\Einstein-chess.exe --seed 42` 指定对局种子，范围为 0 到 4294967295。省略 `--seed` 时，程序通过 `std::random_device` 取得种子。固定对局种子、阵营、布阵和玩家走法即可复现一局对弈。同一局面和骰点总会得到相同的建议。旧命令中的 `--hint-seed` 仍可传入，其值不参与搜索。

### 编译和运行图形版

图形版使用 C++17、MSYS2 UCRT64 的 `g++` 和 raylib。首次配置时，在 **MSYS2 UCRT64** 终端运行以下命令。GLFW 会作为 raylib 的依赖一同安装。

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-raylib
```

也可以下载 MSYS2 的 UCRT64 安装包并核对 SHA256，再将两个包中的 `ucrt64/` 解压到 `build/gui-deps/`，得到 `build/gui-deps/ucrt64/`。如果这个目录下已有 `include/raylib.h`，脚本便从该目录读取依赖。 [raylib 安装包](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-raylib) · [GLFW 安装包](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-glfw)

在项目根目录运行以下两条 PowerShell 命令即可编译并打开棋盘。

```powershell
.\build.ps1 -Gui
.\build\gui\Einstein-chess.exe
```

脚本将 `glfw3.dll` 和 `value-student-a2-64.txt` 复制到 `build/gui/`。移动图形版时请保留这两个文件。构建时从源文件提取中文字符到 `gui_glyphs.inc`。

主菜单右上角可以选择英文或中文。F2 随时切换语言，每次启动默认使用英文。英文标题使用 Baskerville，正文和按钮使用 Segoe UI 常规和半粗体。中文标题使用华文中宋，正文和按钮使用等线和等线粗体。缺少这些字体时会尝试使用 Georgia、Arial 和黑体。水晶棋子的数字使用 Times New Roman Bold。

图形版通过 raylib 和 OpenGL 3.3 绘制棋盘。`build.ps1 -Gui` 从 `demo/materials.js` 提取两段 GLSL，转换版本声明并生成 `gui_shaders.inc` 编入程序。调整材质后需重新编译。运行时无需浏览器或 Node.js。着色器加载失败时使用二维棋盘。

棋盘上按住左键拖动旋转，滚轮缩放，V 切换俯视，R 复位，F11 切换无边框全屏。棋子编号始终朝向观察者。落点和复盘坐标以棋盘上的行列标号为准。

#### 对局和电脑难度

- 在「新对局」选择阵营和难度。点击两枚棋子交换位置，也可以随机布阵。电脑随机布阵，红方先走。
- 入门随机选择合法走法，简单使用贪心策略，普通使用三步搜索。困难使用手工评估，最多 5 层、限时 50 ms。大师使用当前基线 64×32 价值网络限时搜索 50 ms。自定义可切换手工评估和 64×32 价值网络，设置 1 至 12 层及 10 至 990 ms 的上限。限时搜索在后台执行。
- 点击掷骰按钮或按空格，只有一枚候选棋子时自动选中。金色圆环标记可选棋子，金框标记落点，红色感叹号提醒此步会吃掉己方棋子。青绿色框标出提示或复盘的起点和终点。再次点击选中的棋子可以取消选择。
- 按 H 查看提示。「走法分析」列出所有走法的评分和风险。危险值是对方下回合能立即获胜的骰面数除以 6。点列表行预览，点棋盘目标格执行。Ctrl+Z 悔棋，恢复上次玩家落子前的骰点和随机状态。Esc 逐级返回，在主菜单退出。

#### 存档和复盘

- 从「存档与复盘」或对局顶栏「存档」进入。选中存档可预览，载入、覆盖和删除均需确认。查看存档终局、复盘和试走不会替换当前棋局。
- 默认难度沿用 `EinsteinChessReplay1`。其他难度写入 `EinsteinChessReplay2`，在原数据前增加难度、网络开关、深度和限时。新版终端与图形版均可读取两种格式，终端对手仍使用三步搜索。
- 复盘开始页汇总双方的累计运气和决策损失。方向键逐手切换，Home 和 End 跳到首尾，空格播放或暂停，可选 0.5、1、2、4 倍速。拖动时间轴或点击评价曲线跳转，在右侧面板滚轮翻看完整棋谱。点击「实战」和「推荐」切换落子后的棋盘。
- 「从此手试走」还原该手落子前的局面和骰点，可替双方设置后续骰点并试走，退出分支后回到原棋谱。
- 提示、走法分析和复盘统一使用三步搜索原始评分。每手从行动方视角对六种骰点分别取最佳评分，等权平均得到掷前期望。运气等于实际骰点的最佳评分减去掷前期望，决策损失等于最佳评分减去实战评分。金点标出损失至少 5 分的走法。曲线以红方为正，起点取首手掷前期望，其余点取各手实战评分，纵轴按整局最大绝对分值缩放。分数不代表胜率。

### 本地对局接口

- `createLocalGame` 接收玩家阵营、布阵顺序和随机引擎状态，随机排列电脑棋子，并创建红方先手的对局。
- `rollLocalDie` 保存本回合骰点。重复调用会返回同一点数，已有骰点时可以用 `getLegalMoves(game.state, game.die)` 查询合法走法。
- `chooseLocalMove` 对当前骰点的合法走法运行 `search3`，由电脑和提示共用。
- `playPlayerMove` 执行一条合法走法。`playComputerTurn` 执行一个电脑回合，已有骰点时沿用，否则先掷骰，再调用 `chooseLocalMove` 选步。每步记录走子前的棋盘和骰点，并清空骰点。若对局继续则换手，若分出胜负则保留胜方为当前行动方，供界面用 `hasWon(game.state)` 判断终局。
- `undoLocalMove` 回到上一次玩家走子前，恢复棋盘、骰点和该时刻的随机引擎状态，并移除从那一步开始的历史记录。

本地对局操作由调用方按次触发。终端版读取命令并显示结果，图形版根据按钮和棋格点击推进对局。轮到电脑时，图形界面短暂停留在玩家落子后的棋盘，再执行电脑回合。

### 单独编译 Botzone 入口

Botzone 入口使用平台提供的 JsonCpp。首次编译时，在项目根目录执行以下 PowerShell 命令，将本地编译依赖放入 `build/`。

```powershell
New-Item -ItemType Directory -Path build\botzone-jsoncpp -Force | Out-Null
curl.exe -fL https://www.botzone.org.cn/static/JsonCPP_modified2.zip -o build\botzone-jsoncpp.zip
tar.exe -xf build\botzone-jsoncpp.zip -C build\botzone-jsoncpp
```

先运行打包脚本生成包含当前基线权重的单文件提交源码 `build/botzone.cpp`，再用与本地程序相同的 g++ 环境编译，并向它传入一条布阵请求。

```powershell
.\package-botzone.ps1
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -static -isystem build/botzone-jsoncpp build/botzone.cpp -o build/Botzone.exe
'{"requests":[{"phase":"layout","color":0,"region":[[0,0],[0,1],[0,2],[1,0],[1,1],[2,0]]}],"responses":[]}' | .\build\Botzone.exe
```

标准输出应只有一行 `{"response":{"layout":[1,2,3,4,5,6]}}`。依赖的用法见 [Botzone JsonCpp 文档](https://wiki.botzone.org.cn/index.php?title=JSONCPP)。

### 生成 Botzone 提交源码

在项目根目录运行 `.\package-botzone.ps1`，生成 `build/botzone.cpp`。它把平台入口、棋规、当前基线价值权重（默认 `models/value-student-a2-64.txt`，可用 `-Weights` 指定其他文本权重）、限时价值搜索（`MoveOnly` 迭代加深，默认 50 ms，可用 `-TimeLimitMs` 指定）全部内联进一个独立源文件，只保留平台提供的 `jsoncpp/json.h` 引用，不再引用项目内其他头文件；`-Output` 可指定输出路径。修改源码或权重后重新生成提交文件。当前两份提交候选由以下命令分别生成：

```powershell
.\package-botzone.ps1 -Weights models\value-student-a2-64.txt -TimeLimitMs 50 -Output build\botzone-64x32-50ms.cpp
.\package-botzone.ps1 -Weights models\value-student-a2-128.txt -TimeLimitMs 990 -Output build\botzone-128x64-990ms.cpp
```

在「我的 Bot」中为 EinStein 创建版本，选择 C++17 并提交 `build/botzone.cpp`。编译通过后，在 EinStein 游戏桌中分别测试执红和执蓝。回放时切换到调试模式，核对布阵、走法是否合法，以及同一棋盘和骰点下的走法是否与本地 `search3` 一致。

### 电脑策略对局

```powershell
.\build.ps1 -Match
.\build\Einstein-match.exe greedy random 1000 42
```

四个参数依次是第一轮的红方策略、蓝方策略、每种红蓝分配的局数、随机种子。`search3` 表示固定深度 3，使用 `random`、`greedy`、`policy`、`searchN` 或下文的价值搜索与手写评分限时搜索（`value-time<ms>=<权重路径>`、`value-time<ms>-def=<权重路径>`、`hand-time<ms>`）。种子范围为 0 到 4294967295。示例中两种策略交换红蓝各打 1000 局，共 2000 局。每对对局使用相同的开局和骰点序列，骰点和随机策略的选步使用各自的随机数引擎。限时选步会随运行环境浮动。

工具分别报告两种红蓝分配的胜场、胜率、选步次数、平均和最大单步耗时。计时从合法走法生成后开始，到策略返回走法时结束。

贪心策略优先选择立即获胜的走法。其余走法按走后局面评分，每枚存活棋子值 `6 + (4 - 距角步数)`，距角步数取行、列距离的较大值，因为棋子可以斜走。局面得分为己方总分减去对方总分，同分时取规则模块先生成的走法。搜索到达深度上限时复用 `evaluatePosition`，终局由 `hasWon` 判断。

追加 `--log-games <csv-path>` 后，工具为每局再写一行 CSV，列为对局编号、红方策略、蓝方策略、胜方颜色、总步数、获胜方式（`corner` 为到达目标角，`capture` 为吃光对方棋子）和双方累计选步耗时（微秒）。策略名按命令行传入的形式记录，文件在每次运行时覆盖。

```powershell
.\build.ps1 -Match
.\build\Einstein-match.exe search3 greedy 5 42 --log-games .\build\search3-greedy.csv
```

追加 `--log-moves <csv-path>` 后，工具为每次选步写一行 CSV，列为对局编号、阵营、步序号（从 1 开始）、骰点、本次选步耗时（微秒）、完成深度、是否因预算用完而停止加深（`1` 或 `0`）、是否使用了后备走法（`1` 或 `0`）、合法根走法数、对手存在一步取胜威胁的不安全根候选数、是否选到不安全走法（`1` 或 `0`）、是否触发一步防御过滤（`1` 或 `0`）和被拦截的候选数。非限时策略的深度列写 `0`。两种日志可以同时启用，文件在每次运行时覆盖。

```powershell
.\build\Einstein-match.exe 'value-time50=models/value-selfplay-v1.txt' 'hand-time50' 100 67301 --log-games .\build\teacher-games.csv --log-moves .\build\teacher-moves.csv
```

`hand-time<ms>` 使用与 `value-time<ms>` 相同的迭代加深和截止时间，只把非终局叶子的评估换回手写评分。它的分值尺度不是 `[-100, 100]`，只应在同一次运行内比较。两个策略共用同一份搜索代码，因此可以只改变叶点评估来对照棋力。

### 固定深度 Expectiminimax

深度按走子次数计，当前这手算第 1 步。`scoreSearchMoves` 接收当前骰点下的合法走法，并从当前行动方的视角逐一评分。未来每个骰点下，己方取最大分，对手取最小分，再对六个骰点等权平均。走完即胜优先选取，终局按 `+100` 或 `-100` 计分。在深度上限的非终局节点，沿用贪心的棋子数和距角评分。

独立工具从标准输入读取一个未结束且已掷骰的局面。可以输入任一版本的存档，工具会重放历史走法得到当前棋盘。手工构造局面时，第一行依次写玩家阵营、当前行动方和骰点，接下来五行写棋盘。下面的样本导出示例给出了这种格式。

```powershell
.\build.ps1 -Search
Get-Content .\save\save1.txt | .\build\Einstein-search.exe 2
```

工具先输出 `best fromX fromY toX toY`，再为每个候选输出一行 `move fromX fromY toX toY score`。坐标从 1 开始。

### 导出单个训练样本

`Einstein-sample.exe` 的两个参数依次为搜索深度和非负整数对局 ID。输入与搜索工具相同，需要给出已掷出的骰点。下面用深度 3 导出对局 `42` 的一条样本，并通过管道交给 Python。`conda run` 加上 `--no-capture-output` 后，Python 可以读取管道输入。

```powershell
.\build.ps1 -Sample
$position = @'
1 1 1
0 0 0 0 0
0 0 0 0 0
0 0 0 0 0
0 0 0 1 -2
0 0 0 0 0
'@
$sample = $position | .\build\Einstein-sample.exe 3 42
$sample | conda run --no-capture-output -n einstein-ai python .\training\read_sample.py --temperature 1.0
$sample | conda run --no-capture-output -n einstein-ai python .\training\read_sample.py --mode hard
```

C++ 每次输出一行 JSON，包含 `game_id`、`board`、`side`、`die`、`legal_actions`、`action_scores` 和 `immediate_win_actions`。`action_scores` 和 `legal_actions` 按相同顺序排列，`immediate_win_actions` 保存所有走完立即获胜的动作编号。棋盘按行保存原来的带符号棋子编号。动作编号为 `3 × (棋子编号 − 1) + 方向编号`，横、竖、斜依次为 `0`、`1`、`2`，红蓝方向沿用棋规。

Python 读取后补上 `best_actions`，以及长度为 18 的 `legal_mask` 和 `target_policy`。有立即获胜动作时，两种模式都在这些动作间均分概率。其余局面的 `best_actions` 记录与最高搜索分相差至多 `1e-9` 的动作。默认 `--mode soft` 对合法动作分数做 softmax，`--temperature` 默认为 `1.0`，须为有限正数。使用 `--mode hard` 时，标签概率均分给 `best_actions`。上面的示例含有立即获胜的动作，因此两种模式会给出相同标签。

### 从自动对局导出训练样本

```powershell
.\build.ps1 -Match
.\build\Einstein-match.exe search3 greedy 3 42 --export .\build\samples.jsonl 100
```

`--export` 后依次传入 JSONL 路径和首局 ID。示例生成原配色三局（ID 为 100–102）和换色三局（ID 为 103–105）。每对换色对局的 ID 相差 3。合并不同批次时，为每批指定互不重叠的 ID 范围。若输出文件已存在，命令会覆盖它。

每回合在掷骰后、执行走法前导出一条样本，所有合法走法均由深度 3 的 Expectiminimax 打分。执棋方照常使用命令指定的策略，若该策略是 `search3`，就复用其选步时计算的分数。终端继续报告对局统计。额外的样本搜索与文件写入均在选步计时之外。

样本字段与单局面导出相同。可以用现有 Python 脚本查看 soft 或 hard 标签。

```powershell
Get-Content .\build\samples.jsonl | conda run --no-capture-output -n einstein-ai python .\training\read_sample.py --mode soft
```

### 与 search3 逐手对局

`Einstein-duel.exe` 供外部代理逐手对局，对手固定为同一套 `search3`。工具无状态：每次调用用种子和已下的走法重放整局，自动走完对手回合，停在下一次代理决策处，只打印棋盘、当回合骰点和合法走法，不打印任何搜索评分。

```powershell
.\build.ps1 -Duel
.\build\Einstein-duel.exe --seed 70004 --side red --moves 3,1,2,2
```

`--moves` 是代理每手的合法走法序号（从 1 开始，按打印顺序），空列表写成 `--moves ''`。`--opening 3,4,2,6,1,5` 可指定自己的布阵，默认与对手一样按种子洗牌。`--depth` 换对手深度，`--json` 输出结构化局面。走法越界或对局已结束时工具以退出码 2 拒绝并列出当时的合法走法，因此外部代理不可能下出非法步。

`--record-dir <目录>` 把代理的每一手写成 `<目录>/seed<种子>-<颜色>.jsonl`，字段为 `game`、`seed`、`side`、`move_no`、`die`、`board`、`legal_actions`、`chosen_action`、`chosen_from`、`chosen_to`。前四个字段中除 `move_no` 外都与训练样本一致，`chosen_action` 是代理的选择，可用于模仿学习。同一局重复调用会重写同一文件，内容不变。

```powershell
.\build\Einstein-duel.exe --seed 70004 --side red --moves 3,1,2,2,3,3,2,3 --record-dir duel
```

与 `search3` 的五局记录见 [duel-games.md](duel-games.md)。

### 训练第一版策略 MLP

在项目根目录运行下列命令。脚本默认读取 `build/6.3.2-pilot-v2/` 中现有的训练集和验证集。将 `$python` 指向 `einstein-ai` 环境中的解释器。如果终端已经激活该环境，可将它设为 `python`。

```powershell
$python = "$env:USERPROFILE\anaconda3\envs\einstein-ai\python.exe"
& $python -B .\training\train-policy.py
& $python -B .\training\train-policy.py --mask-training
& $python -B .\training\train-policy.py --mode hard
& $python -B .\training\train-policy.py --mode hard --mask-training
```

- 输入先统一为当前行动方视角。蓝方行动时把双方棋子位置一起旋转 180°。按己方 1–6 号、对方 1–6 号的顺序，为每枚棋子记录存活位、行除以 4、列除以 4，再接六维骰点 one-hot。被吃掉的棋子对应三个零。
- 默认用 `soft` 标签、温度 `1.0`、批大小 `32`、Adam 学习率 `0.001`、随机种子 `42`，训练 50 轮。默认在 18 个动作上计算交叉熵，`--mask-training` 将归一化范围缩到合法动作。两种模式在验证时都只从合法动作中选步。
- 默认把最后一轮模型存为 `build/6.3.3/policy-<mode>-<masked或unmasked>.pt`。检查点保存 `model_state_dict`、模型结构和输入编码、训练设置及验证指标。可用 `--output` 改存放位置，用 `--train` 和 `--validation` 指定其他数据。用 `--help` 查看全部参数。

### 在 C++ 对局工具中使用策略 MLP

在项目根目录导出权重并重新编译。下面的 `$python` 沿用训练部分的解释器。

```powershell
& $python -B .\training\export-policy.py .\build\6.3.3\policy-soft-unmasked.pt
& $python -B .\training\export-policy.py .\build\6.3.3\policy-soft-masked.pt
.\build.ps1 -Match
.\build\Einstein-match.exe policy greedy 5 63401
.\build\Einstein-match.exe "policy=build/6.3.4/policy-soft-masked.txt" policy 5 63401
```

- 训练时可用 `--hidden-sizes FIRST SECOND` 指定两个隐藏层的宽度，默认均为 32。比较不同宽度时，用相同的 `--data-seed` 单独固定批次的洗牌顺序，`--seed` 固定模型初始化所用的随机种子。
- 导出器从检查点读取 `model_state_dict`，默认把文本权重放在 `build/6.3.4/`，也可以用 `--output` 指定位置。v1 对应 `42 → 第一隐藏层 → 第二隐藏层 → 18` 的 ReLU MLP。文件头记录四层宽度，例如 `einstein-policy-v1 42 64 32 18`。C++ 按文件头读取各层，每个线性层依次存按输出单元排列的权重和一行偏置。
- 两个策略参数都接受 `policy` 或 `policy=<权重路径>`。前者默认读当前工作目录下的 `build/6.3.4/policy-soft-unmasked.txt`。后者可以为双方指定不同模型，含空格时给整个参数加引号。权重在开赛前读取，换色时模型随策略交换。
- C++ 运行时可直接用可执行文件和文本权重。已掷出的骰点用于编码和生成合法走法。模型给 18 个动作打分，程序只比较合法动作的分数，同分取编号较小的一步。`--export` 仍为导出的局面附上 `search3` 教师分数。

### 训练和使用策略 CNN

在 `training/train-policy.py` 中指定 `--architecture cnn` 可选用 12 通道棋盘编码。两层 `3 × 3` 卷积保留 `5 × 5` 棋盘尺寸，展平后拼接骰点，再经全连接层输出同样的 18 个动作分数。训练数据、标签、损失函数和验证流程沿用 MLP 的实现。

`training/export-policy.py` 从检查点配置识别 CNN，并写出 `einstein-policy-cnn-v1`。该格式按卷积一、卷积二、全连接隐层、输出层的顺序保存权重。卷积核按 PyTorch 的输出通道、输入通道、核行、核列排列，每层权重后写偏置。

对局工具仍用 `policy=<权重路径>` 载入模型，由 `policy.cpp` 根据文件头选择 MLP 或 CNN。CNN 推理在 C++ 中补零、做卷积并拼接骰点，两种模型都从合法走法中选分数最高的一步。完整训练和对局命令见 [experiment-results.md](experiment-results.md)。

### 使用监督学习基线

`models/supervised-baseline.pt` 用于初始化后续 PyTorch 训练，模型参数保存在 `model_state_dict`。`models/supervised-baseline.txt` 是同一模型的 C++ 推理权重，可直接作为自动对局的固定对手。下面的命令复现 6.3.5 的首批对局。

```powershell
.\build\Einstein-match.exe "policy=models/supervised-baseline.txt" search3 250 63501
```

### 生成分组续弈数据

在项目根目录执行以下命令，把 `$train` 指向 6.3.2 v2 的训练集。续弈工具的权重参数读取文本。换用新检查点时，先用 `training/export-policy.py` 导出文本，再为该权重指定对应的版本名。

```powershell
$python = "$env:USERPROFILE\anaconda3\envs\einstein-ai\python.exe"
$train = '.\build\6.3.2-pilot-v2\einstein-6.3.2-pilot-v2-train.jsonl'
.\build.ps1 -Rollout
& $python -B .\training\select-rollout-positions.py $train .\build\6.4\positions.txt --groups 48 --seed 6401
.\build\Einstein-rollout.exe .\build\6.4\positions.txt .\models\supervised-baseline.txt supervised-baseline .\build\6.4\rollouts.jsonl 6402
```

- Python 按 `game_id` 收集各局样本，沿用源文件内的走棋顺序。用从零开始的步号 `ply` 计算 `3 * ply // 局长`，近似划分三个对局阶段，再按行动方和阶段均衡抽样。同一条样本只抽一次。中间文本每行依次写原对局 ID、行动方、已知骰点和按行展开的 25 个棋盘值。
- 分组续弈默认每组 8 次，对手为 `search3`。可在续弈种子后追加组大小和对手，例如 `16 greedy`。每次重新复制初始棋盘，首步和训练方后续走法均从冻结策略的合法动作 softmax 中采样。首步使用输入骰点，之后每手重新掷骰。骰子和策略采样分别使用自己的种子。
- 输出每行是一组，含 `group_id`、原 `game_id`、`board`、`side`、`die`、`legal_actions`、`opponent` 和 `policy_version`。`rollouts` 内记录每次的起始 `action`、其自然对数概率 `old_log_prob`、胜方 `winner`、起始行动方视角的 `reward`、总步数 `plies`、`dice_seed` 和 `move_seed`。红方用 `1`，蓝方用 `-1`。单一合法动作的局面也会导出，其 `old_log_prob` 为 `0`。
- 固定输入顺序、权重、对手、组大小和种子，在同一次编译的程序上可复现整份输出。命令会覆盖同名的中间文本和输出 JSONL。

### 使用策略快照对手

在 `Einstein-rollout` 的组大小后传入 `snapshots <百分比> <池文件>`。每组以该百分比的概率从池内等概率抽取一个快照，其余组使用 `search3`。抽中的对手贯穿组内所有续弈，走棋时复用 `choosePolicyMove`，从合法走法中选最高分。对手抽样和每条续弈的骰子、走法种子分别生成，因此可以用相同种子与固定 `search3` 做配对对照。

池文件每行写一个唯一名称和一份 C++ 文本权重路径，用空格分隔。相对路径以池文件所在目录为准。名称可用字母、数字、点、下划线和连字符。由调用方在轮次开始前决定保留哪些旧快照，并把已导出的新权重加入下一轮的池文件。

```text
supervised-baseline ../../models/supervised-baseline.txt
round-01 round-01/policy.txt
```

例如，上面的 `pool.txt` 放在 `build/6.4/` 时，可以这样生成下一批数据。

```powershell
.\build\Einstein-rollout.exe .\build\6.4\positions.txt .\build\6.4\round-01\policy.txt round-01 .\build\6.4\rollouts-mixed.jsonl 64412 8 snapshots 50 .\build\6.4\pool.txt
```

JSONL 的 `opponent` 字段记录实选的 `search3` 或 `snapshot:<名称>`，`policy_version` 仍记录负责采样的训练方策略。同批 JSONL 可以包含不同对手，直接传给 `train-grpo.py` 更新。

### 使用一批续弈数据更新 GRPO

将上一节生成的 JSONL 和采样时使用的 PyTorch 检查点一起传给更新脚本。

```powershell
& $python -B .\training\train-grpo.py .\build\6.4\rollouts.jsonl .\models\supervised-baseline.pt --output .\build\6.4\grpo-round-01.pt
& $python -B .\training\export-policy.py .\build\6.4\grpo-round-01.pt --output .\build\6.4\grpo-round-01.txt
```

- 更新前从检查点重算所有已采样首步的概率，报告新旧概率比率与 1 的最大偏差。偏差超过 `0.001` 时中止，避免用错检查点。同一批 JSONL 中的组须使用同一个 `policy_version`。
- 在每组内按奖励的总体标准差计算优势，标准差加 `1e-8`。全胜、全负或只有一个合法走法的组跳过。其余组中的每条续弈分别参与损失，重复采到同一走法的记录也保留。
- 每次调用默认做 `2` 次全批量 Adam 更新，学习率为 `1e-4`，裁剪宽度为 `0.2`。分别用 `--steps`、`--learning-rate` 和 `--clip` 调整。同一批的旧对数概率固定。完成后用导出的新权重生成下一批续弈数据。
- 检查点保留策略参数、Adam 状态、训练配置和统计。下一批用上一批产出的检查点即可继续 Adam 更新。如果整批都被跳过，仍会保存检查点和跳过统计，策略参数和 Adam 状态沿用输入。

## Botzone 棋力诊断数据采集

第一阶段棋力诊断的公开对局已抓取到 `build/botzone-phase1/`（Git 忽略），采集与解析脚本位于该目录下的 `scripts/`。数据快照截止 2026-12-25 15:47。

### 目标版本与数量

- Botzone 账号 `molplus` 的最新 Bot 为 `EinsteinVT50`（V5 价值权重、50 ms 限时 `value-time50` 搜索、Move-only 剪枝；固定布阵 `[1,2,3,4,5,6]`，日志中单步约 52 ms）。账号下另有 `EinsteinRandom`、`EinsteinSearch3`。
- 截至快照，`EinsteinVT50` 共有 74 局公开对局，全部保留，平台计 41 胜 33 负。初筛时 73 局有走子记录，另 1 局人类对手在布阵阶段超时弃权（`valid=false`、`issues=["bad_layout","no_turns"]`）。对手为 52 局排名 Bot、21 局未上榜 Bot、1 局人类。复核后有 71 局正常结束，详见下文。
- 分层使用 2026-12-25 榜单快照（按分数排序，共 294 个 Bot）：前 30 名 rank 1–30，中游 rank 31–180，低分 rank ≥240。分层桶只纳入双方均为榜单内 Bot 的已完成对局；自己的对局桶保留全部对局（含未上榜 Bot 和人类）。低分桶按“至少一方为低分 Bot”定义，因为低分对低分的候选池只有 71 局，不足 100。
- 数量（目标 / 实际 / 候选池）：自己的最新版 500 / 74 / 74；前 30 名之间 600 / 600 / 841；前 30 名对中游 500 / 500 / 3,970；中游之间 300 / 300 / 3,723；低分 Bot 对局 100 / 100 / 812；合计约 2,000 / 1,574。四类非己方对局全部达到目标，缺口来自自己的公开对局只有 74 局。
- 抽样参数：`seed=20261225`，强选择合并（前 30 互打 + 前 30 对中游）的单个 Bot 占比上限 10%，单日上限 20%。选中的对局若在布阵阶段弃权（`bad_layout`、`no_turns`），会从候选池补选（`topup_valid.py`，`seed=20261227`；`selection.json` 记录 `replacements` 和 `topup_rejections`），最终 600/500/300/100 均通过采集初筛；自己的 1 局弃权对局保留并标记。

### 多样性与验证

- 强 Bot 选择（前 30 互打 600 + 前 30 对中游 500，共 1,100 局）：30/30 个前 30 Bot 全部出现（20–110 次），共 110 个不同 Bot/作者、19 个比赛日、5 类语言/标准（`.cpp17` 1491、`.cpp17a` 427、`.cpp` 124、`.py36` 92、`.cpp11` 66）；前 30 对中游的 500 局含 103 个不同 Bot/作者，单个占比最高 9.8%。
- 单个 Bot 占比：强选择合并上限为 10%（最多 110/1,100 = 10.0%）；整个数据集最高 110/1,574 = 7.0%。单独看“前 30 互打”桶内最高占比为 110/600 = 18.3%，受高活跃强 Bot 的供给集中限制。
- 布阵：强选择共出现 344 种 `(红方布阵, 蓝方布阵)` 组合（红方 91 种、蓝方 77 种），最常见组合占 6.45%，红蓝同阵占 8.2%。中游之间 300 局有 210 种组合；低分 100 局有 64 种组合。
- 算法代理特征：强选择 110 个 Bot 中 55 个固定布阵、55 个多布阵；单步中位响应时间分布为 <100 ms 10 个、100–500 ms 18 个、500–2,000 ms 78 个、≥2,000 ms 2 个、未知 2 个。Botzone 上多数强 Bot 不公开源码或算法说明，算法多样性主要以全部 30 个作者、语言、版本/日期、布阵和响应时间行为体现。
- 中游之间 300 局：140 个不同 Bot/作者、20 个比赛日；低分 100 局：110 个不同 Bot/作者、18 个比赛日，构成为低分+低分 11、低分+中游 48、低分+前 30 17、低分+其他 24。

### 文件与字段

- `dataset/games.jsonl`（1,574 行，7.6 MB，25,572 步）：每行一局，含 `bucket`、`players`（账号、Bot、版本、比分、快照排名/分数/作者/语言/算法族/分层）、`layouts`（红/蓝布阵）、`turns`（棋盘、骰点、行动方、走子 `[x0,y0,x1,y1]`、`verdict`、`time_ms`）、`result`、`own_slot`、`valid`、`issues` 和 `raw_log_gz`。
- `dataset/summary.json`：计数、占比、布阵、行为和覆盖统计。
- `matches/raw_logs/<mid>.json.gz`：1,574 份原始裁判日志（2.3 MB）；`matches/parsed.jsonl` 为解析缓存。
- `selection/selection.json`、`selection/ids.txt`：抽样与补选记录；`index/rows.jsonl`：全站列表索引 35,176 行；`ranklist/ranklist.json` 与 `ranklist/pages/`：2026-12-25 榜单快照（294 个 Bot）。
- 复现主流程（在项目根目录用带 `requests` 的 einstein-ai 环境执行）：`scan_matchlist.py` 按 `startid` 向前翻页并可用十六进制时间戳跳转；`merge_matchlist.py` 合并分片并按 `mid` 去重；`select_matches.py` 生成 `selection.json` 与 `ids.txt`；`fetch_matches.py` 并行抓取 `/match/<id>` 并解析 `_rawLogJSON`；`build_dataset.py` 校验并生成 `games.jsonl` 与 `summary.json`；`topup_valid.py` 负责弃权局补选。

### 限制

- 官方月度数据包 `https://extra.botzone.org.cn/matchpacks/<游戏>-<年>-<月>.zip` 当前返回 502，数据改从公开的 `/globalmatchlist?game=6a6adcae27e7bf01db0957a6` 和 `/match/<id>` 页面抓取；单局页面内嵌 `_rawLogJSON` 和 `playerNames`，无需登录。
- 全站列表扫描范围为 2026-12-04 23:45 至 2026-12-25 15:47（12-10～12-11 有少量未扫空档，不影响配额与多样性），入选对局覆盖 20 个比赛日。
- 分层使用当前榜单快照，不追溯对局发生时的历史排名；`EinsteinVT50` 的 74 局是 2026-12-25 15:47 前的公开对局，之后的新对局不在本批数据中。

## Botzone 实战复盘与符号推理（2026-12-25）

**复盘时先判断这一步损失了多少胜率，再看它是否影响整局结果。** 本次既找到了单步损失超过 26 个百分点的实战错误，也找到了看似不佳、输棋后仍能证明是最优的走法。两类案例都值得保留。下文手数按红蓝双方合计，从 1 开始。坐标为从 0 开始的（行，列）。

### 数据复核与样本偏差

从 1,574 份裁判日志重新解析。15 局有一方用字符串返回 JSON，原解析器只接收字典，补回了 121 手。排除 1 局布阵异常、6 局超时、1 局运行错误、3 局非法走子。逐手核对初始布阵、行动方、骰点、合法走法、棋盘转移和终局，得到 **1,563 局、25,646 手**。其中己方 71 局、前 30 互弈 600 局、前 30 对中游 499 局、中游互弈 297 局、含低分 Bot 96 局。

己方扣除布阵弃权和两次对手超时后为 **38 胜 33 负**，先手 56 局、后手 15 局。对前 30 为 4 胜 8 负，其中 9 局对同一个 Bot。对低分组 22 胜 16 负，全部来自 `SinEtein` 的不同版本。对未上榜 Bot 12 胜 9 负，没有对中游的正常局。这个总胜率受对手和先后手分布影响，难以据此估计与强 Bot 的差距。

### 估值、布阵与搜索预算

- **估值对称性。** 主对角线转置、红方编号反转、蓝方编号反转可独立组合成八种表示。编号反转为 $i\mapsto 7-i$。公平骰下，掷骰前的最优胜率应保持不变。若已掷骰，反转行动方编号时也要反转骰点，转置棋盘时要转置走法坐标。600 局前 30 互弈的 9,648 手中，单独转置使 V5 的预测平均绝对变化 7.06 个百分点，2,483 手超过 10 个百分点。[最大分歧局面](https://botzone.org.cn/match/6b2caa0ec913f80c35bcdb88)第 11 手掷骰前的红胜率从 79.30% 变为 30.83%。
- **八种预测取均值。** 以行动方实战胜负为标签，每手等权的 Brier 分数（胜率预测的均方误差，越低越好）在前 30 互弈中从 0.23661 降至 0.23049，全部局面从 0.23517 降至 0.23063。按整局等权，前 30 互弈的误差变化为 −0.00551，近似 95% 区间为 [−0.00852, −0.00250]。重复对手和开局仍有相关性。预测改善能否抵消八次推理的搜索开销，尚未通过同预算对弈验证。
- **布阵。** 两个强组中前 30 出场 1,699 次，`125634`、`652143`、`164235`、`613542` 共 1,175 次，涉及 23 个 Bot。这四种阵型可通过转置或编号反转互换。单独转置一方时，对阵组合未必等价。另做 800 对本地实验，双方均用 V5 50 ms，对手阵型按采集时前 30 的相应颜色出场频率抽取。每对固定我方颜色、对手布阵和骰序，只将我方从 `123456` 换成 `125634`。红蓝各 400 对，从 393 胜增至 405 胜，差值 +1.50 个百分点，配对近似 95% 区间为 [−3.11, +6.11] 个百分点。暂时保留原阵。
- **主动吃己子。** 前 6 手中同时存在自吃和不自吃走法时，前 30 在两个强组中自吃 1,675/2,135，己方 48/98。改用同一批 147 个强强互弈局面比较，实战自吃 113 次，V5 在两个时限下分别自吃 103 次。局面分布会影响频率，暂不增加固定自吃奖励。

去掉只有一种走法或能立即取胜的局面，共复盘 2,340 手。己方取全部 540 手，前 30 互弈取 1,080 手，中游互弈和低分 Bot 各取 360 手。后三组均在三个阶段等量抽样。下表比较 V5 在同一棋盘、同一骰点下与前 30 实战走法的一致率。

| 阶段 | 50 ms 同着 | 500 ms 同着 | 完成深度中位数 |
| --- | ---: | ---: | ---: |
| 第 1–6 手 | 222/360 | 248/360 | 4 → 5 |
| 第 7–12 手 | 279/360 | 290/360 | 5 → 6 |
| 第 13 手起 | 296/360 | 313/360 | 7 → 10 |
| 合计 | 797/1,080 | 851/1,080 | 5 → 6 |

加时后 87 手从分歧变为同着，33 手从同着变为分歧。另有 180 手两个时限都选了相同走法，却与实战不同，适合挑作复盘题。本地 50 ms 复现了己方线上 518/540 手，后续统计分开记录实战和本地重搜。

### 用胜率上下界检验直觉

对公平骰、双方最优走法，记 $V(s)$ 为状态 $s$ 下待行动方掷骰前的胜率，$A(s,d)$ 为骰点 $d$ 下的合法走法，$T(s,a)$ 为执行 $a$ 后轮到对手的状态。若本手获胜，后继状态对手胜率为 0。由于每手都减少棋子到目标角的总曼哈顿距离，可以递推至终局。

$$
V(s)=\frac{1}{6}\sum_{d=1}^{6}\max_{a\in A(s,d)}\left[1-V(T(s,a))\right].
$$

离线求解器只用棋规与概率。终局使用精确结果，搜索截止时仍未解决的叶子保留区间 $[0,1]$。若后继胜率为 $[L,U]$，当前走法的胜率为 $[1-U,1-L]$。针对每个骰点分别对走法下界、上界取最大值，再对六个骰点等权平均。

已知实战骰点，设走法 $a$ 的区间为 $[l_a,u_a]$，实战走法为 $m$。它相对最优走法的胜率损失满足

$$
\max\left(0,\max_{a\ne m}l_a-u_m\right)
\leq \Delta(m) \leq
\max\left(0,\max_{a\ne m}u_a-l_m\right).
$$

损失下界大于零即可证明有更好的走法。上界为零即可证明实战最优（含并列）。其余标为未知。若求得精确值，实际骰点下的最优胜率减去 $V(s)$ 就是本手骰运收益，最优胜率减去实战走法胜率就是决策损失。

批量求解在每个候选走法后最多再搜 12 手，每轮最多展开 15 万个未命中缓存的非叶节点，保留最后完整一轮。己方 540 手中，**83 手可证最优，4 手可证有误，453 手未知**。前 6 手的 213 个决策全部未知，不能将 4/540 当成真实失误率。

在同一批前 30 互弈、第 13 手起的 360 个局面上，用相同的胜率界比较三种选择。最后一列是已证错误的子集。

| 走法来源 | 可证最优 | 可证有误 | 未知 | 已证损失超过 5 个百分点 |
| --- | ---: | ---: | ---: | ---: |
| 前 30 实战 | 287 | 3 | 70 | 0 |
| 本地 V5 50 ms | 279 | 13 | 68 | 3 |
| 本地 V5 500 ms | 289 | 1 | 70 | 0 |

实战与 50 ms 搜索有 64 手不同，其中至少 28 手双方都可证最优。**走法分歧可能来自并列最优，接近的总胜率也可能掩盖少数代价很大的错误。** 这批数据支持进一步研究残局搜索，尚不能估计全局棋力上限。

### 复盘案例

**可以证明的失误。** [对 SinEtein，执蓝](https://botzone.org.cn/match/6b2019407645315f669a2b4f)。第 14 手掷出 5，蓝方仅剩 1、2 号，必须走 2 号。重点局面将每轮节点上限提高至 500 万，并用基于 `game.cpp` 的独立递推复核。三个重点局面的 12 个候选走法上下界全部一致。

| 手数 | 实战和本地 50 ms | 本地 500 ms | 可证最优 | 实战损失 |
| --- | --- | --- | --- | ---: |
| 14 | (4,3) → (4,2)，32.435%–32.449% | (4,3) → (3,2)，52.42% | (4,3) → (3,3)，59.07% | 约 26.63 个百分点 |
| 16 | (4,2) → (3,2)，38.24% | (4,2) → (3,1)，47.81% | (4,2) → (3,1)，47.81% | 约 9.57 个百分点 |

第 14 手加时后仍有更好的走法。第 16 手实战直接吃掉红 6，蓝方斜走保留红 6 反而更好。两手损失分别以各自局面为条件，不能相加当作整局改进幅度。

**输棋仍走对。** [对天天开心，执红](https://botzone.org.cn/match/6b2e14efc913f80c35be9cd2)。第 17 手只剩红 1，从 (3,2) 走到 (3,3) 或 (4,3) 的理论胜率均为 $1/3$，走到 (4,2) 为 $5/36$。实战走到 (3,3)，蓝方掷出 2 后到角获胜。红方此手决策损失为零，复盘应向前追溯。

### 后续实验与本地产物

1. **先量化可解范围。** 按存活子数、距目标角距离和计算预算，分别统计可证最优比例、可证错误比例、未知比例及损失区间。保留并列最优和大损失案例作回归测试。对未决局面比较更深搜索和共用后续骰序的重复续弈，单列估计结果。
2. **研究错误机制。** 区分搜索深度、价值估计、竞速和吃子后的激活概率。仅剩 1、2 号时，2 号在下一手可走的概率为 $5/6$。若激活概率保持不变且没有阻挡，三次己方回合至少激活两次的概率为 $25/27$。可用这类简化模型提出候选规则，再用精确残局验证。
3. **分离搜索和估值收益。** 固定 V5 做 50 ms 与 500 ms 换色配对赛，再固定网络容量和训练预算比较对称增强、对称蒸馏与原训练方案。优先离线使用八种预测均值。若引入实战训练数据，先按整局划分再增强，检查对称局面泄漏，另留新对局做最终验证。

本次没有更改提交策略或权重。以下文件位于 Git 忽略的 `build/botzone-phase1/analysis-v1/`，仅本地保留。

- [分析报告与复现命令](../build/botzone-phase1/analysis-v1/report.md)、[清洗棋谱](../build/botzone-phase1/analysis-v1/clean.jsonl)、[清洗明细](../build/botzone-phase1/analysis-v1/audit.csv)、[限时选步](../build/botzone-phase1/analysis-v1/choices.csv)。
- [上下界求解器](../build/botzone-phase1/analysis-v1/proof/bounds.cpp)、[批量判定](../build/botzone-phase1/analysis-v1/proof/review.csv)、[重点案例](../build/botzone-phase1/analysis-v1/proof/cases.csv)、[独立复核](../build/botzone-phase1/analysis-v1/proof/verify.cpp)。批量表中损失按 0–1 记录，重点案例表按百分点记录。

## Git 分支

- `main` 保持可编译、可运行，随时可以用于演示。改注释、修文档和经过验证的小修可以直接提交到 `main`。
- 需要分几步实现和测试的功能，从 `main` 开短期功能分支，例如 `feature/botzone`。一个分支围绕一个目标，可以按逻辑拆成多次可验证的提交。
- 需要比较效果后再决定是否采用的方案，放到实验分支，例如 `experiment/self-play`。根据测试结果决定是否合并。平时优先一次推进一个功能分支。

工作区干净时，从 `main` 创建功能分支。

```powershell
git switch main
git switch -c feature/botzone
```

功能完成后，先编译并运行相关用例，确认改动已提交，再合回 `main`。合并成功后可以删除已合并的功能分支。

```powershell
git switch main
git merge --ff-only feature/botzone
git branch -d feature/botzone
```

## 每轮协作

- 一轮围绕一个能演示的目标展开，把改动控制在相关文件中。规则有歧义时，先对照课程要求，并说明本次采用的解释。
- 实现后由 AI 编译并运行，检查本轮的正常用例，以及与本次改动直接相关的边界用例。涉及随机性时，可以用固定输入或固定种子复现关键情形。
- 汇报时简要说明改了什么、从哪里开始读代码、运行验证了什么。若用了我可能不熟悉的 C++ 写法，结合实际代码说明它的用途。
- 每个里程碑收尾时，能沿着代码讲清输入如何变成一次合法走棋、哪些数据被更新，以及对应规则是在哪一步检查的。

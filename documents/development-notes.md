# Einstein Chess 项目开发注意事项

本项目是《计算概论》课程的大作业。开发采用 vibe coding，由 AI 编写和修改代码，我通过阅读、运行和复盘参与。如果一段代码只能靠逐行讲解才能看懂，先把实现写得更直接。作业的功能、运行环境和提交要求以 [课程要求](requirements.pdf) 为准。

## 代码写法

- 使用 C++，可以用 STL。优先选常见的数组、`std::vector`、`std::string`、`struct`、普通函数和循环。例如，棋盘尺寸固定时，二维数组就能直接表达行和列。
- 优先让代码顺着游戏流程读下来。用清楚的英文命名，如 `rollDie`、`getLegalMoves`、`currentPlayer`。条件、计算和状态更新较多时，分成容易检查的几步。
- 在一段逻辑有明确职责，或同一条规则确实需要复用时，再提取函数。保持 `main` 的回合流程容易追踪，棋盘更新和合法走法判断集中在游戏规则代码中。
- 用熟悉的语法表达逻辑。自定义模板、复杂的继承层次和难读的链式调用会增加阅读成本，常规功能优先用普通函数和简单的数据结构实现。
- 文件名、目录名和代码注释使用英文。README、开发大纲、规则说明等文档的正文使用中文，代码标识符和命令保留原样。

### 注释

- 每个函数的注释以一句简短的英文开头，概括函数的整体功能。公开函数也在头文件的声明处说明调用约定，方便调用时查阅。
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
| `botzone.cpp` | Botzone 独立入口，读取裁判请求并输出 JSON 应答 |
| `console.h`、`console.cpp` | 棋盘与走法显示、终端输入校验 |
| `game.h`、`game.cpp` | 棋盘与走法的数据定义、游戏规则和状态更新 |
| `ai.h`、`ai.cpp` | 加入独立电脑策略时存放选步逻辑 |
| `local_game.h`、`local_game.cpp` | 本地对局状态、创建新局、掷骰、走棋和悔棋 |
| `save.h`、`save.cpp` | 本地对局的纯文本存盘和读盘 |
| `build.ps1` | 编译脚本，默认生成 `build/Einstein-chess.exe`，加 `-Gui` 生成 `build/gui/Einstein-chess.exe` |
| `README.md` | 暂时留空，开发说明记在本文档中 |
| `guideline.md`、`rules.md` | 中文进度大纲和棋局规则，各自按需维护 |
| `tests/` | 需要保存可重复运行的测试时再建立 |
| `build/` | 需要集中存放可执行文件等编译产物时使用 |

## 本地编译与运行

在项目根目录的 PowerShell 中执行以下命令。`build.ps1` 默认调用 `g++` 编译终端版 `build/Einstein-chess.exe`。

```powershell
.\build.ps1
.\build\Einstein-chess.exe
```

掷骰后，在选择走法时输入 `H` 或 `hint` 可查看下一步建议。程序从当前合法走法中等概率抽取一步，显示编号、棋子和起止坐标。留在同一选步界面时，重复请求会显示同一条建议。输入建议的编号即可采纳，也可以选其他编号。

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

程序读取首行为 `EinsteinChessReplay1` 的存档。文件记录起始棋盘、当前随机数引擎状态，以及每步的骰点和走法。玩家落子的记录还包含悔棋用的随机数状态。读档时根据走法重建各步棋盘。

### 编译时为什么要换一个 PATH

终端激活 Conda 后，提示符前会多出 `(base)`，此时 Conda 把 `anaconda3\Library\mingw-w64\bin` 排到 `PATH` 最前面。该目录里的 `libstdc++-6.dll` 和 `libwinpthread-1.dll` 与 MSYS2 的版本不兼容，编译器的子工具加载后直接退出，症状是退出码为 1 却没有任何报错。因此脚本编译时只用「编译器自己的 `bin` 加系统目录」组成 `PATH`，编译结束再还原；检测到这类冲突目录时会打印一行警告。

不用脚本时可以自己调整 `PATH`，或者先退出 Conda 环境：

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;$env:PATH"
g++ -std=c++17 -Wall -Wextra -Wpedantic -static main.cpp console.cpp local_game.cpp game.cpp ai.cpp save.cpp -o build/Einstein-chess.exe
```

测试时可用 `.\build\Einstein-chess.exe --seed 42` 指定对局种子。省略 `--seed` 时，程序通过 `std::random_device` 取得对局种子。提示引擎默认使用同一个初始种子，也可用 `.\build\Einstein-chess.exe --seed 42 --hint-seed 7` 单独指定。两个种子均可取 0 到 4294967295，参数顺序不限。

对局和提示各自维护引擎状态。固定对局种子、阵营、布阵和走法可以复现电脑布阵、骰点和电脑走法。再固定提示种子和提示请求顺序，可以复现建议。提示引擎在每次启动时初始化，并在本次运行中持续使用。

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

脚本静态链接 raylib，并把 `glfw3.dll` 复制到 `build/gui/`。移动图形版时，让 `Einstein-chess.exe` 和 `glfw3.dll` 保持在同一目录。

- 从 `New game` 进入选色界面。左键依次点击本方两枚棋子交换位置，再点击 `Start game` 开始。电脑随机布阵，红方始终先手。
- 轮到玩家时点击 `Roll dice`。棋盘用边框标出可走的棋子，选中棋子后再用浅绿色填充合法目标格。点击目标格走子，电脑自动应手。右侧显示当前行动方和掷骰结果。
- 点击 `Main menu` 可返回菜单，再选 `Continue` 恢复当前棋局。续局保留已经掷过的骰点，重新选择要移动的棋子。终局后可用 `View result` 回看最后的棋盘。按 `Esc` 或点击窗口关闭按钮退出程序。

#### 图形版多存档

- 从主菜单选 `Save files`，或在对局中及终局后点击 `Save game`。存档按保存时间从新到旧排列，可用 `Prev` 和 `Next` 翻页。点击存档行可预览棋盘、玩家阵营，以及行动方与骰点或终局胜方。
- `Save new` 把当前棋局存到第一个空闲编号。`Overwrite` 和 `Delete` 对选中的存档生效，需要再次点击 `Confirm`。点击 `Cancel` 可保留原文件。
- `Load` 载入未结束的棋局，恢复已掷点数和对局历史。已结束的存档可用 `View result` 查看最后的棋盘，返回后仍可继续原来暂停的对局。读档失败时可返回列表继续选择，当前棋局仍保留。
- 从项目根目录启动时，图形版和终端版共用 `save/` 中的 `EinsteinChessReplay1` 存档。读档得到的来源档在列表中标为 `source`，进入列表时会优先选中。另存一份后，原来源档仍是默认选择。

### 本地对局接口

- `createLocalGame` 接收玩家阵营、布阵顺序和随机引擎状态，随机排列电脑棋子，并创建红方先手的对局。
- `rollLocalDie` 保存本回合骰点。重复调用会返回同一点数，已有骰点时可以用 `getLegalMoves(game.state, game.die)` 查询合法走法。
- `playPlayerMove` 执行一条合法走法。`playComputerTurn` 执行一个电脑回合，已有骰点时沿用，否则先掷骰。每步记录走子前的棋盘和骰点，并清空骰点。若对局继续则换手，若分出胜负则保留胜方为当前行动方，供界面用 `hasWon(game.state)` 判断终局。
- `undoLocalMove` 回到上一次玩家走子前，恢复棋盘、骰点和该时刻的随机引擎状态，并移除从那一步开始的历史记录。

本地对局操作由调用方按次触发。终端版读取命令并显示结果，图形版根据按钮和棋格点击推进对局。轮到电脑时，图形界面短暂停留在玩家落子后的棋盘，再执行电脑回合。

### 单独编译 Botzone 入口

Botzone 入口使用平台提供的 JsonCpp。首次编译时，在项目根目录执行以下 PowerShell 命令，将本地编译依赖放入 `build/`。

```powershell
New-Item -ItemType Directory -Path build\botzone-jsoncpp -Force | Out-Null
curl.exe -fL https://www.botzone.org.cn/static/JsonCPP_modified2.zip -o build\botzone-jsoncpp.zip
tar.exe -xf build\botzone-jsoncpp.zip -C build\botzone-jsoncpp
```

使用与本地程序相同的 g++ 环境，将 Botzone 入口与棋规、选步模块一起编译，再向它传入一条布阵请求。

```powershell
g++ -std=c++17 -Wall -Wextra -Wpedantic -static -isystem build/botzone-jsoncpp botzone.cpp game.cpp ai.cpp -o build/Botzone.exe
'{"requests":[{"phase":"layout","color":0,"region":[[0,0],[0,1],[0,2],[1,0],[1,1],[2,0]]}],"responses":[]}' | .\build\Botzone.exe
```

标准输出应只有一行 `{"response":{"layout":[1,2,3,4,5,6]}}`。依赖的用法见 [Botzone JsonCpp 文档](https://wiki.botzone.org.cn/index.php?title=JSONCPP)。

### 生成 Botzone 提交源码

在项目根目录运行 `.\package-botzone.ps1`，生成 `build/Botzone-submission.cpp`。它包含平台入口、棋规和随机选步，保留平台提供的 `jsoncpp/json.h` 引用。修改源码后重新生成提交文件。

在「我的 Bot」中为 EinStein 创建版本，选择 C++17 并提交 `Botzone-submission.cpp`。编译通过后，在 EinStein 游戏桌中分别测试执红和执蓝。回放时切换到调试模式，核对双方布阵和走子应答。随机选步可能与本地结果不同，验收时检查平台接受的走法是否合法。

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

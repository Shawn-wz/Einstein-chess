# 爱因斯坦棋（Einstein Chess）

《计算概论（A）》课程大作业，使用 C++17 实现。可以在 **终端版**或基于 **raylib 的图形版**中与电脑对弈，也可以生成提交到 Botzone 的单文件 Bot。

## 快速开始

从项目根目录打开 **Windows PowerShell** 运行下文的编译命令。终端版需要支持 C++17 的 `g++`，建议使用 MSYS2 UCRT64。编译脚本会从 `PATH` 和常见安装目录查找编译器。

### 终端版

```powershell
.\build.ps1
.\build\Einstein-chess.exe
```

选 `New game` 后选择阵营，按提示输入 1 到 6 的布阵顺序。轮到你时按回车掷骰，再输入合法走法的编号。掷骰后可输入 `H` 查看提示，输入 `U` 悔棋，输入 `M` 返回主菜单。复现对局时可以用 `.\build\Einstein-chess.exe --seed 42` 固定随机种子。

### 图形版

图形版使用 MSYS2 UCRT64 的 `g++` 和 raylib。首次配置时，在 **MSYS2 UCRT64 终端**安装依赖。

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-raylib
```

回到项目根目录的 **PowerShell** 编译并启动。

```powershell
.\build.ps1 -Gui
.\build\gui\Einstein-chess.exe
```

图形版默认使用英语。点击主菜单右上角的 English 或中文选择语言，也可在任意页面按 F2 切换，当前对局保持不变。语言、声音开关和上次的难度设置保存在 `save/gui-settings.txt`。

图形版默认显示 3D 水晶棋子和石质棋盘。按住鼠标左键拖动旋转，滚轮缩放，按 V 切换俯视，R 复位，F11 切换无边框全屏。旋转只改变视角，棋盘边缘的坐标随棋盘转动。主菜单右上角的喇叭按钮或任意页面的 M 键开关音效，F1（或 Shift+/ 即 ?）打开「玩法与操作」页，内含规则图示和全部快捷键。

进入「新对局」后选择阵营和难度，点击两枚己方棋子交换位置，或随机布阵。空格掷骰，H 查看提示，Ctrl+Z 悔棋。点击「走法分析」或按 A 查看候选胜率、必胜和危险走法，按 1 至 6 预览对应候选；三枚棋子以内的残局给出精确胜率。掷骰、落子、吃子和胜负都有音效。对局结束后可在终局页点「再来一局」，沿用本局阵营、布阵和电脑难度直接开始新对局。对局有未保存进度时，关闭窗口、退出、开始新对局或再来一局都会先询问是否保存。构建脚本将 GLFW 和当前基线权重（`value-student-a2-64.txt`）复制到可执行文件旁。

图形版提供入门、简单、普通、困难、大师及自定义难度。自定义可选择手工评估或当前 64×32 价值网络、最大深度和时间上限。普通难度沿用三步搜索。

从对局或存档进入复盘，拖动时间轴、点击棋谱或用方向键逐手查看；评价曲线以红方胜率为纵轴，悬停显示该手胜率并点击跳转。可切换实战与推荐走法、调整播放速度，或从某一手开始独立试走。复盘起始页汇总双方的运气和决策损失（胜率百分点）。详见[图形版操作与评分说明](documents/development-notes.md#存档和复盘)。

两版均支持提示、悔棋、创建与覆盖存档、读档、删除和复盘。从同一个工作目录启动时，两版共用该目录下的 `save/` 存档。

## 游戏规则

棋盘为 5 × 5，红蓝双方各有 6 枚棋子。玩家可选红方或蓝方并自行布阵，电脑随机布阵，红方先手。

每回合掷骰决定可走的棋子。同号棋子存活时只能走它，否则分别在低于和高于骰点的编号中找最接近的存活棋子。两侧都有候选时任选其一。棋子可以向目标角横走、竖走或斜走一格，落子时会吃掉目标格上的棋子，己方棋子也可以被吃。任一棋子到达目标角，或吃光对方棋子，即获胜。见 [完整规则](documents/rules.md)。

## Botzone 提交

```powershell
.\package-botzone.ps1
```

脚本生成单文件提交源码 `build/botzone.cpp`。在 Botzone 的 **EinStein** 项目中选择 C++17，提交该文件。Bot 使用固定布阵 `125634` 和当前基线价值权重（`models/value-student-a2-64.txt`）下的 50 ms 限时价值搜索（`value-time50`），JSON 接口使用平台提供的 JsonCpp。见 [本地编译与调试说明](documents/development-notes.md#单独编译-botzone-入口)。

脚本支持 `-Weights`、`-TimeLimitMs`、`-Layout`（默认 `125634`，须为 `1`–`6` 的排列）和 `-Output`；两份当前提交候选可分别生成：

```powershell
.\package-botzone.ps1 -Weights models\value-student-a2-64.txt -TimeLimitMs 50 -Layout 125634 -Output build\botzone-64x32-50ms.cpp
.\package-botzone.ps1 -Weights models\value-student-a2-128.txt -TimeLimitMs 990 -Layout 125634 -Output build\botzone-128x64-990ms.cpp
```

50 ms 的 64×32 学生是当前确认基线；990 ms 的 128×64 学生已通过独立 1,000 对确认（对 V5 52.35%，95% 区间 50.65%–54.05%），并在 200 对小规模直接对打中对当前 64×32 50 ms 为 54.00%（95% 区间 50.25%–57.75%，初步正向，仍属小规模筛选），是否切换 990 ms 档位待定。两个单文件已生成并上传，线上对局日志尚待核对。

## AI 与自动对弈

当前 50 ms 提交配置是 64×32 蒸馏学生权重加原 MoveOnly 限时搜索，固定布阵 `125634`。终端版默认电脑和图形版普通难度使用 `search3`；图形版大师难度使用 64×32 价值网络 50 ms 限时搜索，提示、走法分析与复盘使用同一 64×32 价值网络固定 3 层，双方合计不超过 3 枚棋子时改用精确残局表。`search3` 运行三步 **Expectiminimax**，把当前这手计为第一步，对后续可能掷出的六个骰点等权取平均。达到深度上限时，按双方存活棋子的数量和到目标角的距离评估非终局局面。V5（`models/value-distilled-v5.txt`）保留作历史对照。

```powershell
.\build.ps1 -Match
.\build\Einstein-match.exe search3 greedy 100 42
```

示例用随机种子 `42` 让 `search3` 和贪心策略交换红蓝各打 100 局，共 200 局。工具输出两种阵营分配下的胜率和选步耗时，也能加载文本权重评测策略模型和价值模型；加 `--log-games` 可写出逐局记录。现有算法的完整循环赛见[实验记录 6.7 节](documents/experiment-results.md#67-现有算法循环赛)，截至 2026-12-26 的全部研究结论见 [AI 研究总结](documents/ai-research-summary.md)，路线与各轮记录见[双线实验方案](documents/ai-parallel-plan.md)。

## 代码与文档

| 路径 | 用途 |
| --- | --- |
| [`game.cpp`](game.cpp)、[`ai.cpp`](ai.cpp) | 棋规、合法走法、胜负判定和搜索 |
| [`local_game.cpp`](local_game.cpp)、[`save.cpp`](save.cpp) | 本地对局状态、悔棋和存档 |
| [`main.cpp`](main.cpp)、[`gui_main.cpp`](gui_main.cpp)、[`botzone.cpp`](botzone.cpp) | 终端版、图形版和 Botzone 入口 |
| [`gui_crystal.cpp`](gui_crystal.cpp)、[`demo/materials.js`](demo/materials.js) | 原生 3D 棋盘、相机、鼠标点选和与网页演示共用的着色器 |
| [`training/`](training/)、[`models/`](models/) | 样本导出与训练工具、模型权重 |
| [AI 研究总结](documents/ai-research-summary.md)、[双线实验方案](documents/ai-parallel-plan.md) | 截至 2026-12-26 的研究结论与路线 |
| [实验记录](documents/experiment-results.md)及各轮实验文档 | 对局评测设置、复现命令和逐轮结果 |
| [开发注意事项](documents/development-notes.md) | 构建配置、详细操作和 AI 工具命令 |
| [开发计划](documents/guideline.md) | 课程项目的功能目标和开发里程碑 |

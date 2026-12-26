# A 线第二轮　八视角蒸馏与限时对局

**64×32 学生在独立的 1,000 对开局中对 V5 胜率为 52.40%，95% 区间为 50.60%–54.20%。** 固定五层时，精确残局的平均决策损失从 1.086 降至 0.418 个百分点。同为 50 ms 时，两者在这批残局都很少出错，学生没有领先。

沿用[第一轮](value-net-round1.md)的 256×128 增强网作为离线教师，冻结 `value-search.cpp`。学生在对弈时对每个待估值的叶局面只用原始方向预测。所有表中的决策损失均以胜率百分点计。

## 数据与对照

用 V5 三层 MoveOnly 生成 12,000 局。每方独立以一半概率随机布阵，另一半从 125634、652143、164235、613542 等概率抽取，蓝方转到自身视角。第 0–499 局留作测试，500–999 局留作验证，其余用于训练。先隔离整局，再排除与旧五层数据和先前留出集等价的局面。掷骰前的规范键统一行动方视角，允许转置和双方独立编号反转。训练集也排除留出局中所有未走的非终局后继。

训练集含 200,000 个不同规范键，来自 10,999 局。10 万条取自轨迹，6 万条取自其他合法后继，4 万条取自分歧候选。若同一根的八个视角给出不同首选，至少一次被选中且实战未走的后继进入分歧池。有立即获胜手的根不参与分歧判定。每个标签取八次掷骰前胜率的算术平均，后继按对手视角编码。每条记录保留局号、手数、骰点和来源。后继的手数为根手数加一，骰点和走法属于根，均不输入网络。

从各分层按比例截取嵌套的 2,000 和 20,000 条。另用 v1 五层搜索给相同的 2,000 条小样本打标，六进程约 25 秒。第 1–6 手、第 7–12 手、第 13 手起分别有 541、863、596 条，单条平均耗时分别为 193.0、30.3、3.0 ms。20 万条采用大网直接蒸馏，仅小样本有两套训练标签。

各组用种子 68011、68012、68013 独立初始化，批次种子固定 68003，随机对称增强，Adam 学习率 0.0005，每批有放回抽 256 条，更新 20,000 次。每 500 次按 1,000 条自然轨迹验证样本与 v1 五层胜率间的 MSE 选模。下表取三个种子的均值。精确 MSE 对 3,076 个后继等权，决策损失对 875 个根等权，视角极差为自然样本上八个预测最大值与最小值之差的平均。

| 训练标签 | 数据量 | 学生 | 验证 MSE | 精确 MSE | 一步损失 | 视角极差 |
| --- | ---: | --- | ---: | ---: | ---: | ---: |
| v1 五层 | 2,000 | 32×16 | 0.024522 | 0.064907 | 4.488 | 0.1094 |
| 八视角 | 2,000 | 32×16 | 0.019378 | 0.055152 | 3.368 | 0.0786 |
| 八视角 | 20,000 | 32×16 | 0.016227 | 0.047005 | 3.027 | 0.0741 |
| 八视角 | 200,000 | 32×16 | 0.016349 | 0.048014 | 3.263 | 0.0754 |
| 八视角 | 200,000 | 64×32 | 0.013569 | 0.035750 | 2.598 | 0.0615 |

同一批 2,000 条上，八视角软标签训练的小网更好。固定总更新次数，32×16 从 2 万到 20 万没有继续改善。20 万条下，32×16 的验证 MSE 跨种子为 0.01420–0.01906，64×32 收窄到 0.01356–0.01358。每种宽度只让 20 万组中验证 MSE 最低的权重进入测试，均为 68011。

## 独立测试

自然集从 430 局抽取 1,000 手，三个阶段各 377、355、268 手。另选总曼哈顿距离至多 26、有至少两个候选且无立即获胜手的 933 个根，交给 B 线第一轮求解器逐手证明。923 手的全部候选精确，来自 275 局，共 3,247 个后继。用 1 减去根走法胜率得到后继行动方掷骰前胜率。仅用这 923 手比较决策，允许并列最优。

| 权重 | 自然 MSE | 精确 MSE | 一步损失 | 三层损失 | 五层损失 | 五层损失超过 5 的手数 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| V5 | 0.021244 | 0.075699 | 4.372 | 2.641 | 1.086 | 57 |
| 32×16 学生 | 0.015222 | 0.049066 | 3.262 | 1.560 | 0.576 | 30 |
| 64×32 学生 | 0.012949 | 0.043424 | 2.554 | 1.532 | 0.418 | 25 |
| 教师单视角 | 0.012335 | 0.038274 | 2.635 | — | — | — |
| 教师八视角 | 0.011043 | 0.035667 | 2.194 | — | — | — |

64×32 对 v1 的分阶段测试 MSE 为 0.00560、0.01287、0.02340，V5 分别为 0.00500、0.01613、0.05088。改善集中在中后盘。教师八视角比单视角少损失 0.441 个百分点，64×32 仍落后八视角 0.360 个百分点。学生和 V5 的 Python 一步损失均与 C++ FullScores 一层结果吻合。

同一批 923 手改用 50 ms MoveOnly，三款权重各用一个进程并发评测。V5、32×16、64×32 完成深度中位数分别为 15、15、13，次优手数为 3、3、5，平均损失为 0.00500、0.00247、0.00755 个百分点，均无损失超过 5 个百分点的走法。这批小距离残局不能解释全局胜率差。

## 50 ms 换色对局

使用原版 MoveOnly，每对两局复用随机布阵与骰序，交换网络颜色。每批 25 对，最多八批并发。核对逐局颜色、手数和公共骰序前缀，以整对为单位有放回重采样 10,000 次计算 95% 区间。初筛同用种子 68101–68108，选胜率较高的 64×32，冻结后使用独立种子 68201–68240。

| 阶段 | 学生 | 双负 / 各胜一局 / 双胜 | 胜局 | 胜率 | 95% 区间 |
| --- | --- | --- | --- | ---: | --- |
| 初筛 | 32×16 | 21 / 150 / 29 | 208/400 | 52.00% | 48.50%–55.50% |
| 初筛 | 64×32 | 22 / 135 / 43 | 221/400 | 55.25% | 51.25%–59.25% |
| 独立主比较 | 64×32 | 138 / 676 / 186 | 1,048/2,000 | **52.40%** | **50.60%–54.20%** |

主比较中，学生执红赢 576 局，执蓝赢 472 局。按第 1–6 手、第 7–12 手、第 13 手起统计，学生完成深度中位数为 4、5、7，V5 为 4、5、8。双方均无后备选步。学生 16,351 手中 13,987 手超过 50 ms，V5 为 13,912/16,303。双方 P95 均为 50.157 ms，最慢分别为 50.927 和 50.455 ms。这里的 50 ms 是搜索预算，计时覆盖完整选步调用，双方都存在小幅超时。

将 [64×32 文本权重](../models/value-student-a2-64.txt) 与 [PyTorch 检查点](../models/value-student-a2-64.pt) 保留为 A 线候选。文本权重 SHA-256 为 `6fe423519ebb8f6428f166a94f678c9633393f7028b03da3006f4a7d0deef091`。当前结论适用于原搜索、随机布阵、每手 50 ms 的本地换色对局。默认版本继续使用 V5，后续用新开局检验与 B 线的组合收益。

## 本地复现

在 A 线 worktree 根目录运行。使用[第一轮](value-net-round1.md)的教师、评测程序及旧五层数据，另需 B 线提交 `5a10e14` 的 `endgame.exe`。权重、原始对局和 CSV 放在本地 `build/a2/`。新实验请换空目录，避免混用不同采样方案的断点。下列命令按本次选定的种子复测。

```powershell
$py = 'D:\Dev\conda\envs\einstein-ai\python.exe'
& $py -B tests/value_symmetry_test.py
./build.ps1 -Match
./build.ps1 -ValueLabel
g++ -std=c++17 -O3 -static -Wall -Wextra -I. training/value_roots.cpp game.cpp ai.cpp network.cpp value.cpp value-search.cpp -o build/value-roots.exe
New-Item -ItemType Directory -Force build/a2 | Out-Null
./build/value-roots.exe models/value-distilled-v5.txt 68001 0 12000 | Set-Content -Encoding ascii build/a2/roots.txt
$teacher = 'build/widths-67901/256-sym.pt'
& $py -B training/value_pool.py build/a2 ../../build/value-distill-67701 --teacher $teacher
python -B training/distill-value.py label build/a2/holdout 5 --splits test validation
python -B training/distill-value.py label build/a2/pilot 5 --splits train
foreach ($split in 'validation','test') {
    ../exact-search/build/endgame.exe "build/a2/$split/sample.txt" "build/a2/$split/sample.csv" 12 150000 0 all
}
& $py -B training/compare_students.py build/a2 --workers 4
$all = (Get-ChildItem build/a2/students/*.pt).FullName
$best = @('build/a2/students/ensemble-32-68011.pt','build/a2/students/ensemble-64-68011.pt')
& $py -B tests/review_students.py build/a2 validation $teacher models/value-distilled-v5.pt @all
& $py -B tests/review_students.py build/a2 test $teacher models/value-distilled-v5.pt @best
$weights = @('models/value-distilled-v5.txt','build/a2/students/ensemble-32-68011.txt','build/a2/students/ensemble-64-68011.txt')
python -B tests/value_benchmark.py build/a2/test @weights
python -B tests/value_benchmark.py build/a2/test @weights --depths --ms 50
foreach ($width in 32,64) {
    python -B tests/paired_value.py "build/a2/students/ensemble-$width-68011.txt" "build/a2/screen-$width"
}
python -B tests/paired_value.py $weights[2] build/a2/confirm-64 --seed 68201 --batches 40
```

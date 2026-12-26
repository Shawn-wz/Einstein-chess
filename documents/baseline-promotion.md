# 基线晋升确认：64×32 学生

[第三轮合流实验](merge-round1.md)中只有「只换网」候选（`models/value-student-a2-64.txt`，64×32 学生 + 原 MoveOnly 搜索）通过本地随机布阵的 1,000 对替换门槛（52.55%，配对区间 50.75%–54.40%）。按[双线方案](ai-parallel-plan.md)的下一步，本轮在 **Botzone 强强对局布阵分布** 与 **固定布阵 `123456`** 两个新的独立 1,000 对集合上复核，并做 Botzone 入口打包与单步耗时检查。两项确认都超过 50% 门槛，决定把 `value-student-a2-64` 晋升为默认基线；`value-distilled-v5` 保留为历史对照和测试基线。

## 布阵日程

清洗后的 Botzone 数据（`build/botzone-phase1/analysis-v1/clean.jsonl`，1,563 局）中，前 30 名 Bot 在 `top_top`（双方都是前 30）与 `top_mid`（前 30 一方）强组共出场 1,699 次（红 872、蓝 827）。按颜色分别统计的常见布阵：

| 颜色 | 前 5 种布阵及次数 |
| --- | --- |
| 红 | `125634` 296、`164235` 105、`613542` 94、`652143` 80、`162543` 46 |
| 蓝 | `652143` 241、`125634` 149、`164235` 110、`613542` 100、`126345` 37 |

- **Botzone 布阵分布条件**：红、蓝布局各自按上述出场频次独立抽样（Python `random.Random(20261226)`），固定种子 72000–72999；每对两局复用同一对布局与骰序，交换红蓝。1,000 对实际覆盖 246 种布局对，最常见为 `(125634,652143)` 101 对、`(125634,125634)` 65 对、`(125634,164235)` 56 对。
- **固定 `123456` 条件**：双方布阵均为 `123456`，固定种子 73000–73999，同样换色配对复用骰序。消息格式中蓝方布局按 Botzone 约定反向映射到内部开局顺序（与既有 `layout.cpp` 一致）。
- 双方都使用原 MoveOnly 50 ms 搜索，候选为 `value-time50=models/value-student-a2-64.txt`，基线为 `value-time50=models/value-distilled-v5.txt`。评测工具为改造后的 [tests/merge_match.cpp](../tests/merge_match.cpp)：新增 `--schedule` 日程文件，逐手日志追加实际 `red_layout,blue_layout`；随机模式保留原逻辑并已在旧种子 68990 上与第三轮日志核对逐手走法一致。日程由 [tests/make_layout_schedule.py](../tests/make_layout_schedule.py) 生成。

## 胜率结果

| 确认条件 | 种子 | 双负 / 各胜一局 / 双胜 | 胜局 / 局数 | 执红 / 执蓝胜 | 胜率（配对 95% 区间） | \(p\) |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| 随机布阵（第三轮主比较） | 70200–71199 | 150 / 649 / 201 | 1,051 / 2,000 | 563 / 488 | 52.55%（50.75%–54.40%） | 0.0075 |
| **Botzone 强强布阵分布** | 72000–72999 | 138 / 639 / 223 | **1,085 / 2,000** | 589 / 496 | **54.25%（52.40%–56.10%）** | 8.98e-6 |
| **固定 `123456`** | 73000–73999 | 139 / 668 / 193 | **1,054 / 2,000** | 578 / 476 | **52.70%（50.90%–54.45%）** | 0.0036 |

加上 A 线第二轮的随机布阵确认（种子 68201–68240，1,048/2,000 = 52.40%，[50.60%, 54.20%]），64×32 学生已在四个独立的 1,000 对集合上取得区间下限超过 50% 的胜率。区间与 \(p\) 沿用整对 40,000 次重采样（种子 20261226）与双胜/双负精确符号检验。

## 耗时、深度与打包检查

两种新确认条件下的主比较选步统计（完成深度只统计未直接证明的搜索选步；本轮只有原版搜索，无直接证明）：

| 条件 | 一方 | 总手数 | 完成深度中位数（整体 / 1–6 / 7–12 / 13+） | 后备 | P95 ms | 最大 ms | 超 50 ms |
| --- | --- | ---: | --- | ---: | ---: | ---: | ---: |
| Botzone 布阵 | 学生 | 15,783 | 5 / 4 / 5 / 7 | 0 | 50.195 | 52.369 | 13,601 |
| Botzone 布阵 | V5 原版 | 15,698 | 5 / 5 / 6 / 8 | 0 | 50.198 | 52.278 | 13,590 |
| 固定 `123456` | 学生 | 15,684 | 5 / 4 / 5 / 7 | 0 | 50.221 | 50.522 | 13,547 |
| 固定 `123456` | V5 原版 | 15,630 | 5 / 4 / 6 / 8 | 0 | 50.220 | 50.625 | 13,546 |

- 两个条件双方后备选步均为 0，P95 在 50.195–50.221 ms；Botzone 布阵条件有一手学生选步达到 52.369 ms，其余最大不超过 50.625 ms。学生完成深度中位数仍比 V5 低一层（分阶段 4 / 5 / 7 对 5 / 6 / 8；固定 `123456` 下开局同为 4 层）。
- **Botzone 入口打包**：运行 `package-botzone.ps1` 分别嵌入学生与 V5 文本权重，生成两个独立单文件并用 MSYS2 g++ 与本地 JsonCpp 编译；两者的布阵请求均返回 `{"response":{"layout":[1,2,3,4,5,6]}}`。
- **打包入口走子检查**（[tests/check_botzone_entry.py](../tests/check_botzone_entry.py)）：从前 30 强强对局按 1–6、7–12、13 手起三段各随机取 30 个真实掷骰后请求，共 90 条，逐条启动打包后的可执行文件并计时。V5 与学生均返回 90/90 个格式合法的走子（学生与 V5 同着 82/90）；含 Python 启动进程开销的墙钟耗时：V5 中位 64.88 ms（P95 69.68，最大 75.84），学生中位 68.63 ms（P95 73.03，最大 76.99）。学生中位慢约 3.7 ms，未见超时或非法输出；这是本机进程墙钟，线上单步耗时需在 Botzone 日志中复核。

## 晋升决定与改动

按方案预设门槛（换色胜率区间下限超过 50%、耗时与后备满足部署预算），`value-student-a2-64` 通过确认，晋升为默认基线：

- 默认权重路径改为 `models/value-student-a2-64.txt`：`package-botzone.ps1` 默认 `-Weights`、`build.ps1` GUI 权重复制、`gui_main.cpp` 加载路径均已切换；GUI 中「V5 价值网络」文案改为通用「价值网络」，并更新 `botzone.cpp` 注释、`README.md` 与 `documents/development-notes.md` 的操作说明。
- `models/value-distilled-v5.{pt,txt}` 保留作历史对照；既有测试与实验脚本中的 `value-distilled-v5.txt` 引用保持不变，因此第三轮及之前所有对照仍可复现。
- 学生权重文本 SHA-256 仍为 `6fe423519ebb8f6428f166a94f678c9633393f7028b03da3006f4a7d0deef091`，未改动权重文件。
- 本地 `build/botzone.cpp` 由更新后的默认脚本重新生成；Botzone 网站上的现有 `EinsteinVT50` 仍是 V5，需手动上传新的 `build/botzone.cpp` 并在 EinStein 游戏桌分别测试执红/执蓝后才生效。

## 局限

- 确认对局是本地 50 ms 换色配对，对手仍是 V5 原版，不是 Botzone 真实对手；Botzone 布阵日程按红蓝各自边际频率独立抽样，不是原始对局的红蓝联合分布，且没有把实际部署的己方固定 `123456` 与对手混合布阵做非对称对阵（固定 `123456` 条件为双方同阵，既在各阶段单独检查，也可作为己方固定阵的保守参照）。
- 对局使用 8 进程并发分片，限时结果受机器负载影响；Botzone 布阵条件有一手 52.369 ms，仍无后备。打包入口计时为本地 Windows 上逐条启动进程的墙钟，含解释器/系统进程开销，不等于 Botzone 评测机耗时。
- 晋升确认的四个 1,000 对集合各自给出区间，未做跨集合合并 \(p\) 值；新基线在线上实际棋力仍以 Botzone 对局日志为准。

## 复现

在 merge worktree 根目录运行（编译 `merge-match.exe` 所需命令同 [merge-round1.md](merge-round1.md) 的编译段，`review_merge_match.py` 已支持可选布局列）：

```powershell
$py = 'D:\Dev\conda\envs\einstein-ai\python.exe'
New-Item -ItemType Directory -Force build/merge/confirm | Out-Null
& $py -B tests/make_layout_schedule.py ..\..\build\botzone-phase1\analysis-v1\clean.jsonl 72000 1000 build/merge/confirm/layouts-bz.csv --mode botzone
& $py -B tests/make_layout_schedule.py ..\..\build\botzone-phase1\analysis-v1\clean.jsonl 73000 1000 build/merge/confirm/layouts-fixed.csv --mode fixed --layout 123456
& $py -B tests/run_merge_match.py "value-time50=models/value-student-a2-64.txt" "value-time50=models/value-distilled-v5.txt" 72000 1000 build/merge/confirm/bz --workers 8 --schedule build/merge/confirm/layouts-bz.csv
& $py -B tests/run_merge_match.py "value-time50=models/value-student-a2-64.txt" "value-time50=models/value-distilled-v5.txt" 73000 1000 build/merge/confirm/fixed --workers 8 --schedule build/merge/confirm/layouts-fixed.csv
& $py -B tests/review_merge_match.py build/merge/confirm/bz
& $py -B tests/review_merge_match.py build/merge/confirm/fixed
.\package-botzone.ps1
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -static -isystem ..\..\build\botzone-jsoncpp build\botzone.cpp -o build\Botzone.exe
& $py -B tests/check_botzone_entry.py ..\..\build\botzone-phase1\analysis-v1\clean.jsonl --v5 build/merge/confirm/Botzone-v5.exe --student build/merge/confirm/Botzone-student.exe
```

（`make_layout_schedule.py`、`run_merge_match.py` 的输出目录需为新建空目录；重新生成路径时先换新目录。`Botzone-v5.exe` 与 `Botzone-student.exe` 为分别用 `-Weights models\value-distilled-v5.txt` 与 `-Weights models\value-student-a2-64.txt` 打包编译的本地对照二进制。）

本地产物位于 `build/merge/confirm/`：`layouts-bz.csv` / `layouts-bz.json`、`layouts-fixed.csv` / `layouts-fixed.json`、`bz/{match-*.csv,shard-*.log,summary.json,review.txt}`、`fixed/...`、`botzone-student.cpp`、`botzone-v5.cpp`、`Botzone-student.exe`、`Botzone-v5.exe`、`timing.json`。

## 后续状态（2026-12-26）

按本确认晋升的 64×32 学生此后继续通过了[布阵确认](layout-round1.md)：`125634` 对 `123456` 两批合并 2,000 对为 +3.05 个百分点（95% 区间 +0.20 至 +5.95），边缘通过；[布阵筛选](layout-round2.md)未发现优于 `125634` 的固定阵型。Botzone 打包脚本已增加 `-Layout` 并默认 `125634`，50 ms 64×32 与 990 ms 128×64 两个单文件已生成并上传至 Botzone，线上日志尚待核对。50 ms 默认基线保持 `value-student-a2-64`；990 ms 的 128×64 新学生已通过独立 1,000 对确认（对 V5 52.35%，95% 区间 50.65%–54.05%），并在 200 对小规模直接对打中对当前 64×32 50 ms 初步领先（54.00%，95% 区间 50.25%–57.75%），是否启用待定（见 [AI 研究总结](ai-research-summary.md)、[long-limit-990.md](long-limit-990.md)）。

# AgentProg 图 4 的 C++ 简化复现

用三笔模拟外卖订单串起 [AgentProg 图 4](https://arxiv.org/html/2512.10371v2#S3.SS3) 的执行树裁剪、步骤 ID 历史检索和显式变量。两个程序都用已练习的金额：A 为 38 元，B 为 71 元，C 为 45 元。

## 作者代码的离线回放

[全局信念状态对照](agentprog-belief-replay/) 使用作者执行器和固定模型回复，验证状态在 `HOLD` 后进入同一步的下一轮提示词，也在 `CONTINUE` 后进入下一步的首轮提示词。目录包含复跑脚本和逐轮 JSON 日志。

## 文件

- [agentprog_orders.cpp](agentprog_orders.cpp) 逐步打印当前执行路径、历史检索结果和金额列表的变化。
- [agentprog_history_experiment.cpp](agentprog_history_experiment.cpp) 对照四种保存和检索方式，测试没有显式金额变量时能否重建总额。

## 在 Windows 编译和运行

用 **Visual Studio Developer PowerShell** 进入仓库目录，分别执行两组命令。程序使用 C++17 和标准库。

```powershell
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

cl.exe /nologo /std:c++17 /EHsc /W4 /utf-8 agentprog_orders.cpp
if ($LASTEXITCODE -eq 0) { .\agentprog_orders.exe }

cl.exe /nologo /std:c++17 /EHsc /W4 /utf-8 agentprog_history_experiment.cpp
if ($LASTEXITCODE -eq 0) { .\agentprog_history_experiment.exe }
```

## 图 4 的三个部分

1. **执行树裁剪。** 每笔订单是循环节点下的一条分支。当前节点沿父节点回溯到根，形成当前路径。旧分支留在树里。
2. **按步骤 ID 检索。** 三笔订单共享步骤 ID `read_paid`，每次执行有独立的树节点编号。第 5 步查到 A 曾展开付款明细，再从 B 的页面读出 71 元。第 8 步查到 B 的记录，但 C 已显示实付金额，可以直接读取。
3. **显式变量。** 实付金额以整数分写入 `amounts_cents`。读取和写入分属两个步骤。第 10 步从列表取出三笔金额，合计 **154 元**。

## 历史检索对照实验

| 条件 | 最后拿到的金额 | 总额 |
| --- | --- | --- |
| 保存金额变量 | A、B、C | 154 元 |
| 关闭变量，历史仅保存操作，查最近一条 | 缺少全部金额 | 无法确定 |
| 关闭变量，历史也保存金额，查最近一条 | C 的 45 元 | 无法确定 |
| 关闭变量，历史也保存金额，查全部三条 | A、B、C | 154 元 |

第四组的汇总步骤主动查询 `read_paid` 的历史，用订单编号重建金额列表。它展示了把金额和操作记录一起保存、查询范围足够大时，历史可以提供求和所需的数据。

## 实验范围

程序使用固定数据和规则模拟页面状态。这次实现覆盖图 4 的上下文管理机制，检索策略简化为取最近一条或取全部记录。论文中的模型推理、Android 界面操作、全局信念状态和基准评估均在这个实验范围之外。

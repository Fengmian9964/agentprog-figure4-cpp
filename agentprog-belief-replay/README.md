# AgentProg 全局信念状态离线回放

使用作者的工作流执行器和两套提示词模板。对照组共享同一条模拟支出工作流、同样的界面状态和固定动作序列。

- `HOLD` 后工作流留在保存步骤。开启组的第 3 次请求带有“支出仍待确认”。
- `CONTINUE` 后进入核对收据步骤。开启组的第 5 次请求带有“支出已保存”。
- 两组提示词都保留普通变量。独立的全局信念状态段仅在开启组出现。

这项回放验证状态从审核回复到后续提示词的传递。模型决策由本地固定回复提供，Android World 上的任务完成率属于另一项实验。 [AgentProg 论文](https://arxiv.org/html/2512.10371v2#S5.SS2) · [作者代码](https://github.com/MobileLLM/AgentProg)

## 复跑

在仓库根目录使用 Python 3.13 的隔离环境。作者代码固定到实验记录中的提交，回放不需要 Android 模拟器或模型 API 凭据。

```powershell
git clone https://github.com/MobileLLM/AgentProg.git vendor/AgentProg
git -C vendor/AgentProg checkout ef5e2998ac2defa86e0dc4c13e7e00d595e1e7cf
python -m pip install -e vendor/AgentProg
New-Item -ItemType Directory -Force artifacts | Out-Null
python agentprog-belief-replay/agentprog_belief_state_replay.py --upstream vendor/AgentProg --result artifacts/replay.json
```

对照 [逐轮 JSON 日志](agentprog_belief_state_replay.json) 的 `state_in_core_before_query` 和 `state_in_prompt` 字段。

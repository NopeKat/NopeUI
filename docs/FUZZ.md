# Fuzz Run Record

- Date: 2026-11-30
- Target: `tools/xaml_fuzz` against the markup loader
- Entry: `tools/scripts/fuzz.ps1 -Preset x64-debug -Hours <h>`
- Crash drops: `.build/fuzz/crash-*` (none written)
- Diagnostics: `.build/fuzz/diagnostics-*`

## 判据

P0 出口要求模糊测试连续跑满 24 小时不崩溃。判定看三件事：进程正常结束并打印
`done:`、`crash-*` 目录为空、每次分片的 diagnostics 包里没有异常记录。

## 实际跑过的四段

| 段 | 时长 | 迭代 | parse_ok | load_ok | 结果 |
| -- | ---- | ---- | -------- | ------- | ---- |
| `run-24h.log` | 1800 s（0.5 h） | 253,594,213 | 17,140,228 | 5,020,974 | done，无崩溃 |
| `run-24h-continue.log` | 29,297 s（8.1 h） | 193,007,446 | 13,047,136 | 3,819,908 | done，无崩溃 |
| `run-24h-continue2.log` 前段 | 1800 s（0.5 h） | 200,293,247 | 13,535,961 | 3,965,601 | done，无崩溃 |
| `run-24h-continue2.log` 后段 | 1,525 s（0.4 h） | 218,135,247 | 14,736,202 | 4,318,044 | 进程被杀，未收尾 |

四段合计约 8.65 亿次迭代，parse 成功约 5,800 万次，load 成功约 1,700 万次，
`crash-*` 一个都没有，diagnostics 包 15 个（continue 9 个、continue2 6 个）
里也没有异常记录。

## 结论

- 没发现崩溃、断言失败、越界或解析挂死，模糊面是干净的。
- 但连续时长没到 24 小时。最长的一段是 8.1 小时，其余是半小时级的续跑，
  而且后段进程是被外部杀掉的，不是自己跑完的。
- 8.1 小时那段的尾部把速率拖到 6,588/s（前段 113,900/s 上下），说明机器中途
  休眠或被节流。速率掉下去之后迭代增长近乎停滞，这段时长不能算有效覆盖。
- 所以 P0 的“24 小时无崩溃”目前只能算“8 小时级无崩溃”，还不能下肯定结论。

## 收口前要做的

1. 把电源计划改成高性能并关掉睡眠，再跑一次完整 24 小时。
2. 跑完看日志最后一行是不是 `done:`，以及 `crash-*` 是否为空，两者都满足才算过。
3. 分片 diagnostics 包只留最后一次完整跑的，旧的清掉，避免下次误读。

## 复现

```powershell
cd .repos\NopeUI
.\tools\scripts\fuzz.ps1 -Preset x64-debug -Hours 24
```

脚本按分片跑，每片写一份 diagnostics；崩溃时把最小输入写到
`.build/fuzz/crash-<时间戳>`，正常结束打印
`PASS: <迭代> inputs, <解析> parsed, no crash after <小时> h`。

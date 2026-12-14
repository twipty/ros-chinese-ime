# r3m：Dec 基线（`4b393a4`）`/tsf` 复验 —— 加载标记未翻 1，实机出「你好」

日期：2026-12-15 02:42–03:02
平台：LiberNT `0.4.17-amd64-dev 20261209-4b393a4`（克隆机 QMP 6615）
基线：`snapshots/libernt-amd64-base-4b393a4-font.qcow2`（Dec 构建 + Droid 字体，无 `rpmsctf.ime`）

## 步骤

1. guest 用 `INST64.EXE`（`de3339…`，含 `ensure_user_locale`）执行 `TIP.BAT` → `[tip] OK`
   → `TIP.BAT def` → `Preload[1]=00000804`、`user locale 00000804`
2. `system_reset` 重启，开 cmd，跑 harness `--keys "n,i,h,a,o,space"` → `r3m-dec-nihao-space/`
3. 另在 cmd 实机直接输入 `nihao` + 空格：候选窗 `1. 你好 …` → 上屏 `你好`

## 判据（全部通过）

| 判据 | 期望 | 实测 |
|---|---|---|
| `IME\|CtfImeInquireExW` 0804 `prop` | 含 `0x80000` | `0x000D000A`（含 `IME_PROP_UNICODE`） |
| `plain_load_flag`（**“输入法标记”是否翻 1**） | 2，不翻 1 | `before_first_apply_layout=2`、`after_first_apply_layout=2`、`after_create_window=2`、`before_ImmGetContext=2`、`after_ImmGetContext=2`、收尾 `thread_hkl=2`、`list_item 0804=2`（`stored_prop=0x000D000A`） |
| 桥/TIP 模块 | 全 loaded=1 | `msctfime.ime=1`、`msctf.dll=1`、`rospinyin-tip.dll=1` |
| 自动激活 | 无显式 `ACT` 即 `ours=1` | `S9\|after_create_window ours=1 galp_hr=0 enum0804_active=1`；全日志无 `ACT|` 行 |
| 键盘路由 | 字母被 TIP 吃、空格提交 | 5 字母 `TEXT\|after_key len=0`；空格 → `WM_IME_STARTCOMPOSITION` / `WM_IME_COMPOSITION(gcs=RESULTSTR+RESULTCLAUSE)` / `WM_IME_ENDCOMPOSITION` → `WM_CHAR 0x4F60(你)`、`WM_CHAR 0x597D(好)` |
| harness 输出 | `text=你好` | `harness.json`: `keys_sent=6, edit_len_after=2, text="你好", fails=0` |

`SUMMARY`：`ime_msgs=5 keydowns=6 chars=2 result_strs=1 edit_len_before=0 edit_len_after=2 keys_sent=6 fail=0`

## 与旧故障的对照

- Oct 基线（`8e478a2`）：首次 `CreateInputContext` 时 `load_flag` 从 0 翻 1 并永久锁死
  （`r3c-beforeafter`），`prop=0x0003000A` 缺位。
- Dec 基线（`4b393a4`）：`prop=0x000D000A`，6 个观测点 `load_flag` 全为 2，未翻 1；
  `/status` 显示 `IMM\IME File = msctfime.ime`、`imm package absent`（无补丁桥接管）。

## 文件

- `harness.log` / `harness.json`：本轮 harness 原始输出
- `01-cmd-candidate-nihao.png`：cmd 里 `nihao` 候选窗（`1. 你好 2. 你 …`）
- `02-cmd-committed-nihao.png`：空格上屏后提示符后为「你好」
- `03-tsf-install-status.png`：`/tsf` 后 `/status`（`user locale 00000804`、`IMM\IME File msctfime.ime`）

## 操作备注（测试通道）

- locale 切到 0804 后，QMP 的 `type`（Unicode 通道）会被 TIP 接管成中文；向 cmd 打 ASCII
  命令先按一次 `Shift` 切英文（`abc` 实测落地），或在英文态用 `type`。
- `run-on-guest.sh` 的 `--keys` 要逗号分隔且提交键名为 `space`：`--keys "n,i,h,a,o,space"`。

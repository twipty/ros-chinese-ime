# snap-restore-check — 留档快照恢复复验（2026-12-15 03:44–03:53）

快照：`m0/vm/libernt/snapshots/libernt-amd64-4b393a4-font-tip.qcow2`
（582,184,448 B，sha256 `6e91353b98478e0956a60ce97d7b738e2d3be107d21f987592692f11b59c888a`）

## 步骤

1. `BASE=…/snapshots/libernt-amd64-4b393a4-font-tip.qcow2 bash start-clone.sh reset && start`
   → ~45 s 回桌面（`01-desktop-restored.png`，1280×800，水印 `master-4b393a4.amd64-clang.1112-091225`）。
2. 开 cmd：QMP `meta_l r` → `Shift`（TIP 切英文）→ 核对输入框为 `cmod` 时 `ctrl+a` → `type "cmd"` → `ret`
   （`02-cmd-opened.png`，提示符干净）。
3. 与 `r3m` 同法：ginject `CONIN wget http://10.0.2.2:8001/rpth.bat -O C:\RPTH.BAT`、`CONIN C:\RPTH.BAT`
   （`ginject-commands.txt`）；`rpth.bat` 走 8001，`--keys "n,i,h,a,o,space"`。
4. 等 `m0/vm/uploads/HARNESS.JSN` 回传，归档为 `harness.log` / `harness.json`。

## 结果

```
harness.json: keys_sent=6, edit_len_before=0, edit_len_after=2, text="你好", fails=0, timed_out=false
harness.log : SUMMARY ime_msgs=5 keydowns=6 chars=2 result_strs=1 edit_len_after=2 fail=0
              MODULE msctfime.ime=1 / msctf.dll=1 / rospinyin-tip.dll=1
              LAYOUT thread_hkl hkl=0x08040804 plain_load_flag=2 stored_prop=0x000D000A
              S9|after_create_window ours=1 galp_hr=0 enum0804_active=1   （无 ACT| 行）
```

判定：留档快照独立可启动，TIP 自动激活并 `nihao`+`space` → 「你好」，`plain_load_flag` 仍为 2。✅

## 备注（测试通道）

- 本轮第一次直接跑 `tools/tip-harness/run-on-guest.sh` 超时：它的 `inject_type` 用 QMP `type` 打 ASCII 命令行，
  而快照内 0804 + TIP 已激活，未切英文时字母被 TIP 吃进中文输入（截图可见 `:/ /10.0.2.2:8000/ && .wc`，
  并污染了后续 harness 首轮输出 `text="niha哦的 :\"`）。`reset` 回快照（差分盘丢弃，快照未被改写）后改走
  ginject `CONIN` + 先 `Shift` 切英文，干净通过。
- `Shift` 每按一次翻转当前线程中英态：Run 框和之后新开的 cmd 各是独立上下文，别连续多按。
- 复验后已用 `CONIN del C:\RPTH.EXE C:\RPTH.BAT C:\UP.TXT C:\HARNESS.LOG C:\HARNESS.JSN` 清理 guest 临时文件
  （`evidence/ginject-clone/snap-restore-cleanup/`），并删除 `m0/share-clone/rpth.*`、`up.txt`。

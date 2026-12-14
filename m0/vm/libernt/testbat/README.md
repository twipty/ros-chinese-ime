# C:\TEST —— guest 侧测试工具链

主机只下发一句，其余都在 guest 里跑：

```bat
md C:\TEST & wget http://10.0.2.2:8000/testbat/get.bat -O C:\TEST\GET.BAT & C:\TEST\GET.BAT
```

## 脚本

| 脚本 | 作用 |
|---|---|
| `GET.BAT` | 建/刷新 `C:\TEST` 下全部脚本；末尾把自身更新（下成 `GET.NEW` 再换名，下次运行生效） |
| `PKG.BAT` | 拉当前构建载荷：`PKG`＝32 位 IMM32 包，`PKG64`＝64 位 TIP 包，另取 `FTPPUT.EXE` |
| `INST.BAT` | 装 IMM32 包（`/i`）；`INST.BAT step 1` 走 ReactOS 的分步模式 |
| `TIP.BAT` | 装 LiberNT TIP（`/tsf`）；`TIP.BAT def` 追加设为默认 0804 布局 |
| `UPG.BAT` | 升级：先刷新载荷再就地重装；`UPG.BAT imm` 走 IMM32 |
| `UNIN.BAT` | 卸载两个包（`/tsfu` + `/u`），并列出残留 |
| `STAT.BAT` | 只读快照：System32 文件、Preload、TIP CLSID、TIP 状态、安装器视图 |
| `FONT.BAT` | 装 Droid Sans Fallback；`FONT.BAT fix` 额外写三条 FontLink |
| `EVID.BAT` | 把 `STAT.BAT` + 目录 + 清单打成 `C:\TEST\EVID.TXT`，并 `ftpput` 回传到宿主 `m0/vm/uploads/` |

## 约定

- **载荷文件名不能改**：安装器从自己所在目录按 `rospinyin.ime` / `rospinyin.dat` /
  `rospinyin-lexicon.dat` / `rospinyin-tip.dll` 取名后拷进 System32。安装器本体可以改叫 `INST.EXE`。
- `PKG64` 必须用 **64 位安装器**（`INST64.EXE`）：32 位进程写 `System32` 会被重定向到 `SysWOW64`，
  TIP 就读不到 dat。
- `PKG.OK` 是完整性标记，`INST.BAT` / `TIP.BAT` 用它判断是否该先跑 `PKG.BAT`。
- `MANIFEST.TXT` 由主机侧 `m0/vm/libernt/mk-testkit.sh` 生成（大小 + SHA-256，原子写），
  可核对下载是否完整。
- 控制台里中文提示会显示成 `?`（cmd 字体/代码页限制），不是安装失败；要看文本证据请走 `EVID.BAT`。
- 脚本一律 ASCII + CRLF，避免 guest 代码页把脚本本身弄坏。

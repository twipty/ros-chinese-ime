# 成功轮为什么成功、两台机为何分叉：构建代差（20261209-4b393a4 vs 20261013-8e478a2）

日期：2026-12-15 01:10　机器：6084（T1 成功机）/ 克隆机 `libernt-amd64-base-20261214`（QMP 6615）
证据：`../t1-harness/t1-FINAL-nihao-20261214/`、`../harness/s9-fine-grain-20261214/s9-result.md`、`R3-CLEAN-INSTALL-20261215.md`、`../ci-build-retry/result.md`、`../../../uploads/ctrl-base.txt`、`s6c-rpmsctf/`、`r3d-ansibranch/`、`r3e-fixed-nihao/`、`r3h-tim/`、`r3j-tim-origname/`

## 结论

两台机的安装盘**不是同一份**，差两个月：

| | 构建串 | 来源 | `System32\msctfime.ime` |
|---|---|---|---|
| 6084（成功轮） | `0.4.17-amd64-dev 20261209-4b393a4` | 12-09 换上的 CI artifact `48298563858`（`ci-build-retry/result.md` §2） | **307,656 B，2026-12-09 12:21** |
| 克隆基线（失败轮） | `0.4.17-amd64-dev 20261013-8e478a2` | 12-14 18:31 用 `ReactOS.img`（2026-10-13 22:41）重装（`R3-CLEAN-INSTALL-20261215.md` S0） | **216,576 B，2026-10-13** |

版本串是两台机自己报的：6084 见 `s9-fine-grain-20261214/s9-result.md:5`（12-14 当天），克隆见 `R3-CLEAN-INSTALL-20261215.md:11`；文件大小/日期见 `uploads/ctrl-base.txt:83` 与 `components/msctfime-20261013-orig.ime`。

## 分叉的**成因**（不是"版本天然不同"，是 12-14 重装把它覆盖回去了）

四步，每步都有据：

1. **环境资产的定义把 Oct 发布包当唯一可信源**：`m0/vm/libernt/README.md` §1 写死上游 release `nt10.0-043-2555-g8e478a22a1e`（2026-10-14）、包内 raw `ReactOS.img`（10-13）、`libernt-amd64-base.qcow2` 由它 convert 而来；**文件名不带任何版本标识**。
2. **12-09 换 Dec 构建时只做了一次"就地覆盖"**：`ci-build-retry/result.md` §2 把新盘转成同名 `libernt-amd64-base.qcow2`，旧盘改名 `*-8e478a2.qcow2`。Dec 构建没有 raw、没有带版本号的名字、也没同步更新 README/ROUTE（`git log -- m0/vm/libernt/README.md` 只有建立时那一条提交；`ROUTE-RECHECK.md:4` 至今仍写"镜像 8e478a2 一族"）。
3. **12-14 guest 卡死 → 按 README §2.1 重装 SOP 执行**：`sha256sum ReactOS.img`（Oct 包 raw）→ `qemu-img convert` **重新生成同名 `libernt-amd64-base.qcow2`**，流程里没有"先 `ver` 记版本、先把现盘改名保留"这两步。
4. **结果**：Oct 盘覆盖同名文件，Dec 构建在本地被销毁（现在全盘无 `4b393a4` 资产，只剩更早的 `*-8e478a2`）；12-14 19:16 压平的 `snapshots/libernt-amd64-base-20261214.qcow2` 即 Oct 构建。

而 6084 没参与这次重装，仍停在 12-09 装的 Dec 构建——"同一环境"的假设就是在这里断的。

⇒ 结构性根因：**"换构建"与"重装"两条流程各自按"无版本名的同名文件 + 发布包 raw"操作，缺版本标记、缺保留策略、缺版本串校验**。

## 分叉时间线（三行说清）

1. **12-09**：owner 裁决「换较新 LiberNT 构建重测」，把旧盘改名 `*-8e478a2.qcow2` 保留，新盘 = CI artifact `4b393a48998` 转出的 `libernt-amd64-base.qcow2`；6084 随即跑在这份 Dec 构建上（`ci-build-retry/result.md` §2「磁盘切换」）。
2. **12-14 18:31**：整机重装，`libernt-amd64-base.qcow2` 被 `ReactOS.img`（10-13 的 Oct 构建）转出的新盘**覆盖**；随后压平的 `snapshots/libernt-amd64-base-20261214.qcow2` 就是 Oct 构建。
3. **12-14 之后**：T1 验收仍在 6084（Dec 构建）通过，而 R3/T2 全部实机轮跑在克隆（Oct 构建）上 ⇒ 两套结论被拼到一条时间线上比较，看起来像"同一镜像时灵时不灵"。

磁盘现状可对账：`libernt-amd64-base.qcow2` 时间戳 2026-12-14 18:31；全盘无 `4b393a4` 镜像，Dec 构建只剩 6084 那台机。

## 构建代差如何变成"打不出汉字"

同一份 imm32、同一份 msctf.dll，两份桥的行为不同：

| 观测 | Oct 构建（克隆） | Dec 构建（6084/T1） |
|---|---|---|
| `CtfImeInquireExW(0804).fdwProperty` | `0x0003000A`（缺 `IME_PROP_UNICODE`）→ ANSI 分支把类名压成 `M` → `fLoadFlag=1`（`r3d`） | 含该位 → `fLoadFlag=2`（T1 的 `ours=1` 只能由此成立） |
| 桥 `CtfImeCreateThreadMgr` | `E_FAIL`（`r3h`/`r3i`/`r3j`），补丁改 `prop` 后仍 `E_FAIL` | 成功 → TIM 存在 |
| 结果 | 无 TIM，按键纯 ASCII | 键被 key sink 吃掉 → `WM_CHAR 0x4F60/0x597D` |

补丁桥 `rpmsctf.ime` 只能修第一行（`flag=1→2`、`conv=0→1`），修不了第二行——这就是 `r3e`/`r3h`「TIP 能实例化却仍不出字」的全部原因；而 `r3h` 的 `tip loaded=1` 来自 harness 自己的 `ACT|ActivateLanguageProfile`，不是系统链。

## 成功轮日志的判据（`t1-FINAL-nihao-20261214/harness.log`）

```
S9|after_create_window  galp_hr=0 profile=C0F7AF71 ours=1   ← 无 ACT，系统自动激活
MODULE|msctfime.ime     loaded=1
IMM32|ImmGetContext     conv=0x1 sentence=0x8
5 键 → TEXT|after_key len=0                                 ← 键被 TIP 吃掉，无 ASCII
space → WM_IME_STARTCOMPOSITION/COMPOSITION → WM_CHAR 0x4F60、0x597D
```

## 归属（不归平台侧）

- 平台侧反证：同一台 6084（Dec 构建）已出「你好」；克隆机上 `TF_CreateThreadMgr`、`TF_CreateInputProcessorProfiles`、`TF_CreateDisplayAttributeMgr` 全 `S_OK`；`E_FAIL` 只出现在 Oct 构建的桥内部。
- 真实根因是**我们的测试基线在 12-14 被回退到 Oct 构建**，DEF-015/017 都是这个回退的症状；`/tsf` 把 `IMM\IME File` 钉到 `rpmsctf.ime`（Oct 桥的补丁副本）是放大器，让基线即便日后更新也仍走老件。
- DEF-016 的 `ChangeCurrentLanguage=E_NOTIMPL`（`r3h` 实测）同样是 Oct 构建的观测，需在 Dec 构建上复测后才可定论。

## 修复口径

1. **基线回到 Dec 构建**：重新取 CI artifact `48298563858`（GitHub 上可能已过期）或按 master `4b393a4` 重跑/重编，重建 `snapshots/libernt-amd64-base-*.qcow2`；这也是恢复 T1 可复现性的唯一办法。
2. 同批撤掉桥补丁：`/tsf` 不再部署 `rpmsctf.ime`，`IMM\IME File` 指回 `msctfime.ime`；`rpmsctf.ime` 从 `m0/share` 与安装器删除。
3. 复验判据（干净基线，四条同时）：`plain_load_flag=2`、`msctfime.ime loaded=1`、`after_create_window ours=1`（无 `ACT|*`）、`text=你好`。
4. 留一条纪律：**任何实机结论必须绑定构建串**（`ver` 输出），否则跨机比较无效——本次就是 12-14 换盘后未复核版本串。
5. 资产版本化（防复发）：base 一律命名 `libernt-amd64-base-<build>.qcow2`，同名覆盖由脚本拒绝（先 rename 再写）；旁挂 `<base>.ver.txt`；`start-clone.sh` 启动时把 guest `ver` 与旁挂值比对，不一致直接拒启。
6. SOP 前置检查：重装前先 `ver` + `sha256sum`，把当前 base 改名留档（不许直接覆盖），并把版本串写进 `README.md`/`ROUTE.md` 对应行（由脚本生成，不手写）。

## 已执行（2026-12-15 01:10–01:40）

按 owner 指示「清除所有 Oct 版安装镜像和磁盘映像，使用 Dec 版本重建测试基线」：

| 步骤 | 结果 |
|---|---|
| 取 Dec 构建 | artifact `16282652759` → `LiberNT-img-clang-amd64-4b393a48998.zip`，526,174,903 B，sha256 `16fc7180…2b04dba` ✅ |
| 包内核对 | `LiberNT.img` 1,610,612,736 B（2026-12-09 12:21）；7z 读 NTFS：`Windows/system32/msctfime.ime` = **307,656 B**、`msctf.dll` = 381,896 B ✅ |
| 转基底 | `qemu-img convert -O qcow2 -c` → `snapshots/libernt-amd64-base-4b393a4.qcow2`（540 MiB，check 无错） |
| 实机版本 | guest `ver` 回读 `LiberNT [Version 0.4.17-amd64-dev 20261209-4b393a4]`；水印 `master-4b393a4.amd64-clang.1112-091225` ✅ |
| 基线预置 | 关闭 Setup 向导 → `C:\TOOLS{WGET,RHASH}` → `HKLM Path` 含 `C:\TOOLS` → `system_reset` → `wget 22 B` + `rhash` 与宿主一致 ✅ |
| 清理 | 删除 `ReactOS.img`、`libernt-amd64-base{,-8e478a2}.qcow2`、`libernt-amd64{-8e478a2}.qcow2`、`snapshots/*-20261214.qcow2`、`downloads/*8e478a22a1e.zip`（删除前 sha256 已留档）；现库内只剩 Dec 资产 ✅ |
| 待补 | Droid 字体 + FontLink `SystemLink`（新基线暂为纯拉丁字体；`D:\INSTALL-ROSPINYIN.EXE` 是旧 CLI，无 `/fontinstall`） |

启动脚本已改为按构建命名的基线：`start-clone.sh` / `start-libernt.sh` 的 `BASE` 均指向
`snapshots/libernt-amd64-base-4b393a4.qcow2`（可用 `BASE=` 覆盖），并在 `status` 里打印 `.ver.txt`。
下一步：在这条 Dec 基线上重跑 `/tsf`（去掉 `rpmsctf.ime` 补丁桥）→ 判据 `plain_load_flag=2`、
`msctfime.ime loaded=1`、无 `ACT|*` 时 `ours=1`、`text=你好`。

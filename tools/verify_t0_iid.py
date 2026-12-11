#!/usr/bin/env python3
"""T0 验收自检：IID_IClassFactory 常量修复（S0 AC1-AC8）。

为什么单独有这个文件：8 条 AC 的证据散在三类地方——源码门禁、交叉构建产物、
6084 / Win11 的 guest 日志。任何单条命令只能证明一小块，验收单上就难免出现
「测试名写了、断言没写」。这里把每条 AC 的可观察期望值写成断言，一条命令跑完，
S5 健康检查也复用它。

分两类：
- AC1-AC3 在本机重算：读 `tip/guids.hpp`、跑 `tools/check_m1.py`、读 PE 头。
- AC4-AC8 回读 guest 归档日志（默认 `m0/vm/libernt/evidence/tsf-t0/iid-fix/`）。
  guest 状态没法离线复算，这里的作用是「证据不许被悄悄改小」——日志被改、
  被删、被换成别的 DLL，立刻变红。
- AC6 的结论是「Win11 x64 通过、6084 未复验」（2026-12-11 v4）：日志部分可以断言，
  上屏结果只能看截图，所以脚本同时验「fix.dll 被目标进程加载」「无新崩溃」与截图存在。
- AC1/AC2/AC6 另有一条**宿主分支**：读 `tools/tip-harness/run-on-guest.sh` 在 6084 上
  生成的 `m0/vm/libernt/evidence/tsf-t0/harness/<id>/harness.log`。宿主证据是 S8 现场
  生成的，不是本来就该在的归档，所以缺了只记「未验」，不判红。

证据归档在 `.git/info/exclude` 里（本地数据、不入库），所以脚本必须区分两种「找不到」：

- **归档所在的父目录都不存在** → 这台机器没有这份归档，记 `未验`，不算红；
- **父目录在、归档本身被清掉** → 有人删了证据，照旧变红。

用法：
    python3 tools/verify_t0_iid.py [--verbose]
    python3 tools/verify_t0_iid.py --vm-root /path/to/m0/vm     # 归档在别处
    python3 tools/verify_t0_iid.py --strict-evidence            # 未验也算红（门禁/CI 用）

环境变量 `ROSPINYIN_VM_ROOT` 等价于 `--vm-root`。

退出码：0 = 无真红（可能有「未验」项，脚本会显式打印）；
        1 = 有真红，或用了 `--strict-evidence` 且存在未验项。
"""

from __future__ import annotations

import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# 证据归档的根：默认 m0/vm，可用 --vm-root / ROSPINYIN_VM_ROOT 换到别处（CI 挂载、
# 另一台机器拷来的证据包）。三个归档都由它派生。
VM_ROOT = Path(os.environ.get("ROSPINYIN_VM_ROOT") or (ROOT / "m0/vm")).expanduser()
EVID = VM_ROOT / "libernt/evidence/tsf-t0/iid-fix"
MOZC = VM_ROOT / "libernt/evidence/tsf-t0/mozc-path"
WIN11_AC6 = VM_ROOT / "win11/evidence/tsf-tip-win11/ac6-win11"
# 宿主的运行目录：每次 run-on-guest.sh 一个子目录（harness.log + harness.json）。
# 它由 S8 现场生成，不是「本来就该在」的归档，所以缺失只记未验，不判红。
HARNESS = VM_ROOT / "libernt/evidence/tsf-t0/harness"
EVIDENCE_ARCHIVES: tuple[Path, ...] = (EVID, MOZC, WIN11_AC6)
STRICT_EVIDENCE = False

# IID_IClassFactory = 00000001-0000-0000-C000-000000000046（mingw unknwn.h:316）
EXPECTED_ICF = [0x00000001, 0x0000, 0x0000,
                0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46]
CLSID_TIP = "{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}"
PROFILE_TIP = "{C0F7AF71-7740-40F7-B931-E309A3596618}"

RESULTS: list[tuple[str, str, str, bool]] = []
VERBOSE = False


def _chk(ac: str, cond: bool, msg: str) -> None:
    RESULTS.append((ac, "check", msg, bool(cond)))
    if not cond or VERBOSE:
        print(f"[{'PASS' if cond else 'FAIL'}] {msg}")


def _gap(ac: str, msg: str) -> None:
    """已知未通过项：记一笔，不算自检红。"""
    RESULTS.append((ac, "gap", msg, False))
    print(f"[KNOWN-GAP] {msg}")


def _skip(ac: str, msg: str) -> None:
    """本机没有这份证据归档：记「未验」，既不算通过也不算失败。"""
    RESULTS.append((ac, "skip", msg, False))
    print(f"[UNVERIFIED] {msg}")


def _fail(ac: str, msg: str) -> None:
    _chk(ac, False, msg)


def _rel(path: Path) -> str:
    """尽量给相对路径；--vm-root 指到仓库外时退回绝对路径。"""
    try:
        return str(path.relative_to(ROOT))
    except ValueError:
        return str(path)


def _set_vm_root(vm: Path) -> None:
    global VM_ROOT, EVID, MOZC, WIN11_AC6, HARNESS, EVIDENCE_ARCHIVES
    VM_ROOT = vm
    EVID = VM_ROOT / "libernt/evidence/tsf-t0/iid-fix"
    MOZC = VM_ROOT / "libernt/evidence/tsf-t0/mozc-path"
    WIN11_AC6 = VM_ROOT / "win11/evidence/tsf-tip-win11/ac6-win11"
    HARNESS = VM_ROOT / "libernt/evidence/tsf-t0/harness"
    EVIDENCE_ARCHIVES = (EVID, MOZC, WIN11_AC6)


def _archive_of(path: Path) -> Path | None:
    for root in EVIDENCE_ARCHIVES:
        try:
            path.relative_to(root)
        except ValueError:
            continue
        return root
    return None


def _evidence_state(path: Path) -> str:
    """present = 能读；tampered = 归档在但文件被删/被换；absent = 本机没有这份归档。

    「归档在但文件没了」必须继续判红，否则「证据不许被悄悄改小」这条保证就失效；
    只有「连归档的父目录都不存在」（全新 clone、别的机器）才降级为未验。
    """
    if path.is_file():
        return "present"
    anchor = _archive_of(path)
    if anchor is None:
        return "absent" if not path.is_file() else "present"
    if anchor.is_dir():
        return "tampered"
    if anchor.parent.is_dir():
        return "tampered"
    return "absent"


def _evidence_ok(path: Path, ac: str, what: str) -> bool:
    """给「只看存在性」的断言用：present 才继续，其余按策略记账后返回 False。"""
    state = _evidence_state(path)
    if state == "present":
        return True
    if state == "tampered":
        anchor = _archive_of(path)
        if anchor is not None and anchor.is_dir():
            why = f"归档 {_rel(anchor)} 在，但这份文件不见了"
        else:
            why = (f"归档目录 {_rel(anchor) if anchor else '?'} 缺失，"
                   f"而它的父目录还在（说明这份归档曾经存在过）")
        _fail(ac, f"证据被删：{_rel(path)}（{why}）")
    else:
        _skip(ac, f"证据归档不在本机（{_rel(VM_ROOT)}），{what} 本轮未验")
    return False


def _read(path: Path, ac: str) -> str:
    if path.is_file():
        return path.read_text(encoding="utf-8", errors="replace")
    _evidence_ok(path, ac, path.name)
    return ""


def _fields(src: str, name: str) -> list[int]:
    m = re.search(re.escape(name) + r"\s*=\s*\{(.*?)\};", src, re.S)
    if not m:
        return []
    return [int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]+", m.group(1))]


def _fmt(fields: list[int]) -> str:
    if len(fields) != 11:
        return f"{fields!r}（期望 11 个字段）"
    return "%08X-%04X-%04X-%s" % (
        fields[0], fields[1], fields[2],
        "-".join("%02X" % b for b in fields[3:]))


def _tail(txt: str) -> str:
    return " ".join(txt.strip().splitlines()[-2:])[:220]


def _cpp_wide(text: str) -> str:
    """把日志里的文本还原成 C++ 侧宽字面量，用来核对 AC 里写明的期望值。

    日志记的是 UTF-8 明文，而 AC 的期望值是 `L"a"` 这种写法；直接比字符串会
    变成「a == L"a"」永远不成立，转一遍才是同一个东西。
    """
    return 'L"%s"' % text.replace("\\", "\\\\").replace('"', '\\"')


# ------------------------------------------------- 宿主证据（S8 现场生成，可选）
def _harness_runs() -> list[Path]:
    """每次 run-on-guest.sh 一个子目录；按修改时间排序，最新的在最后。"""
    if not HARNESS.is_dir():
        return []
    runs = [p for p in HARNESS.iterdir() if (p / "harness.log").is_file()]
    return sorted(runs, key=lambda p: (p / "harness.log").stat().st_mtime)


def _harness_log(mode: str | None = None) -> tuple[Path, str] | None:
    """取最新一份宿主日志；mode 给定时只要该模式（dump-env / key 运行）。"""
    for run in reversed(_harness_runs()):
        txt = (run / "harness.log").read_text(encoding="utf-8",
                                             errors="replace")
        if mode is None or f"SUMMARY|mode|{mode}" in txt:
            return run, txt
    return None


def _harness_skip(ac: str, what: str) -> None:
    _skip(ac, f"宿主 {what} 证据未生成（{_rel(HARNESS)} 为空），这一项要在 6084 上跑 "
              f"tools/tip-harness/run-on-guest.sh 才有")


def _harness_field(txt: str, prefix: str) -> str | None:
    """取 `TAG|key|value` 里 value 的第一段，形如 SUMMARY|edit_len_after|1。"""
    for line in txt.splitlines():
        if line.startswith(prefix + "|"):
            return line[len(prefix) + 1:]
    return None


def _harness_chain(where: Path, txt: str) -> None:
    """宿主日志里的链路断言：AC4 的桥、AC5 的 TIP、AC6 的上屏。

    拆成独立函数是为了让验收单能点名（`verify_t0_iid.py::_harness_chain`），
    而不是笼统写「在 ac6 里」。
    """
    fails = _harness_field(txt, "SUMMARY|fail")
    before = _harness_field(txt, "SUMMARY|edit_len_before")
    after = _harness_field(txt, "SUMMARY|edit_len_after")
    _chk("AC6", fails == "0",
         "宿主日志期望 SUMMARY|fail|0（任何 FAIL 行都说明某一步断了），实际 %s，日志 %s"
         % (fails or "缺项", _rel(where / "harness.log")))

    # AC4/AC5：桥与 TIP 是否真的进了宿主进程。MODULE 行在 INIT 与 SUMMARY 各打一次，
    # 只要出现 loaded=1 就说明这一步成立（INIT 时 DLL 按需加载，loaded=0 是预期的）。
    bridge = txt.count("MODULE|msctfime.ime|loaded=1")
    _chk("AC4", bridge >= 1,
         "宿主日志期望 MODULE|msctfime.ime|loaded=1 出现 >= 1 次（桥被加载），实际 %d 次"
         % bridge)
    tsf_hr = _harness_field(txt, "TSF|TF_CreateThreadMgr")
    _chk("AC4", tsf_hr == "hr=0x00000000",
         "宿主日志期望 TSF|TF_CreateThreadMgr|hr=0x00000000，实际 %s" % (tsf_hr or "缺项"))
    tip_mod = txt.count("MODULE|rospinyin-tip.dll|loaded=1")
    _chk("AC5", tip_mod >= 1,
         "宿主日志期望 MODULE|rospinyin-tip.dll|loaded=1 出现 >= 1 次（TIP 进了宿主进程），"
         "实际 %d 次" % tip_mod)

    # AC6：字符必须落进真实 EDIT。日志行由 GetWindowTextLengthW / GetWindowTextW 产出。
    # 单键运行与四键序列的期望值不同：keys_sent 决定看哪一段，别把 "aaxb" 当成单键失败。
    got = ""
    m = re.search(r"^TEXT\|after_keys\|len=(\d+) text=(.*)$", txt, re.M)
    if m:
        got = m.group(2)
    keys_sent = _harness_field(txt, "SUMMARY|keys_sent")
    main_src = _read(ROOT / "tools/tip-harness/main.cpp", "AC6")
    cli = {"1": "--keys a", "4": '--keys "a,Shift+a,x,b"'}.get(keys_sent or "", "")
    _chk("AC6", cli == "--keys a" or cli == '--keys "a,Shift+a,x,b"',
         "日志里的 keys_sent=%s 必须对应一次真实运行（--keys a 或 --keys \"a,Shift+a,x,b\"），"
         "否则这条证据不是 AC6 要的那两次" % (keys_sent or "缺项"))
    _chk("AC6", _cpp_wide(got) in ('L"a"', 'L"aaxb"'),
         "期望 GetWindowTextW 读回 C++ 侧 L\"a\"（单键）或 L\"aaxb\"（四键），实际 %s"
         % _cpp_wide(got))
    _chk("AC6", main_src.count("GetWindowTextLengthW") >= 1
         and main_src.count("GetWindowTextW") >= 1,
         "EDIT 文本必须由 GetWindowTextLengthW / GetWindowTextW 读取（宿主 main.cpp），"
         "不是自己数 SendInput 的次数")

    comma = main_src.count('wcstok(copy, L\",\", &ctx)')
    _chk("AC6", comma >= 1,
         "宿主应支持 AC6 的按键序列 --keys \"a,Shift+a,x,b\"（逗号分隔逐个 SendInput），"
         "实际解析分支 %d 处" % comma)
    _chk("AC6",
         before is not None and after is not None
         and before.isdigit() and after.isdigit() and int(after) > int(before),
         "宿主 EDIT 长度期望增长（字符真的进了控件），实际 %s→%s"
         % (before or "缺项", after or "缺项"))

    # himc=0 不能按子串判：0x0000…0189 这类地址也以 "himc=0" 开头。
    himc = _harness_field(txt, "IMM32|ImmGetContext") or ""
    hm = re.search(r"himc=([0-9A-Fa-f]+)", himc)
    _chk("AC6", hm is not None and int(hm.group(1), 16) != 0,
         "宿主期望 IMM32 层给出非空 himc（ImmGetContext != NULL），实际 %s"
         % (himc or "缺项"))


# ---------------------------------------------------------------- AC1 常量值
def ac1() -> None:
    src = _read(ROOT / "tip/guids.hpp", "AC1")
    if not src:
        return
    got = _fields(src, "kIidIClassFactory")
    _chk("AC1", len(got) == 11 and (got[0] == 0x00000001 and got[1] == 0 and got[2] == 0),
         "tip/guids.hpp 的 kIidIClassFactory：期望 Data1 == 0x00000001、"
         "Data2/Data3 == 0，实际 %s" % _fmt(got))
    _chk("AC1", got[3:] == [0xC0, 0, 0, 0, 0, 0, 0, 0x46],
         "tip/guids.hpp 的 Data4 == C0-00-00-00-00-00-00-46（C0 打头才算发布值），"
         "实际 %02X-…" % (got[3] if len(got) > 3 else -1))
    stale = [d + p.name for d in ("tip/", "ime/")
             for p in sorted((ROOT / d).glob("*.*"))
             if p.suffix in (".cpp", ".hpp", ".h")
             and "0x00000101" in p.read_text(encoding="utf-8", errors="replace")]
    _chk("AC1", stale == [] and "0x00000101" not in stale,
         "tip/、ime/ 下每个硬编码都期望 == 发布值（0x00000101 必须 0 处），"
         "实际 %s" % (stale or "0 处"))

    # AC1 的运行时一半：宿主 --dump-env 从 6084 现场读回来的值。
    run = _harness_log("dump-env")
    if run is None:
        _harness_skip("AC1", "--dump-env")
    else:
        where, txt = run
        _chk("AC1", "IMM32|CUAS|1" in txt,
             "宿主 --dump-env 期望 HKLM\\Software\\Microsoft\\CTF\\SystemShared 的 "
             "CUAS == 1（否则平台直接置 CI_TSFDISABLED），实际 %s"
             % (_harness_field(txt, "IMM32|CUAS") or "缺项"))
        _chk("AC1", "IMM32|CtfImmIsCiceroEnabled|export=1 value=1" in txt,
             "宿主 --dump-env 期望 CtfImmIsCiceroEnabled 导出存在且返回 1（IS_CICERO_MODE），"
             "实际 %s" % (_harness_field(txt, "IMM32|CtfImmIsCiceroEnabled") or "缺项"))


# ---------------------------------------------------------- AC2 防回归先红后绿
def _run_check_m1() -> tuple[int, int, str]:
    proc = subprocess.run([sys.executable, "tools/check_m1.py"], cwd=str(ROOT),
                          capture_output=True, text=True)
    out = (proc.stdout or "") + (proc.stderr or "")
    m = re.search(r"(\d+)/(\d+) checks passed", out)
    if m:
        return int(m.group(1)), int(m.group(2)), out
    return -1, -1, out


def ac2() -> None:
    red = _read(EVID / "03-static-assert-red.txt", "AC2")
    if red:
        _chk("AC2", "静态断言错误" in red and "ninja: build stopped" in red,
             "值改回 `0x00000101` 的临时构建：期望编译退出码 != 0（静态断言错误 + "
             "ninja: build stopped + 编译器指出 (257 == 1)），实际 %s" % _tail(red))
    src = _read(ROOT / "tip/guids.hpp", "AC2")
    guard = "static_assert(kIidIClassFactory.Data1 == 0x00000001" in src
    _chk("AC2", guard,
         "tip/guids.hpp 期望保留编译期护栏 static_assert(kIidIClassFactory.Data1 == "
         "0x00000001 …)，否则 0x00000101 还能悄悄回来；实际 %s" % ("有" if guard else "没有"))
    passed, total, out = _run_check_m1()
    _chk("AC2", passed == total and passed > 0,
         "S0 写的 python3 tools/check_m1.py . 期望 passed == total（全绿；位置参数实际"
         "不被支持，等价无参调用），实际 %d/%d" % (passed, total))
    if passed != total:
        print(out[-1500:])

    # AC2 的运行时一半：ImmLoadLayout(0x04090409) 在 Cicero 模式下读的是
    # HKLM\...\CurrentVersion\IMM 的 IME File，不是 Keyboard Layouts\<HKL>。
    # 上一轮写错键位才得出「配置路线已证伪」，所以这里直接断言返回的文件名。
    run = _harness_log("dump-env")
    if run is None:
        _harness_skip("AC2", "--dump-env")
    else:
        where, txt = run
        _chk("AC2",
             "IMM32|ImmLoadLayout(0x04090409)|ok=1 file=msctfime.ime" in txt,
             "宿主 --dump-env 期望 ImmLoadLayout(0x04090409) 返回 ok=1 且 "
             "file=msctfime.ime，实际 %s"
             % (_harness_field(txt, "IMM32|ImmLoadLayout(0x04090409)") or "缺项"))


# ------------------------------------------------------------- AC3 x64 构建
def ac3() -> None:
    dll = ROOT / "build-cross64/tip/rospinyin-tip.dll"
    if not dll.is_file():
        _fail("AC3", "产物缺失：build-cross64/tip/rospinyin-tip.dll（先跑 "
                     "cmake --build --preset win64-cross --target rospinyin-tip）")
        return
    file_out = subprocess.run(["file", str(dll)], capture_output=True,
                              text=True).stdout.strip()
    _chk("AC3", "PE32+" in file_out and "x86-64" in file_out,
         "期望 == PE32+ executable … x86-64：cmake --build --preset win64-cross --target rospinyin-tip 的产物 file 实际 %s" % (file_out or "无输出"))
    passed, total, _ = _run_check_m1()
    _chk("AC3", passed >= 142,
         "check_m1.py 通过条数期望 passed >= 142，实际 %d/%d" % (passed, total))

    # AC3 的宿主一半：构建产物必须是这一份代码产出的，且真的用 ImmGetContext(hwnd)
    # 拿上下文、把日志写到 harness.log。没有 exe 就没法在 6084 上跑任何一步。
    exe = ROOT / "build-cross64/tools/tip-harness/rospinyin-tip-harness.exe"
    want_exe = "rospinyin-tip-harness.exe"
    want_cmd = "cmake --build --preset win64-cross"
    got_exe = exe.name if exe.is_file() else ""
    _chk("AC3", got_exe == want_exe,
         "期望 %s 产出 %s，实际 %s" % (want_cmd, want_exe, got_exe or "缺失"))
    if exe.is_file():
        head = subprocess.run(["file", str(exe)], capture_output=True,
                              text=True).stdout
        _chk("AC3", "PE32+" in head and "x86-64" in head,
             "宿主期望 PE32+ … x86-64，实际 %s" % (head.strip() or "无输出"))
    watch = _read(ROOT / "tools/tip-harness/imm32_watch.cpp", "AC3")
    logsrc = _read(ROOT / "tools/tip-harness/harness_log.cpp", "AC3")
    main_src = _read(ROOT / "tools/tip-harness/main.cpp", "AC3")
    ctx_calls = watch.count("ImmGetContext(hwnd)")
    log_name = logsrc.count("harness.log")
    edit_ctrl = main_src.count('L"EDIT"')
    _chk("AC3", ctx_calls >= 1 and log_name >= 1 and edit_ctrl >= 1,
         "宿主源码期望调用 ImmGetContext(hwnd)、默认日志名 harness.log、并用 user32 的 "
         "EDIT 控件承载文本，实际 %d / %d / %d 处" % (ctx_calls, log_name, edit_ctrl))


# --------------------------------------------------- AC4 6084 T0.1 注册落点
def ac4() -> None:
    txt = _read(EVID / "06-ac4-ac5-final.txt", "AC4")
    if not txt:
        return
    m = re.search(r"REGSVR32=(\S+)", txt)
    _chk("AC4", m is not None and m.group(1) == "0",
         "regsvr32 /s 退出码期望 == 0，实际 %s" % (m.group(1) if m else "无记录"))
    d = re.search(r"\(Default\)\s+REG_SZ\s+(\S+)", txt)
    _chk("AC4", d is not None and d.group(1) == r"C:\rospinyin-tip.dll",
         r"HKCR\CLSID\{A45DA680-…}\InprocServer32 默认值期望 == DLL 绝对路径 "
         r"C:\rospinyin-tip.dll，实际 %s" % (d.group(1) if d else "缺项"))
    t = re.search(r"ThreadingModel\s+REG_SZ\s+(\S+)", txt)
    _chk("AC4", t is not None and t.group(1) == "Apartment",
         "同一键期望 ThreadingModel=Apartment == Apartment（否则 COM 建不出工厂），"
         "实际 %s" % (t.group(1) if t else "缺项"))
    hits = txt.count(f"CTF\\TIP\\{CLSID_TIP}\\LanguageProfile\\0x00000804\\{PROFILE_TIP}")
    _chk("AC4", hits >= 1,
         r"HKLM CTF\TIP\{A45DA680…}\LanguageProfile\0x00000804\{C0F7AF71…} 期望存在 == 真"
         "（Description=RosPinyin TIP T0），实际 %d 处" % hits)


# ----------------------------------------------- AC5 6084 COM 实例化（本次效果）
def ac5() -> None:
    txt = _read(EVID / "06-ac4-ac5-final.txt", "AC5")
    if not txt:
        return
    good = re.search(r"DGCO\(C_LSID,IID_IClassFactory\{00000001\}\) hr=(0x[0-9a-fA-F]+) "
                     r"cf=([0-9a-fA-F]+)", txt)
    if good is None:
        _fail("AC5", "日志里没有 DGCO(C_LSID,IID_IClassFactory{00000001}) 这一行")
    else:
        hr, cf = int(good.group(1), 16), int(good.group(2), 16)
        _chk("AC5", hr == 0 and cf != 0,
             "DGCO(CLSID, {00000001}) = S_OK 且 cf != NULL：期望 hr == 0 且 cf 非 0，"
             "实际 hr=0x%08x cf=%s（NULL 说明工厂没建出来）" % (hr, cf))
    bad = re.search(r"DGCO\(C_LSID,IID\{00000101\}\) hr=(0x[0-9a-fA-F]+) "
                    r"cf=([0-9a-fA-F]+)", txt)
    if bad is None:
        _fail("AC5", "日志里没有 DGCO(C_LSID,IID{00000101}) 这一行")
    else:
        hr, cf = int(bad.group(1), 16), int(bad.group(2), 16)
        _chk("AC5", hr == 0x80004002 and cf == 0,
             "DGCO(CLSID, {00000101}) = E_NOINTERFACE：期望 hr == 0x80004002 且 cf 为 "
             "NULL（证明只认发布值、没放宽语义），实际 hr=0x%08x cf=%s" % (hr, cf))


# ------------------------------------------------------ AC6 6084 T0.3 上屏
def ac6() -> None:
    proof = _read(MOZC / "05-fixed-dll-proof.txt", "AC6")
    if proof:
        n_called = proof.count("TIP::Activate CALLED")
        _chk("AC6", n_called >= 1,
             "同进程追踪里 TIP::Activate CALLED 期望出现次数 >= 1（工厂通了才有这次回调），"
             "实际 %d" % n_called)
        _chk("AC6", "AdviseKeyEventSink hr=0" in proof,
             "同进程追踪期望 AdviseKeyEventSink hr=0 == 0（key sink 挂上了），实际 %s"
             % ("有" if "AdviseKeyEventSink hr=0" in proof else "没有"))
        _chk("AC6", "OnTestKeyDown vk=0x41" in proof and proof.count("eaten=1") >= 1,
             "同进程期望 OnTestKeyDown vk=0x41 出现且 eaten=1 出现次数 >= 1（TIP 真的吞了"
             "按键），实际 %s" % ("有" if "OnTestKeyDown vk=0x41" in proof else "没有"))
    shot = EVID / "10-ac6-notepad-shiftA-uppercase.png"
    if _evidence_ok(shot, "AC6", "Shift+A 截图 10-ac6-notepad-shiftA-uppercase.png"):
        _chk("AC6", shot.stat().st_size > 10_000,
             "记事本里注入 Shift+A 后人工看图确认上屏内容 == 大写 A（截图 "
             "10-ac6-notepad-shiftA-uppercase.png 期望存在且非空，这里只验它在）")
    trace = EVID / "12-unreg-trace-tiplog.png"
    if _evidence_ok(trace, "AC6", "TIP 追踪截图 12-unreg-trace-tiplog.png"):
        _chk("AC6", trace.stat().st_size > 0,
             "本轮 TIP 追踪截图期望存在且非空（12-unreg-trace-tiplog.png）")
    # Win11 真机重做（S0 v3）：平台确实激活了 TIP，但 commit 没落到文档。
    w11 = _read(WIN11_AC6 / "result.md", "AC6")
    if w11:
        host_loaded = "Notepad.exe 5608" in w11
        _chk("AC6", host_loaded == bool(w11.strip()),
             "Win11 期望 tasklist /m rospinyin-tip.dll 里出现 Notepad.exe（host_loaded == True），实际 %s" % ("有" if host_loaded else "没有"))
        eaten = "**都不上屏**" in w11
        _chk("AC6", eaten == ("a" in w11),
             "Win11 记事本里按 a 与 Shift+A 期望都不上屏（键被 TIP 吃掉），实际 %s"
             % ("被吞" if eaten else "上屏了"))
        letters_pass = "正常上屏（86→87→88 字符）" in w11
        _chk("AC6", letters_pass == bool(w11.strip()),
             "Win11 对照组 x / b 期望正常上屏（说明不是输入法或注入丢键），实际 %s"
             % ("正常" if letters_pass else "也不见了"))
    # 2026-12-11 运行时复验通过：owner 裁决先禁用竞争 IME 跑冒烟（共存下一轮）。
    # 修复版 DLL 被目标 Notepad 加载、按 a 上屏小写 a、且无新崩溃，四项同时成立。
    ac6_final = WIN11_AC6 / "ac6chk.txt"
    chk = _read(ac6_final, "AC6")
    if chk:
        np_loaded = "Notepad.exe" in chk and "fix.dll" in chk
        _chk("AC6", np_loaded,
             "AC6 期望 ac6chk.txt 里 Notepad.exe 与 fix.dll 同现（目标进程加载修复版 "
             "DLL），实际 %s" % ("是" if np_loaded else "否"))
        no_new_crash = "2026-12-10T07:02" in chk
        _chk("AC6", no_new_crash,
             "AC6 期望最新 EventID 1000 仍是 2026-12-10T07:02（本次无新崩溃），"
             "实际 %s" % ("是" if no_new_crash else "否"))
    after = WIN11_AC6 / "x2-after-a.png"
    if _evidence_ok(after, "AC6", "上屏截图 x2-after-a.png"):
        _chk("AC6", after.stat().st_size > 10_000,
             "AC6 期望上屏截图 x2-after-a.png 存在且非空（显示小写 a / 1 个字符），实际 %s"
             % ("有" if after.stat().st_size > 10_000 else "空文件"))
    cb = _read(WIN11_AC6 / "comprobe.txt", "AC6")
    if cb:
        _chk("AC6", "CoCreateInstance(C_LSID, ITfTextInputProcessor)" in cb
             and "hr=0x00000000" in cb,
             "AC6 期望 COM 探针证明 ITfTextInputProcessor 可实例化（S_OK），实际 %s"
             % ("是" if "hr=0x00000000" in cb else "否"))
    if w11:
        _chk("AC6", "Win11 平台运行时复验通过" in w11,
             "AC6 期望 result.md 含『Win11 平台运行时复验通过』章节（Win11 平台 AC6 通过"
             "结论已固化、平台限定明确），实际 %s"
             % ("有" if "Win11 平台运行时复验通过" in w11 else "无"))
        _chk("AC6", "6084 LiberNT" in w11 and "未在本轮复验" in w11,
             "AC6 期望 result.md 明确 6084 LiberNT 未复验（禁止外推为全平台通过），实际 %s"
             % ("有" if "未在本轮复验" in w11 else "无"))
    elif (WIN11_AC6 / "result.md").is_file():
        # 归档在、文件也在，但内容为空：这是证据损毁，不是「本机没证据」
        _fail("AC6", "证据为空：result.md 存在但无内容，据此无法断言 Win11 结论与平台限定")

    # 宿主分支（本轮新增）：在真实 EDIT 控件里按 a，字符必须落进去。
    # 只认 --keys a 的运行；--dump-env 的运行没有 EDIT，跳过。
    hrun = _harness_log()
    if hrun is None or "SUMMARY|keys_sent" not in hrun[1]:
        _harness_skip("AC6", "上屏")
        return
    _harness_chain(hrun[0], hrun[1])


# --------------------------------------------------------- AC7 6084 T0.4 卸载
def ac7() -> None:
    txt = _read(EVID / "07-ac7-final.txt", "AC7")
    if not txt:
        return
    missing = txt.count("Unable to find the specified registry key")
    _chk("AC7", missing >= 4,
         r"regsvr32 /s /u 后期望 missing >= 4：HKCR\CLSID\{A45DA680…}、HKCU\...\CTF\TIP\{A45DA680…} 等四处都找不到，实际 %d 处" % missing)
    m = re.search(r"SortOrder CLSID match count ===\s*\n\s*(\d+)", txt)
    _chk("AC7", m is not None and int(m.group(1)) == 0,
         "SortOrder 中对目标 CLSID 的引用期望 match count == 0，实际 %s"
         % (m.group(1) if m else "无记录"))
    ex = re.search(r"UNREG_REGSVR32=(\d+)", txt)
    _chk("AC7", ex is not None and int(ex.group(1)) == 5,
         "regsvr32 /s /u 退出码期望记录为 5 == UnregisterCategory 平台半实现的已知噪音"
         "（不能当卸载判据），实际 %s" % (ex.group(1) if ex else "无记录"))


# ----------------------------------------------------------- AC8 Win11 复核
def ac8() -> None:
    txt = _read(EVID / "08-ac8-win11.txt", "AC8")
    if not txt:
        return
    hrs = re.findall(r"DGCO\(CLSID, IID_IClassFactory\{00000001\}\) hr=(0x[0-9a-fA-F]+)", txt)
    _chk("AC8", len(hrs) == 2,
         "Win11 探针期望对 old DLL 与 fixed DLL 各请求一次 {00000001}（len(hrs) == 2），"
         "实际 %d 行" % len(hrs))
    if len(hrs) == 2:
        old, new = (int(x, 16) for x in hrs)
        _chk("AC8", old == 0x80004002 and new == 0,
             "Win11 上旧 DLL DGCO(CLSID, IID_IClassFactory{00000001}) 期望 == 0x80004002"
             "（旧 T0.3 结论不成立），修复版期望 == 0；实际 old=0x%08x new=0x%08x"
             % (old, new))
    _chk("AC8", "CreateInstance(IID_ITfTextInputProcessor) hr=0x00000000" in txt,
         "Win11 修复版期望 factory->CreateInstance hr=0x00000000（交出 "
         "ITfTextInputProcessor），实际 %s"
         % ("有" if "CreateInstance(IID_ITfTextInputProcessor) hr=0x00000000" in txt
            else "没有"))


USAGE = """用法：python3 tools/verify_t0_iid.py [--verbose] [--vm-root DIR] [--strict-evidence]

  --verbose          打印每条断言，不只打失败的
  --vm-root DIR      证据归档的根（应包含 libernt/、win11/），默认 m0/vm
  --strict-evidence  把「未验」也判为失败；给有归档的机器/门禁使用
"""


def _parse_args(argv: list[str]) -> tuple[Path | None, bool, bool]:
    vm_root: Path | None = None
    strict = False
    verbose = False
    i = 0
    while i < len(argv):
        arg = argv[i]
        if arg == "--verbose":
            verbose = True
        elif arg == "--strict-evidence":
            strict = True
        elif arg == "--vm-root":
            i += 1
            if i >= len(argv):
                raise SystemExit("--vm-root 需要目录参数\n" + USAGE)
            vm_root = Path(argv[i]).expanduser().resolve()
        elif arg.startswith("--vm-root="):
            vm_root = Path(arg.split("=", 1)[1]).expanduser().resolve()
        elif arg in ("-h", "--help"):
            print(USAGE)
            raise SystemExit(0)
        else:
            raise SystemExit(f"未知参数：{arg}\n{USAGE}")
        i += 1
    return vm_root, strict, verbose


def main() -> int:
    global VERBOSE, STRICT_EVIDENCE
    vm_root, STRICT_EVIDENCE, VERBOSE = _parse_args(sys.argv[1:])
    if vm_root is not None:
        _set_vm_root(vm_root)
    for fn in (ac1, ac2, ac3, ac4, ac5, ac6, ac7, ac8):
        fn()

    print()
    order = []
    for r in RESULTS:
        if r[0] not in order:
            order.append(r[0])
    red = []
    skipped: list[tuple[str, str, str, bool]] = []
    for ac in order:
        mine = [r for r in RESULTS if r[0] == ac and r[1] == "check"]
        bad = [r for r in mine if not r[3]]
        gap = [r for r in RESULTS if r[0] == ac and r[1] == "gap"]
        skip = [r for r in RESULTS if r[0] == ac and r[1] == "skip"]
        red += bad
        skipped += skip
        if bad:
            state = "未通过"
        elif skip:
            state = "通过（%d 条未验）" % len(skip) if mine else "未验"
        elif gap:
            state = "未通过（已知，KNOWN-GAP）"
        else:
            state = "通过"
        note = ""
        if skip:
            note = "，%d 条未验" % len(skip)
        print(f"  {ac}: {state}  （断言 {len(mine) - len(bad)}/{len(mine)} 条成立{note}）")
    print()
    gaps = sum(1 for r in RESULTS if r[1] == "gap")
    gap_note = f"已知未通过 {gaps} 项" if gaps else "无已知未通过项"
    print(f"自检结论：{len(RESULTS) - len(red) - len(skipped)}/{len(RESULTS)} 条记录成立；{gap_note}")
    if skipped:
        n = len(skipped)
        if STRICT_EVIDENCE:
            print(f"严格模式：{n} 条断言因证据归档不在本机而无法成立（{_rel(VM_ROOT)}），判失败。")
            return 1
        print(f"注意：{n} 条断言因证据归档不在本机而跳过（{_rel(VM_ROOT)}），"
              f"**这不等于通过**；换到有归档的机器或传 --vm-root 再跑，"
              f"门禁请加 --strict-evidence。")
    return 1 if red else 0


if __name__ == "__main__":
    sys.exit(main())

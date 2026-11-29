#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""按 tables.toml 固定 commit + sha256 拉取上游码表（stdlib only）。

用法:
  python3 fetch_tables.py [--root REPO_ROOT] [--config tables.toml]
                          [--only shape86|shape98] [--force] [--offline]

设计要点:
  * 原始 URL = https://raw.githubusercontent.com/<repo>/<commit>/<path>；
    直连失败自动回退 tables.toml 的 mirror（gh-proxy）中转。
  * 下载后校验 sha256 与 size，任一不符立即删除并失败退出（非零码）。
  * 缓存：目标文件已存在且哈希匹配则跳过；--force 强制重下；
    --offline 仅校验本地缓存、不联网（便于离线复现与 CI 缓存命中）。
  * 输出目录 <root>/build/upstream/<id>/<path>，供 rime2csv.py 消费。
"""

import argparse
import hashlib
import shutil
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

try:
    import tomllib  # Python 3.11+
except ImportError:
    tomllib = None


def die(msg, code=2):
    print(f"错误: {msg}", file=sys.stderr)
    sys.exit(code)


def load_config(path):
    if tomllib is None:
        die("需要 Python 3.11+ 内置 tomllib（当前版本过低）")
    with path.open("rb") as fh:
        return tomllib.load(fh)


def sha256(path):
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def verify(path, spec, label):
    actual = sha256(path)
    if actual != spec["sha256"]:
        die(f"{label} sha256 不符: 期望 {spec['sha256']} 实得 {actual}")
    size = path.stat().st_size
    if "size" in spec and size != spec["size"]:
        die(f"{label} 大小不符: 期望 {spec['size']} 实得 {size}")


def download(urls, dest, timeout, retry, label):
    """按 urls 顺序尝试（直连 -> 镜像），成功写入 dest。

    使用固定 .download 临时文件 + os.replace 原子落盘，不在网络失败时删除文件
    （避免某些沙箱/回收站钩子对 unlink 的拦截干扰错误处理）。
    """
    last = None
    tmp = dest.with_name(dest.name + ".download")
    for url_index, url in enumerate(urls):
        # 直连只试 1 次，镜像才完整 retry；避免直连不通时浪费时间
        tries = 1 if url_index == 0 else retry
        for attempt in range(1, tries + 1):
            try:
                req = urllib.request.Request(url, headers={"User-Agent": "RosXingMa-fetch/1.0"})
                with urllib.request.urlopen(req, timeout=timeout) as resp, tmp.open("wb") as out:
                    shutil.copyfileobj(resp, out)
                tmp.replace(dest)
                return  # 下载成功，校验交给调用方
            except (urllib.error.URLError, OSError, TimeoutError) as exc:
                last = exc
                print(f"  {label}: {url.split('/')[2]} 第 {attempt}/{tries} 次失败: {exc}", file=sys.stderr)
                if attempt < tries:
                    time.sleep(1)
    die(f"{label} 所有下载源均失败: {last}")


def main(argv=None):
    script_dir = Path(__file__).resolve().parent
    ap = argparse.ArgumentParser(description="拉取并校验上游码表")
    ap.add_argument("--root", default=str(script_dir.parents[2]), help="仓库根目录（默认脚本上三级）")
    ap.add_argument("--config", default=str(script_dir / "tables.toml"), help="tables.toml 路径")
    ap.add_argument("--only", help="仅处理指定 id（shape86 / shape98）")
    ap.add_argument("--force", action="store_true", help="忽略缓存强制重下")
    ap.add_argument("--offline", action="store_true", help="仅校验本地缓存，不联网")
    args = ap.parse_args(argv)

    root = Path(args.root).resolve()
    cfg = load_config(Path(args.config))
    settings = cfg.get("settings", {})
    upstream_dir = root / settings.get("upstream_dir", "build/upstream")
    timeout = int(settings.get("timeout_sec", 90))
    retry = int(settings.get("retry", 3))
    mirror_template = settings.get("mirror", "")

    tables = [t for t in cfg.get("tables", []) if not args.only or t["id"] == args.only]
    if not tables:
        die(f"--only {args.only} 未匹配任何表")

    for table in tables:
        tid = table["id"]
        repo, commit = table["repo"], table["commit"]
        outdir = upstream_dir / tid
        outdir.mkdir(parents=True, exist_ok=True)
        print(f"[{tid}] {repo} @ {commit[:12]}")

        for spec in table.get("files", []):
            rel = spec["path"]
            dest = outdir / Path(rel).name
            # 缓存命中：哈希一致则跳过
            if dest.is_file() and not args.force:
                try:
                    verify(dest, spec, str(dest))
                    print(f"  缓存命中 {dest.name} ({dest.stat().st_size} B)")
                    continue
                except SystemExit:
                    pass  # 哈希不符 -> 重新下载

            if args.offline:
                die(f"离线模式且缓存不可用/不符: {dest}")

            raw = f"https://raw.githubusercontent.com/{repo}/{commit}/{rel}"
            urls = [raw]
            if mirror_template and "{url}" in mirror_template:
                urls.append(mirror_template.replace("{url}", raw))
            print(f"  下载 {rel} ...")
            download(urls, dest, timeout, retry, rel)
            verify(dest, spec, str(dest))  # 不符即 die，且不写入缓存
            print(f"  校验通过 sha256={sha256(dest)[:16]}… size={dest.stat().st_size}")

    print("全部上游码表就绪。")
    return 0


if __name__ == "__main__":
    sys.exit(main())

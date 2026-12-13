"""M3 100-char paragraph stress: commit a run of words into Notepad.

Each entry is one pinyin run; Space commits the top candidate and closes the
composition, so the next run starts clean. Screenshots are taken every batch
so the transcript can be read back from evidence.
"""
import sys
import time

sys.path.insert(0, "m0/vm")
from qmp import QMP  # noqa: E402

# 101 expected characters, in order.
WORDS = [
    # sentence 1 (60 chars)
    "jintian", "tianqi", "henhao", "women", "yiqi", "qu", "gongyuan",
    "sanbu", "kanjian", "henduo", "pengyou", "tamen", "zhengzai", "xuexi",
    "zhongwen", "shuru", "fangfa", "dajia", "juede", "zhege", "shuru",
    "fa", "zhende", "henhao", "yong", "erqie", "dazi", "sudu", "henkuai",
    "xinqing", "ye", "biande", "hen", "hao",
    # sentence 2 (28 chars)
    "meitian", "zaoshang", "wo", "dou", "hui", "lai", "zheli", "dushu",
    "xiezi", "ting", "yinyue", "kan", "fengjing", "shenghuo", "feichang",
    "anjing", "shufu",
    # sentence 3 (13 chars)
    "xinli", "chongman", "xiwang", "mingtian", "genghao", "le", "jixu",
]

SHOT = "m0/vm/evidence/m3m5/steps/%s.png"


def main() -> int:
    q = QMP("127.0.0.1", 6611)
    q.key(["esc"])          # drop any leftover composition
    time.sleep(0.5)
    q.shot(SHOT % "240-paragraph-start")
    for i, pinyin in enumerate(WORDS, 1):
        q.type_text(pinyin)
        time.sleep(0.25)
        q.key(["spc"])
        time.sleep(0.22)
        if i % 12 == 0 or i == len(WORDS):
            q.shot(SHOT % ("241-paragraph-%03d" % i))
            print("batch shot at word", i, pinyin)
    q.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

// RosPinyin - local diagnostic only (git-excluded under m0/).
// Times the exact load chain used by both dat_source_win.cpp and
// dat_source_haiku.cpp, broken into phases, to answer: is the 8.18 s
// "scheme warm-up" an intrinsic cost of the algorithm or a Haiku/QEMU
// environment artifact?
//
// Build (host, native):
//   g++ -std=c++17 -O2 -I framework/include -I pinyin/include \
//       m0/bench/load_timing.cpp \
//       build-host/framework/libimfw-engine.a \
//       build-host/pinyin/librospinyin-engine.a -o m0/bench/load_timing.exe

#include <imfw/code_table.hpp>
#include <rospinyin/lexicon_guard.hpp>
#include <rospinyin/pinyin.hpp>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using Clock = std::chrono::steady_clock;
static double ms(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

static std::vector<char> read_all(const char* path) {
    std::ifstream f(path, std::ios::binary);
    f.seekg(0, std::ios::end);
    auto n = f.tellg();
    f.seekg(0);
    std::vector<char> b(static_cast<std::size_t>(n));
    f.read(b.data(), n);
    return b;
}

int main(int argc, char** argv) {
    const char* dat = argc > 1 ? argv[1] : "m0/share/haiku-build/data/rospinyin.dat";
    const char* lex = argc > 2 ? argv[2] : "m0/share/haiku-build/data/rospinyin-lexicon.dat";

    auto t0 = Clock::now();
    auto dat_bytes = read_all(dat);
    auto t1 = Clock::now();
    auto lex_bytes = read_all(lex);
    auto t2 = Clock::now();

    imfw::CodeTable table;
    auto n1 = table.load_dat(
        std::string_view(dat_bytes.data(), dat_bytes.size()),
        &rospinyin::pinyin::syllable_of);
    auto t3 = Clock::now();

    auto status = rospinyin::lexicon::classify(
        reinterpret_cast<const std::uint8_t*>(lex_bytes.data()), lex_bytes.size());
    auto t4 = Clock::now();

    auto n2 = table.load_lexicon_dat(
        std::string_view(lex_bytes.data(), lex_bytes.size()),
        &rospinyin::pinyin::syllable_of);
    auto t5 = Clock::now();

    std::printf("read rospinyin.dat   : %8.2f ms  (%zu bytes)\n",
                ms(t0, t1), dat_bytes.size());
    std::printf("read lexicon.dat     : %8.2f ms  (%zu bytes)\n",
                ms(t1, t2), lex_bytes.size());
    std::printf("load_dat (build idx) : %8.2f ms  (chars=%zu)\n",
                ms(t2, t3), n1);
    std::printf("classify (SHA-256)   : %8.2f ms  (status=%d)\n",
                ms(t3, t4), static_cast<int>(status));
    std::printf("load_lexicon_dat     : %8.2f ms  (words=%zu)\n",
                ms(t4, t5), n2);
    std::printf("-----------------------------------------\n");
    std::printf("TOTAL                : %8.2f ms\n", ms(t0, t5));
    return 0;
}

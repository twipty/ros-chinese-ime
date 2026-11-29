// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// mkdat-shape: compile a canonical CSV / TSV text table into shape.dat v2.
// Exit codes follow TABLE-IMPORT-SPEC §11:
//   0 success / 1 usage / 2 parse / 3 validation / 4 IO / 6 unsupported.

#include <roxingma/dat_writer.hpp>
#include <roxingma/table_io.hpp>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

void usage() {
    std::cerr << "usage: mkdat-shape --in <csv|tsv> --out <shape.dat>\n"
                 "  [--name N] [--max-code-len 1..8] [--auto-commit 0|1|2]\n";
}

std::string extension_of(const std::string& path) {
    const auto dot = path.find_last_of('.');
    return dot == std::string::npos ? std::string() : path.substr(dot);
}

int parse_u32(const std::string& s, unsigned& out) {
    if (s.empty()) return 1;
    unsigned long value = 0;
    for (const char c : s) {
        if (c < '0' || c > '9') return 1;
        value = value * 10 + static_cast<unsigned>(c - '0');
        if (value > 0xFFFFFFFFul) return 1;
    }
    out = static_cast<unsigned>(value);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::string input, output, name = "ImportedShape";
    unsigned max_code_len = 0, auto_commit = 0;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const auto value = [&](std::string& target) -> bool {
            if (i + 1 >= argc) return false;
            target = argv[++i];
            return true;
        };
        if (arg == "--in") {
            if (!value(input)) return usage(), 1;
        } else if (arg == "--out") {
            if (!value(output)) return usage(), 1;
        } else if (arg == "--name") {
            if (!value(name)) return usage(), 1;
        } else if (arg == "--max-code-len") {
            std::string v;
            if (!value(v) || parse_u32(v, max_code_len)) return usage(), 1;
        } else if (arg == "--auto-commit") {
            std::string v;
            if (!value(v) || parse_u32(v, auto_commit)) return usage(), 1;
        } else if (arg == "--help" || arg == "-h") {
            usage();
            return 0;
        } else {
            std::cerr << "unknown option: " << arg << "\n";
            usage();
            return 1;
        }
    }
    if (input.empty() || output.empty()) return usage(), 1;
    if (max_code_len > 8 || auto_commit > 2) return usage(), 1;

    std::ifstream in(input, std::ios::binary);
    if (!in) {
        std::cerr << "cannot read: " << input << "\n";
        return 4;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    if (in.bad()) {
        std::cerr << "read failed: " << input << "\n";
        return 4;
    }

    std::string hint;
    const auto format = roxingma::tableio::detect_format(buffer.str(),
                                                         extension_of(input), hint);
    if (format == roxingma::tableio::Format::Unsupported) {
        std::cerr << "unsupported format" << (hint.empty() ? "" : ": ") << hint << "\n";
        return 6;
    }

    roxingma::tableio::ParseOptions options;
    options.name = name;
    options.max_code_len = static_cast<std::uint8_t>(max_code_len);
    options.auto_commit = static_cast<std::uint8_t>(auto_commit);
    auto parsed = roxingma::tableio::parse(buffer.str(), format, options);
    if (!parsed.error.empty()) {
        std::cerr << parsed.report() << "\n";
        return parsed.error == "no valid entries" ||
                       parsed.error == "alphabet too small" ||
                       parsed.error == "max_code_len out of range" ||
                       parsed.error == "invalid max_code_len option"
                   ? 3
                   : 2;
    }

    const auto entries = roxingma::tableio::normalize(std::move(parsed.entries));
    roxingma::tableio::DatOptions dat_options;
    dat_options.name = name;
    dat_options.alphabet = parsed.alphabet;
    dat_options.max_code_len = parsed.max_code_len;
    dat_options.auto_commit = options.auto_commit;
    dat_options.source = input;
    const auto dat = roxingma::tableio::build_dat(entries, dat_options);
    if (!dat.ok) {
        std::cerr << "dat build failed: " << dat.error << "\n";
        return 3;
    }

    std::ofstream out(output, std::ios::binary | std::ios::trunc);
    if (!out) {
        std::cerr << "cannot write: " << output << "\n";
        return 4;
    }
    out.write(dat.bytes.data(), static_cast<std::streamsize>(dat.bytes.size()));
    out.close();
    if (!out) {
        std::cerr << "write failed: " << output << "\n";
        return 4;
    }

    std::cout << "wrote " << output << " (" << dat.bytes.size() << " bytes, "
              << entries.size() << " entries, " << parsed.rejects.size()
              << " rejected lines)\n";
    return 0;
}

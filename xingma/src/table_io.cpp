// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT

#include <roxingma/table_io.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <map>
#include <set>
#include <string_view>

namespace roxingma {
namespace tableio {
namespace {

constexpr std::size_t kMaxTextCodePoints = 32;

bool decode_utf8_impl(std::string_view bytes, std::u32string& out) {
    out.clear();
    out.reserve(bytes.size());
    std::size_t i = 0;
    while (i < bytes.size()) {
        const auto lead = static_cast<unsigned char>(bytes[i]);
        char32_t cp = 0;
        std::size_t extra = 0;
        if (lead < 0x80) {
            cp = lead;
        } else if ((lead & 0xE0) == 0xC0) {
            cp = lead & 0x1Fu;
            extra = 1;
        } else if ((lead & 0xF0) == 0xE0) {
            cp = lead & 0x0Fu;
            extra = 2;
        } else if ((lead & 0xF8) == 0xF0) {
            cp = lead & 0x07u;
            extra = 3;
        } else {
            return false;
        }
        if (i + extra >= bytes.size()) return false;
        for (std::size_t k = 1; k <= extra; ++k) {
            const auto cont = static_cast<unsigned char>(bytes[i + k]);
            if ((cont & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cont & 0x3Fu);
        }
        if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) ||
            (extra == 3 && cp < 0x10000) ||
            (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) {
            return false;
        }
        out.push_back(cp);
        i += extra + 1;
    }
    return true;
}

std::string trim(std::string_view s) {
    std::size_t begin = 0;
    std::size_t end = s.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(s[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return std::string(s.substr(begin, end - begin));
}

std::string lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
    }
    return s;
}

// A code is lowercase by spec; uppercase text like "A" must not be mistaken
// for one during column-order guessing.
bool looks_like_code(std::string_view s) {
    if (s.empty() || s.size() > 8) return false;
    for (const char c : s) {
        if (c < 'a' || c > 'z') return false;
    }
    return true;
}

struct Row {
    std::vector<std::string> fields;
    std::uint32_t line = 0;
};

enum class SepMode { Comma, Tab, Whitespace };

std::vector<Row> split_rows(const std::string& text, SepMode mode) {
    std::vector<Row> rows;
    Row current;
    std::string field;
    bool in_quotes = false;
    bool field_started = false;
    std::uint32_t line = 1;
    std::uint32_t row_line = 1;

    const auto push_field = [&]() {
        current.fields.push_back(field);
        field.clear();
        field_started = false;
    };
    const auto push_row = [&]() {
        if (!current.fields.empty() || !field.empty()) {
            push_field();
            current.line = row_line;
            rows.push_back(std::move(current));
            current = Row{};
        }
    };

    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (mode == SepMode::Whitespace) {
            if (c == '\n' || c == '\r') {
                if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
                push_row();
                ++line;
                row_line = line;
            } else if (std::isspace(static_cast<unsigned char>(c))) {
                if (!field.empty()) push_field();
            } else {
                field.push_back(c);
            }
            continue;
        }

        if (in_quotes) {
            if (c == '"') {
                if (i + 1 < text.size() && text[i + 1] == '"') {
                    field.push_back('"');
                    ++i;
                } else {
                    in_quotes = false;
                }
            } else {
                if (c == '\n') ++line;
                field.push_back(c);
            }
            continue;
        }

        const char sep = mode == SepMode::Comma ? ',' : '\t';
        if (c == '"' && !field_started) {
            in_quotes = true;
            field_started = true;
        } else if (c == sep) {
            push_field();
        } else if (c == '\n' || c == '\r') {
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
            push_row();
            ++line;
            row_line = line;
        } else {
            field.push_back(c);
            field_started = true;
        }
    }
    if (in_quotes) return {};  // unterminated quote: whole-file parse failure
    push_row();
    return rows;
}

std::string strip_bom(std::string content) {
    if (content.size() >= 3 &&
        static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB &&
        static_cast<unsigned char>(content[2]) == 0xBF) {
        return content.substr(3);
    }
    return content;
}

bool parse_weight(std::string_view s, std::uint32_t& weight) {
    if (s.empty()) return false;
    std::uint64_t value = 0;
    for (const char c : s) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + static_cast<unsigned>(c - '0');
        if (value > 0xFFFFFFFFull) return false;
    }
    weight = static_cast<std::uint32_t>(value);
    return true;
}

}  // namespace

bool decode_utf8(std::string_view bytes, std::u32string& out) {
    return decode_utf8_impl(bytes, out);
}

std::string encode_utf8(const std::u32string& text) {
    std::string out;
    for (const char32_t cp : text) {
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

Format detect_format(const std::string& content, const std::string& extension,
                     std::string& hint) {
    hint.clear();
    if (content.compare(0, 3, "BZh") == 0) {
        hint = "检测到 bzip2 压缩表，请先运行 xingma/tools/table-convert/bz2csv.py";
        return Format::Unsupported;
    }
    if (content.compare(0, 15, "SQLite format 3") == 0) {
        hint = "检测到 sqlite 码表，请先运行 xingma/tools/table-convert/ibusdb2csv.py";
        return Format::Unsupported;
    }
    const std::string ext = lower(extension);
    if (ext == ".mb") {
        hint = "fcitx 4 二进制码表永久不支持，请改用 fcitx 5 文本表";
        return Format::Unsupported;
    }
    if (content.find("BEGIN_DEFINITION") != std::string::npos) {
        hint = "检测到 ibus-table 源表，P5 阶段支持";
        return Format::Unsupported;
    }
    if (content.find("columns:") != std::string::npos &&
        content.find("...") != std::string::npos) {
        hint = "检测到 Rime 字典，请先运行 xingma/tools/table-convert/rime2csv.py";
        return Format::Unsupported;
    }
    if (content.find("[数据]") != std::string::npos ||
        content.find("[Data]") != std::string::npos) {
        hint = "检测到 fcitx 文本表，P5 阶段支持";
        return Format::Unsupported;
    }
    if (ext == ".csv") return Format::Csv;
    if (ext == ".tsv" || ext == ".txt") return Format::Tsv;
    return Format::Unsupported;
}

ParseResult parse(const std::string& raw_content, Format format,
                  const ParseOptions& options) {
    ParseResult result;
    if (format != Format::Csv && format != Format::Tsv) {
        result.error = "unsupported format";
        return result;
    }
    const std::string content = strip_bom(raw_content);

    // TSV: tab优先；无 tab 时用连续空格。同一文件内一致。
    SepMode mode = SepMode::Comma;
    if (format == Format::Tsv) {
        const std::size_t first = content.find_first_not_of("\r\n");
        std::string sample = first == std::string::npos
                                 ? std::string()
                                 : content.substr(first, content.find('\n', first) - first);
        mode = sample.find('\t') != std::string::npos ? SepMode::Tab
                                                      : SepMode::Whitespace;
    }

    const std::vector<Row> rows = split_rows(content, mode);
    if (rows.empty()) {
        result.error = "no data rows";
        return result;
    }
    result.total_lines = rows.size();
    if (rows.size() > options.max_lines) {
        result.error = "too many lines";
        return result;
    }

    // 表头识别：跳过开头的注释/空行后再看第一行数据（大小写不敏感）。
    int code_col = 0, text_col = 1, weight_col = -1, type_col = -1;
    std::size_t data_begin = 0;
    const auto is_comment = [](const Row& row) {
        if (row.fields.empty()) return true;
        const std::string f = trim(row.fields[0]);
        // An empty first column followed by more fields is a bad row, not a
        // comment: it must reach validation and be reported as a reject.
        if (row.fields.size() > 1 && f.empty()) return false;
        return f.empty() || f[0] == '#';
    };
    while (data_begin < rows.size() && is_comment(rows[data_begin])) ++data_begin;
    if (data_begin >= rows.size()) {
        result.error = "no data rows";
        return result;
    }
    const auto& first = rows[data_begin];
    int header_code = -1, header_text = -1, header_weight = -1, header_type = -1;
    for (std::size_t i = 0; i < first.fields.size(); ++i) {
        const std::string name = lower(trim(first.fields[i]));
        if (name == "code") header_code = static_cast<int>(i);
        else if (name == "text") header_text = static_cast<int>(i);
        else if (name == "weight") header_weight = static_cast<int>(i);
        else if (name == "type") header_type = static_cast<int>(i);
    }
    const bool has_header = header_code >= 0 || header_text >= 0;
    if (has_header) {
        if (header_code < 0 || header_text < 0) {
            result.error = "header missing code/text column";
            return result;
        }
        code_col = header_code;
        text_col = header_text;
        weight_col = header_weight;
        type_col = header_type;
        ++data_begin;
    } else {
        // 列序猜测：第二列像编码且第一列不像 → 交换。
        if (first.fields.size() >= 2 && looks_like_code(trim(first.fields[1])) &&
            !looks_like_code(trim(first.fields[0]))) {
            code_col = 1;
            text_col = 0;
        }
        if (first.fields.size() >= 3) weight_col = 2;
        if (first.fields.size() >= 4) type_col = 3;
    }

    std::set<char> alphabet_set;
    std::size_t max_len = 0;
    for (std::size_t i = data_begin; i < rows.size(); ++i) {
        const Row& row = rows[i];
        if (row.fields.empty()) continue;
        const std::string first_field = trim(row.fields[0]);
        if (row.fields.size() <= 1 && first_field.empty()) continue;  // 空行
        if (!first_field.empty() && first_field[0] == '#') continue;  // 注释行

        if (static_cast<std::size_t>(code_col) >= row.fields.size() ||
            static_cast<std::size_t>(text_col) >= row.fields.size()) {
            result.rejects.push_back({row.line, "missing columns"});
            continue;
        }
        const std::string code = lower(trim(row.fields[code_col]));
        if (code.empty()) {
            result.rejects.push_back({row.line, "empty code"});
            continue;
        }
        if (!looks_like_code(code)) {
            result.rejects.push_back({row.line, "code contains non-letter"});
            continue;
        }
        std::u32string text;
        if (!decode_utf8_impl(trim(row.fields[text_col]), text) || text.empty()) {
            result.rejects.push_back({row.line, "invalid or empty text"});
            continue;
        }
        if (text.size() > kMaxTextCodePoints) {
            result.rejects.push_back({row.line, "text too long"});
            continue;
        }
        bool control = false;
        for (const char32_t cp : text) {
            if (cp < 0x20 || cp == 0x7F) { control = true; break; }
        }
        if (control) {
            result.rejects.push_back({row.line, "control character in text"});
            continue;
        }

        std::uint32_t weight = 0;
        std::uint8_t type = 0;
        if (weight_col >= 0 && static_cast<std::size_t>(weight_col) < row.fields.size() &&
            !trim(row.fields[weight_col]).empty()) {
            if (!parse_weight(trim(row.fields[weight_col]), weight)) {
                result.rejects.push_back({row.line, "invalid weight"});
                continue;
            }
        }
        if (type_col >= 0 && static_cast<std::size_t>(type_col) < row.fields.size() &&
            !trim(row.fields[type_col]).empty()) {
            const std::string raw_type = lower(trim(row.fields[type_col]));
            if (raw_type == "single") type = 0;
            else if (raw_type == "word") type = 1;
            else if (raw_type == "auto") type = text.size() >= 2 ? 1 : 0;
            else {
                result.rejects.push_back({row.line, "invalid type"});
                continue;
            }
        } else {
            type = text.size() >= 2 ? 1 : 0;
        }

        // weight 越大越靠前；rank>=1；无权重时按行序。
        const std::uint32_t rank = (weight_col >= 0 &&
                                    static_cast<std::size_t>(weight_col) < row.fields.size() &&
                                    !trim(row.fields[weight_col]).empty())
                                       ? 65535u - std::min(weight, 65534u)
                                       : static_cast<std::uint32_t>(i + 1);
        for (const char c : code) alphabet_set.insert(c);
        max_len = std::max(max_len, code.size());
        result.entries.push_back(RawEntry{code, text, rank, type, 0,
                                          static_cast<std::uint32_t>(row.line)});
    }

    if (result.entries.empty()) {
        result.error = "no valid entries";
        return result;
    }
    if (alphabet_set.size() < 2) {
        result.error = "alphabet too small";
        return result;
    }
    if (max_len < 1 || max_len > 8) {
        result.error = "max_code_len out of range";
        return result;
    }
    if (options.max_code_len != 0 &&
        (options.max_code_len < 1 || options.max_code_len > 8)) {
        result.error = "invalid max_code_len option";
        return result;
    }
    for (const char c : alphabet_set) result.alphabet.push_back(c);
    result.max_code_len = options.max_code_len != 0 ? options.max_code_len
                                                    : static_cast<std::uint8_t>(max_len);
    for (const auto& entry : result.entries) {
        if (entry.code.size() > result.max_code_len) {
            result.rejects.push_back({entry.src_line, "code longer than max_code_len"});
        }
    }
    // Drop entries that fail the override check; rejects already recorded.
    std::vector<RawEntry> kept;
    kept.reserve(result.entries.size());
    for (const auto& entry : result.entries) {
        if (entry.code.size() <= result.max_code_len) kept.push_back(entry);
    }
    result.entries = std::move(kept);
    if (result.entries.empty()) {
        result.error = "all entries exceed max_code_len";
        return result;
    }
    result.ok = true;
    return result;
}

std::vector<RawEntry> normalize(std::vector<RawEntry> entries) {
    std::sort(entries.begin(), entries.end(), [](const RawEntry& a, const RawEntry& b) {
        if (a.code != b.code) return a.code < b.code;
        if (a.rank != b.rank) return a.rank < b.rank;
        return a.text < b.text;
    });
    std::vector<RawEntry> out;
    out.reserve(entries.size());
    for (auto& entry : entries) {
        if (!out.empty() && out.back().code == entry.code &&
            out.back().text == entry.text) {
            continue;  // smallest rank wins (sorted order guarantees it)
        }
        out.push_back(std::move(entry));
    }
    return out;
}

std::string ParseResult::report() const {
    std::string out = "format parse: ";
    out += ok ? "OK" : "FAILED";
    out += "\nlines: " + std::to_string(total_lines);
    out += "\nvalid entries: " + std::to_string(entries.size());
    out += "\nrejected lines: " + std::to_string(rejects.size());
    if (!error.empty()) out += "\nerror: " + error;
    return out;
}

}  // namespace tableio
}  // namespace roxingma

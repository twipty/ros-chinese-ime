// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT

#include <roxingma/shape_store.hpp>

#include <fstream>
#include <iterator>
#include <utility>

namespace roxingma {
namespace {

const NullTableSource& null_source() {
    static const NullTableSource instance;
    return instance;
}

bool read_file(const std::string& path, std::string& bytes) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    bytes.assign(std::istreambuf_iterator<char>(in),
                 std::istreambuf_iterator<char>());
    return in.good() || in.eof();
}

}  // namespace

// ---- MemoryTableSource --------------------------------------------------

void MemoryTableSource::set(TableDescriptor descriptor, std::string bytes) {
    descriptor_ = std::move(descriptor);
    bytes_ = std::move(bytes);
    has_table_ = true;
}

void MemoryTableSource::clear() noexcept {
    descriptor_ = TableDescriptor{};
    bytes_.clear();
    has_table_ = false;
}

bool MemoryTableSource::current(TableDescriptor& out) const {
    if (!has_table_) return false;
    out = descriptor_;
    return true;
}

bool MemoryTableSource::read(const std::string& path, std::string& bytes) const {
    if (!has_table_ || path != descriptor_.path) return false;
    bytes = bytes_;
    return true;
}

// ---- ShapeDatLoader -----------------------------------------------------

ShapeDatLoader::ShapeDatLoader() : reader_(read_file) {}

ShapeDatLoader::ShapeDatLoader(Reader reader) : reader_(std::move(reader)) {
    if (!reader_) reader_ = read_file;
}

bool ShapeDatLoader::load(const std::string& path,
                          std::shared_ptr<const ShapeTable>& out,
                          std::string& error) const {
    std::string bytes;
    if (!reader_(path, bytes)) {
        error = "cannot read dat: " + path;
        return false;
    }
    auto table = std::make_shared<ShapeTable>();
    if (table->load_dat(bytes) == 0) {
        error = "invalid shape.dat: " + path;
        return false;
    }
    out = std::move(table);
    error.clear();
    return true;
}

// ---- ShapeStore ---------------------------------------------------------

ShapeStore::ShapeStore()
    : source_(null_source()), loader_() {}

ShapeStore::ShapeStore(const TableSource& source, ShapeDatLoader loader)
    : source_(source), loader_(std::move(loader)) {}

bool ShapeStore::reload() {
    TableDescriptor next;
    if (!source_.current(next)) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!table_ && descriptor_.id.empty()) return true;
        table_.reset();
        descriptor_ = TableDescriptor{};
        last_error_.clear();
        return true;
    }

    // A single reload is a snapshot operation. The full revision/seqlock
    // protocol and LRU cache belong to P4; this layer only avoids rebuilding
    // an unchanged table.
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (table_ && descriptor_ == next) return true;
    }

    std::shared_ptr<const ShapeTable> loaded;
    std::string error;
    if (!loader_.load(next.path, loaded, error)) {
        // Never silently fall back to another table (plan §5.3 step 3).
        std::lock_guard<std::mutex> lock(mutex_);
        last_error_ = error;
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    table_ = std::move(loaded);
    descriptor_ = std::move(next);
    last_error_.clear();
    return true;
}

std::shared_ptr<const ShapeTable> ShapeStore::current() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return table_;
}

}  // namespace roxingma

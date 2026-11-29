// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Data layer for the shape scheme: a replaceable TableSource (where the
// active table lives), a validated dat loader, and a store that publishes
// immutable table snapshots to engine sessions. Windows-free on purpose so
// host tests exercise exactly the same code the .ime will use.

#pragma once

#include <roxingma/shape_table.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace roxingma {

// What a scheme needs to know to locate its active table. `id` empty means
// "no active table": the scheme then absorbs no keys at all (plan §5.4).
struct TableDescriptor {
    std::string id;
    std::string path;
    std::uint32_t revision = 0;

    bool operator==(const TableDescriptor& other) const noexcept {
        return id == other.id && path == other.path &&
               revision == other.revision;
    }
    bool operator!=(const TableDescriptor& other) const noexcept {
        return !(*this == other);
    }
};

// Where the active descriptor comes from. The Win32 registry-backed source
// arrives with the .ime assembly; this layer only needs the query.
class TableSource {
public:
    virtual ~TableSource() = default;
    // Returns false when there is no active table. Never throws.
    virtual bool current(TableDescriptor& out) const = 0;
};

// Default source: no table. Keeps "no dat installed" transparent instead of
// making the scheme swallow letters with nothing to show.
class NullTableSource final : public TableSource {
public:
    bool current(TableDescriptor&) const override { return false; }
};

// Test/demo source: a descriptor plus its dat bytes held in memory. The
// matching read() lets a ShapeDatLoader with an injected reader fetch them.
class MemoryTableSource final : public TableSource {
public:
    void set(TableDescriptor descriptor, std::string bytes);
    void clear() noexcept;
    bool current(TableDescriptor& out) const override;
    bool read(const std::string& path, std::string& bytes) const;

private:
    TableDescriptor descriptor_;
    std::string bytes_;
    bool has_table_ = false;
};

// Validates a shape.dat v2 file and returns a self-contained snapshot.
// A failed load produces no table (the store keeps its previous one).
class ShapeDatLoader {
public:
    using Reader =
        std::function<bool(const std::string& path, std::string& bytes)>;

    ShapeDatLoader();
    explicit ShapeDatLoader(Reader reader);

    bool load(const std::string& path,
              std::shared_ptr<const ShapeTable>& out,
              std::string& error) const;

private:
    Reader reader_;
};

// Publishes one immutable table snapshot at a time. `reload()` is the only
// mutation point: it is called by Scheme::reload_data() (framework rebuild
// path), never from the key hot path. Failed reloads leave the old table in
// place and record last_error().
class ShapeStore {
public:
    ShapeStore();
    explicit ShapeStore(const TableSource& source, ShapeDatLoader loader = {});

    // Re-reads the source. Returns false only when a *new* table failed to
    // load; "no active table" is a valid state and returns true.
    bool reload();

    std::shared_ptr<const ShapeTable> current() const noexcept;
    const TableDescriptor& descriptor() const noexcept {
        return descriptor_;
    }
    const std::string& last_error() const noexcept { return last_error_; }

private:
    const TableSource& source_;
    ShapeDatLoader loader_;
    std::shared_ptr<const ShapeTable> table_;
    TableDescriptor descriptor_;
    std::string last_error_;
    mutable std::mutex mutex_;
};

}  // namespace roxingma

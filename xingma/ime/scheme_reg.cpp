// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Assembly glue: the only thing that distinguishes rosxingma.ime from the
// shared framework host. Defines scheme_factory() for SchemeRegistry; every
// object here is built on the first query (IMM32's first key), never in
// DllMain.

#include <imfw/scheme_registry.hpp>

#include <roxingma/shape_scheme.hpp>
#include <roxingma/shape_store.hpp>
#include <roxingma/table_source_win.hpp>

namespace imfw {

Scheme* scheme_factory() {
    static roxingma::Win32TableSource source;
    static roxingma::ShapeDatLoader loader(roxingma::win32_dat_reader);
    static roxingma::ShapeStore store(source, loader);
    static roxingma::ShapeScheme scheme(store);
    // One read on first use: no table installed is a valid, transparent state.
    static const bool initialized = [] {
        (void)store.reload();
        return true;
    }();
    (void)initialized;
    return &scheme;
}

}  // namespace imfw

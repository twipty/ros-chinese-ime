// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Remote data-pack locations for the optional 86 table. The release manager
// MUST replace the ZIP URL with the actual asset before publishing; until
// then the download fails and the GUI falls back to the releases page.

#pragma once

// A build may override the URL with -DROSXINGMA_PACK86_ZIP_URL=... (used by
// VM acceptance tests against a local HTTP server). The source default is
// always the public release asset.
#ifdef ROSXINGMA_PACK86_ZIP_URL_OVERRIDE
#define ROSXINGMA_PACK86_ZIP_URL ROSXINGMA_PACK86_ZIP_URL_OVERRIDE
#else
#define ROSXINGMA_PACK86_ZIP_URL                                             \
    L"https://github.com/twipty/ros-chinese-ime/releases/latest/download/"   \
    L"RosXingMa-Pack-Shape86-v1.0.0.zip"
#endif

#define ROSXINGMA_PACK86_PAGE_URL                                            \
    L"https://github.com/twipty/ros-chinese-ime/releases"

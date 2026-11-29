// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Remote data-pack location for the optional 86 table. This is the published
// release asset (Rubus-v0.1.0); a build may override it for VM acceptance
// tests against a local HTTP server.

#pragma once

// A build may override the URL with -DROSXINGMA_PACK86_ZIP_URL=... (used by
// VM acceptance tests against a local HTTP server). The source default is the
// fixed release asset: `latest` must not be used here because a newer
// non-pack release would silently steal the download URL.
#ifdef ROSXINGMA_PACK86_ZIP_URL_OVERRIDE
#define ROSXINGMA_PACK86_ZIP_URL ROSXINGMA_PACK86_ZIP_URL_OVERRIDE
#else
#define ROSXINGMA_PACK86_ZIP_URL                                             \
    L"https://github.com/twipty/ros-chinese-ime/releases/download/"          \
    L"Rubus-v0.1.0/RosXingMa-Pack-Shape86-v1.0.0.zip"
#endif

#define ROSXINGMA_PACK86_PAGE_URL                                            \
    L"https://github.com/twipty/ros-chinese-ime/releases/tag/Rubus-v0.1.0"

// 0.0.17: SHA-256 whitelist for same-directory local pack discovery. A build
// may override it with -DROSXINGMA_PACK86_SHA256=<hex>[;<hex>...]. Multiple
// digests let later table variants be recognized without a logic change.
// The default is the shape86 v1.0.0 zip shipped with this source tree.
#ifndef ROSXINGMA_PACK86_SHA256_W
#define ROSXINGMA_PACK86_SHA256_W                                            \
    L"3f0edf50f770c75391ef51b5640f6b3d251b4b4800c7007451ce92ad2d1f735c"
#endif

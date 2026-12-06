// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Version stamped into rosxingma.ime. Follows xingma/docs/VERSIONING.md:
// pre-milestone builds count 0.0.N; the first milestone is reserved 0.1.0.
// Release tags use the 悬钩子 / rubus product prefix, e.g. "rubus-v0.2.0";
// tools/check_release_version.py compares this string to the tag verbatim.

#ifndef ROSXINGMA_VERSION_H
#define ROSXINGMA_VERSION_H

#define ROSXINGMA_VERSION_MAJOR 0
#define ROSXINGMA_VERSION_MINOR 2
#define ROSXINGMA_VERSION_PATCH 1
#define ROSXINGMA_VERSION_BUILD 0

#define ROSXINGMA_VERSION_COMMA                       \
    ROSXINGMA_VERSION_MAJOR, ROSXINGMA_VERSION_MINOR, \
    ROSXINGMA_VERSION_PATCH, ROSXINGMA_VERSION_BUILD

#define ROSXINGMA_VERSION_STRING "rubus-v0.2.1"

#endif  // ROSXINGMA_VERSION_H

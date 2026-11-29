#!/usr/bin/env bash
# finish-setup.sh - Complete QEMU test env setup once both ISO downloads finish.
# Run this manually after the two background curl downloads complete.
set -uo pipefail

VM_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DL_DIR="$VM_DIR/../downloads"
QEMU_IMG=/c/msys64/ucrt64/bin/qemu-img.exe
SEVENZ="/c/Program Files/7-Zip/7z.exe"

STABLE_ZIP="$DL_DIR/ReactOS-0.4.16-i386.zip"
NIGHTLY_7Z="$DL_DIR/reactos-bootcd-0.4.17-dev-1420-g60a3898-x86-gcc-lin-dbg.7z"

echo "=== RosPinyin QEMU env - finish setup ==="

# 1. Verify download sizes
check_size() {
    local f="$1" expected="$2" actual
    [ -f "$f" ] || { echo "MISSING: $f"; return 1; }
    actual=$(stat -c %s "$f")
    echo "$f: $actual bytes (expected ~$expected)"
}

check_size "$STABLE_ZIP" 198087895 || exit 1
check_size "$NIGHTLY_7Z" 120000000 || exit 1

# 2. Extract stable ISO from zip
echo "=== Extracting stable ISO from zip ==="
cd "$DL_DIR"
"$SEVENZ" x -y "$STABLE_ZIP" >/dev/null 2>&1
if [ -f "$DL_DIR/ReactOS.iso" ]; then
    mv -f "$DL_DIR/ReactOS.iso" "$DL_DIR/ReactOS-0.4.16-i386.iso"
fi
[ -f "$DL_DIR/ReactOS-0.4.16-i386.iso" ] || { echo "stable ISO extraction failed"; exit 1; }
echo "stable ISO ready: $(stat -c %s "$DL_DIR/ReactOS-0.4.16-i386.iso") bytes"

# 3. Extract nightly ISO from 7z
echo "=== Extracting nightly ISO from 7z ==="
"$SEVENZ" x -y -o"$DL_DIR/nightly-extract" "$NIGHTLY_7Z" >/dev/null 2>&1
NISO=$(find "$DL_DIR/nightly-extract" -name '*.iso' -type f | head -1)
[ -n "$NISO" ] || { echo "nightly ISO extraction failed"; exit 1; }
mv -f "$NISO" "$DL_DIR/reactos-bootcd-0.4.17-dev-1420-g60a3898-x86-gcc-lin-dbg.iso"
echo "nightly ISO ready: $(stat -c %s "$DL_DIR/reactos-bootcd-0.4.17-dev-1420-g60a3898-x86-gcc-lin-dbg.iso") bytes"

# 4. Create tools.iso (wget.exe for guest) if not present
echo "=== Creating tools.iso ==="
if [ ! -f "$VM_DIR/tools.iso" ]; then
    bash "$VM_DIR/make_tools_iso.py" 2>/dev/null || python "$VM_DIR/make_tools_iso.py" 2>&1 | head -5
fi

# 5. Start shared services and verify
echo "=== Starting shared HTTP :8000 ==="
bash "$VM_DIR/start-vm.sh" share start
sleep 2
bash "$VM_DIR/start-vm.sh" share status

echo "=== Setup complete ==="
echo "Next steps (owner performs guest interaction manually):"
echo "  1. bash $VM_DIR/start-vm.sh 6080 start       # or 6081/6082"
echo "  2. bash $VM_DIR/start-vm.sh novnc 6080"
echo "  3. Open http://127.0.0.1:6080/vnc.html?autoconnect=1"
echo "  4. Install ReactOS via noVNC manually (owner)"

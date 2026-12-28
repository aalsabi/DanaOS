#!/bin/bash
# Check the runner command line with stubs. Never launch or attach to QEMU.
set -euo pipefail
base=$(realpath "$(dirname "$0")/..")
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cd "$tmp"
touch OVMF_CODE_4M.fd OVMF_VARS_4M.fd sample.iso
export DANA_OVMF_DIR="$tmp"
export PATH="$tmp:$PATH"
cat >qemu-system-x86_64 <<'STUB'
#!/bin/sh
case "$*" in
    *",help") echo '  x-pcie-pm-no-soft-reset=<bool>';exit 0 ;;
esac
echo "$*" >> calls
STUB
printf '#!/bin/sh\nexit 0\n' >qemu-img
chmod +x qemu-system-x86_64 qemu-img
printf '#!/bin/sh\ntouch "$2.aml"\n' >iasl
chmod +x iasl
for profile in default virtio lab lab-dual lab-triple lab-power;do
    args=(sample.iso)
    if [[ $profile != default ]];then args+=("--$profile");fi
    : >calls
    printf 'y\n'|"$base/tools/test-vm" "${args[@]}"
    test "$(wc -l <calls)" = 2
    ! grep -E '/dev/|hostfwd|virtfs|fsdev' calls || exit 1
    head -1 calls | grep -q -- '-nic none .* -cdrom '
    ! head -1 calls |grep -q DANA-QA-USB || exit 1
    ! tail -1 calls |grep -q -- '-cdrom' || exit 1
    if [[ "$profile" == virtio || "$profile" == lab-dual || "$profile" == lab-triple || "$profile" == lab-power ]];then
        tail -1 calls |grep -q 'pcie-root-port,id=gport,'
        tail -1 calls |grep -q 'bus=gport,x-pcie-pm-no-soft-reset=on'
        tail -1 calls |grep -q 'base=utc,clock=host'
        tail -1 calls |grep -q 'hpet=off'
        tail -1 calls |grep -q 'virtio-gpu-pci,max_outputs'
    fi
    if [[ $profile == lab-power ]];then
        tail -1 calls |grep -q 'product=DanaOS-Power-Lab'
        tail -1 calls |grep -q -- '-nic none'
        tail -1 calls |grep -q -- '-acpitable file='
        ! grep -q -- '-nic user' calls || exit 1
    elif [[ $profile == lab* ]];then
        tail -1 calls |grep -q -- '-nic user,model=virtio-net-pci'
        tail -1 calls |grep -q 'serial=DANA-QA-USB'
        tail -1 calls |grep -q -- '-monitor stdio'
        tail -1 calls |grep -q -- '-audiodev none,id=silent'
        tail -1 calls |grep -q -- 'usb-audio,audiodev=silent'
        if [[ $profile == lab-triple ]];then
            tail -1 calls |grep -q -- 'virtio-gpu-pci,max_outputs=2'
            tail -1 calls |grep -q -- 'virtio-gpu-pci,max_outputs=1'
            tail -1 calls |grep -q -- 'product=DanaOS-QEMU-Triple'
            ! head -1 calls |grep -q -- 'vgpu2' || exit 1
        elif [[ $profile == lab-dual ]];then
            tail -1 calls |grep -q -- 'virtio-gpu-pci,max_outputs=2'
            tail -1 calls |grep -q -- 'product=DanaOS-QEMU-Dual'
            ! tail -1 calls |grep -q -- '-vga std' || exit 1
        fi
    else
        tail -1 calls |grep -q -- '-nic none'
        ! grep -q DANA-QA-USB calls || exit 1
        if [[ $profile == virtio ]];then
            tail -1 calls |grep -q -- 'virtio-gpu-pci,max_outputs=1'
            ! grep -q 'DanaOS-QEMU-Dual' calls || exit 1
        fi
    fi
done
: >calls
"$base/tools/test-vm" sample.iso --live-light
test "$(wc -l <calls)" = 1
grep -q 'ICH9-LPC.disable_s3=1' calls
grep -q 'hpet=off' calls
grep -q 'virtio-gpu-pci,max_outputs=1' calls
grep -q -- '-nic none' calls
grep -q -- '-cdrom ' calls
! grep -E 'qcow2|/dev/|hostfwd|virtfs|fsdev' calls || exit 1

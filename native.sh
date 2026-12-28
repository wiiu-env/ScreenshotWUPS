#!/usr/bin/env bash
set -euo pipefail
export PATH="/usr/bin:$PATH"
if [[ -n ${WIIU_PROJECT:-} ]]; then cd -- "$(cygpath -u "$WIIU_PROJECT")"; fi
project=$PWD
mode=${1:-build}
case "$mode" in setup|build) ;; *) exit 2;; esac
exec > >(tee "$project/native-$mode.log") 2>&1
fail() { echo "ERROR: $*" >&2; exit 1; }
trap 'echo "Failed at native.sh line $LINENO. Check the messages above." >&2' ERR
if [[ -n ${DEVKITPRO:-} ]]; then
    DEVKITPRO=$(cygpath -u "$DEVKITPRO")
else
    DEVKITPRO=/opt/devkitpro
fi
[[ -d "$DEVKITPRO" ]] || fail "Open devkitPro MSYS2 and verify DEVKITPRO."
[[ $DEVKITPRO != *' '* ]] || fail "The SDK itself must be in a path without spaces."
export DEVKITPRO DEVKITPPC="$DEVKITPRO/devkitPPC"
export PATH="$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH"
sdk="$DEVKITPRO/wiiu-env/screenshot-20260418"
work=$(mktemp -d /tmp/wiiu-native.XXXXXXXX)
trap 'rm -rf -- "$work"' EXIT
fetch_layer() {
    local name=$1 hash=$2 token file="$work/$1.tgz"
    echo "Fetching wiiu-env/$name"
    token=$(curl -fsSL --retry 3 --connect-timeout 20 "https://ghcr.io/token?scope=repository:wiiu-env/$name:pull&service=ghcr.io" |
        sed -n 's/.*"token"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p')
    [[ -n $token ]] || fail "No public GHCR token for $name"
    curl -fsSL --retry 3 --connect-timeout 20 -H "Authorization: Bearer $token" \
        "https://ghcr.io/v2/wiiu-env/$name/blobs/sha256:$hash" -o "$file"
    printf '%s  %s\n' "$hash" "$file" | sha256sum -c -
    tar -xzf "$file" --strip-components=1 -C "$work/sdk" artifacts
}
check_libs() {
    local path
    for path in wups/share/wups_rules wups/lib/libwups.a wups/include/wups.h wums/share/libmappedmemory.ld \
        wums/lib/libmappedmemory.a wums/lib/libnotifications.a wums/include/notifications/notifications.h; do
        [[ -s "$1/$path" ]] || fail "Missing $1/$path. Check the setup log."
    done
}
if [[ $mode == setup ]]; then
    command -v pacman >/dev/null || fail "Use devkitPro MSYS2."
    echo "Review pacman's updates. Press Enter for all wiiu-dev members."
    echo "If MSYS2 requests a restart, close it and run Setup-WiiU.cmd again."
    pacman -Syu --needed wiiu-dev ppc-zlib ppc-libgd ppc-libpng ppc-libjpeg-turbo make curl tar
    if [[ ! -e $sdk ]]; then
        mkdir -p "$work/sdk" "$DEVKITPRO/wiiu-env"
        fetch_layer wiiupluginsystem 39575ead5501401f0ed492b311f07b000ee36e5ad5c5602f605645316d2e589d
        fetch_layer libmappedmemory b61a007c22425be217facfe74bfd25fe0fb34a0a67466b319b87aa023155a660
        fetch_layer libnotifications 4cd42a18afee6b9ad692dac20fe31c9fd8876f56c159dfc7fa7a74bdd4cc0f87
        check_libs "$work/sdk"
        mv "$work/sdk" "$sdk"
    fi
fi
for tool in powerpc-eabi-gcc powerpc-eabi-g++ powerpc-eabi-ar elf2rpl make; do
    command -v "$tool" || fail "Missing $tool. Run Setup-WiiU.cmd."
done
[[ -f "$DEVKITPRO/wut/share/wut_rules" ]] || fail "WUT missing. Run Setup-WiiU.cmd."
check_libs "$sdk"
powerpc-eabi-g++ --version
printf '#include <wut.h>\nint main() { return 0; }\n' > "$work/smoke.cpp"
powerpc-eabi-g++ -std=c++20 -mcpu=750 -meabi -mhard-float -I"$DEVKITPRO/wut/include" -c "$work/smoke.cpp" -o "$work/smoke.o"
[[ -s $work/smoke.o ]] || fail "Toolchain smoke test failed."
if [[ $mode == setup ]]; then
    echo "Wii U compiler check passed. Run Build-Native.cmd next."
    exit 0
fi
mkdir "$work/project"
cp -R Makefile src vendor "$work/project/"
if [[ -d data ]]; then cp -R data "$work/project/"; fi
cd "$work/project"
opts=("WUPS_ROOT=$sdk/wups" "WUMS_ROOT=$sdk/wums")
make "${opts[@]}" clean
make -j2 "${opts[@]}"
[[ -s screenshot.wps ]] || fail "No plugin produced."
mkdir -p "$project/native-output"
cp screenshot.wps "$project/native-output/screenshot.wps"
echo "Plugin output size in bytes: $(wc -c < screenshot.wps)"
if [[ -f screenshot.elf ]] && command -v powerpc-eabi-size >/dev/null; then
    powerpc-eabi-size screenshot.elf || true
fi
echo "Built $(cygpath -w "$project/native-output/screenshot.wps")"

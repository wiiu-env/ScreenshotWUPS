#!/usr/bin/env bash
set -euo pipefail
export PATH="/usr/bin:$PATH"
cd -- "$(cygpath -u "$WIIU_PROJECT")"
fail() { echo "ERROR: $*" >&2; exit 1; }
[[ -f native.sh && -f src/main.cpp && -f Makefile ]] || fail "Extract both files beside Build-Native.cmd."
sender="$(cygpath -u "$DKP_WIFI")/tools/bin/wiiload.exe"
[[ -x $sender ]] || fail "Missing $sender"
out=native-output/screenshot.wps
settings="$(cygpath -u "$LOCALAPPDATA")/ScreenshotWUPS-Plus"
saved="$settings/wiiload-ip.txt"
ip=''
if [[ -s $saved ]]; then read -r ip < "$saved" || true; fi
valid() {
    [[ $1 =~ ^(10|192\.168|172\.(1[6-9]|2[0-9]|3[01]))\. ]] || return 1
    [[ $1 =~ ^([0-9]{1,3}\.){3}[0-9]{1,3}$ ]] || return 1
    local oct
    for oct in ${1//./ }; do
        [[ $oct == 0 || $oct != 0* ]] && (( 10#$oct < 256 )) || return 1
    done
}
if ! valid "$ip"; then ip=''; fi
echo "Save your game and return to the Wii U Menu. Wiiload relaunches the current title."
echo "Enable Wiiload in Aroma and close the plugin menu. Ctrl+C cancels."
while true; do
    printf 'Wii U local IPv4 address%s: ' "${ip:+ [Enter for $ip]}"
    read -r input || exit 1
    input=${input%$'\r'}
    target=${input:-$ip}
    if valid "$target"; then break; fi
    echo "Use a private IPv4 address, for example 192.168.1.42."
done
echo "Building Screenshot Plugin for $target ..."
bash ./native.sh build || fail "Build failed. Nothing sent."
[[ -s $out ]] || fail "No plugin produced. Nothing sent."
echo "Sending $out to $target ..."
export WIILOAD="tcp:$target"
export MSYS2_ENV_CONV_EXCL="WIILOAD"
(cd native-output && "$sender" screenshot.wps) || fail "Check Wiiload and the Wii U IP. No successful transfer reported."
echo "Sender finished. Confirm the new version in Aroma after the reload."
mkdir -p "$settings" && printf '%s\n' "$target" > "$saved" || echo "Could not remember IP."

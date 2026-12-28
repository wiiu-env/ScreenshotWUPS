#!/usr/bin/env bash
set -euo pipefail
export PATH="/usr/bin:$PATH"
cd -- "$(cygpath -u "$WIIU_PROJECT")"
fail() { echo "ERROR: $*" >&2; exit 1; }
curl="$(cygpath -u "$LOG_CURL")"
if [[ ! -x $curl ]]; then curl=$(command -v curl) || fail "curl was not found."; fi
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
echo "Return to the Wii U Menu. Enable FTPiiU on your trusted home network and close the Aroma menu."
while true; do
    printf 'Wii U local IPv4 address%s: ' "${ip:+ [Enter for $ip]}"
    read -r input || exit 1
    input=${input%$'\r'}
    target=${input:-$ip}
    if valid "$target"; then break; fi
    echo "Use a private IPv4 address, for example 192.168.1.42."
done
printf 'FTPiiU port [Enter for 21]: '
read -r port || exit 1
port=${port%$'\r'}
port=${port:-21}
[[ $port =~ ^[1-9][0-9]{0,4}$ ]] && (( port <= 65535 )) || fail 'Invalid port.'
case "${CAPTURE_GAME:-}" in
    Cave) stem=cave071 ;;
    Nano) stem=nano071 ;;
    *) fail "Launch Get-Cave-Log.cmd or Get-Nano-Log.cmd." ;;
esac
mkdir -p logs
temp=$(mktemp logs/.${stem}.XXXXXXXX)
trap 'rm -f -- "$temp"' EXIT
echo "Reading sd:/wiiu/${stem}.log from $target ..."
export MSYS2_ARG_CONV_EXCL='*'
"$curl" -q --noproxy '*' --ftp-method nocwd --ftp-skip-pasv-ip --connect-timeout 6 --max-time 30 --silent --show-error --output "$temp" "ftp://$target:$port//fs/vol/external01/wiiu/${stem}.log" || fail "Check FTPiiU, address, port and log availability. The previous download is unchanged."
[[ -s $temp ]] || fail "FTP transfer completed but the log was empty. Previous download unchanged."
if ! tail -n 1 "$temp" | grep -aEq '^net_end=071 start_ms=[0-9]+ duration_ms=[0-9]+[[:space:]]*$'; then
    partial=$(mktemp logs/${stem}-partial-XXXXXXXX.log)
    mv -f -- "$temp" "$partial"
    echo "FTP transfer succeeded. No final marker. Saved $partial separately."
    exit 0
fi
mv -f -- "$temp" logs/${stem}.log
echo "Saved logs/${stem}.log next to Get-${CAPTURE_GAME}-Log.cmd. Last capture session:"
grep -a '^net_end=071 ' logs/${stem}.log | tail -1 | tr -cd '[:print:]\n'
# Only print selected fields from the final completed session. Keep raw log private.
if command -v awk >/dev/null; then
    awk -f summary.awk logs/${stem}.log
    grep -a '^display=' logs/${stem}.log | tail -2 || true
    awk '
    /^pair=/ {
        line=""
        for(i=1;i<=NF;i++)
            if($i ~ /^(pair|screen|status|mode|stage|sd_ok|upload|result|peak_ms|over25)=[A-Za-z0-9_-]+$/)
                line=line " " $i
        rows[++n]=line
    }
    /^admission=071 / { guard=$0 }
    /^net_end=071 / {
        last=""
        for(j=(n>8?n-7:1);j<=n;j++) last=last rows[j] "\n"
        n=0
    }
    END { if(length(guard)) print guard; if(length(last)) printf "Latest screen results (up to 8)\n%s",last
          else print "No completed screen results in the last session." }
    ' logs/${stem}.log
fi

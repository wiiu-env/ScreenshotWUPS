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
mkdir -p logs
temp=$(mktemp logs/.debug-v04.XXXXXXXX)
trap 'rm -f -- "$temp"' EXIT
export MSYS2_ARG_CONV_EXCL='*'
echo "Reading sd:/wiiu/screenshot-discord/debug-v04.log from $target ..."
"$curl" -q --noproxy '*' --ftp-method nocwd --ftp-skip-pasv-ip --connect-timeout 6 --max-time 60 --silent --show-error --output "$temp" "ftp://$target:$port//fs/vol/external01/wiiu/screenshot-discord/debug-v04.log" || {
    code=$?
    case $code in
      78|9|19) echo "File missing or inaccessible. Check FTPiiU and Performance logging in Screenshot Plugin." ;;
      *) echo "Check FTPiiU, console IP and port. Curl error $code." ;;
    esac
    fail "Previous downloads unchanged."
}
[[ -s "$temp" ]] || fail "The log is empty. Check Performance logging. Previous downloads unchanged."
out="logs/debug-v04-$(date +%Y%m%d-%H%M%S)-${temp##*.}.log"
mv -- "$temp" "$out"
echo "Saved $out"
awk '{
 for(i=1;i<=NF;i++)if($i~/^game=/){
   n++; last=$i
 }
}
END{
 printf "Rows with game names: %d.\n",n
 if(n){gsub(/[^A-Za-z0-9_=.-]/,"?",last); print "Last recorded " last}
}' "$out"
echo "Review logs for private details before sharing. Keep config.ini and seed files private."

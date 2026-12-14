#!/usr/bin/env bash
# Push a xiao_kiss app image to the XIAO over Wi-Fi.
#   hardware/xiao-kiss/ota.sh <host-or-ip> [image.bin]
# Default image: work/xiao-web/build/xiao_kiss.bin. The token comes from the
# gitignored main/local_config.h. The XIAO refuses non-xiao_kiss images, boots
# the new one as pending, and rolls back unless it comes up on Wi-Fi again.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
host=${1:?usage: ota.sh <host-or-ip> [image.bin]}
img=${2:-$here/../../work/xiao-web/build/xiao_kiss.bin}
token=$(sed -n 's/^#define OTA_TOKEN "\(.*\)"/\1/p' "$here/main/local_config.h")
[ -n "$token" ] || { echo "no OTA_TOKEN in main/local_config.h" >&2; exit 1; }
before=$(curl -fsS --max-time 5 "http://$host/api/status" | jq -r '"\(.version) on \(.partition)"')
echo "running: $before"
echo "pushing: $img ($(stat -c %s "$img") bytes)"
curl -fsS --max-time 120 -H "X-Token: $token" -H 'Content-Type: application/octet-stream' \
    --data-binary @"$img" "http://$host/api/ota"
for _ in $(seq 30); do
    sleep 2
    if s=$(curl -fsS --max-time 3 "http://$host/api/status" 2>/dev/null); then
        echo "now:     $(jq -r '"\(.version) on \(.partition), built \(.built)"' <<<"$s")"
        exit 0
    fi
done
echo "XIAO did not come back within 60 s; it rolls back on its next reset" >&2
exit 1

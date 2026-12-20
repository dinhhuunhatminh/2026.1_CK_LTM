#!/usr/bin/env bash
set -euo pipefail

# Đường dẫn do người dùng truyền được tính từ thư mục gọi lệnh.
db=${1:-data/demo.sqlite3}
if [[ $db != /* ]]; then db="$PWD/$db"; fi
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

make -s
umask 077
logs="${db%.sqlite3}-logs"
mkdir -p "$logs"
exec 9>"$db.lock"
if ! flock -n 9; then
    printf 'Bản demo đang dùng %s. Hãy thoát phiên đó trước.\n' "$db" >&2
    exit 1
fi

# Cho controller tạo schema bằng chính lớp lưu trữ dùng trong lúc demo.
printf '0\n' | ./build/controller --db "$db" > /dev/null

inventory=$(python3 - "$db" <<'PY'
import sqlite3
import sys
from pathlib import Path

with sqlite3.connect(sys.argv[1]) as db:
    db.execute('PRAGMA foreign_keys=ON')
    if not db.execute("SELECT 1 FROM metadata WHERE key='demo_ready'").fetchone():
        if db.execute('SELECT EXISTS(SELECT 1 FROM gardens) OR '
                      'EXISTS(SELECT 1 FROM device_settings) OR '
                      'EXISTS(SELECT 1 FROM sensor_samples)').fetchone()[0]:
            sys.exit('File SQLite đang chứa dữ liệu khác. Hãy chọn đường dẫn mới cho demo.')
        db.executescript(Path('docs/DU_LIEU_DEMO.sql').read_text(encoding='utf-8'))
    for device in db.execute('SELECT type, id, port, online FROM demo_devices ORDER BY rowid'):
        print(*device)
PY
)

device_pids=()
stop_devices() {
    local pid
    for pid in "${device_pids[@]}"; do
        kill "$pid" 2>/dev/null || true
    done
    for pid in "${device_pids[@]}"; do
        wait "$pid" 2>/dev/null || true
    done
}
trap stop_devices EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

tcp_is_open() {
    (: > "/dev/tcp/127.0.0.1/$1") 2>/dev/null
}

start_device() {
    local type=$1 id=$2 port=$3 pid attempt
    local output="$logs/$id.console.log"

    ./build/device_sim --type "$type" --id "$id" --port "$port" \
        --bind 127.0.0.1 --scan-bind 127.255.255.255 --scan-port 19999 \
        --timescale 60 --db "$db" --log-dir "$logs" \
        > "$output" 2>&1 &
    pid=$!
    device_pids+=("$pid")

    for ((attempt = 0; attempt < 50; attempt++)); do
        kill -0 "$pid" 2>/dev/null || break
        if tcp_is_open "$port"; then return 0; fi
        sleep 0.1
    done

    printf 'Không khởi động được %s. Xem %s\n' "$id" "$output" >&2
    return 1
}

# Kiểm tra cả cổng của thiết bị đang ngắt kết nối để giữ đúng trạng thái demo.
while read -r type id port online; do
    if tcp_is_open "$port"; then
        printf 'Cổng TCP %s của %s đang được sử dụng.\n' "$port" "$id" >&2
        exit 1
    fi
done <<< "$inventory"

while read -r type id port online; do
    if [[ $online == 1 ]]; then start_device "$type" "$id" "$port"; fi
done <<< "$inventory"

./build/controller --db "$db" --scan-host 127.255.255.255 --scan-port 19999

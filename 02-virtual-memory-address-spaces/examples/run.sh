#!/usr/bin/env bash
set -e
ulimit -c 0
cd "$(dirname "$0")"

binaries=(same_address memory_layout pages page_faults major_faults segfault segfault_plain)
sleeper_pid=
cleanup() {
    if [[ -n "$sleeper_pid" ]]; then
        kill "$sleeper_pid" 2>/dev/null || true
        wait "$sleeper_pid" 2>/dev/null || true
    fi
    rm -f "${binaries[@]}" pagecache-test.dat
}
trap cleanup EXIT

echo "=== same virtual address, separate processes"
g++ -std=c++20 -Wall -Wextra same_address.cpp -o same_address
./same_address

echo "=== process memory layout"
g++ -std=c++20 -Wall -Wextra memory_layout.cpp -o memory_layout
./memory_layout

echo "=== page numbers and offsets"
g++ -std=c++20 -Wall -Wextra pages.cpp -o pages
./pages

echo "=== demand paging"
g++ -std=c++20 -Wall -Wextra page_faults.cpp -o page_faults
./page_faults

echo "=== file-backed major faults"
g++ -std=c++20 -Wall -Wextra major_faults.cpp -o major_faults
./major_faults

echo "=== handled segmentation faults"
g++ -std=c++20 -Wall -Wextra segfault.cpp -o segfault
for mode in unmapped protected; do
    if ./segfault "$mode"; then
        status=0
    else
        status=$?
    fi
    echo "$mode exit status: $status"
done

echo "=== plain segmentation fault"
g++ -std=c++20 -Wall -Wextra -DNO_HANDLER segfault.cpp -o segfault_plain
if ./segfault_plain unmapped; then
    status=0
else
    status=$?
fi
echo "plain exit status: $status"

echo "=== /proc maps and memory status"
sleep 5 &
sleeper_pid=$!
echo "/proc/$sleeper_pid/maps (first 20 lines)"
head -20 "/proc/$sleeper_pid/maps"
echo "/proc/$sleeper_pid/status"
awk '/^Vm(Peak|Size|HWM|RSS):/' "/proc/$sleeper_pid/status"
kill "$sleeper_pid"
if wait "$sleeper_pid"; then
    :
else
    echo "sleeper exit status: $?"
fi
sleeper_pid=

#!/usr/bin/env bash
set -e
ulimit -c 0
cd "$(dirname "$0")"

binaries=(raw_read raw_syscall cout_buffering syscall_cost)
temporary_files=(eos-data.txt cout-output.txt cout-buffering.strace)
sleeper_pid=
cleanup() {
    if [[ -n "$sleeper_pid" ]]; then
        kill "$sleeper_pid" 2>/dev/null || true
        wait "$sleeper_pid" 2>/dev/null || true
    fi
    rm -f "${binaries[@]}" "${temporary_files[@]}"
}
trap cleanup EXIT

echo "=== libc raw read and traced syscalls"
g++ -std=c++20 -Wall -Wextra raw_read.cpp -o raw_read
strace -e trace=openat,read,write,close ./raw_read 2>&1

echo "=== direct system calls"
g++ -std=c++20 -Wall -Wextra raw_syscall.cpp -o raw_syscall
./raw_syscall

echo "=== cout buffering"
g++ -std=c++20 -Wall -Wextra cout_buffering.cpp -o cout_buffering
strace -e trace=write -o cout-buffering.strace ./cout_buffering > cout-output.txt
cat cout-buffering.strace

echo "=== strace directory listing"
strace ls / 2>&1 >/dev/null | head -15

echo "=== strace summary for ls"
strace -c ls / > /dev/null

echo "=== syscall costs"
g++ -std=c++20 -Wall -Wextra -O2 syscall_cost.cpp -o syscall_cost
./syscall_cost

echo "=== strace summary for byte-at-a-time writes"
strace -c -e trace=write ./syscall_cost bytes > /dev/null

echo "=== strace attach"
sleep 5 &
sleeper_pid=$!
if timeout 1 strace -p "$sleeper_pid" 2>&1; then
    status=0
else
    status=$?
fi
echo "strace -p exit status: $status"
kill "$sleeper_pid" 2>/dev/null || true
if wait "$sleeper_pid"; then
    :
else
    :
fi
sleeper_pid=

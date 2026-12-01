#!/usr/bin/env bash
set -e
ulimit -c 0
cd "$(dirname "$0")"

binaries=(fd_table read_offset partial_io pread_threads fd_leak shared_offset)
temporary_files=(eos-data.txt blocks.dat)
cleanup() {
    rm -f "${binaries[@]}" "${temporary_files[@]}"
}
trap cleanup EXIT

echo "=== shell file descriptor limit"
ulimit -n
ls -l "/proc/$$/fd"

echo "=== file descriptor table"
g++ -std=c++20 -Wall -Wextra fd_table.cpp -o fd_table
./fd_table

echo "=== file offsets"
g++ -std=c++20 -Wall -Wextra read_offset.cpp -o read_offset
./read_offset

echo "=== partial reads and writes"
g++ -std=c++20 -Wall -Wextra -pthread partial_io.cpp -o partial_io
./partial_io

echo "=== pread with two threads"
g++ -std=c++20 -Wall -Wextra -pthread pread_threads.cpp -o pread_threads
./pread_threads

echo "=== leaked and managed file descriptors"
g++ -std=c++20 -Wall -Wextra fd_leak.cpp -o fd_leak
./fd_leak

echo "=== shared file offset"
g++ -std=c++20 -Wall -Wextra shared_offset.cpp -o shared_offset
./shared_offset

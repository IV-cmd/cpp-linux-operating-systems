#!/usr/bin/env bash
# Builds and runs the process-management examples.
set -e
ulimit -c 0
cd "$(dirname "$0")"

binaries=(eos-server process_contents fork_exec_wait exec_ls zombie orphan)
server_pids=()
cleanup() {
    for pid in "${server_pids[@]}"; do
        kill "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    done
    rm -f "${binaries[@]}"
}
trap cleanup EXIT

echo "=== eos-server process inspection"
g++ -std=c++20 -Wall -Wextra -pthread eos_server.cpp -o eos-server
./eos-server 5 &
server1=$!
./eos-server 5 &
server2=$!
server_pids=("$server1" "$server2")
sleep 0.1
echo "pgrep -a eos-server"
pgrep -a eos-server
echo "ps -o pid,ppid,stat,cmd"
ps -o pid,ppid,stat,cmd -p "$server1,$server2"
echo "ps -ef | grep '[e]os-server'"
ps -ef | grep '[e]os-server'
echo "process tree"
if command -v pstree >/dev/null 2>&1; then
    pstree -p "$$"
else
    echo "pstree unavailable; using ps --forest"
    ps --forest -o pid,ppid,cmd -g "$$"
fi
echo "ls /proc/$server1 (first 15 entries)"
ls "/proc/$server1" | head -15
echo "ps aux (first 5 lines)"
ps aux | head -5
kill "$server1" "$server2"
for pid in "$server1" "$server2"; do
    status=0
    if wait "$pid"; then
        status=0
    else
        status=$?
    fi
    echo "eos-server pid $pid exit status: $status"
done
server_pids=()

echo "=== process_contents"
g++ -std=c++20 -Wall -Wextra -pthread process_contents.cpp -o process_contents
./process_contents

echo "=== fork_exec_wait"
g++ -std=c++20 -Wall -Wextra fork_exec_wait.cpp -o fork_exec_wait
./fork_exec_wait

echo "=== exec_ls"
g++ -std=c++20 -Wall -Wextra exec_ls.cpp -o exec_ls
./exec_ls

echo "=== zombie"
g++ -std=c++20 -Wall -Wextra -pthread zombie.cpp -o zombie
./zombie

echo "=== orphan"
g++ -std=c++20 -Wall -Wextra -pthread orphan.cpp -o orphan
./orphan
sleep 0.5

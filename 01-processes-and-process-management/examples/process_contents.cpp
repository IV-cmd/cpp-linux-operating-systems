#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <latch>
#include <syncstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>
#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>

int main() {
    const int hostnameFd = ::open("/etc/hostname", O_RDONLY);
    if (hostnameFd == -1) {
        std::perror("open /etc/hostname");
        return 1;
    }
    const auto cwd = std::filesystem::current_path();

    std::latch start(1);
    std::vector<std::thread> workers;
    for (int i = 0; i < 3; ++i) {
        workers.emplace_back([&start, i] {
            start.wait();
            std::osyncstream(std::cout) << "worker " << i
                                        << " tid " << ::syscall(SYS_gettid) << '\n';
        });
    }

    std::cout << "pid: " << ::getpid() << '\n';
    std::cout << "ppid: " << ::getppid() << '\n';
    std::cout << "uid: " << ::getuid() << '\n';
    std::cout << "gid: " << ::getgid() << '\n';
    std::cout << "cwd: " << cwd.string() << '\n';

    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line)) {
        if (line.starts_with("Threads:")) {
            std::cout << line << '\n';
            break;
        }
    }

    std::vector<std::string> tids;
    std::error_code error;
    for (std::filesystem::directory_iterator it("/proc/self/task", error), end;
         it != end && !error;
         it.increment(error)) {
        tids.push_back(it->path().filename().string());
    }
    std::sort(tids.begin(), tids.end());
    std::cout << "thread tids:";
    for (const auto& tid : tids) {
        std::cout << ' ' << tid;
    }
    std::cout << '\n';

    error.clear();
    std::cout << "file descriptors:\n";
    for (std::filesystem::directory_iterator it("/proc/self/fd", error), end;
         it != end && !error;
         it.increment(error)) {
        const auto target = std::filesystem::read_symlink(it->path(), error);
        std::cout << "fd " << it->path().filename().string() << " -> ";
        if (error) {
            std::cout << "unavailable\n";
            error.clear();
        } else {
            std::cout << target.string() << '\n';
        }
    }

    std::cout << std::flush;
    start.count_down();
    for (auto& worker : workers) {
        worker.join();
    }
    if (::close(hostnameFd) == -1) {
        std::perror("close /etc/hostname");
        return 1;
    }
}

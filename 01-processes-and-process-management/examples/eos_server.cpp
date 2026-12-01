#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <unistd.h>

int main(int argc, char* argv[]) {
    const int seconds = argc > 1 ? std::atoi(argv[1]) : 30;
    char executable[4096];
    const ssize_t length = ::readlink("/proc/self/exe", executable, sizeof(executable) - 1);
    if (length == -1) {
        std::perror("readlink");
        return 1;
    }
    executable[length] = '\0';

    std::cout << "eos-server: pid " << ::getpid() << " ppid " << ::getppid()
              << " exe " << executable << '\n' << std::flush;
    std::this_thread::sleep_for(std::chrono::seconds(seconds));
}

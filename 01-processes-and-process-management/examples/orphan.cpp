#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <sys/types.h>
#include <unistd.h>
#include <thread>

int main() {
    const pid_t child = ::fork();
    if (child == -1) {
        std::perror("fork");
        return 1;
    }
    if (child > 0) {
        std::cout << "parent: pid " << ::getpid() << " exiting soon\n" << std::flush;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        return 0;
    }

    std::cout << "child: pid " << ::getpid() << " initial ppid " << ::getppid() << '\n'
              << std::flush;
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    const pid_t newParent = ::getppid();
    std::cout << "child: ppid after parent exit " << newParent << '\n';

    std::ifstream comm("/proc/" + std::to_string(newParent) + "/comm");
    std::string name;
    if (std::getline(comm, name)) {
        std::cout << "child: new parent comm " << name << '\n';
    } else {
        std::cout << "child: new parent comm unavailable\n";
    }
}

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

int main() {
    const pid_t child = ::fork();
    if (child == -1) {
        std::perror("fork");
        return 1;
    }
    if (child == 0) {
        ::_exit(0);
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    const std::string procPath = "/proc/" + std::to_string(child);
    std::ifstream statFile(procPath + "/stat");
    std::string statLine;
    if (std::getline(statFile, statLine)) {
        const std::size_t closingParen = statLine.rfind(')');
        const std::size_t statePosition = statLine.find_first_not_of(' ', closingParen + 1);
        if (statePosition != std::string::npos) {
            std::cout << "child state before wait: " << statLine[statePosition] << std::endl;
        }
    }

    const std::string psCommand = "ps -o pid,ppid,stat,cmd -p " + std::to_string(child);
    if (std::system(psCommand.c_str()) == -1) {
        std::perror("system ps");
        return 1;
    }

    int status = 0;
    if (::waitpid(child, &status, 0) == -1) {
        std::perror("waitpid");
        return 1;
    }

    struct stat childStat {};
    const int statResult = ::stat(procPath.c_str(), &childStat);
    const int statError = errno;
    if (statResult == -1 && statError == ENOENT) {
        std::cout << "child proc entry: no longer exists (ENOENT)\n";
    } else if (statResult == 0) {
        std::cout << "child proc entry still exists\n";
    } else {
        std::perror("stat /proc child");
        return 1;
    }

    if (std::system(psCommand.c_str()) == -1) {
        std::perror("system ps");
        return 1;
    }
}

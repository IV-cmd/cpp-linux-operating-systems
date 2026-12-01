#include <cstdio>
#include <sys/wait.h>
#include <unistd.h>

int main() {
    const pid_t child = ::fork();
    if (child == -1) {
        std::perror("fork");
        return 1;
    }
    if (child == 0) {
        ::execl("/bin/ls", "ls", "-l", "/proc/self/fd", static_cast<char*>(nullptr));
        std::perror("execl");
        ::_exit(127);
    }

    if (::wait(nullptr) == -1) {
        std::perror("wait");
        return 1;
    }
    std::puts("parent: ls finished");
}

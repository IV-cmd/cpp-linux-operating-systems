#include <iostream>
#include <sys/wait.h>
#include <unistd.h>

int counter = 0;

int main() {
    const pid_t child = ::fork();
    if (child == -1) {
        std::perror("fork");
        return 1;
    }
    if (child == 0) {
        counter = 100;
        std::cout << "pid " << ::getpid() << ", &counter "
                  << static_cast<const void*>(&counter) << ", counter " << counter
                  << std::endl;
        ::_exit(0);
    }

    std::cout << "pid " << ::getpid() << ", &counter "
              << static_cast<const void*>(&counter) << ", counter " << counter << '\n';
    int status = 0;
    if (::waitpid(child, &status, 0) == -1) {
        std::perror("waitpid");
        return 1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

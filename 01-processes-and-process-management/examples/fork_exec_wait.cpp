#include <cstdio>
#include <iostream>
#include <sys/wait.h>
#include <unistd.h>

int main() {
    std::cout << "parent: pid " << ::getpid() << std::endl;
    const pid_t child = ::fork();
    if (child == -1) {
        std::perror("fork");
        return 1;
    }
    if (child == 0) {
        std::cout << "child: pid " << ::getpid() << ", ppid " << ::getppid()
                  << " (before exec)" << std::endl;
        ::execl("/bin/sh", "sh", "-c",
                "echo \"child: pid $$ is now running sh (after exec)\"; exit 7",
                static_cast<char*>(nullptr));
        std::perror("execl");
        std::cout << "this line only runs if exec failed" << std::endl;
        ::_exit(127);
    }

    int status = 0;
    if (::waitpid(child, &status, 0) == -1) {
        std::perror("waitpid");
        return 1;
    }
    if (WIFEXITED(status)) {
        std::cout << "parent: child " << child << " exited with status "
                  << WEXITSTATUS(status) << '\n';
    } else {
        std::cout << "parent: child " << child << " did not exit normally\n";
    }
}

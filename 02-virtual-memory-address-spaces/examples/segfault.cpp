#include <cstdio>
#include <cstring>
#include <iostream>
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>

#ifndef NO_HANDLER
void handleSegv(int, siginfo_t* info, void*) {
    const char* code = "UNKNOWN";
    if (info->si_code == SEGV_MAPERR) {
        code = "SEGV_MAPERR";
    } else if (info->si_code == SEGV_ACCERR) {
        code = "SEGV_ACCERR";
    }
    char message[128];
    const int length = std::snprintf(message, sizeof(message), "SIGSEGV at %p code %s\n",
                                     info->si_addr, code);
    if (length > 0) {
        const auto bytes = static_cast<std::size_t>(length) < sizeof(message)
                               ? static_cast<std::size_t>(length)
                               : sizeof(message);
        ::write(STDERR_FILENO, message, bytes);
    }
    ::_exit(139);
}
#endif

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "usage: segfault unmapped|protected\n";
        return 2;
    }

#ifndef NO_HANDLER
    struct sigaction action {};
    action.sa_sigaction = handleSegv;
    action.sa_flags = SA_SIGINFO;
    if (::sigemptyset(&action.sa_mask) == -1 ||
        ::sigaction(SIGSEGV, &action, nullptr) == -1) {
        std::perror("sigaction");
        return 1;
    }
#endif

    if (std::strcmp(argv[1], "unmapped") == 0) {
        *reinterpret_cast<volatile int*>(0x10) = 1;
        return 0;
    }
    if (std::strcmp(argv[1], "protected") == 0) {
        const long pageSize = ::sysconf(_SC_PAGESIZE);
        if (pageSize <= 0) {
            std::perror("sysconf");
            return 1;
        }
        void* page = ::mmap(nullptr, static_cast<std::size_t>(pageSize), PROT_NONE,
                            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (page == MAP_FAILED) {
            std::perror("mmap");
            return 1;
        }
        *static_cast<volatile int*>(page) = 1;
        return 0;
    }

    std::cerr << "mode must be unmapped or protected\n";
    return 2;
}

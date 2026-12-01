#include <cstdint>
#include <iostream>
#include <unistd.h>

int globalValue = 7;

void printPage(const char* name, const void* pointer, long pageSize) {
    const auto address = reinterpret_cast<std::uintptr_t>(pointer);
    const auto size = static_cast<std::uintptr_t>(pageSize);
    std::cout << name << ": address " << pointer << ", page " << address / size
              << ", offset " << address % size << '\n';
}

int main() {
    const long pageSize = ::sysconf(_SC_PAGESIZE);
    if (pageSize <= 0) {
        std::perror("sysconf");
        return 1;
    }
    int* heapValue = new int(9);
    int localValue = 11;

    std::cout << "page size: " << pageSize << '\n';
    printPage("global", &globalValue, pageSize);
    printPage("heap", heapValue, pageSize);
    printPage("local", &localValue, pageSize);

    delete heapValue;
}

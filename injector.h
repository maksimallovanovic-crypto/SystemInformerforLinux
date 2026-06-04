#pragma once
#include <string>

class Injector {
public:
    static bool isWineProcess(int pid);
    static bool injectDll(int pid, const std::string& linuxDllPath);

private:
    static std::string convertToWinePath(const std::string& linuxPath);
};

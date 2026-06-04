#include "injector.h"
#include <fstream>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <unistd.h>

bool Injector::isWineProcess(int pid) {
    std::ifstream cmdFile("/proc/" + std::to_string(pid) + "/cmdline");
    if (!cmdFile.is_open()) return false;

    std::string cmdline;
    std::getline(cmdFile, cmdline);
    
    if (cmdline.find("wine") != std::string::npos || 
        cmdline.find("wineserver") != std::string::npos || 
        cmdline.find("proton") != std::string::npos ||
        cmdline.find(".exe") != std::string::npos) {
        return true;
    }
    return false;
}

std::string Injector::convertToWinePath(const std::string& linuxPath) {
    std::string winePath = "Z:";
    for (char ch : linuxPath) {
        if (ch == '/') {
            winePath += "\\\\";
        } else {
            winePath += ch;
        }
    }
    return winePath;
}

bool Injector::injectDll(int pid, const std::string& linuxDllPath) {
    std::cout << "[Injector] Попытка инжекта в PID: " << pid << " Файл: " << linuxDllPath << std::endl;

    if (isWineProcess(pid)) {
        // Логика инжекта для Windows-процессов внутри Wine
        std::string winePath = convertToWinePath(linuxDllPath);
        std::string command = "wine winedbg --command \"attach " + std::to_string(pid) + 
                              "; expr LoadLibraryA(\\\"" + winePath + "\\\"); detach\"";
        
        std::cout << "[Injector] Обнаружен Wine. Запуск winedbg..." << std::endl;
        int result = std::system(command.c_str());
        if (result == 0) return true;

        // Альтернативный проброс через rundll32
        std::string altCommand = "WINEPROCESS=" + std::to_string(pid) + " wine rundll32.exe kernel32,LoadLibraryA " + winePath + " 2>/dev/null";
        return (std::system(altCommand.c_str()) == 0);
    } else {
        // Логика инжекта для ЧИСТЫХ Linux-процессов (используем gdb + dlopen)
        std::cout << "[Injector] Нативный Linux процесс. Используем gdb-инжекцию..." << std::endl;
        
        std::string gdbCommand = "gdb -p " + std::to_string(pid) + 
                                 " -batch -ex \"attach " + std::to_string(pid) + "\"" +
                                 " -ex \"call (void*)dlopen(\\\"" + linuxDllPath + "\\\", 2)\"" +
                                 " -ex \"detach\" -ex \"quit\" > /dev/null 2>&1";
        
        int res = std::system(gdbCommand.c_str());
        return (res == 0);
    }
}

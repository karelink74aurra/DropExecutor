#include <windows.h>
#include <tlhelp32.h>
#include <iostream>
#include <string>
#include <fstream>
#include <sstream>
#include <cstdint>

// ===================== OFFSETS =====================
// Заполнить через ReClass / Cheat Engine под текущую версию Roblox.
namespace Offsets {
    constexpr uintptr_t LuaState   = 0x0; // указатель на lua_State
    constexpr uintptr_t LuauLoad   = 0x0; // функция luau_load
    constexpr uintptr_t LuaPcall   = 0x0; // функция lua_pcall
}

// ===================== EXPLOIT =====================
using luau_load_t = int(__cdecl*)(void*, const char*, const char*, size_t, const char*, int);
using lua_pcall_t = int(__cdecl*)(void*, int, int, int);

static void ExecuteScript(const std::string& src) {
    void* L = *reinterpret_cast<void**>(Offsets::LuaState);
    if (!L) { std::cout << "[!] lua_State не найден\n"; return; }

    auto load = reinterpret_cast<luau_load_t>(Offsets::LuauLoad);
    auto pcall = reinterpret_cast<lua_pcall_t>(Offsets::LuaPcall);
    if (!load || !pcall) { std::cout << "[!] смещения не заполнены\n"; return; }

    load(L, "=drop", src.c_str(), src.size(), "drop", 0);
    pcall(L, 0, 0, 0);
    std::cout << "[+] Скрипт выполнен\n";
}

// ===================== DLL MODE =====================
#ifdef BUILD_DLL
BOOL APIENTRY DllMain(HMODULE hMod, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hMod);
        CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
            Sleep(3000);
            ExecuteScript("print('DropExecutor loaded')");
            return 0;
        }, nullptr, 0, nullptr);
    }
    return TRUE;
}
#else

// ===================== INJECTOR =====================
static DWORD FindProcess(const wchar_t* name) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe{ sizeof(pe) };
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, name) == 0) {
                CloseHandle(snap);
                return pe.th32ProcessID;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return 0;
}

static bool Inject(DWORD pid, const char* dllPath) {
    HANDLE hProc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!hProc) { std::cout << "[!] OpenProcess failed: " << GetLastError() << "\n"; return false; }

    size_t len = strlen(dllPath) + 1;
    LPVOID remote = VirtualAllocEx(hProc, nullptr, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) { CloseHandle(hProc); return false; }

    WriteProcessMemory(hProc, remote, dllPath, len, nullptr);

    HMODULE k32 = GetModuleHandleA("kernel32.dll");
    auto loadLib = (LPTHREAD_START_ROUTINE)GetProcAddress(k32, "LoadLibraryA");

    HANDLE hThread = CreateRemoteThread(hProc, nullptr, 0, loadLib, remote, 0, nullptr);
    if (!hThread) {
        VirtualFreeEx(hProc, remote, 0, MEM_RELEASE);
        CloseHandle(hProc);
        return false;
    }

    WaitForSingleObject(hThread, INFINITE);

    DWORD exitCode = 0;
    GetExitCodeThread(hThread, &exitCode);

    VirtualFreeEx(hProc, remote, 0, MEM_RELEASE);
    CloseHandle(hThread);
    CloseHandle(hProc);
    return exitCode != 0;
}

int main() {
    std::cout << "DropExecutor\n";
    std::cout << "1) Инжект DLL\n2) Выполнить скрипт\nВыбор: ";

    int choice = 0;
    std::cin >> choice;
    std::cin.ignore();

    DWORD pid = 0;
    while (!(pid = FindProcess(L"RobloxPlayerBeta.exe"))) {
        std::cout << "RobloxPlayerBeta.exe не найден. Запусти Roblox и нажми Enter...\n";
        std::cin.get();
    }
    std::cout << "[+] PID " << pid << "\n";

    if (choice == 1) {
        std::cout << "Путь к DLL: ";
        std::string dll; std::getline(std::cin, dll);
        std::cout << (Inject(pid, dll.c_str()) ? "[+] Инжект OK\n" : "[!] Ошибка инжекта\n");
    } else {
        std::cout << "Путь к .lua: ";
        std::string path; std::getline(std::cin, path);
        std::ifstream f(path);
        if (!f) { std::cout << "[!] Файл не открыт\n"; return 1; }
        std::stringstream ss; ss << f.rdbuf();
        ExecuteScript(ss.str());
    }

    std::cin.get();
    return 0;
}
#endif

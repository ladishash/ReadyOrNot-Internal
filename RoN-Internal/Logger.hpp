#pragma once
#include <Windows.h>
#include <cstdio>
#include <mutex>
#include <string>

namespace Logger
{
    // Shared state for all translation units
    struct State {
        bool bAllocated = false;
        std::mutex LogMutex;
    };

    // Meyers Singleton: Guarantees one instance across the DLL
    inline State& GetState() {
        static State s;
        return s;
    }

    // Empties the log so it only ever holds the current launch
    inline void StartNewFile()
    {
        FILE* f = nullptr;
        fopen_s(&f, "RoN-Internal.log", "w");
        if (f) fclose(f);
    }

    inline void Init()
    {
        State& s = GetState();
        std::lock_guard<std::mutex> lock(s.LogMutex);

        if (s.bAllocated) return;
        
        AllocConsole();
        FILE* Dummy;
        freopen_s(&Dummy, "CONOUT$", "w", stdout);
        freopen_s(&Dummy, "CONIN$", "r", stdin);
        
        s.bAllocated = true;
        printf("[+] Console Initialized\n");
    }

    inline void Cleanup()
    {
        State& s = GetState();
        std::lock_guard<std::mutex> lock(s.LogMutex);

        if (s.bAllocated)
        {
            FreeConsole();
            if (stdout) fclose(stdout);
            if (stdin) fclose(stdin);
            s.bAllocated = false;
        }
    }

    // Variadic Log
    template <typename... Args>
    inline void Log(const char* format, Args... args)
    {
        State& s = GetState();
        std::lock_guard<std::mutex> lock(s.LogMutex);

        char buf[1024];
        snprintf(buf, sizeof(buf), format, args...);

        if (s.bAllocated)
        {
            printf("%s\n", buf);
        }

        // Also write to RoN-Internal.log next to DLL if possible
        FILE* f = nullptr;
        fopen_s(&f, "RoN-Internal.log", "a");
        if (f)
        {
            fprintf(f, "%s\n", buf);
            fclose(f);
        }
    }

    // String overload
    inline void Log(const std::string& msg)
    {
        Log("%s", msg.c_str());
    }
    
    // Char* overload (ambiguity resolution)
    inline void Log(const char* msg)
    {
        Log("%s", msg);
    }
}
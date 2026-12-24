#include "threads.h"

#include <QtGlobal>

#ifdef Q_OS_WIN
#include <cstring>

#include <windows.h>
#endif

#ifdef __MINGW32__
#include <pthread.h>

namespace
{
    int join(const pthread_t thread, void **result)
    {
        const int error = pthread_join(thread, result);
        if (error == 0)
            return 0;
        const auto handle = reinterpret_cast<HANDLE>(thread);
        const DWORD id = GetThreadId(handle);
        if (id == 0 || id == GetCurrentThreadId())
            return error;
        // Such a thread sleeps when it is done, until it is called; this is what win_thread::join() of Boost.Asio does.
        QueueUserAPC([](ULONG_PTR) {}, handle, 0);
        return WaitForSingleObject(handle, INFINITE) == WAIT_OBJECT_0 ? 0 : error;
    }
}

void waitForThreadsOfLibtorrent()
{
    const HMODULE library = GetModuleHandleW(L"libtorrent-rasterbar.dll");
    if (!library)
        return;
    auto *const base = reinterpret_cast<std::byte *>(library);
    const auto *const head = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + reinterpret_cast<const IMAGE_DOS_HEADER *>(base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY &imports = head->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (imports.Size == 0)
        return;
    for (auto *from = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR *>(base + imports.VirtualAddress); from->Name != 0; ++from)
    {
        if (from->OriginalFirstThunk == 0)
            continue;
        const auto *name = reinterpret_cast<const IMAGE_THUNK_DATA *>(base + from->OriginalFirstThunk);
        auto *place = reinterpret_cast<IMAGE_THUNK_DATA *>(base + from->FirstThunk);
        for (; name->u1.AddressOfData != 0; ++name, ++place)
        {
            if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal)
                || std::strcmp(reinterpret_cast<const char *>(reinterpret_cast<const IMAGE_IMPORT_BY_NAME *>(base + name->u1.AddressOfData)->Name), "pthread_join") != 0)
                continue;
            DWORD before = 0;
            if (!VirtualProtect(&place->u1.Function, sizeof(place->u1.Function), PAGE_READWRITE, &before))
                return;
            place->u1.Function = reinterpret_cast<ULONGLONG>(&join);
            VirtualProtect(&place->u1.Function, sizeof(place->u1.Function), before, &before);
            return;
        }
    }
}
#else
void waitForThreadsOfLibtorrent() {}
#endif

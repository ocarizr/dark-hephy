#pragma once
#include <memory>
#include <windows.h>

namespace dh::platform::windows
{
struct CloseHandleOnExit
{
    void operator()(void *handle) const noexcept
    {
        CloseHandle(handle);
    }
};

using Handle = std::unique_ptr<void, CloseHandleOnExit>;

inline Handle own_handle(HANDLE handle)
{
    return Handle(handle == INVALID_HANDLE_VALUE ? nullptr : handle);
}
} // namespace dh::platform::windows

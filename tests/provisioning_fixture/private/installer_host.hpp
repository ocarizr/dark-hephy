#pragma once
#include <string_view>

inline constexpr int restart_required = 3010;
inline constexpr int restart_initiated = 1641;

unsigned long fixture_process_id();
bool launch_managed_fixture_child(const wchar_t *executable, std::wstring_view child_argument);
bool inherited_windows_paths_match();

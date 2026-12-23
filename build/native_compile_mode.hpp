#pragma once

// Compiled before each translation unit sharing production C++ types.
#if defined(__APPLE__)
#if !defined(__cpp_rtti)
#error Dark Hephy native mode requires RTTI for Apple system exceptions
#endif
#elif defined(_CPPRTTI) || defined(__GXX_RTTI) || defined(__cpp_rtti)
#error Dark Hephy native mode requires RTTI to be disabled
#endif

#if defined(__clang__)
#if !__has_feature(cxx_exceptions)
#error Dark Hephy native mode requires C++ exceptions
#endif
#if defined(__APPLE__) != __has_feature(cxx_rtti)
#error Dark Hephy native mode requires the host RTTI setting
#endif
#elif defined(_MSC_VER)
#if !defined(_CPPUNWIND)
#error Dark Hephy native mode requires C++ exception unwinding
#endif
#else
#error Dark Hephy native mode requires MSVC or Clang
#endif

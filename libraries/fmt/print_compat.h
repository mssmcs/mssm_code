#ifndef MSSM_PRINT_COMPAT_H
#define MSSM_PRINT_COMPAT_H

// This header provides compatibility for C++23's print/println functions
// It will use the native implementation when available, and fallback to
// the fmt library when needed
//
// Formatting always uses std::format, so a std::formatter for your own type works
// with std::format, print and println on every compiler.

#include <format>

// CMake checks if print works, because some compilers have the header but can't link it
#if defined(HAS_CPP23_PRINT)
#define MSSM_HAS_CPP23_PRINT HAS_CPP23_PRINT
#elif __cpp_lib_print >= 202207L
// Fallback to checking the feature test macro
#define MSSM_HAS_CPP23_PRINT 1
#else
// Neither CMake nor feature test macro indicates print is available
#define MSSM_HAS_CPP23_PRINT 0
#endif

// Include the appropriate headers based on what's available
#if MSSM_HAS_CPP23_PRINT
#include <print>
#else
#include <cstdio>
#include <fmt/format.h>

// Create std::print and std::println fallbacks. fmt only writes the text, because it
// shows Unicode correctly in the Windows console.
namespace std {
template<typename... Args>
void print(FILE* file, format_string<Args...> fmt_str, Args&&... args) {
    fmt::print(file, "{}", std::format(fmt_str, std::forward<Args>(args)...));
}

template<typename... Args>
void print(format_string<Args...> fmt_str, Args&&... args) {
    std::print(stdout, fmt_str, std::forward<Args>(args)...);
}

template<typename... Args>
void println(FILE* file, format_string<Args...> fmt_str, Args&&... args) {
    fmt::print(file, "{}\n", std::format(fmt_str, std::forward<Args>(args)...));
}

template<typename... Args>
void println(format_string<Args...> fmt_str, Args&&... args) {
    std::println(stdout, fmt_str, std::forward<Args>(args)...);
}

// Special case for no arguments
inline void println(FILE* file) {
    fmt::print(file, "\n");
}

inline void println() {
    std::println(stdout);
}
}
#endif

// Helper macro to define formatters for custom types
#define MSSM_DEFINE_FORMATTER(Type, FormatFunc) \
template <> \
    struct std::formatter<Type> : std::formatter<std::string> { \
        template <typename FormatContext> \
        auto format(const Type& value, FormatContext& ctx) const { \
            return FormatFunc(value, ctx); \
    } \
}

#endif // MSSM_PRINT_COMPAT_H

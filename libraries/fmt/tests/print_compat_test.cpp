#include <gtest/gtest.h>

#include <format>
#include <string>

#include <fmt/format.h> // has to be available with every compiler

#include "array.h"
#include "print_compat.h"
#include "vec2d.h"
#include "vec3d.h"
#include "vec4d.h"

namespace {

struct Celsius {
    double degrees;
};

} // namespace

template <typename FormatContext>
auto formatCelsius(const Celsius& value, FormatContext& ctx) {
    return std::format_to(ctx.out(), "{:.1f} C", value.degrees);
}

MSSM_DEFINE_FORMATTER(Celsius, formatCelsius);

namespace {

TEST(PrintCompat, PrintsToStdout) {
    testing::internal::CaptureStdout();
    std::print("{} {:>3}", "a", 1);
    std::println("{}", Vec2d{1, 2});
    std::println();
    EXPECT_EQ(testing::internal::GetCapturedStdout(), "a   1" + std::format("{}", Vec2d{1, 2}) + "\n\n");
}

TEST(PrintCompat, PrintsToStderr) {
    testing::internal::CaptureStderr();
    std::print(stderr, "{}", 1);
    std::println(stderr, "{{{}}}", 2);
    EXPECT_EQ(testing::internal::GetCapturedStderr(), "1{2}\n");
}

TEST(PrintCompat, StdFormatKnowsTheLibraryTypes) {
    EXPECT_EQ(std::format("{}", Vec2d{1, 2}), vec2_to_string(Vec2d{1, 2}));
    EXPECT_EQ(std::format("{}", Vec3d{1, 2, 3}), vec3_to_string(Vec3d{1, 2, 3}));
    EXPECT_EQ(std::format("{}", Vec4d{1, 2, 3, 4}), vec4_to_string(Vec4d{1, 2, 3, 4}));
    mssm::Array<int> numbers{1, 2, 3};
    EXPECT_EQ(std::format("{}", numbers), array_to_string(numbers));
}

TEST(PrintCompat, DefineFormatterWorks) {
    EXPECT_EQ(std::format("{}", Celsius{21.5}), "21.5 C");
}

TEST(PrintCompat, FmtIsAvailable) {
    EXPECT_EQ(fmt::format("{:x}", 255), "ff");
}

} // namespace

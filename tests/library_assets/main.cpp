#include "paths.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

bool failed = false;

void check(bool ok, const std::string& what)
{
    std::cout << (ok ? "ok: " : "FAILED: ") << what << std::endl;
    failed = failed || !ok;
}

std::string firstLine(const std::string& asset)
{
    std::ifstream file(Paths::findAsset(asset));
    std::string line;
    std::getline(file, line);
    if (!line.empty() && line.back() == '\r') {
        line.pop_back(); // git can check out text files with Windows line ends
    }
    return line;
}

} // namespace

int main()
{
    check(firstLine("app.txt") == "Only the app has this file.", "the app has its own asset");
    check(std::filesystem::exists(Paths::findAsset("fonts/Roboto-Regular.ttf")), "the app has the library's asset");
    check(firstLine("fonts/LICENSE.txt") == "This file belongs to the app.", "the app's file is used instead of the library's");
    return failed ? 1 : 0;
}

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

// Shows what run.bat gave it. test.bat checks this.
int main(int argc, char** argv)
{
    const char* vsync = std::getenv("MSSM_VSYNC");
    std::cout << "vsync=" << (vsync ? vsync : "unset") << "\n";
    std::cout << "folder=" << std::filesystem::current_path().filename().string() << "\n";
    for (int i = 1; i < argc; i++) {
        std::cout << "argument " << i << "=[" << argv[i] << "]\n";
    }
    std::string line;
    std::getline(std::cin, line);
    std::cout << "typed=[" << line << "]\n";
    return 3;
}

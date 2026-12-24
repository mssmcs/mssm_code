#ifndef PATHS_H
#define PATHS_H

#include <string>

class Paths
{
public:
    static std::string findAsset(std::string filename);
    // findAsset for a program at the given path
    static std::string findAssetFor(const std::string& executable, std::string filename);
    static std::string executablePath();
    static std::string documentsFolder();
};

#endif // PATHS_H

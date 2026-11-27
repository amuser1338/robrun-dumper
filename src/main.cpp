#include "il2cpp.h"
#include "util.h"

#include <cstdio>

int main(int argc, char** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("ROB RUN IL2CPP dumper\n");

    std::string argument = argc > 1 ? argv[1] : std::string();
    std::string gameDirectory = FindGameDirectory(argument);
    if (gameDirectory.empty()) {
        std::printf("Game directory not found\n");
        return 1;
    }
    std::printf("Game: %s\n", gameDirectory.c_str());

    std::string dataDirectory = FindDataDirectory(gameDirectory);
    if (dataDirectory.empty()) {
        std::printf("Data directory not found\n");
        return 1;
    }

    std::string il2cppDirectory = PathCombine(dataDirectory, "il2cpp_data");
    if (!DirectoryExists(il2cppDirectory)) il2cppDirectory = dataDirectory;
    std::string metadataPath = PathCombine(PathCombine(il2cppDirectory, "Metadata"), "global-metadata.dat");
    if (!FileExists(metadataPath)) {
        std::printf("global-metadata.dat not found: %s\n", metadataPath.c_str());
        return 1;
    }

    std::string assemblyPath = PathCombine(gameDirectory, "GameAssembly.dll");
    if (!FileExists(assemblyPath)) {
        std::printf("GameAssembly.dll not found: %s\n", assemblyPath.c_str());
        return 1;
    }

    DumpModel model;
    model.gameDirectory = gameDirectory;
    model.dataDirectory = dataDirectory;
    model.il2cppDirectory = il2cppDirectory;
    model.assemblyPath = assemblyPath;
    model.metadataPath = metadataPath;
    model.imageBase = PeImageBase(assemblyPath);
    model.typeCount = 0;
    model.methodCount = 0;
    model.fieldCount = 0;

    Il2CppApi api;
    std::string error;
    std::printf("Loading %s\n", assemblyPath.c_str());
    if (!LoadIl2CppApi(assemblyPath, api, error)) {
        std::printf("Failed: %s\n", error.c_str());
        return 1;
    }
    model.moduleBase = api.base;
    std::printf("Module base: 0x%016llX\n", static_cast<unsigned long long>(model.moduleBase));

    std::printf("Initializing runtime and enumerating types...\n");
    if (!EnumerateIl2Cpp(api, model, error)) {
        std::printf("Failed: %s\n", error.c_str());
        return 1;
    }

    std::printf("Types: %llu, Methods: %llu, Fields: %llu\n",
        static_cast<unsigned long long>(model.typeCount),
        static_cast<unsigned long long>(model.methodCount),
        static_cast<unsigned long long>(model.fieldCount));

    std::string exeDirectory = ExecutableDirectory();
    std::string outputDirectory = exeDirectory.empty() ? "dump" : PathCombine(exeDirectory, "dump");
    CreateDirectoryA(outputDirectory.c_str(), nullptr);

    std::printf("Writing dump.cs, script.json, classes.json...\n");
    WriteDumps(model, outputDirectory);
    std::printf("Writing dummy assemblies...\n");
    WriteDummyDlls(model, outputDirectory);
    std::printf("Done. Output: %s\n", outputDirectory.c_str());
    return 0;
}

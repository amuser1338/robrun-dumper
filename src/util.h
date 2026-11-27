#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

struct DumpModel;

void WriteDumps(const DumpModel& model, const std::string& outputDirectory);
void WriteDummyDlls(const DumpModel& model, const std::string& outputDirectory);

std::string ToLower(std::string value);
std::string Trim(const std::string& value);
std::string PathCombine(const std::string& left, const std::string& right);
std::string PathDirectory(const std::string& path);
std::string PathFileName(const std::string& path);
std::string StripExtension(const std::string& name);
bool FileExists(const std::string& path);
bool DirectoryExists(const std::string& path);
std::string JsonEscape(const std::string& value);
std::string Hex(uint64_t value, int digits = 0);
std::string NormalizeTypeName(const std::string& name);
std::string SimpleTypeName(const std::string& fullName);
std::string ExecutableDirectory();
std::string FindGameDirectory(const std::string& argument);
std::string FindDataDirectory(const std::string& gameDirectory);
uint64_t PeImageBase(const std::string& path);
uint64_t RvaToFileOffset(const std::string& path, uint64_t rva);
bool ReadRegistryString(HKEY root, const char* key, const char* value, std::string& output);
std::vector<std::string> GetSteamLibraryPaths();

class BufferedFile {
public:
    explicit BufferedFile(const std::string& path);
    ~BufferedFile();
    bool Open();
    void Write(const char* data, size_t length);
    void Write(const std::string& text);
    void WriteLine(const std::string& text);
    void Flush();
    bool Good() const;
private:
    std::string path;
    FILE* file;
    std::vector<char> buffer;
    size_t used;
};

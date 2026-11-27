#include "util.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

static std::string ReadFileBytes(const std::string& path, size_t limit)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream) return std::string();
    std::string data;
    data.resize(limit);
    stream.read(&data[0], static_cast<std::streamsize>(limit));
    data.resize(static_cast<size_t>(stream.gcount()));
    return data;
}

std::string ToLower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string Trim(const std::string& value)
{
    size_t start = value.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return std::string();
    size_t end = value.find_last_not_of(" \t\r\n");
    return value.substr(start, end - start + 1);
}

std::string PathCombine(const std::string& left, const std::string& right)
{
    if (left.empty()) return right;
    if (right.empty()) return left;
    char last = left.back();
    if (last == '\\' || last == '/') return left + right;
    return left + "\\" + right;
}

std::string PathDirectory(const std::string& path)
{
    size_t pos = path.find_last_of("\\/");
    if (pos == std::string::npos) return std::string();
    return path.substr(0, pos);
}

std::string PathFileName(const std::string& path)
{
    size_t pos = path.find_last_of("\\/");
    if (pos == std::string::npos) return path;
    return path.substr(pos + 1);
}

std::string StripExtension(const std::string& name)
{
    size_t pos = name.rfind('.');
    if (pos == std::string::npos) return name;
    return name.substr(0, pos);
}

bool FileExists(const std::string& path)
{
    DWORD attr = GetFileAttributesA(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

bool DirectoryExists(const std::string& path)
{
    DWORD attr = GetFileAttributesA(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
}

std::string JsonEscape(const std::string& value)
{
    std::string out;
    out.reserve(value.size() + 8);
    for (unsigned char c : value) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out += static_cast<char>(c);
            }
        }
    }
    return out;
}

std::string Hex(uint64_t value, int digits)
{
    char buf[32];
    if (digits > 0) std::snprintf(buf, sizeof(buf), "%0*llX", digits, static_cast<unsigned long long>(value));
    else std::snprintf(buf, sizeof(buf), "%llX", static_cast<unsigned long long>(value));
    return std::string(buf);
}

std::string NormalizeTypeName(const std::string& name)
{
    static const char* pairs[][2] = {
        {"System.Void", "void"},
        {"System.Boolean", "bool"},
        {"System.Char", "char"},
        {"System.SByte", "sbyte"},
        {"System.Byte", "byte"},
        {"System.Int16", "short"},
        {"System.UInt16", "ushort"},
        {"System.Int32", "int"},
        {"System.UInt32", "uint"},
        {"System.Int64", "long"},
        {"System.UInt64", "ulong"},
        {"System.Single", "float"},
        {"System.Double", "double"},
        {"System.String", "string"},
        {"System.Object", "object"},
        {"System.Decimal", "decimal"},
        {"System.IntPtr", "IntPtr"},
        {"System.UIntPtr", "UIntPtr"}
    };
    for (auto& pair : pairs) {
        if (name == pair[0]) return pair[1];
    }
    return name;
}

std::string SimpleTypeName(const std::string& fullName)
{
    size_t pos = fullName.rfind('.');
    if (pos == std::string::npos) return fullName;
    return fullName.substr(pos + 1);
}

std::string ExecutableDirectory()
{
    char path[MAX_PATH];
    DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return std::string();
    return PathDirectory(std::string(path, length));
}

bool ReadRegistryString(HKEY root, const char* key, const char* value, std::string& output)
{
    HKEY handle = nullptr;
    if (RegOpenKeyExA(root, key, 0, KEY_READ, &handle) != ERROR_SUCCESS) return false;
    char buffer[4096];
    DWORD size = sizeof(buffer);
    LONG result = RegQueryValueExA(handle, value, nullptr, nullptr, reinterpret_cast<LPBYTE>(buffer), &size);
    RegCloseKey(handle);
    if (result != ERROR_SUCCESS) return false;
    output.assign(buffer, size > 0 ? size - 1 : 0);
    return !output.empty();
}

std::vector<std::string> GetSteamLibraryPaths()
{
    std::vector<std::string> paths;
    std::string steam;
    if (!ReadRegistryString(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", steam)) {
        ReadRegistryString(HKEY_LOCAL_MACHINE, "SOFTWARE\\WOW6432Node\\Valve\\Steam", "InstallPath", steam);
    }
    if (!steam.empty()) paths.push_back(steam);

    std::vector<std::string> roots = paths;
    for (const auto& root : roots) {
        std::string vdf = PathCombine(PathCombine(root, "steamapps"), "libraryfolders.vdf");
        std::string content = ReadFileBytes(vdf, 1 << 22);
        std::istringstream stream(content);
        std::string line;
        while (std::getline(stream, line)) {
            size_t keyPos = line.find("\"path\"");
            if (keyPos == std::string::npos) continue;
            size_t first = line.find('"', keyPos + 6);
            size_t second = first == std::string::npos ? std::string::npos : line.find('"', first + 1);
            if (second == std::string::npos) continue;
            std::string folder = line.substr(first + 1, second - first - 1);
            std::replace(folder.begin(), folder.end(), '/', '\\');
            std::string doubled;
            for (char c : folder) {
                doubled += c;
                if (c == '\\') doubled += c;
            }
            paths.push_back(folder);
        }
    }
    return paths;
}

std::string FindGameDirectory(const std::string& argument)
{
    std::vector<std::string> candidates;
    if (!argument.empty()) candidates.push_back(argument);
    candidates.push_back("C:\\Program Files (x86)\\Steam\\steamapps\\common\\Rob Run");
    candidates.push_back("C:\\Program Files\\Steam\\steamapps\\common\\Rob Run");

    for (const auto& root : GetSteamLibraryPaths()) {
        candidates.push_back(PathCombine(PathCombine(PathCombine(root, "steamapps"), "common"), "Rob Run"));
    }

    std::string exeDir = ExecutableDirectory();
    if (!exeDir.empty()) {
        candidates.push_back(exeDir);
        candidates.push_back(PathDirectory(exeDir));
    }
    candidates.push_back(".");

    for (const auto& candidate : candidates) {
        if (candidate.empty()) continue;
        if (FileExists(PathCombine(candidate, "GameAssembly.dll")) && DirectoryExists(PathCombine(candidate, "ROB RUN_Data"))) {
            char absolute[MAX_PATH];
            if (GetFullPathNameA(candidate.c_str(), MAX_PATH, absolute, nullptr) != 0) return absolute;
            return candidate;
        }
    }

    for (const auto& candidate : candidates) {
        if (candidate.empty()) continue;
        if (FileExists(PathCombine(candidate, "GameAssembly.dll"))) {
            char absolute[MAX_PATH];
            if (GetFullPathNameA(candidate.c_str(), MAX_PATH, absolute, nullptr) != 0) return absolute;
            return candidate;
        }
    }
    return std::string();
}

std::string FindDataDirectory(const std::string& gameDirectory)
{
    std::vector<std::string> candidates;
    candidates.push_back(PathCombine(gameDirectory, "ROB RUN_Data"));
    candidates.push_back(PathCombine(gameDirectory, "Rob Run_Data"));

    WIN32_FIND_DATAA findData;
    std::string pattern = PathCombine(gameDirectory, "*_Data");
    HANDLE handle = FindFirstFileA(pattern.c_str(), &findData);
    if (handle != INVALID_HANDLE_VALUE) {
        do {
            if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                candidates.push_back(PathCombine(gameDirectory, findData.cFileName));
            }
        } while (FindNextFileA(handle, &findData));
        FindClose(handle);
    }

    for (const auto& candidate : candidates) {
        if (FileExists(PathCombine(PathCombine(PathCombine(candidate, "il2cpp_data"), "Metadata"), "global-metadata.dat"))) return candidate;
    }
    for (const auto& candidate : candidates) {
        if (FileExists(PathCombine(PathCombine(candidate, "Metadata"), "global-metadata.dat"))) return candidate;
    }
    return candidates.empty() ? std::string() : candidates.front();
}

uint64_t PeImageBase(const std::string& path)
{
    std::string data = ReadFileBytes(path, 0x1000);
    if (data.size() < 0x100) return 0;
    uint32_t peOffset = 0;
    std::memcpy(&peOffset, data.data() + 0x3C, 4);
    if (peOffset + 24 > data.size()) return 0;
    uint16_t magic = 0;
    std::memcpy(&magic, data.data() + peOffset + 24, 2);
    uint64_t imageBase = 0;
    if (magic == 0x20B) {
        std::memcpy(&imageBase, data.data() + peOffset + 24 + 24, 8);
    } else if (magic == 0x10B) {
        uint32_t value = 0;
        std::memcpy(&value, data.data() + peOffset + 24 + 28, 4);
        imageBase = value;
    }
    return imageBase;
}

uint64_t RvaToFileOffset(const std::string& path, uint64_t rva)
{
    std::string data = ReadFileBytes(path, 0x4000);
    if (data.size() < 0x100) return rva;
    uint32_t peOffset = 0;
    std::memcpy(&peOffset, data.data() + 0x3C, 4);
    if (peOffset + 24 > data.size()) return rva;
    uint16_t sections = 0;
    uint16_t optionalSize = 0;
    std::memcpy(&sections, data.data() + peOffset + 6, 2);
    std::memcpy(&optionalSize, data.data() + peOffset + 20, 2);
    size_t table = peOffset + 24 + optionalSize;
    for (uint16_t i = 0; i < sections; ++i) {
        size_t row = table + i * 40;
        if (row + 40 > data.size()) break;
        uint32_t virtualSize = 0;
        uint32_t virtualAddress = 0;
        uint32_t rawSize = 0;
        uint32_t rawPointer = 0;
        std::memcpy(&virtualSize, data.data() + row + 8, 4);
        std::memcpy(&virtualAddress, data.data() + row + 12, 4);
        std::memcpy(&rawSize, data.data() + row + 16, 4);
        std::memcpy(&rawPointer, data.data() + row + 20, 4);
        uint64_t span = virtualSize > rawSize ? virtualSize : rawSize;
        if (rva >= virtualAddress && rva < virtualAddress + span) return rawPointer + (rva - virtualAddress);
    }
    return rva;
}

BufferedFile::BufferedFile(const std::string& target) : path(target), file(nullptr), buffer(1 << 20), used(0)
{
}

BufferedFile::~BufferedFile()
{
    Flush();
    if (file) std::fclose(file);
}

bool BufferedFile::Open()
{
    file = std::fopen(path.c_str(), "wb");
    return file != nullptr;
}

void BufferedFile::Write(const char* data, size_t length)
{
    if (!file) return;
    if (length >= buffer.size()) {
        Flush();
        std::fwrite(data, 1, length, file);
        return;
    }
    if (used + length > buffer.size()) Flush();
    std::memcpy(buffer.data() + used, data, length);
    used += length;
}

void BufferedFile::Write(const std::string& text)
{
    Write(text.data(), text.size());
}

void BufferedFile::WriteLine(const std::string& text)
{
    Write(text);
    Write("\n", 1);
}

void BufferedFile::Flush()
{
    if (!file) return;
    if (used > 0) std::fwrite(buffer.data(), 1, used, file);
    used = 0;
}

bool BufferedFile::Good() const
{
    return file != nullptr;
}

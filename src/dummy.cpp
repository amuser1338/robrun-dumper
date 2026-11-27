#include "il2cpp.h"
#include "util.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <unordered_map>

namespace {

enum TableId {
    T_MODULE = 0x00,
    T_TYPEREF = 0x01,
    T_TYPEDEF = 0x02,
    T_FIELD = 0x04,
    T_METHOD = 0x06,
    T_PARAM = 0x08,
    T_INTERFACEIMPL = 0x09,
    T_EVENT = 0x14,
    T_PROPERTY = 0x17,
    T_METHODSEMANTICS = 0x18,
    T_MODULEREF = 0x1A,
    T_TYPESPEC = 0x1B,
    T_ASSEMBLY = 0x20,
    T_ASSEMBLYREF = 0x23,
    T_COUNT = 0x40
};

void AppendU16(std::vector<uint8_t>& out, uint32_t value)
{
    out.push_back(static_cast<uint8_t>(value));
    out.push_back(static_cast<uint8_t>(value >> 8));
}

void AppendU32(std::vector<uint8_t>& out, uint32_t value)
{
    out.push_back(static_cast<uint8_t>(value));
    out.push_back(static_cast<uint8_t>(value >> 8));
    out.push_back(static_cast<uint8_t>(value >> 16));
    out.push_back(static_cast<uint8_t>(value >> 24));
}

void AppendWidth(std::vector<uint8_t>& out, uint32_t value, uint32_t width)
{
    for (uint32_t i = 0; i < width; ++i) out.push_back(static_cast<uint8_t>(value >> (i * 8)));
}

template <typename T>
void WriteAt(std::vector<uint8_t>& out, size_t offset, T value)
{
    uint64_t bits = static_cast<uint64_t>(value);
    for (size_t i = 0; i < sizeof(T); ++i) out[offset + i] = static_cast<uint8_t>(bits >> (i * 8));
}

void AppendCompressed(std::vector<uint8_t>& out, uint32_t value)
{
    if (value < 0x80) {
        out.push_back(static_cast<uint8_t>(value));
    } else if (value < 0x4000) {
        out.push_back(static_cast<uint8_t>(0x80 | (value >> 8)));
        out.push_back(static_cast<uint8_t>(value));
    } else {
        out.push_back(static_cast<uint8_t>(0xC0 | (value >> 24)));
        out.push_back(static_cast<uint8_t>(value >> 16));
        out.push_back(static_cast<uint8_t>(value >> 8));
        out.push_back(static_cast<uint8_t>(value));
    }
}

uint32_t Align4(uint32_t value)
{
    return (value + 3) & ~3u;
}

struct StringHeap {
    std::vector<uint8_t> data;
    std::unordered_map<std::string, uint32_t> cache;

    StringHeap() { data.push_back(0); }

    uint32_t Add(const std::string& text)
    {
        auto it = cache.find(text);
        if (it != cache.end()) return it->second;
        uint32_t offset = static_cast<uint32_t>(data.size());
        data.insert(data.end(), text.begin(), text.end());
        data.push_back(0);
        cache[text] = offset;
        return offset;
    }
};

struct BlobHeap {
    std::vector<uint8_t> data;
    std::unordered_map<std::string, uint32_t> cache;

    BlobHeap() { data.push_back(0); }

    uint32_t Add(const std::vector<uint8_t>& blob)
    {
        std::string key(reinterpret_cast<const char*>(blob.data()), blob.size());
        auto it = cache.find(key);
        if (it != cache.end()) return it->second;
        uint32_t offset = static_cast<uint32_t>(data.size());
        AppendCompressed(data, static_cast<uint32_t>(blob.size()));
        data.insert(data.end(), blob.begin(), blob.end());
        cache[key] = offset;
        return offset;
    }
};

struct TypeLocation {
    std::string assembly;
    bool valueType;
};

class AssemblyBuilder {
public:
    explicit AssemblyBuilder(const std::string& name, const std::unordered_map<std::string, TypeLocation>& locations)
        : assemblyName(name), locations(locations), rows(T_COUNT), guids(16, 0)
    {
        guids[0] = 0x2A;
        guids[15] = 0x7C;
    }

    StringHeap strings;
    BlobHeap blobs;
    std::vector<uint8_t> guids;
    std::vector<std::vector<std::vector<uint32_t>>> rows;
    std::string assemblyName;
    const std::unordered_map<std::string, TypeLocation>& locations;
    std::unordered_map<std::string, uint32_t> assemblyRefs;
    std::unordered_map<std::string, uint32_t> typeRefs;
    std::unordered_map<std::string, uint32_t> typeDefs;

    uint32_t StringWidth() const { return strings.data.size() < 0x10000 ? 2 : 4; }
    uint32_t BlobWidth() const { return blobs.data.size() < 0x10000 ? 2 : 4; }
    uint32_t GuidWidth() const { return (guids.size() / 16) < 0x10000 ? 2 : 4; }
    uint32_t SimpleWidth(int table) const { return rows[table].size() < 0x10000 ? 2 : 4; }

    uint32_t CodedWidth(int bits, std::initializer_list<int> tables) const
    {
        size_t maximum = 0;
        for (int table : tables) maximum = std::max(maximum, rows[table].size());
        return maximum < (static_cast<size_t>(1) << (16 - bits)) ? 2 : 4;
    }

    uint32_t CodedTypeDefOrRef(uint32_t tableId, uint32_t index)
    {
        uint32_t tag = tableId == T_TYPEDEF ? 0 : (tableId == T_TYPEREF ? 1 : 2);
        return (index << 2) | tag;
    }

    uint32_t AddAssemblyRef(const std::string& name)
    {
        auto it = assemblyRefs.find(name);
        if (it != assemblyRefs.end()) return it->second;
        uint32_t index = static_cast<uint32_t>(rows[T_ASSEMBLYREF].size() + 1);
        rows[T_ASSEMBLYREF].push_back({0, 0, 0, 0, 0, 0, strings.Add(name), 0, 0});
        assemblyRefs[name] = index;
        return index;
    }

    uint32_t AddTypeRef(const std::string& fullName, const std::string& ownerAssembly)
    {
        std::string key = ownerAssembly + "|" + fullName;
        auto it = typeRefs.find(key);
        if (it != typeRefs.end()) return it->second;
        size_t dot = fullName.rfind('.');
        std::string ns = dot == std::string::npos ? std::string() : fullName.substr(0, dot);
        std::string name = dot == std::string::npos ? fullName : fullName.substr(dot + 1);
        uint32_t scope = 0;
        if (!ownerAssembly.empty() && ownerAssembly != assemblyName) {
            scope = (AddAssemblyRef(ownerAssembly) << 2) | 2;
        }
        uint32_t index = static_cast<uint32_t>(rows[T_TYPEREF].size() + 1);
        rows[T_TYPEREF].push_back({scope, strings.Add(name), strings.Add(ns)});
        typeRefs[key] = index;
        return index;
    }

    uint32_t ResolveType(const std::string& fullName)
    {
        auto local = typeDefs.find(fullName);
        if (local != typeDefs.end()) return CodedTypeDefOrRef(T_TYPEDEF, local->second);

        std::string bare = fullName;
        size_t tick = bare.find('`');
        if (tick != std::string::npos) bare = bare.substr(0, tick);

        auto location = locations.find(fullName);
        std::string owner;
        if (location != locations.end()) {
            owner = location->second.assembly;
        } else {
            auto fallback = locations.find(bare);
            if (fallback != locations.end()) owner = fallback->second.assembly;
        }
        if (owner.empty()) owner = "mscorlib";
        return CodedTypeDefOrRef(T_TYPEREF, AddTypeRef(fullName, owner));
    }

    void EncodePrimitive(std::vector<uint8_t>& out, const std::string& name, bool& matched)
    {
        static const std::map<std::string, uint8_t> primitives = {
            {"void", 0x01}, {"bool", 0x02}, {"char", 0x03}, {"sbyte", 0x04},
            {"byte", 0x05}, {"short", 0x06}, {"ushort", 0x07}, {"int", 0x08},
            {"uint", 0x09}, {"long", 0x0A}, {"ulong", 0x0B}, {"float", 0x0C},
            {"double", 0x0D}, {"string", 0x0E}, {"IntPtr", 0x18}, {"UIntPtr", 0x19},
            {"object", 0x1C}, {"System.Void", 0x01}, {"System.Boolean", 0x02},
            {"System.Char", 0x03}, {"System.SByte", 0x04}, {"System.Byte", 0x05},
            {"System.Int16", 0x06}, {"System.UInt16", 0x07}, {"System.Int32", 0x08},
            {"System.UInt32", 0x09}, {"System.Int64", 0x0A}, {"System.UInt64", 0x0B},
            {"System.Single", 0x0C}, {"System.Double", 0x0D}, {"System.String", 0x0E},
            {"System.IntPtr", 0x18}, {"System.UIntPtr", 0x19}, {"System.Object", 0x1C}
        };
        auto it = primitives.find(name);
        matched = it != primitives.end();
        if (matched) out.push_back(it->second);
    }

    std::vector<uint8_t> EncodeType(std::string name)
    {
        std::vector<uint8_t> wrappers;
        while (true) {
            if (name.size() >= 2 && name.compare(name.size() - 2, 2, "[]") == 0) {
                wrappers.push_back(0x1D);
                name.resize(name.size() - 2);
            } else if (name.size() >= 3 && name.compare(name.size() - 3, 3, "[,]") == 0) {
                wrappers.push_back(0x14);
                name.resize(name.size() - 3);
            } else if (!name.empty() && name.back() == '&') {
                wrappers.push_back(0x10);
                name.resize(name.size() - 1);
            } else if (!name.empty() && name.back() == '*') {
                wrappers.push_back(0x0F);
                name.resize(name.size() - 1);
            } else {
                break;
            }
        }

        size_t bracket = name.find('[');
        if (bracket != std::string::npos) name = name.substr(0, bracket);
        size_t comma = name.find(", ");
        if (comma != std::string::npos) name = name.substr(0, comma);
        name = Trim(name);

        std::vector<uint8_t> out;
        bool matched = false;
        EncodePrimitive(out, name, matched);
        if (!matched) {
            if (!name.empty() && name[0] == '!') {
                out.push_back(0x1C);
            } else {
                uint32_t location = ResolveType(name);
                auto it = locations.find(name);
                bool valueType = it != locations.end() && it->second.valueType;
                out.push_back(valueType ? 0x11 : 0x12);
                AppendCompressed(out, location);
            }
        }
        for (auto it = wrappers.rbegin(); it != wrappers.rend(); ++it) {
            out.push_back(*it);
            if (*it == 0x14) {
                out.push_back(2);
                out.push_back(0);
                out.push_back(0);
            }
        }
        return out;
    }

    uint32_t AddField(const FieldRecord& field)
    {
        std::vector<uint8_t> signature;
        signature.push_back(0x06);
        std::vector<uint8_t> encoded = EncodeType(field.type);
        signature.insert(signature.end(), encoded.begin(), encoded.end());
        uint32_t index = static_cast<uint32_t>(rows[T_FIELD].size() + 1);
        rows[T_FIELD].push_back({field.flags & 0x7FFF, strings.Add(field.name), blobs.Add(signature)});
        return index;
    }

    uint32_t AddMethod(const MethodRecord& method)
    {
        std::vector<uint8_t> signature;
        signature.push_back(0x00);
        AppendCompressed(signature, static_cast<uint32_t>(method.parameters.size()));
        std::vector<uint8_t> returnType = EncodeType(method.returnType);
        signature.insert(signature.end(), returnType.begin(), returnType.end());
        for (const auto& parameter : method.parameters) {
            std::vector<uint8_t> encoded = EncodeType(parameter.type);
            signature.insert(signature.end(), encoded.begin(), encoded.end());
        }
        uint32_t firstParam = static_cast<uint32_t>(rows[T_PARAM].size() + 1);
        uint32_t index = static_cast<uint32_t>(rows[T_METHOD].size() + 1);
        rows[T_METHOD].push_back({0, method.implFlags & 0x1F, method.flags & 0x7FFF, strings.Add(method.name), blobs.Add(signature), firstParam});
        for (uint32_t i = 0; i < method.parameters.size(); ++i) {
            rows[T_PARAM].push_back({0, i + 1, strings.Add(method.parameters[i].name)});
        }
        return index;
    }

    void AddInterface(uint32_t typeDefIndex, uint32_t codedInterface)
    {
        rows[T_INTERFACEIMPL].push_back({typeDefIndex, codedInterface});
    }

    void AddSemantics(uint16_t flags, uint32_t methodIndex, uint32_t association, bool isEvent)
    {
        uint32_t coded = (association << 1) | (isEvent ? 0 : 1);
        rows[T_METHODSEMANTICS].push_back({flags, methodIndex, coded});
    }

    std::vector<uint8_t> BuildTilde()
    {
        uint64_t valid = 0;
        for (int table = 0; table < T_COUNT; ++table) {
            if (!rows[table].empty()) valid |= (1ULL << table);
        }

        std::vector<uint8_t> out(24 + 4 * T_COUNT, 0);
        uint32_t strWidth = StringWidth();
        uint32_t blobWidth = BlobWidth();
        uint32_t guidWidth = GuidWidth();
        uint32_t typeDefOrRefWidth = CodedWidth(2, {T_TYPEDEF, T_TYPEREF, T_TYPESPEC});
        uint32_t hasSemanticsWidth = CodedWidth(1, {T_EVENT, T_PROPERTY});
        uint32_t resolutionScopeWidth = CodedWidth(2, {T_MODULE, T_MODULEREF, T_ASSEMBLYREF, T_TYPEREF});

        out[4] = 2;
        out[5] = 0;
        out[6] = static_cast<uint8_t>((strWidth == 4 ? 1 : 0) | (guidWidth == 4 ? 2 : 0) | (blobWidth == 4 ? 4 : 0));
        out[7] = 1;
        WriteAt(out, 8, valid);
        WriteAt(out, 16, uint64_t(0));

        for (int table = 0; table < T_COUNT; ++table) {
            WriteAt(out, 24 + table * 4, static_cast<uint32_t>(rows[table].size()));
        }

        for (int table = 0; table < T_COUNT; ++table) {
            for (const auto& row : rows[table]) {
                switch (table) {
                case T_MODULE:
                    AppendU16(out, row[0]);
                    AppendWidth(out, row[1], strWidth);
                    AppendWidth(out, row[2], guidWidth);
                    AppendWidth(out, row[3], guidWidth);
                    AppendWidth(out, row[4], guidWidth);
                    break;
                case T_TYPEREF:
                    AppendWidth(out, row[0], resolutionScopeWidth);
                    AppendWidth(out, row[1], strWidth);
                    AppendWidth(out, row[2], strWidth);
                    break;
                case T_TYPEDEF:
                    AppendU32(out, row[0]);
                    AppendWidth(out, row[1], strWidth);
                    AppendWidth(out, row[2], strWidth);
                    AppendWidth(out, row[3], typeDefOrRefWidth);
                    AppendWidth(out, row[4], SimpleWidth(T_FIELD));
                    AppendWidth(out, row[5], SimpleWidth(T_METHOD));
                    break;
                case T_FIELD:
                    AppendU16(out, row[0]);
                    AppendWidth(out, row[1], strWidth);
                    AppendWidth(out, row[2], blobWidth);
                    break;
                case T_METHOD:
                    AppendU32(out, row[0]);
                    AppendU16(out, row[1]);
                    AppendU16(out, row[2]);
                    AppendWidth(out, row[3], strWidth);
                    AppendWidth(out, row[4], blobWidth);
                    AppendWidth(out, row[5], SimpleWidth(T_PARAM));
                    break;
                case T_PARAM:
                    AppendU16(out, row[0]);
                    AppendU16(out, row[1]);
                    AppendWidth(out, row[2], strWidth);
                    break;
                case T_INTERFACEIMPL:
                    AppendWidth(out, row[0], SimpleWidth(T_TYPEDEF));
                    AppendWidth(out, row[1], typeDefOrRefWidth);
                    break;
                case T_EVENT:
                    AppendU16(out, row[0]);
                    AppendWidth(out, row[1], strWidth);
                    AppendWidth(out, row[2], typeDefOrRefWidth);
                    break;
                case T_PROPERTY:
                    AppendU16(out, row[0]);
                    AppendWidth(out, row[1], strWidth);
                    AppendWidth(out, row[2], blobWidth);
                    break;
                case T_METHODSEMANTICS:
                    AppendU16(out, row[0]);
                    AppendWidth(out, row[1], SimpleWidth(T_METHOD));
                    AppendWidth(out, row[2], hasSemanticsWidth);
                    break;
                case T_ASSEMBLY:
                    AppendU32(out, row[0]);
                    AppendU16(out, row[1]);
                    AppendU16(out, row[2]);
                    AppendU16(out, row[3]);
                    AppendU16(out, row[4]);
                    AppendU32(out, row[5]);
                    AppendWidth(out, row[6], blobWidth);
                    AppendWidth(out, row[7], strWidth);
                    AppendWidth(out, row[8], strWidth);
                    break;
                case T_ASSEMBLYREF:
                    AppendU16(out, row[0]);
                    AppendU16(out, row[1]);
                    AppendU16(out, row[2]);
                    AppendU16(out, row[3]);
                    AppendU32(out, row[4]);
                    AppendWidth(out, row[5], blobWidth);
                    AppendWidth(out, row[6], strWidth);
                    AppendWidth(out, row[7], strWidth);
                    AppendWidth(out, row[8], blobWidth);
                    break;
                }
            }
        }
        return out;
    }

private:
    template <typename T>
    static void WriteAt(std::vector<uint8_t>& out, size_t offset, T value)
    {
        uint64_t bits = static_cast<uint64_t>(value);
        for (size_t i = 0; i < sizeof(T); ++i) out[offset + i] = static_cast<uint8_t>(bits >> (i * 8));
    }
};

struct StreamInfo {
    const char* name;
    std::vector<uint8_t> data;
    uint32_t offset;
};

std::vector<uint8_t> BuildMetadata(AssemblyBuilder& builder)
{
    std::vector<StreamInfo> streams;
    streams.push_back({"#~", builder.BuildTilde(), 0});
    streams.push_back({"#Strings", builder.strings.data, 0});
    streams.push_back({"#US", std::vector<uint8_t>(1, 0), 0});
    streams.push_back({"#GUID", builder.guids, 0});
    streams.push_back({"#Blob", builder.blobs.data, 0});

    std::string version = "v4.0.30319";
    uint32_t versionLength = Align4(static_cast<uint32_t>(version.size() + 1));
    uint32_t headerSize = 16 + versionLength + 4 + static_cast<uint32_t>(streams.size()) * 8;
    for (const auto& stream : streams) headerSize += Align4(static_cast<uint32_t>(std::strlen(stream.name)) + 1);
    uint32_t cursor = Align4(headerSize);
    for (auto& stream : streams) {
        stream.offset = cursor;
        cursor = Align4(cursor + static_cast<uint32_t>(stream.data.size()));
    }

    std::vector<uint8_t> out(cursor, 0);
    WriteAt(out, 0, 0x424A5342);
    WriteAt(out, 4, 1);
    WriteAt(out, 6, 1);
    WriteAt(out, 8, 0);
    WriteAt(out, 12, versionLength);
    std::memcpy(out.data() + 16, version.data(), version.size());
    WriteAt(out, 16 + versionLength, 0);
    WriteAt(out, 18 + versionLength, static_cast<uint16_t>(streams.size()));

    size_t header = 20 + versionLength;
    for (const auto& stream : streams) {
        WriteAt(out, header, stream.offset);
        WriteAt(out, header + 4, static_cast<uint32_t>(stream.data.size()));
        header += 8;
        size_t length = std::strlen(stream.name) + 1;
        std::memcpy(out.data() + header, stream.name, length);
        header += Align4(static_cast<uint32_t>(length));
    }
    for (const auto& stream : streams) {
        std::memcpy(out.data() + stream.offset, stream.data.data(), stream.data.size());
    }
    return out;
}

std::vector<uint8_t> BuildPe(const std::vector<uint8_t>& metadata)
{
    uint32_t textSize = (0x48 + static_cast<uint32_t>(metadata.size()) + 0x1FF) & ~0x1FFu;
    std::vector<uint8_t> out(0x200 + textSize, 0);

    out[0] = 'M';
    out[1] = 'Z';
    WriteAt(out, 0x3C, 0x80);
    WriteAt(out, 0x80, 0x00004550);
    WriteAt(out, 0x84, 0x014C);
    WriteAt(out, 0x86, 1);
    WriteAt(out, 0x94, 0x00E0);
    WriteAt(out, 0x96, 0x2102);

    size_t opt = 0x98;
    WriteAt(out, opt, 0x010B);
    WriteAt(out, opt + 4, textSize);
    WriteAt(out, opt + 20, 0x2000);
    WriteAt(out, opt + 24, 0x2000);
    WriteAt(out, opt + 28, 0x00400000);
    WriteAt(out, opt + 32, 0x2000);
    WriteAt(out, opt + 36, 0x200);
    WriteAt(out, opt + 40, 4);
    WriteAt(out, opt + 48, 4);
    WriteAt(out, opt + 56, (0x2000 + textSize + 0x1FFF) & ~0x1FFFu);
    WriteAt(out, opt + 60, 0x200);
    WriteAt(out, opt + 68, 3);
    WriteAt(out, opt + 72, 0x100000);
    WriteAt(out, opt + 76, 0x1000);
    WriteAt(out, opt + 80, 0x100000);
    WriteAt(out, opt + 84, 0x1000);
    WriteAt(out, opt + 92, 16);
    WriteAt(out, opt + 96 + 14 * 8, 0x2000);
    WriteAt(out, opt + 96 + 14 * 8 + 4, 72);

    size_t section = opt + 0xE0;
    std::memcpy(out.data() + section, ".text", 5);
    WriteAt(out, section + 8, textSize);
    WriteAt(out, section + 12, 0x2000);
    WriteAt(out, section + 16, textSize);
    WriteAt(out, section + 20, 0x200);
    WriteAt(out, section + 36, 0x60000020);

    WriteAt(out, 0x200, 72);
    WriteAt(out, 0x204, 2);
    WriteAt(out, 0x206, 5);
    WriteAt(out, 0x208, 0x2000 + 0x48);
    WriteAt(out, 0x20C, static_cast<uint32_t>(metadata.size()));
    WriteAt(out, 0x210, 1);
    WriteAt(out, 0x214, 0);

    std::memcpy(out.data() + 0x248, metadata.data(), metadata.size());
    return out;
}

bool WriteFileBytes(const std::string& path, const std::vector<uint8_t>& data)
{
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) return false;
    if (!data.empty()) std::fwrite(data.data(), 1, data.size(), file);
    std::fclose(file);
    return true;
}

}

void WriteDummyDlls(const DumpModel& model, const std::string& outputDirectory)
{
    std::string directory = PathCombine(outputDirectory, "dummydll");
    CreateDirectoryA(directory.c_str(), nullptr);

    std::unordered_map<std::string, TypeLocation> locations;
    for (const auto& assembly : model.assemblies) {
        for (const auto& type : assembly.types) {
            std::string fullName = type.ns.empty() ? type.name : type.ns + "." + type.name;
            locations[fullName] = TypeLocation{StripExtension(assembly.name), type.valueType || type.enumType};
        }
    }

    for (const auto& assembly : model.assemblies) {
        AssemblyBuilder builder(StripExtension(assembly.name), locations);
        builder.rows[T_MODULE].push_back({0, builder.strings.Add(PathFileName(assembly.name)), 1, 0, 0});
        builder.rows[T_ASSEMBLY].push_back({0x8004, 0, 0, 0, 0, 0, 0, builder.strings.Add(StripExtension(assembly.name)), 0});

        for (const auto& type : assembly.types) {
            std::string fullName = type.ns.empty() ? type.name : type.ns + "." + type.name;
            builder.typeDefs[fullName] = static_cast<uint32_t>(builder.rows[T_TYPEDEF].size() + 1);
        }

        for (const auto& type : assembly.types) {
            uint32_t typeIndex = static_cast<uint32_t>(builder.rows[T_TYPEDEF].size() + 1);
            uint32_t firstField = static_cast<uint32_t>(builder.rows[T_FIELD].size() + 1);
            uint32_t firstMethod = static_cast<uint32_t>(builder.rows[T_METHOD].size() + 1);

            for (const auto& field : type.fields) builder.AddField(field);

            std::unordered_map<void*, uint32_t> methodRows;
            for (const auto& method : type.methods) {
                methodRows[method.handle] = builder.AddMethod(method);
            }

            uint32_t extends = 0;
            if (!type.baseType.empty() && type.baseType != "object" && type.baseType != "System.Object") {
                extends = builder.ResolveType(type.baseType);
            }
            uint32_t flags = type.flags;
            flags &= 0x0007u | 0x0018u | 0x0020u | 0x0080u | 0x0100u | 0x0400u | 0x1000u | 0x2000u | 0x4000u | 0x100000u;
            builder.rows[T_TYPEDEF].push_back({flags, builder.strings.Add(type.name), builder.strings.Add(type.ns), extends, firstField, firstMethod});

            for (const auto& interfaceName : type.interfaces) {
                builder.AddInterface(typeIndex, builder.ResolveType(interfaceName));
            }

            for (const auto& property : type.properties) {
                std::string propertyType = "object";
                if (property.getHandle) {
                    for (const auto& method : type.methods) {
                        if (method.handle == property.getHandle) { propertyType = method.returnType; break; }
                    }
                } else if (property.setHandle) {
                    for (const auto& method : type.methods) {
                        if (method.handle == property.setHandle && !method.parameters.empty()) {
                            propertyType = method.parameters.back().type;
                            break;
                        }
                    }
                }
                std::vector<uint8_t> signature;
                signature.push_back(0x08);
                signature.push_back(0);
                std::vector<uint8_t> encoded = builder.EncodeType(propertyType);
                signature.insert(signature.end(), encoded.begin(), encoded.end());
                uint32_t propertyIndex = static_cast<uint32_t>(builder.rows[T_PROPERTY].size() + 1);
                builder.rows[T_PROPERTY].push_back({0, builder.strings.Add(property.name), builder.blobs.Add(signature)});
                auto getter = methodRows.find(property.getHandle);
                if (getter != methodRows.end()) builder.AddSemantics(0x0002, getter->second, propertyIndex, false);
                auto setter = methodRows.find(property.setHandle);
                if (setter != methodRows.end()) builder.AddSemantics(0x0001, setter->second, propertyIndex, false);
            }

            for (const auto& event : type.events) {
                uint32_t eventType = builder.ResolveType(event.type.empty() ? "System.Object" : event.type);
                uint32_t eventIndex = static_cast<uint32_t>(builder.rows[T_EVENT].size() + 1);
                builder.rows[T_EVENT].push_back({0, builder.strings.Add(event.name), eventType});
                for (const auto& method : type.methods) {
                    auto row = methodRows.find(method.handle);
                    if (row == methodRows.end()) continue;
                    if (method.name == event.adder) builder.AddSemantics(0x0008, row->second, eventIndex, true);
                    if (method.name == event.remover) builder.AddSemantics(0x0010, row->second, eventIndex, true);
                }
            }
        }

        std::vector<uint8_t> image = BuildPe(BuildMetadata(builder));
        WriteFileBytes(PathCombine(directory, PathFileName(assembly.name)), image);
    }
}

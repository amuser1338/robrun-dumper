#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

struct Il2CppApi {
    HMODULE module;
    uintptr_t base;

    void (*init)(const char*);
    void (*setDataDir)(const char*);
    void (*setConfigDir)(const char*);

    void* (*domainGet)();
    void* (*domainGetAssemblies)(void*, size_t*);
    void* (*assemblyGetImage)(void*);
    const char* (*imageGetName)(void*);
    size_t (*imageGetClassCount)(void*);
    void* (*imageGetClass)(void*, size_t);

    const char* (*classGetName)(void*);
    const char* (*classGetNamespace)(void*);
    void* (*classGetMethods)(void*, void**);
    void* (*classGetFields)(void*, void**);
    void* (*classGetProperties)(void*, void**);
    void* (*classGetEvents)(void*, void**);
    void* (*classGetParent)(void*);
    void* (*classGetInterfaces)(void*, void**);
    uint32_t (*classGetFlags)(void*);
    bool (*classIsValuetype)(void*);
    bool (*classIsEnum)(void*);
    bool (*classIsInterface)(void*);
    void* (*classGetType)(void*);
    uint32_t (*classGetTypeToken)(void*);

    const char* (*methodGetName)(void*);
    uint32_t (*methodGetToken)(void*);
    uint32_t (*methodGetFlags)(void*, uint32_t*);
    void* (*methodGetReturnType)(void*);
    uint8_t (*methodGetParamCount)(void*);
    void* (*methodGetParam)(void*, uint32_t);
    const char* (*methodGetParamName)(void*, uint32_t);

    const char* (*fieldGetName)(void*);
    uint32_t (*fieldGetOffset)(void*);
    uint32_t (*fieldGetFlags)(void*);
    void* (*fieldGetType)(void*);

    const char* (*typeGetName)(void*);
    const char* (*typeGetAssemblyQualifiedName)(void*);

    const char* (*propertyGetName)(void*);
    uint32_t (*propertyGetFlags)(void*);
    void* (*propertyGetGetMethod)(void*);
    void* (*propertyGetSetMethod)(void*);
};

struct EventInfo {
    const char* name;
    void* type;
    void* parent;
    void* add;
    void* remove;
    void* raise;
    uint32_t token;
};

struct ParameterRecord {
    std::string name;
    std::string type;
    uint32_t token;
};

struct MethodRecord {
    std::string name;
    std::string returnType;
    std::vector<ParameterRecord> parameters;
    uint32_t token;
    uint32_t flags;
    uint32_t implFlags;
    uint64_t pointer;
    uint64_t rva;
    uint64_t fileOffset;
    void* handle;
};

struct FieldRecord {
    std::string name;
    std::string type;
    uint32_t offset;
    uint32_t token;
    uint32_t flags;
};

struct PropertyRecord {
    std::string name;
    std::string getter;
    std::string setter;
    uint32_t flags;
    void* getHandle;
    void* setHandle;
};

struct EventRecord {
    std::string name;
    std::string type;
    std::string adder;
    std::string remover;
    uint32_t token;
};

struct TypeRecord {
    std::string ns;
    std::string name;
    std::string image;
    std::string assembly;
    uint32_t token;
    uint32_t flags;
    bool valueType;
    bool enumType;
    bool interfaceType;
    std::string baseType;
    std::vector<std::string> interfaces;
    std::vector<FieldRecord> fields;
    std::vector<MethodRecord> methods;
    std::vector<PropertyRecord> properties;
    std::vector<EventRecord> events;
    void* handle;
};

struct AssemblyRecord {
    std::string name;
    std::vector<TypeRecord> types;
};

struct DumpModel {
    std::string gameDirectory;
    std::string dataDirectory;
    std::string il2cppDirectory;
    std::string assemblyPath;
    std::string metadataPath;
    uint64_t imageBase;
    uint64_t moduleBase;
    std::vector<AssemblyRecord> assemblies;
    uint64_t typeCount;
    uint64_t methodCount;
    uint64_t fieldCount;
};

bool LoadIl2CppApi(const std::string& dllPath, Il2CppApi& api, std::string& error);
bool EnumerateIl2Cpp(Il2CppApi& api, DumpModel& model, std::string& error);

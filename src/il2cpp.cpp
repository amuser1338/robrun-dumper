#include "il2cpp.h"
#include "util.h"

#include <cstring>

template <typename T>
static T Resolve(HMODULE module, const char* name)
{
    FARPROC address = GetProcAddress(module, name);
    return reinterpret_cast<T>(reinterpret_cast<void*>(address));
}

#define REQUIRE(field, symbol) \
    api.field = Resolve<decltype(api.field)>(module, symbol); \
    if (!api.field) { error = std::string("Missing export: ") + symbol; FreeLibrary(module); return false; }

bool LoadIl2CppApi(const std::string& dllPath, Il2CppApi& api, std::string& error)
{
    HMODULE module = LoadLibraryExA(dllPath.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!module) {
        error = "LoadLibraryA failed: " + std::to_string(GetLastError());
        return false;
    }

    std::memset(&api, 0, sizeof(api));
    api.module = module;
    api.base = reinterpret_cast<uintptr_t>(module);

    REQUIRE(init, "il2cpp_init")
    REQUIRE(setDataDir, "il2cpp_set_data_dir")
    REQUIRE(setConfigDir, "il2cpp_set_config_dir")
    REQUIRE(domainGet, "il2cpp_domain_get")
    REQUIRE(domainGetAssemblies, "il2cpp_domain_get_assemblies")
    REQUIRE(assemblyGetImage, "il2cpp_assembly_get_image")
    REQUIRE(imageGetName, "il2cpp_image_get_name")
    REQUIRE(imageGetClassCount, "il2cpp_image_get_class_count")
    REQUIRE(imageGetClass, "il2cpp_image_get_class")
    REQUIRE(classGetName, "il2cpp_class_get_name")
    REQUIRE(classGetNamespace, "il2cpp_class_get_namespace")
    REQUIRE(classGetMethods, "il2cpp_class_get_methods")
    REQUIRE(classGetFields, "il2cpp_class_get_fields")
    REQUIRE(classGetProperties, "il2cpp_class_get_properties")
    REQUIRE(classGetEvents, "il2cpp_class_get_events")
    REQUIRE(classGetParent, "il2cpp_class_get_parent")
    REQUIRE(classGetInterfaces, "il2cpp_class_get_interfaces")
    REQUIRE(classGetFlags, "il2cpp_class_get_flags")
    REQUIRE(classIsValuetype, "il2cpp_class_is_valuetype")
    REQUIRE(classIsEnum, "il2cpp_class_is_enum")
    REQUIRE(classIsInterface, "il2cpp_class_is_interface")
    REQUIRE(classGetType, "il2cpp_class_get_type")
    REQUIRE(classGetTypeToken, "il2cpp_class_get_type_token")
    REQUIRE(methodGetName, "il2cpp_method_get_name")
    REQUIRE(methodGetToken, "il2cpp_method_get_token")
    REQUIRE(methodGetFlags, "il2cpp_method_get_flags")
    REQUIRE(methodGetReturnType, "il2cpp_method_get_return_type")
    REQUIRE(methodGetParamCount, "il2cpp_method_get_param_count")
    REQUIRE(methodGetParam, "il2cpp_method_get_param")
    REQUIRE(methodGetParamName, "il2cpp_method_get_param_name")
    REQUIRE(fieldGetName, "il2cpp_field_get_name")
    REQUIRE(fieldGetOffset, "il2cpp_field_get_offset")
    REQUIRE(fieldGetFlags, "il2cpp_field_get_flags")
    REQUIRE(fieldGetType, "il2cpp_field_get_type")
    REQUIRE(typeGetName, "il2cpp_type_get_name")
    REQUIRE(typeGetAssemblyQualifiedName, "il2cpp_type_get_assembly_qualified_name")
    REQUIRE(propertyGetName, "il2cpp_property_get_name")
    REQUIRE(propertyGetFlags, "il2cpp_property_get_flags")
    REQUIRE(propertyGetGetMethod, "il2cpp_property_get_get_method")
    REQUIRE(propertyGetSetMethod, "il2cpp_property_get_set_method")

    return true;
}

#undef REQUIRE

static std::string SafeString(const char* value)
{
    return value ? std::string(value) : std::string();
}

static std::string TypeName(Il2CppApi& api, void* type)
{
    if (!type) return std::string();
    return NormalizeTypeName(SafeString(api.typeGetName(type)));
}

static void CollectMethods(Il2CppApi& api, TypeRecord& type, DumpModel& model)
{
    void* iterator = nullptr;
    while (true) {
        void* method = api.classGetMethods(type.handle, &iterator);
        if (!method) break;

        MethodRecord record;
        record.handle = method;
        record.name = SafeString(api.methodGetName(method));
        record.token = api.methodGetToken(method);
        record.implFlags = 0;
        record.flags = api.methodGetFlags(method, &record.implFlags);
        record.returnType = TypeName(api, api.methodGetReturnType(method));

        uint32_t count = api.methodGetParamCount(method);
        for (uint32_t i = 0; i < count; ++i) {
            ParameterRecord parameter;
            parameter.name = SafeString(api.methodGetParamName(method, i));
            parameter.type = TypeName(api, api.methodGetParam(method, i));
            parameter.token = 0;
            record.parameters.push_back(parameter);
        }

        record.pointer = *reinterpret_cast<uint64_t*>(method);
        record.rva = record.pointer ? record.pointer - model.moduleBase : 0;
        record.fileOffset = record.rva ? RvaToFileOffset(model.assemblyPath, record.rva) : 0;
        type.methods.push_back(record);
        ++model.methodCount;
    }
}

static void CollectFields(Il2CppApi& api, TypeRecord& type, DumpModel& model)
{
    void* iterator = nullptr;
    while (true) {
        void* field = api.classGetFields(type.handle, &iterator);
        if (!field) break;
        FieldRecord record;
        record.name = SafeString(api.fieldGetName(field));
        record.type = TypeName(api, api.fieldGetType(field));
        record.offset = api.fieldGetOffset(field);
        record.token = *reinterpret_cast<uint32_t*>(reinterpret_cast<uintptr_t>(field) + 0x1C);
        record.flags = api.fieldGetFlags(field);
        type.fields.push_back(record);
        ++model.fieldCount;
    }
}

static void CollectProperties(Il2CppApi& api, TypeRecord& type)
{
    void* iterator = nullptr;
    while (true) {
        void* property = api.classGetProperties(type.handle, &iterator);
        if (!property) break;
        PropertyRecord record;
        record.name = SafeString(api.propertyGetName(property));
        record.flags = api.propertyGetFlags(property);
        void* getter = api.propertyGetGetMethod(property);
        void* setter = api.propertyGetSetMethod(property);
        record.getHandle = getter;
        record.setHandle = setter;
        record.getter = getter ? SafeString(api.methodGetName(getter)) : std::string();
        record.setter = setter ? SafeString(api.methodGetName(setter)) : std::string();
        type.properties.push_back(record);
    }
}

static void CollectEvents(Il2CppApi& api, TypeRecord& type)
{
    void* iterator = nullptr;
    while (true) {
        void* item = api.classGetEvents(type.handle, &iterator);
        if (!item) break;
        EventInfo* info = reinterpret_cast<EventInfo*>(item);
        EventRecord record;
        record.name = SafeString(info->name);
        record.type = TypeName(api, info->type);
        record.token = info->token;
        record.adder = info->add ? SafeString(api.methodGetName(info->add)) : std::string();
        record.remover = info->remove ? SafeString(api.methodGetName(info->remove)) : std::string();
        type.events.push_back(record);
    }
}

bool EnumerateIl2Cpp(Il2CppApi& api, DumpModel& model, std::string& error)
{
    api.setDataDir(model.il2cppDirectory.c_str());
    api.setConfigDir(model.dataDirectory.c_str());
    api.init("Dumper");

    void* domain = api.domainGet();
    if (!domain) {
        error = "il2cpp_domain_get returned null";
        return false;
    }

    size_t assemblyCount = 0;
    void* assemblies = api.domainGetAssemblies(domain, &assemblyCount);
    if (!assemblies || assemblyCount == 0) {
        error = "No assemblies found";
        return false;
    }

    void** list = reinterpret_cast<void**>(assemblies);
    for (size_t i = 0; i < assemblyCount; ++i) {
        void* image = api.assemblyGetImage(list[i]);
        if (!image) continue;
        AssemblyRecord assembly;
        assembly.name = SafeString(api.imageGetName(image));
        size_t classCount = api.imageGetClassCount(image);
        std::printf("    image %zu: %s (%zu classes)\n", i, assembly.name.c_str(), classCount);
        for (size_t j = 0; j < classCount; ++j) {
            void* handle = api.imageGetClass(image, j);
            if (!handle) continue;
            const char* name = api.classGetName(handle);
            if (!name) continue;

            TypeRecord type;
            type.handle = handle;
            type.name = name;
            type.ns = SafeString(api.classGetNamespace(handle));
            type.image = assembly.name;
            type.assembly = assembly.name;
            type.ns = SafeString(api.classGetNamespace(handle));
            type.token = api.classGetTypeToken(handle);
            type.flags = api.classGetFlags(handle);
            type.valueType = api.classIsValuetype(handle);
            type.enumType = api.classIsEnum(handle);
            type.interfaceType = api.classIsInterface(handle);

            void* parent = api.classGetParent(handle);
            if (parent) type.baseType = TypeName(api, api.classGetType(parent));
            void* interfaceIterator = nullptr;
            while (true) {
                void* interfaceClass = api.classGetInterfaces(handle, &interfaceIterator);
                if (!interfaceClass) break;
                std::string interfaceName = TypeName(api, api.classGetType(interfaceClass));
                if (!interfaceName.empty()) type.interfaces.push_back(interfaceName);
            }
            CollectFields(api, type, model);
            CollectMethods(api, type, model);
            CollectProperties(api, type);
            CollectEvents(api, type);

            assembly.types.push_back(type);
            ++model.typeCount;
        }
        model.assemblies.push_back(assembly);
        std::printf("  %-58s %6zu types\n", assembly.name.c_str(), assembly.types.size());
    }
    return true;
}

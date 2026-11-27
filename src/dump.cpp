#include "il2cpp.h"
#include "util.h"

#include <map>
#include <sstream>

static std::string MethodVisibility(uint32_t flags)
{
    switch (flags & 0x7) {
    case 1: return "private";
    case 2: return "protected internal";
    case 3: return "internal";
    case 4: return "protected";
    case 5: return "protected internal";
    case 6: return "public";
    default: return "private";
    }
}

static std::string FieldVisibility(uint32_t flags)
{
    switch (flags & 0x7) {
    case 1: return "private";
    case 2: return "protected internal";
    case 3: return "internal";
    case 4: return "protected";
    case 5: return "protected internal";
    case 6: return "public";
    default: return "private";
    }
}

static std::string TypeVisibility(uint32_t flags)
{
    switch (flags & 0x7) {
    case 2: return "public";
    case 3: return "private";
    case 4: return "protected";
    case 5: return "internal";
    case 6: return "protected internal";
    case 7: return "protected internal";
    case 1: return "public";
    default: return "internal";
    }
}

static std::string MethodModifiers(const MethodRecord& method)
{
    std::string out = MethodVisibility(method.flags);
    if (method.flags & 0x10) out += " static";
    if (method.flags & 0x400) out += " abstract";
    else if (method.flags & 0x40) out += " virtual";
    if (method.flags & 0x20) out += " sealed";
    if (method.flags & 0x80) out += " hidebysig";
    return out;
}

static std::string FieldModifiers(const FieldRecord& field)
{
    std::string out = FieldVisibility(field.flags);
    if (field.flags & 0x40) out += " const";
    else if (field.flags & 0x10) out += " static";
    if (field.flags & 0x20) out += " readonly";
    return out;
}

static std::string TypeDeclaration(const TypeRecord& type)
{
    std::string out = TypeVisibility(type.flags);
    if (type.interfaceType) out += " interface";
    else if (type.enumType) out += " enum";
    else if (type.valueType) out += " struct";
    else out += " class";
    if (type.flags & 0x80) out = "abstract " + out;
    else if (type.flags & 0x100) out = "sealed " + out;
    return out;
}

static std::string MethodSignature(const MethodRecord& method)
{
    std::string out = method.returnType + " " + method.name + "(";
    for (size_t i = 0; i < method.parameters.size(); ++i) {
        if (i) out += ", ";
        out += method.parameters[i].type;
        if (!method.parameters[i].name.empty()) out += " " + method.parameters[i].name;
    }
    out += ")";
    return out;
}

static void WritePropertyBlock(BufferedFile& file, const TypeRecord& type)
{
    if (type.properties.empty()) return;
    file.WriteLine("\t\t// Properties");
    for (const auto& property : type.properties) {
        std::string line = "\t\tpublic ";
        std::string typeName = "object";
        if (!property.getter.empty()) {
            for (const auto& method : type.methods) {
                if (method.name == property.getter) { typeName = method.returnType; break; }
            }
        } else if (!property.setter.empty()) {
            for (const auto& method : type.methods) {
                if (method.name == property.setter && !method.parameters.empty()) {
                    typeName = method.parameters.back().type;
                    break;
                }
            }
        }
        line += typeName + " " + property.name + " { ";
        if (!property.getter.empty()) line += "get; ";
        if (!property.setter.empty()) line += "set; ";
        line += "}";
        file.WriteLine(line);
    }
    file.WriteLine("");
}

static void WriteDumpCs(const DumpModel& model, const std::string& path)
{
    BufferedFile file(path);
    if (!file.Open()) return;
    file.WriteLine("// ROB RUN - IL2CPP dump");
    file.WriteLine("// Assembly: GameAssembly.dll");
    file.WriteLine("// Image base: 0x" + Hex(model.imageBase, 16));
    file.WriteLine("// Module base: 0x" + Hex(model.moduleBase, 16));
    file.WriteLine("// Types: " + std::to_string(model.typeCount) + ", Methods: " + std::to_string(model.methodCount) + ", Fields: " + std::to_string(model.fieldCount));
    file.WriteLine("");

    for (const auto& assembly : model.assemblies) {
        std::map<std::string, std::vector<const TypeRecord*>> grouped;
        for (const auto& type : assembly.types) grouped[type.ns].push_back(&type);
        for (const auto& group : grouped) {
            if (!group.first.empty()) {
                file.WriteLine("namespace " + group.first);
                file.WriteLine("{");
            }
            for (const TypeRecord* typePtr : group.second) {
                const TypeRecord& type = *typePtr;
                std::string indent = group.first.empty() ? "" : "\t";
                file.WriteLine(indent + "\t// Assembly: " + assembly.name + ", TypeDefIndex: " + std::to_string(type.token & 0xFFFFFF));
                std::string head = indent + "\t" + TypeDeclaration(type) + " " + type.name;
                if (!type.baseType.empty() || !type.interfaces.empty()) {
                    head += " : ";
                    bool first = true;
                    if (!type.baseType.empty()) {
                        head += type.baseType;
                        first = false;
                    }
                    for (const auto& interfaceName : type.interfaces) {
                        if (!first) head += ", ";
                        head += interfaceName;
                        first = false;
                    }
                }
                head += " // TypeToken: 0x" + Hex(type.token, 8);
                file.WriteLine(head);
                file.WriteLine(indent + "\t{");

                if (!type.fields.empty()) {
                    file.WriteLine(indent + "\t\t// Fields");
                    for (const auto& field : type.fields) {
                        std::string line = indent + "\t\t" + FieldModifiers(field) + " " + field.type + " " + field.name;
                        line += "; // 0x" + Hex(field.offset, 2) + " Token: 0x" + Hex(field.token, 8);
                        file.WriteLine(line);
                    }
                    file.WriteLine("");
                }

                WritePropertyBlock(file, type);

                if (!type.events.empty()) {
                    file.WriteLine(indent + "\t\t// Events");
                    for (const auto& event : type.events) {
                        file.WriteLine(indent + "\t\tpublic event " + event.type + " " + event.name + "; // Token: 0x" + Hex(event.token, 8));
                    }
                    file.WriteLine("");
                }

                if (!type.methods.empty()) {
                    file.WriteLine(indent + "\t\t// Methods");
                    for (const auto& method : type.methods) {
                        std::string line = indent + "\t\t" + MethodModifiers(method) + " " + MethodSignature(method) + ";";
                        line += " // RVA: 0x" + Hex(method.rva, 6) + " Offset: 0x" + Hex(method.fileOffset, 6) + " VA: 0x" + Hex(method.pointer, 16) + " Token: 0x" + Hex(method.token, 8);
                        file.WriteLine(line);
                    }
                    file.WriteLine("");
                }
                file.WriteLine(indent + "\t}");
                file.WriteLine("");
            }
            if (!group.first.empty()) file.WriteLine("}");
            file.WriteLine("");
        }
    }
    file.Flush();
}

static void WriteScriptJson(const DumpModel& model, const std::string& path)
{
    BufferedFile file(path);
    if (!file.Open()) return;
    file.WriteLine("{");
    file.WriteLine("  \"Script\": [");
    bool firstEntry = true;
    for (const auto& assembly : model.assemblies) {
        for (const auto& type : assembly.types) {
            std::string prefix = type.ns.empty() ? type.name : type.ns + "." + type.name;
            for (const auto& method : type.methods) {
                if (!method.rva) continue;
                if (!firstEntry) file.WriteLine(",");
                firstEntry = false;
                std::string name = prefix + "::" + method.name;
                file.WriteLine("    {");
                file.WriteLine("      \"Address\": " + std::to_string(method.pointer) + ",");
                file.WriteLine("      \"RVA\": \"0x" + Hex(method.rva, 6) + "\",");
                file.WriteLine("      \"Name\": \"" + JsonEscape(name) + "\"");
                file.Write("    }");
            }
        }
    }
    file.WriteLine("");
    file.WriteLine("  ]");
    file.WriteLine("}");
    file.Flush();
}

static void WriteClassesJson(const DumpModel& model, const std::string& path)
{
    BufferedFile file(path);
    if (!file.Open()) return;
    file.WriteLine("{");
    file.WriteLine("  \"Game\": \"ROB RUN\",");
    file.WriteLine("  \"Assembly\": \"GameAssembly.dll\",");
    file.WriteLine("  \"ImageBase\": \"0x" + Hex(model.imageBase, 16) + "\",");
    file.WriteLine("  \"ModuleBase\": \"0x" + Hex(model.moduleBase, 16) + "\",");
    file.WriteLine("  \"Assemblies\": [");
    for (size_t a = 0; a < model.assemblies.size(); ++a) {
        const auto& assembly = model.assemblies[a];
        file.WriteLine("    {");
        file.WriteLine("      \"Name\": \"" + JsonEscape(assembly.name) + "\",");
        file.WriteLine("      \"Types\": [");
        for (size_t t = 0; t < assembly.types.size(); ++t) {
            const auto& type = assembly.types[t];
            file.WriteLine("        {");
            file.WriteLine("          \"Namespace\": \"" + JsonEscape(type.ns) + "\",");
            file.WriteLine("          \"Name\": \"" + JsonEscape(type.name) + "\",");
            file.WriteLine("          \"Token\": \"0x" + Hex(type.token, 8) + "\",");
            file.WriteLine("          \"Flags\": \"0x" + Hex(type.flags, 4) + "\",");
            file.WriteLine("          \"ValueType\": " + std::string(type.valueType ? "true" : "false") + ",");
            file.WriteLine("          \"Enum\": " + std::string(type.enumType ? "true" : "false") + ",");
            file.WriteLine("          \"Interface\": " + std::string(type.interfaceType ? "true" : "false") + ",");
            file.WriteLine("          \"BaseType\": \"" + JsonEscape(type.baseType) + "\",");
            file.WriteLine("          \"Interfaces\": [");
            for (size_t i = 0; i < type.interfaces.size(); ++i) {
                file.Write("            \"" + JsonEscape(type.interfaces[i]) + "\"");
                if (i + 1 < type.interfaces.size()) file.Write(",");
                file.WriteLine("");
            }
            file.WriteLine("          ],");
            file.WriteLine("          \"Fields\": [");
            for (size_t i = 0; i < type.fields.size(); ++i) {
                const auto& field = type.fields[i];
                file.Write("            {\"Name\": \"" + JsonEscape(field.name) + "\", \"Type\": \"" + JsonEscape(field.type) + "\", \"Offset\": " + std::to_string(field.offset) + ", \"Token\": \"0x" + Hex(field.token, 8) + "\", \"Flags\": \"0x" + Hex(field.flags, 4) + "\"}");
                if (i + 1 < type.fields.size()) file.Write(",");
                file.WriteLine("");
            }
            file.WriteLine("          ],");
            file.WriteLine("          \"Methods\": [");
            for (size_t i = 0; i < type.methods.size(); ++i) {
                const auto& method = type.methods[i];
                std::string line = "            {\"Name\": \"" + JsonEscape(method.name) + "\", \"ReturnType\": \"" + JsonEscape(method.returnType) + "\", \"RVA\": \"0x" + Hex(method.rva, 6) + "\", \"Offset\": \"0x" + Hex(method.fileOffset, 6) + "\", \"VA\": \"0x" + Hex(method.pointer, 16) + "\", \"Token\": \"0x" + Hex(method.token, 8) + "\", \"Flags\": \"0x" + Hex(method.flags, 4) + "\", \"Parameters\": [";
                for (size_t p = 0; p < method.parameters.size(); ++p) {
                    if (p) line += ", ";
                    line += "{\"Name\": \"" + JsonEscape(method.parameters[p].name) + "\", \"Type\": \"" + JsonEscape(method.parameters[p].type) + "\", \"Token\": \"0x" + Hex(method.parameters[p].token, 8) + "\"}";
                }
                line += "]}";
                file.Write(line);
                if (i + 1 < type.methods.size()) file.Write(",");
                file.WriteLine("");
            }
            file.WriteLine("          ],");
            file.WriteLine("          \"Properties\": [");
            for (size_t i = 0; i < type.properties.size(); ++i) {
                const auto& property = type.properties[i];
                file.Write("            {\"Name\": \"" + JsonEscape(property.name) + "\", \"Getter\": \"" + JsonEscape(property.getter) + "\", \"Setter\": \"" + JsonEscape(property.setter) + "\", \"Flags\": \"0x" + Hex(property.flags, 4) + "\"}");
                if (i + 1 < type.properties.size()) file.Write(",");
                file.WriteLine("");
            }
            file.WriteLine("          ],");
            file.WriteLine("          \"Events\": [");
            for (size_t i = 0; i < type.events.size(); ++i) {
                const auto& event = type.events[i];
                file.Write("            {\"Name\": \"" + JsonEscape(event.name) + "\", \"Type\": \"" + JsonEscape(event.type) + "\", \"Add\": \"" + JsonEscape(event.adder) + "\", \"Remove\": \"" + JsonEscape(event.remover) + "\", \"Token\": \"0x" + Hex(event.token, 8) + "\"}");
                if (i + 1 < type.events.size()) file.Write(",");
                file.WriteLine("");
            }
            file.WriteLine("          ]");
            file.Write("        }");
            if (t + 1 < assembly.types.size()) file.Write(",");
            file.WriteLine("");
        }
        file.WriteLine("      ]");
        file.Write("    }");
        if (a + 1 < model.assemblies.size()) file.Write(",");
        file.WriteLine("");
    }
    file.WriteLine("  ]");
    file.WriteLine("}");
    file.Flush();
}

void WriteDumps(const DumpModel& model, const std::string& outputDirectory)
{
    WriteDumpCs(model, PathCombine(outputDirectory, "dump.cs"));
    WriteScriptJson(model, PathCombine(outputDirectory, "script.json"));
    WriteClassesJson(model, PathCombine(outputDirectory, "classes.json"));
}

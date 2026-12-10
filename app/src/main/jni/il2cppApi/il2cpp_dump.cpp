#pragma once
#include "il2cpp_dump.h"
#include "il2cpp-tabledefs.h"
#include "il2cpp-api-functions.h"
#include "il2cpp-class.h"
#include <dlfcn.h>
#include <cstdlib>
#include <cstring>
#include <cinttypes>
#include <string>
#include <vector>
#include <sstream>
#include <fstream>
#include <unistd.h>
#include <map>
#include <set>
#include <algorithm>
#include <sys/stat.h>
#include "xdl/xdl.h"
#include "Includes/Logger.h"
#include "Includes/obfuscate.h"
#include "utf8.h"


uint64_t il2cpp_base = 0;

static std::map<std::string, std::vector<Il2CppClass*>> g_AssemblyMap;
static std::vector<Il2CppClass*> g_AllClasses;

std::string sanitize_filename(std::string name) {
    for (char &c : name) {
        if (!isalnum(c) && c != '.') c = '_';
    }
    std::replace(name.begin(), name.end(), '.', '_');
    return name;
}

bool _is_byref(const Il2CppType *type) { return type->byref; }

std::string sanitize_cpp_name(const char* rawName);

std::string get_safe_param_name(const MethodInfo* method, int index) {
    const char* rawName = il2cpp_method_get_param_name(method, index);
    
    if (rawName && strlen(rawName) > 0 && strcmp(rawName, "_") != 0) {
        return sanitize_cpp_name(rawName);
    }
    return "p" + std::to_string(index);
}

std::string get_method_modifier(uint32_t flags) {
    std::stringstream outPut;
    auto access = flags & METHOD_ATTRIBUTE_MEMBER_ACCESS_MASK;
    switch (access) {
        case METHOD_ATTRIBUTE_PRIVATE: outPut << "private "; break;
        case METHOD_ATTRIBUTE_PUBLIC: outPut << "public "; break;
        case METHOD_ATTRIBUTE_FAMILY: outPut << "protected "; break;
        case METHOD_ATTRIBUTE_ASSEM:
        case METHOD_ATTRIBUTE_FAM_AND_ASSEM: outPut << "internal "; break;
        case METHOD_ATTRIBUTE_FAM_OR_ASSEM: outPut << "protected internal "; break;
    }
    if (flags & METHOD_ATTRIBUTE_STATIC) outPut << "static ";
    if (flags & METHOD_ATTRIBUTE_ABSTRACT) outPut << "abstract ";
    else if (flags & METHOD_ATTRIBUTE_FINAL) outPut << "sealed ";
    else if (flags & METHOD_ATTRIBUTE_VIRTUAL) outPut << "virtual ";
    if (flags & METHOD_ATTRIBUTE_PINVOKE_IMPL) outPut << "extern ";
    return outPut.str();
}

std::string get_csharp_full_type_name(const Il2CppType* type) {
    if (!type) return "void";
    
    if (type->type == 0x0f) { // PTR
        Il2CppClass* ptrClass = il2cpp_class_from_type(type);
        if (ptrClass) {
            std::string ptrName = il2cpp_class_get_name(ptrClass);
            if (ptrName == "Void*") return "void*";
            if (ptrName == "Int32*") return "int*";
            if (ptrName == "Boolean*") return "bool*";
            if (ptrName == "Byte*") return "byte*";
            if (ptrName == "Single*") return "float*";
            if (ptrName == "String*") return "string*";
        }
    }

    Il2CppClass* klass = il2cpp_class_from_type(type);
    std::string name = klass ? il2cpp_class_get_name(klass) : "unknown";
    
    if (name == "Void") return "void";
    if (name == "Boolean") return "bool";
    if (name == "Byte") return "byte";
    if (name == "SByte") return "sbyte";
    if (name == "Int16") return "short";
    if (name == "UInt16") return "ushort";
    if (name == "Int32") return "int";
    if (name == "UInt32") return "uint";
    if (name == "Int64") return "long";
    if (name == "UInt64") return "ulong";
    if (name == "Single") return "float";
    if (name == "Double") return "double";
    if (name == "String") return "string";
    if (name == "Object") return "object";

    std::string fullName;
    if (klass) {
        const char* ns = il2cpp_class_get_namespace(klass);
        if (ns && strlen(ns) > 0) {
            fullName += ns;
            fullName += ".";
        }
        std::vector<std::string> nesting;
        Il2CppClass* declaring = il2cpp_class_get_declaring_type(klass);
        while (declaring) {
            nesting.push_back(il2cpp_class_get_name(declaring));
            declaring = il2cpp_class_get_declaring_type(declaring);
        }
        for (auto it = nesting.rbegin(); it != nesting.rend(); ++it) {
            fullName += *it + ".";
        }
        fullName += name;
    } else {
        fullName = name;
    }

    size_t tickPos = fullName.find('`');
    if (tickPos != std::string::npos) {
        std::string countStr;
        size_t end = tickPos + 1;
        while(end < fullName.length() && isdigit(fullName[end])) end++;
        countStr = fullName.substr(tickPos + 1, end - tickPos - 1);
        try {
            int argCount = std::stoi(countStr);
            fullName = fullName.substr(0, tickPos);
            fullName += "<";
            for (int i = 0; i < argCount; ++i) {
                fullName += (argCount == 1) ? "T" : ("T" + std::to_string(i + 1));
                if (i < argCount - 1) fullName += ", ";
            }
            fullName += ">";
        } catch (...) {}
    }
    
    if (fullName.length() > 2 && fullName.substr(fullName.length()-2) == "[]") {
        std::string elem = fullName.substr(0, fullName.length()-2);
        if(elem == "System.Int32") return "int[]";
        if(elem == "System.Single") return "float[]";
        if(elem == "System.Boolean") return "bool[]";
        if(elem == "System.String") return "string[]";
        if(elem == "System.Object") return "object[]";
        if(elem == "System.Byte") return "byte[]";
        if(elem == "System.Void") return "void[]";
    }

    return fullName;
}

std::string get_csharp_method_signature(const MethodInfo* method) {
    std::stringstream ss;
    uint32_t iflags = 0;
    auto flags = il2cpp_method_get_flags(method, &iflags);
    
    ss << get_method_modifier(flags);
    
    auto retType = il2cpp_method_get_return_type(method);
    if(_is_byref(retType)) ss << "ref ";
    ss << get_csharp_full_type_name(retType) << " ";
    
    ss << il2cpp_method_get_name(method) << "(";
    
    int count = il2cpp_method_get_param_count(method);
    for(int i=0; i<count; ++i) {
        auto param = il2cpp_method_get_param(method, i);
        if(_is_byref(param)) ss << "ref ";
        ss << get_csharp_full_type_name(param) << " " << get_safe_param_name(method, i);
        if(i < count - 1) ss << ", ";
    }
    ss << ")";
    return ss.str();
}

void GenerateCSharpDump(const std::string& outDir) {
    LOGI("Generating C# dump.cs and method_info.txt ...");
    
    std::stringstream methodInfoSS;
    std::ofstream outStream(outDir + "/files/dump.cs");
    
    if (!outStream.is_open()) return;

    for (auto const& [dllName, classes] : g_AssemblyMap) {
        outStream << "\n// dump from lilimao\n";
        outStream << "\n// ===========================================================\n";
        outStream << "// Dll : " << dllName << "\n";
        outStream << "// ===========================================================\n";

        for (auto klass : classes) {
            const char* ns = il2cpp_class_get_namespace(klass);
            outStream << "\n// Namespace: " << (ns ? ns : "") << "\n";
            auto flags = il2cpp_class_get_flags(klass);
            if (flags & TYPE_ATTRIBUTE_SERIALIZABLE) outStream << "[Serializable]\n";
            
            auto visibility = flags & TYPE_ATTRIBUTE_VISIBILITY_MASK;
            switch (visibility) {
                case TYPE_ATTRIBUTE_PUBLIC: case TYPE_ATTRIBUTE_NESTED_PUBLIC: outStream << "public "; break;
                case TYPE_ATTRIBUTE_NOT_PUBLIC: case TYPE_ATTRIBUTE_NESTED_FAM_AND_ASSEM: case TYPE_ATTRIBUTE_NESTED_ASSEMBLY: outStream << "internal "; break;
                case TYPE_ATTRIBUTE_NESTED_PRIVATE: outStream << "private "; break;
                case TYPE_ATTRIBUTE_NESTED_FAMILY: outStream << "protected "; break;
                case TYPE_ATTRIBUTE_NESTED_FAM_OR_ASSEM: outStream << "protected internal "; break;
            }
            
            if (il2cpp_class_is_enum(klass)) outStream << "enum ";
            else if (il2cpp_class_is_valuetype(klass)) outStream << "struct ";
            else outStream << "class ";
            
            outStream << get_csharp_full_type_name(il2cpp_class_get_type(klass));
            
            std::vector<std::string> extends;
            Il2CppClass* parent = il2cpp_class_get_parent(klass);
            if (!il2cpp_class_is_valuetype(klass) && !il2cpp_class_is_enum(klass) && parent) {
                if (il2cpp_class_get_type(parent)->type != IL2CPP_TYPE_OBJECT) 
                    extends.push_back(get_csharp_full_type_name(il2cpp_class_get_type(parent)));
            }
            void* iter = nullptr;
            while (auto itf = il2cpp_class_get_interfaces(klass, &iter)) {
                extends.push_back(get_csharp_full_type_name(il2cpp_class_get_type(itf)));
            }
            if (!extends.empty()) {
                outStream << " : " << extends[0];
                for (size_t i = 1; i < extends.size(); ++i) outStream << ", " << extends[i];
            }
            outStream << "\n{\n";

            iter = nullptr;
            while (auto field = il2cpp_class_get_fields(klass, &iter)) {
                outStream << "\t";
                auto attrs = il2cpp_field_get_flags(field);
                if (attrs & FIELD_ATTRIBUTE_LITERAL) outStream << "const ";
                else {
                    if (attrs & FIELD_ATTRIBUTE_STATIC) outStream << "static ";
                    if (attrs & FIELD_ATTRIBUTE_INIT_ONLY) outStream << "readonly ";
                }
                outStream << get_csharp_full_type_name(il2cpp_field_get_type(field)) << " " << il2cpp_field_get_name(field);
                if (attrs & FIELD_ATTRIBUTE_LITERAL && il2cpp_class_is_enum(klass)) {
                    uint64_t val = 0;
                    il2cpp_field_static_get_value(field, &val);
                    outStream << " = " << std::dec << val;
                }
                outStream << "; // 0x" << std::hex << il2cpp_field_get_offset(field) << "\n";
            }

            iter = nullptr;
            while (auto prop = il2cpp_class_get_properties(klass, &iter)) {
                auto get = il2cpp_property_get_get_method(const_cast<PropertyInfo *>(prop));
                auto set = il2cpp_property_get_set_method(const_cast<PropertyInfo *>(prop));
                outStream << "\t";
                Il2CppClass* pClass = nullptr;
                uint32_t iflags = 0;
                if(get) {
                    outStream << get_method_modifier(il2cpp_method_get_flags(get, &iflags));
                    pClass = il2cpp_class_from_type(il2cpp_method_get_return_type(get));
                } else if(set) {
                    outStream << get_method_modifier(il2cpp_method_get_flags(set, &iflags));
                    pClass = il2cpp_class_from_type(il2cpp_method_get_param(set, 0));
                }
                if(pClass) {
                    outStream << get_csharp_full_type_name(il2cpp_class_get_type(pClass)) << " " << il2cpp_property_get_name(const_cast<PropertyInfo *>(prop)) << " { ";
                    if(get) outStream << "get; ";
                    if(set) outStream << "set; ";
                    outStream << "}\n";
                }
            }

            iter = nullptr;
            while (auto method = il2cpp_class_get_methods(klass, &iter)) {
                uint64_t rva = (uint64_t)method->methodPointer;
                if (rva > 0) rva -= il2cpp_base;
                outStream << "\t" << get_csharp_method_signature(method);
                outStream << "; // 0x" << std::hex << rva << "\n";

                static int once = 0;
                if(once == 0) { methodInfoSS << "// dump from lilimao\n// RVA : 类名::方法名\n"; once = 1; }
                if(rva > 0) {
                    methodInfoSS << "0x" << std::hex << rva << " : " << get_csharp_full_type_name(il2cpp_class_get_type(klass)) 
                                 << "::" << il2cpp_method_get_name(method) << "\n";
                }
            }
            outStream << "}\n";
        }
    }
    outStream.close();
    std::ofstream infoStream(outDir + "/files/method_info.txt");
    if(infoStream.is_open()) { infoStream << methodInfoSS.str(); infoStream.close(); }
}

std::string sanitize_cpp_name(const char* rawName) {
    if (!rawName) return "UnknownType";
    std::string name(rawName);
    std::replace(name.begin(), name.end(), '`', '_');
    for (char &c : name) {
        if (!isalnum(c) && c != '_') c = '_';
    }
    static const std::set<std::string> keywords = {
        "if", "else", "while", "for", "switch", "case", "default", "break", "continue", "return",
        "class", "struct", "public", "private", "protected", "virtual", "static", "template", "typename",
        "namespace", "new", "delete", "operator", "sizeof", "alignof", "alignas", "decltype", "noexcept",
        "constexpr", "nullptr", "true", "false", "bool", "int", "float", "double", "void", "char",
        "short", "long", "unsigned", "signed", "const", "volatile", "register", "auto", "extern",
        "mutable", "thread_local", "friend", "typedef", "using", "inline", "asm", "union", "enum",
        "goto", "try", "catch", "throw", "typeid", "const_cast", "static_cast", "dynamic_cast",
        "reinterpret_cast", "this", "explicit", "export",
        "stdin", "stdout", "stderr", "NULL", "int8_t", "uint8_t", "int16_t", "uint16_t", 
        "int32_t", "uint32_t", "int64_t", "uint64_t", "size_t", "and", "or", "xor", "not",
        //排除列表 防止编译时头文件冲突
        "bzero", "AF_INET6", "_int32",
    };
    if (isdigit(name[0])) name = "_" + name;
    if (keywords.count(name)) name += "_t";
    return name;
}

std::string get_unique_class_name(Il2CppClass* klass) {
    if (!klass) return "void";
    std::string ns = il2cpp_class_get_namespace(klass);
    std::string nesting = "";
    Il2CppClass* declaring = il2cpp_class_get_declaring_type(klass);
    while (declaring) {
        std::string declName = il2cpp_class_get_name(declaring);
        nesting = declName + "_" + nesting;
        declaring = il2cpp_class_get_declaring_type(declaring);
    }
    std::string name = il2cpp_class_get_name(klass);
    std::string fullName;
    if (!ns.empty()) fullName += ns + "_";
    fullName += nesting + name;
    return sanitize_cpp_name(fullName.c_str());
}

std::string get_cpp_type(const Il2CppType* type) {
    if (!type) return "void*";
    if (type->type == 0x13 || type->type == 0x1e) return "void*"; 
    if (type->type == 0x1d || type->type == 0x14) return "struct Il2CppArray*";

    if (type->type == 0x0f) {
        Il2CppClass* ptrClass = il2cpp_class_from_type(type);
        if (ptrClass) {
            std::string ptrName = il2cpp_class_get_name(ptrClass);
            if (ptrName == "Void*") return "void*";
            if (ptrName == "Boolean*") return "bool*";
            if (ptrName == "Byte*") return "uint8_t*";
            if (ptrName == "SByte*") return "int8_t*";
            if (ptrName == "Int16*") return "int16_t*";
            if (ptrName == "UInt16*") return "uint16_t*";
            if (ptrName == "Int32*") return "int32_t*";
            if (ptrName == "UInt32*") return "uint32_t*";
            if (ptrName == "Int64*") return "int64_t*";
            if (ptrName == "UInt64*") return "uint64_t*";
            if (ptrName == "Single*") return "float*";
            if (ptrName == "Double*") return "double*";
            if (ptrName == "IntPtr*") return "void**";
        }
    }

    Il2CppClass* klass = il2cpp_class_from_type(type);
    if (!klass) return "void*";

    std::string name = il2cpp_class_get_name(klass);
    if (name.length() > 2 && name.substr(name.length() - 2) == "[]") return "struct Il2CppArray*";

    std::string ns = il2cpp_class_get_namespace(klass);
    if (ns == "System") {
        if (name == "Void") return "void";
        if (name == "Boolean") return "bool";
        if (name == "Byte") return "uint8_t";
        if (name == "SByte") return "int8_t";
        if (name == "Int16") return "int16_t";
        if (name == "UInt16") return "uint16_t";
        if (name == "Int32") return "int32_t";
        if (name == "UInt32") return "uint32_t";
        if (name == "Int64") return "int64_t";
        if (name == "UInt64") return "uint64_t";
        if (name == "Single") return "float";
        if (name == "Double") return "double";
        if (name == "IntPtr" || name == "UIntPtr") return "void*";
        if (name == "String") return "struct Il2CppString*";
        if (name == "Object") return "struct Il2CppObject*";
    }

    return "struct " + get_unique_class_name(klass) + "*";
}

bool _is_primitive_cpp(std::string typeName) { 
    return typeName != "void*" && typeName.find('*') == std::string::npos && typeName != "void"; 
}

void extract_dependency(const Il2CppType* type, std::set<std::string>& dependencySet) {
    if (!type) return;
    Il2CppClass* klass = il2cpp_class_from_type(type);
    if (type->type == 0x0f && klass) { 
         Il2CppClass* element = il2cpp_class_get_element_class(klass);
         if (element) klass = element;
    }
    if (klass) {
        std::string name = get_unique_class_name(klass);
        if (name != "void" && name != "UnknownType") dependencySet.insert(name);
    }
}

void collect_dependencies(Il2CppClass* klass, std::set<std::string>& dependencySet) {
    if(!klass) return;
    dependencySet.insert(get_unique_class_name(klass));
    void* iter = nullptr;
    while (auto field = il2cpp_class_get_fields(klass, &iter)) {
        extract_dependency(il2cpp_field_get_type(field), dependencySet);
    }
    iter = nullptr;
    while (auto method = il2cpp_class_get_methods(klass, &iter)) {
        extract_dependency(il2cpp_method_get_return_type(method), dependencySet);
        auto paramCount = il2cpp_method_get_param_count(method);
        for (int i = 0; i < paramCount; ++i) extract_dependency(il2cpp_method_get_param(method, i), dependencySet);
    }
}

std::string dump_cpp_class_definition(Il2CppClass* klass, const std::string& dllName) {
    std::stringstream ss;
    if (!klass) return "";

    std::string safeStructName = get_unique_class_name(klass);
    std::string parentName = "Il2CppObject"; 
    
    const char* debug_ns = il2cpp_class_get_namespace(klass);
    const char* debug_name = il2cpp_class_get_name(klass);
    std::string str_ns = debug_ns ? debug_ns : "";
    std::string str_name = debug_name ? debug_name : "";

    ss << "// Namespace: " << str_ns << "\n";
    ss << "// Class: " << str_name << "\n";
    ss << "struct " << safeStructName << " : " << parentName << " {\n";

    std::stringstream fieldsSS;
    bool hasInstanceFields = false;
    
    void* iter = nullptr;
    while (auto field = il2cpp_class_get_fields(klass, &iter)) {
        auto fieldType = il2cpp_field_get_type(field);
        std::string typeName = get_cpp_type(fieldType); 
        const char* rawFieldName = il2cpp_field_get_name(field);
        std::string fieldName = sanitize_cpp_name(rawFieldName);
        
        bool isStatic = (il2cpp_field_get_flags(field) & FIELD_ATTRIBUTE_STATIC);
        
        if (!isStatic) {
            hasInstanceFields = true;
            uint32_t offset = il2cpp_field_get_offset(field);
            int32_t padding = (int32_t)offset - 0x10;
            if (padding >= 0) {
                fieldsSS << "\t\tstruct {\n";
                if (padding > 0) fieldsSS << "\t\t\tchar __pad_" << fieldName << "[0x" << std::hex << padding << "];\n";
                fieldsSS << "\t\t\t// " << get_csharp_full_type_name(fieldType) << " " << rawFieldName << "\n";
                fieldsSS << "\t\t\t" << typeName << " " << fieldName << ";\n";
                fieldsSS << "\t\t};\n";
            }
        } else {
            ss << "\t// static " << get_csharp_full_type_name(fieldType) << " " << rawFieldName << "\n";
            ss << "\tstatic " << typeName << " __get_" << fieldName << "() {\n";
            ss << "\t\treturn *(" << typeName << "*)Il2CppGetStaticFieldOffset(\"" << dllName << "\", \"" << str_ns << "\", \"" << str_name << "\", \"" << rawFieldName << "\");\n";
            ss << "\t}\n";
            
            ss << "\tstatic void __set_" << fieldName << "(" << typeName << " value) {\n";
            ss << "\t\t*(" << typeName << "*)Il2CppGetStaticFieldOffset(\"" << dllName << "\", \"" << str_ns << "\", \"" << str_name << "\", \"" << rawFieldName << "\") = value;\n";
            ss << "\t}\n";
        }
    }

    if (hasInstanceFields) {
        ss << "\tunion {\n";
        ss << fieldsSS.str();
        ss << "\t};\n";
    }

    std::set<std::string> usedMemberNames;
    std::map<std::string, int> methodOverloadCounts;
    
    ss << "\n";
    iter = nullptr;
    while (auto method = il2cpp_class_get_methods(klass, &iter)) {
        if (method->methodPointer) {
            uint64_t rva = (uint64_t) method->methodPointer - il2cpp_base;
            auto retType = il2cpp_method_get_return_type(method);
            std::string cppRetType = get_cpp_type(retType);
            if (_is_byref(retType)) cppRetType += "*";

            const char* mName = il2cpp_method_get_name(method);
            std::string safeMethodName = sanitize_cpp_name(mName);
            
            if (safeMethodName == safeStructName || usedMemberNames.count(safeMethodName)) safeMethodName += "_Method";
            int count = methodOverloadCounts[safeMethodName]++;
            if (count > 0) safeMethodName += "_" + std::to_string(count);
            usedMemberNames.insert(safeMethodName);
            
            std::stringstream argsSign, argsCall, argsPass;
            bool isStatic = (il2cpp_method_get_flags(method, nullptr) & METHOD_ATTRIBUTE_STATIC);

            if (!isStatic) {
                argsSign << "struct " << safeStructName << "*"; 
                argsCall << "struct " << safeStructName << "* __this"; 
                argsPass << "__this";
            }

            auto paramCount = il2cpp_method_get_param_count(method);
            
            std::vector<std::string> paramNames;
            std::set<std::string> usedParamNames;
            for (int i = 0; i < paramCount; ++i) {
                std::string pName = get_safe_param_name(method, i);
                while(usedParamNames.count(pName)) {
                    pName += "_";
                }
                usedParamNames.insert(pName);
                paramNames.push_back(pName);
            }

            for (int i = 0; i < paramCount; ++i) {
                auto param = il2cpp_method_get_param(method, i);
                std::string pType = get_cpp_type(param);
                if (_is_byref(param)) { if(pType.back() == '*') pType += "*"; else pType += "*"; }
                
                if ((!isStatic && i == 0) || i > 0) { argsSign<<", "; argsCall<<", "; argsPass<<", "; }
                argsSign << pType;
                argsCall << pType << " " << paramNames[i];
                argsPass << paramNames[i];
            }

            std::string addrFuncName = "__addr_" + safeMethodName;
            ss << "\tstatic inline uintptr_t " << addrFuncName << "() {\n";
            if (rva > 0) {
                ss << "\t\tuintptr_t addr = il2cpp_base + 0x" << std::hex << rva << ";\n";
                ss << "\t\treturn addr;\n";
            } else {
                ss << "\t\treturn (uintptr_t)Il2CppGetMethodOffset(\"" << dllName << "\", \"" << str_ns << "\", \"" << str_name << "\", \"" << mName << "\", " << std::dec << paramCount << ");\n";
            }
            ss << "\t}\n";

            ss << "\t// " << get_csharp_method_signature(method) << "\n";
            ss << "\t// RVA: 0x" << std::hex << rva << "\n";
            ss << "\tstatic " << cppRetType << " " << safeMethodName << "(" << argsCall.str() << ") {\n";
            ss << "\t\ttypedef " << cppRetType << " (*Neko_Func_t)(" << argsSign.str() << ");\n";
            ss << "\t\treturn ((Neko_Func_t)" << addrFuncName << "())(" << argsPass.str() << ");\n";
            ss << "\t}\n";
        }
    }
    ss << "};\n\n";
    return ss.str();
}

void GenerateCppSDK(const std::string& outDir) {
    std::string baseDir = outDir + "/files/include";
    mkdir((outDir + "/files").c_str(), 0777);
    mkdir(baseDir.c_str(), 0777);

    {
        std::ofstream f(baseDir + "/il2cpp_base.h");
        f << "// dump from lilimao\n#pragma once\n#include <stdint.h>\n#include <cstdint>\n#include <cstddef>\n\n";
        f << "extern uint64_t il2cpp_base;\n\n";
        
        f << "// 自行添加头文件\n";
        f << "extern unsigned long Il2CppGetStaticFieldOffset(const char *image, const char *namespaze, const char *clazz, const char *name);\n";
        f << "extern void *Il2CppGetMethodOffset(const char *image, const char *namespaze, const char *clazz, const char *name, int argsCount);\n";
        f << "// ---------------------------------------------------\n\n";

        f << "struct Il2CppObject {\n    union {\n        void* klass;\n        void* vtable;\n    };\n    void* monitor;\n};\n";
        f << "struct Il2CppString : Il2CppObject {\n    int32_t length;\n    uint16_t chars[0];\n};\n";
        f << "struct Il2CppArray : Il2CppObject {\n    void* bounds;\n    uintptr_t max_length;\n};\n";
        f.close();
    }

    {
        std::ofstream f(baseDir + "/il2cpp_forwards.h");
        f << "#pragma once\n\n";
        std::set<std::string> forwardDeclared;
        for (auto klass : g_AllClasses) {
            std::set<std::string> deps;
            collect_dependencies(klass, deps);
            for(const auto& dep : deps) forwardDeclared.insert(dep);
        }
        static const std::set<std::string> ignoredTypes = {
            "void", "bool", "char", "float", "double", "void*", "UnknownType",
            "int8_t", "uint8_t", "int16_t", "uint16_t", 
            "int32_t", "uint32_t", "int64_t", "uint64_t",
            "Il2CppObject", "Il2CppString", "Il2CppArray"
        };
        for (const auto& name : forwardDeclared) {
            if (ignoredTypes.find(name) == ignoredTypes.end()) {
                f << "struct " << name << ";\n";
            }
        }
        f.close();
    }

    std::vector<std::string> generatedFiles;
    for (auto const& [dllName, classes] : g_AssemblyMap) {
        std::string safeFileName = sanitize_filename(dllName) + ".h";
        generatedFiles.push_back(safeFileName);
        std::ofstream f(baseDir + "/" + safeFileName);
        f << "#pragma once\n#include \"il2cpp_base.h\"\n#include \"il2cpp_forwards.h\"\n\n";
        for (auto klass : classes) f << dump_cpp_class_definition(klass, dllName);
        f.close();
        LOGI("Generated %s", safeFileName.c_str());
    }

    {
        std::ofstream f(baseDir + "/il2cpp_dump.h");
        f << "#pragma once\n#include \"il2cpp_base.h\"\n#include \"il2cpp_forwards.h\"\n\n";
        for (const auto& fileName : generatedFiles) f << "#include \"" << fileName << "\"\n";
        f.close();
    }
}

void il2cpp_api_init(void *handle) {
    LOGI("il2cpp_handle: %p", handle);
    
    il2cpp_api_init();
    if (il2cpp_domain_get_assemblies) {
        Dl_info dlInfo;
        if (dladdr((void *) il2cpp_domain_get_assemblies, &dlInfo)) il2cpp_base = reinterpret_cast<uint64_t>(dlInfo.dli_fbase);
    } else if (il2cpp_capture_memory_snapshot) {
        Dl_info dlInfo;
        if (dladdr((void *) il2cpp_capture_memory_snapshot, &dlInfo)) il2cpp_base = reinterpret_cast<uint64_t>(dlInfo.dli_fbase);
    }
    LOGI("il2cpp_base: %" PRIx64"", il2cpp_base);
    
    while (!il2cpp_is_vm_thread(nullptr)) sleep(1);
    
    auto domain = il2cpp_domain_get();
    il2cpp_thread_attach(domain);
    
}

void il2cpp_dump(const char *outDir) {
    
    g_AssemblyMap.clear();
    g_AllClasses.clear();
    std::set<std::string> uniqueCheck;

    bool strategy1 = false;
    if (il2cpp_domain_get_assemblies && il2cpp_assembly_get_image && il2cpp_image_get_class) {
        size_t size = 0;
        auto domain = il2cpp_domain_get();
        auto assemblies = il2cpp_domain_get_assemblies(domain, &size);
        if (size > 0) {
            for (int i = 0; i < size; ++i) {
                auto image = il2cpp_assembly_get_image(assemblies[i]);
                std::string dllName = il2cpp_image_get_name(image);
                auto classCount = il2cpp_image_get_class_count(image);
                for (int j = 0; j < classCount; ++j) {
                    auto klass = il2cpp_image_get_class(image, j);
                    if (klass) {
                        std::string uid = get_unique_class_name(const_cast<Il2CppClass*>(klass));
                        if(uniqueCheck.find(uid) == uniqueCheck.end()) {
                            g_AssemblyMap[dllName].push_back(const_cast<Il2CppClass*>(klass));
                            g_AllClasses.push_back(const_cast<Il2CppClass*>(klass));
                            uniqueCheck.insert(uid);
                        }
                    }
                }
            }
            strategy1 = true;
        }
    }

    if (!strategy1 && il2cpp_capture_memory_snapshot) {
        auto snapshot = il2cpp_capture_memory_snapshot();
        if (snapshot) {
            auto typeCount = snapshot->metadata.typeCount;
            auto types = snapshot->metadata.types;
            for (int i = 0; i < typeCount; ++i) {
                if (types[i].assemblyName) {
                    std::string dllName = std::string(types[i].assemblyName) + ".dll";
                    auto klass = reinterpret_cast<Il2CppClass*>(types[i].typeInfoAddress);
                    if (klass) {
                        std::string uid = get_unique_class_name(klass);
                        if(uniqueCheck.find(uid) == uniqueCheck.end()) {
                            g_AssemblyMap[dllName].push_back(klass);
                            g_AllClasses.push_back(klass);
                            uniqueCheck.insert(uid);
                        }
                    }
                }
            }
            il2cpp_free_captured_memory_snapshot(snapshot);
        }
    }

    if (g_AllClasses.empty()) { LOGE("Dump failed: No classes found."); return; }

    std::string dir(outDir);
    mkdir((dir + "/files").c_str(), 0777);
    
    GenerateCSharpDump(dir); 
    GenerateCppSDK(dir);     

    LOGI("Dump Complete!");
}



std::string Utf16ToUtf8(const Il2CppChar *utf16String, int maximumSize) {
    const Il2CppChar *ptr = utf16String;
    size_t length = 0;
    while (*ptr) {
        ptr++;
        length++;
        if (maximumSize != -1 && length == maximumSize)
            break;
    }

    std::string utf8String;
    utf8String.reserve(length);
    utf8::unchecked::utf16to8(utf16String, ptr, std::back_inserter(utf8String));

    return utf8String;
}

std::string Utf16ToUtf8(const Il2CppChar *utf16String) {
    return Utf16ToUtf8(utf16String, -1);
}

std::string Il2CppStringToStdString(Il2CppString *str) {
    if (!str) return "";
    int len = il2cpp_string_length(str);
    if (len < 0 || len > 2048) return ""; // Safety check
    auto chars = il2cpp_string_chars(str);
    return Utf16ToUtf8(chars, len);
}
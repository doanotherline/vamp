#include "module.hh"
#include <algorithm>
#include <cstring>
#include <vector>
#include <windows.h>
#include <winternl.h>

namespace core {
    namespace detail {
        std::string narrow(const UNICODE_STRING& value) {
            if (!value.Buffer || !value.Length) return std::string{};
            const int wide_length = static_cast<int>(value.Length / sizeof(wchar_t));
            const int size = WideCharToMultiByte(CP_UTF8, 0, value.Buffer, wide_length, nullptr, 0, nullptr, nullptr);
            if (size <= 0) return std::string{};

            std::string out(static_cast<std::size_t>(size), '\0');
            WideCharToMultiByte(CP_UTF8, 0, value.Buffer, wide_length, out.data(), size, nullptr, nullptr);
            return out;
        }

        std::string lowered(std::string value) {
            std::transform(value.begin(), value.end(), value.begin(), [](unsigned char glyph) { return static_cast<char>(::tolower(glyph)); });
            return value;
        }

        IMAGE_NT_HEADERS* headers_of(address base) {
            if (!base) return nullptr;
            IMAGE_DOS_HEADER* dos = ptr_at<IMAGE_DOS_HEADER>(base);
            if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
            IMAGE_NT_HEADERS* nt = ptr_at<IMAGE_NT_HEADERS>(base, dos->e_lfanew);
            if (nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;
            return nt;
        }

        void fill_text(module_info& module) {
            IMAGE_NT_HEADERS* nt = headers_of(module.base);
            if (!nt) return;

            module.image_size = nt->OptionalHeader.SizeOfImage;
            IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
            for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
                char name[9]{};
                std::memcpy(name, section->Name, 8);
                if (std::strcmp(name, ".text")) continue;
                module.text = section_span{ module.base + section->VirtualAddress, module.base + section->VirtualAddress + section->Misc.VirtualSize };
            }
        }

        std::vector<module_info> loaded_modules() {
            std::vector<module_info> out;
            PEB* peb = NtCurrentTeb()->ProcessEnvironmentBlock;
            if (!peb || !peb->Ldr) return out;

            LIST_ENTRY* head = &peb->Ldr->InMemoryOrderModuleList;
            for (LIST_ENTRY* cursor = head->Flink; cursor && cursor != head; cursor = cursor->Flink) {
                LDR_DATA_TABLE_ENTRY* entry = CONTAINING_RECORD(cursor, LDR_DATA_TABLE_ENTRY, InMemoryOrderLinks);
                if (!entry->DllBase) continue;

                module_info module;
                module.name = lowered(narrow(entry->FullDllName));
                const std::size_t slash = module.name.find_last_of(R"(\/)");
                if (slash != std::string::npos) module.name = module.name.substr(slash + 1);
                module.base = reinterpret_cast<address>(entry->DllBase);
                fill_text(module);
                if (module.is_valid()) out.push_back(std::move(module));
            }
            return out;
        }
    }

#pragma region lookup

    module_info find_module(const char* name) {
        if (!name) return module_info{};
        const std::string wanted = detail::lowered(name);
        for (module_info& module : detail::loaded_modules())
            if (module.name == wanted) return module;
        return module_info{};
    }

    module_info module_of(address value) {
        if (!value) return module_info{};
        for (module_info& module : detail::loaded_modules())
            if (value >= module.base && value < module.base + module.image_size) return module;
        return module_info{};
    }

    address find_export(const module_info& module, const char* symbol) {
        if (!module.is_valid() || !symbol) return 0;
        IMAGE_NT_HEADERS* nt = detail::headers_of(module.base);
        if (!nt) return 0;
        const IMAGE_DATA_DIRECTORY& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        if (!directory.VirtualAddress || !directory.Size) return 0;

        IMAGE_EXPORT_DIRECTORY* exports = ptr_at<IMAGE_EXPORT_DIRECTORY>(module.base, directory.VirtualAddress);
        DWORD* names = ptr_at<DWORD>(module.base, exports->AddressOfNames);
        WORD* ordinals = ptr_at<WORD>(module.base, exports->AddressOfNameOrdinals);
        DWORD* functions = ptr_at<DWORD>(module.base, exports->AddressOfFunctions);
        for (DWORD i = 0; i < exports->NumberOfNames; ++i)
            if (!std::strcmp(ptr_at<const char>(module.base, names[i]), symbol)) return module.base + functions[ordinals[i]];
        return 0;
    }

#pragma endregion
}

#pragma once
#include <gen/emit.hh>
#include <model/model.hh>
#include <cstdio>
#include <string>

namespace app {
#pragma region evidence dump

    inline bool write_diagnostics(const std::string& path, const model::snapshot& shot, const gen::emit_report& report) {
        FILE* stream = nullptr;
        if (fopen_s(&stream, path.c_str(), "w") || !stream) return false;

        std::fprintf(stream, "layout %s\n", shot.layout.c_str());
        std::fprintf(stream, "scopes %zu\nclasses %zu\nenums %zu\nfields %zu\n\n", shot.scopes.size(), shot.class_count(), shot.enum_count(), shot.field_count());

        std::fprintf(stream, "== unmodeled atomics by field count ==\n");
        if (report.top_opaque.empty()) std::fprintf(stream, "every atomic is modeled\n");
        for (const auto& [name, hits] : report.top_opaque) std::fprintf(stream, "%zu x %s\n", hits, name.c_str());
        std::fprintf(stream, "\n%s", shot.evidence.c_str());

        std::fclose(stream);
        return true;
    }

#pragma endregion
}

#pragma once
#include <gen/writer.hh>
#include <model/model.hh>
#include <string>
#include <utility>
#include <vector>

namespace gen {
#pragma region options

    struct emit_options {
        std::string out_dir;
        std::string root_namespace = "deadlock";
        bool is_wiping_output = true;
        std::string extras_dir;
    };

#pragma endregion

#pragma region report

    struct emit_report {
        std::size_t files = 0;
        std::size_t classes = 0;
        std::size_t fields = 0;
        std::size_t opaque_fields = 0;
        std::size_t static_fields = 0;
        std::size_t located_statics = 0;
        std::size_t annotations = 0;
        std::size_t unresolved = 0;
        std::size_t extras = 0;
        std::size_t strays = 0;
        cleanup cleared;
        std::vector<std::pair<std::string, std::size_t>> top_opaque;

        [[nodiscard]] bool is_ok() const noexcept { return classes > 0; }
    };

    [[nodiscard]] emit_report emit(const model::snapshot& shot, const emit_options& options);

#pragma endregion
}

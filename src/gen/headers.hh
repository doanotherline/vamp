#pragma once
#include <gen/emit.hh>
#include <gen/plan.hh>
#include <gen/writer.hh>
#include <map>

namespace gen {
#pragma region aliases

    using class_order = std::vector<const class_plan*>;
    using opaque_tally = std::map<std::string, std::size_t>;

#pragma endregion

#pragma region sdk files

    [[nodiscard]] writer entry_file(const std::string& root, const model::snapshot& shot, const std::string& when, const std::vector<std::string>& extras);
    [[nodiscard]] writer runtime_file(const std::string& root, const model::engine_runtime& engine, const size_table& sizes, const type_mapper& mapper);
    [[nodiscard]] writer enums_file(const std::string& root, const enum_plans& enums, const std::vector<unresolved_type>& unresolved);
    [[nodiscard]] writer offsets_file(const std::string& root, const class_order& ordered);
    [[nodiscard]] writer classes_file(const std::string& root, const class_order& ordered, const std::vector<unresolved_type>& unresolved, const type_mapper& mapper, emit_report& report, opaque_tally& opaque);
    [[nodiscard]] writer metadata_file(const std::string& root, const class_order& ordered);

#pragma endregion
}

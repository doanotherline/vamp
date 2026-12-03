#include "emit.hh"
#include <gen/headers.hh>
#include <algorithm>
#include <ctime>

namespace gen {
    namespace detail {
        std::string stamp() {
            const std::time_t now = std::time(nullptr);
            std::tm parts{};
            localtime_s(&parts, &now);
            char text[32];
            std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", &parts);
            return text;
        }

        std::vector<std::pair<std::string, std::size_t>> top_of(const opaque_tally& opaque) {
            std::vector<std::pair<std::string, std::size_t>> out(opaque.begin(), opaque.end());
            std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
            if (out.size() > 6) out.resize(6);
            return out;
        }
    }

#pragma region entry

    emit_report emit(const model::snapshot& shot, const emit_options& options) {
        emit_report report;
        if (options.out_dir.empty()) return report;
        const std::string& root = options.root_namespace;
        const std::string root_dir = join(options.out_dir, root);
        if (options.is_wiping_output) report.cleared = clear_dump(options.out_dir, { root, root + ".hh", "diagnostic.txt" });
        ensure_directory(root_dir);

        const class_plans classes = plan_classes(shot);
        const enum_plans enums = plan_enums(shot);
        const class_order ordered = by_type_name(classes);
        const size_table sizes = measure(shot);
        const type_mapper mapper{ &sizes, shot.runtime.rules };
        const std::vector<unresolved_type> unresolved = find_unresolved(shot, sizes);
        const std::vector<std::string> extras = copy_headers(options.extras_dir, join(root_dir, "extras"));
        report.unresolved = unresolved.size();
        report.extras = extras.size();

        std::vector<std::string> written;
        for (const std::string& extra : extras) written.push_back(join(join(root_dir, "extras"), extra));
        const auto save = [&report, &written](const writer& out, const std::string& path) {
            if (!out.save(path)) return false;
            ++report.files;
            written.push_back(path);
            return true;
        };

        opaque_tally opaque;
        if (!save(classes_file(root, ordered, unresolved, mapper, report, opaque), join(root_dir, "classes.hh"))) report.classes = 0;
        save(runtime_file(root, shot.runtime, sizes, mapper), join(root_dir, "runtime.hh"));
        save(enums_file(root, enums, unresolved), join(root_dir, "enums.hh"));
        save(offsets_file(root, ordered), join(root_dir, "offsets.hh"));
        save(metadata_file(root, ordered), join(root_dir, "metadata.hh"));
        save(entry_file(root, shot, detail::stamp(), extras), join(options.out_dir, root + ".hh"));

        report.strays = count_strays(root_dir, written);
        report.top_opaque = detail::top_of(opaque);
        return report;
    }

#pragma endregion
}

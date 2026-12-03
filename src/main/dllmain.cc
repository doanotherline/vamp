#include <core/log.hh>
#include <core/memory.hh>
#include <gen/emit.hh>
#include <main/config.hh>
#include <main/backends.hh>
#include <main/diagnose.hh>
#include <main/games.hh>
#include <windows.h>

namespace app {
    namespace detail {
        void report_walk(const model::snapshot& shot) {
            core::logger::success("[ schema ] " + std::to_string(shot.scopes.size()) + " scopes, " + std::to_string(shot.class_count()) + " classes, " + std::to_string(shot.enum_count()) + " enums, " + std::to_string(shot.field_count()) + " fields");
            if (shot.skipped) core::logger::warning("[ schema ] skipped " + std::to_string(shot.skipped) + " unreadable bindings");
            if (shot.unlocated_statics) core::logger::warning("[ schema ] " + std::to_string(shot.unlocated_statics) + " static fields live outside any module -> emitted without an rva");
        }

        void report_cleanup(const gen::cleanup& cleared, const gen::emit_options& options) {
            if (!options.is_wiping_output) { core::logger::info("[ emit ] VAMP_KEEP is set -> writing over " + options.out_dir + " without clearing it"); return; }
            if (!cleared.was_present) { core::logger::info("[ emit ] " + options.out_dir + " is new"); return; }
            core::logger::success("[ emit ] found an earlier dump in " + options.out_dir + " -> removed " + std::to_string(cleared.removed) + " files and folders");
            if (cleared.foreign) core::logger::info("[ emit ] left " + std::to_string(cleared.foreign) + " entries vamp did not write");
            if (cleared.locked) core::logger::warning("[ emit ] " + std::to_string(cleared.locked) + " old entries could not be removed -> close anything that has them open and dump again");
        }

        void report_emit(const gen::emit_report& report, const gen::emit_options& options) {
            report_cleanup(report.cleared, options);
            core::logger::success("[ emit ] " + std::to_string(report.files) + " files, " + std::to_string(report.classes) + " classes, " + std::to_string(report.fields) + " accessors");
            core::logger::success("[ emit ] " + std::to_string(report.located_statics) + "/" + std::to_string(report.static_fields) + " static fields located, " + std::to_string(report.annotations) + " annotations");
            if (report.extras) core::logger::success("[ emit ] " + std::to_string(report.extras) + " hand written headers carried over from " + options.extras_dir);
            if (report.strays) core::logger::warning("[ emit ] " + std::to_string(report.strays) + " files in " + options.out_dir + "\\" + options.root_namespace + " are not from this dump -> close anything that has them open and dump again");
            if (report.unresolved) core::logger::warning("[ emit ] " + std::to_string(report.unresolved) + " referenced types were never declared -> stubbed so the sdk still builds");
            if (!report.opaque_fields) return;

            core::logger::info("[ emit ] " + std::to_string(report.opaque_fields) + " fields fell back to " + options.root_namespace + "::opaque");
            for (const auto& [name, hits] : report.top_opaque) core::logger::debug("[ emit ] " + std::to_string(hits) + " x " + name);
        }

        void run() {
            core::logger::open("vamp");
            core::logger::info("[ vamp ] source engine schema to header-only sdk, built " __DATE__ " " __TIME__);
            core::forget_readable_spans();

            const settings config = read_settings();
            const game host = detect_game();
            const gen::emit_options options = emit_options_of(config, host);
            core::logger::info("[ vamp ] " + host.process + " -> " + std::string(engine_name(host.family)) + ", namespace " + options.root_namespace);
            core::logger::info("[ vamp ] output goes to " + options.out_dir);

            const model::snapshot shot = dump_for(host, config);
            if (shot.classes.empty()) return;
            report_walk(shot);

            const gen::emit_report report = gen::emit(shot, options);
            if (!report.is_ok()) { core::logger::error("[ emit ] nothing was written -> check that the output path is writable"); return; }
            report_emit(report, options);

            const std::string evidence = options.out_dir + "\\diagnostic.txt";
            if (write_diagnostics(evidence, shot, report)) core::logger::info("[ emit ] evidence written to " + evidence);
            core::logger::info("[ emit ] add " + options.out_dir + " to your include path and include " + options.root_namespace + ".hh");
        }

        DWORD WINAPI thread_entry(LPVOID) {
            run();
            return 0;
        }
    }
}

#pragma region dll entry

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(module);
    HANDLE worker = CreateThread(nullptr, 0, app::detail::thread_entry, nullptr, 0, nullptr);
    if (worker) CloseHandle(worker);
    return TRUE;
}

#pragma endregion

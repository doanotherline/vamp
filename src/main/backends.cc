#include "backends.hh"
#include <core/log.hh>
#include <source1/netvar_dump.hh>
#if defined(_WIN64)
#include <source2/dump.hh>
#endif

namespace app {
#pragma region backends

    engine engine_in_process() {
#if defined(_WIN64)
        if (source2::is_present()) return engine::source2;
#endif
        if (source1::is_present()) return engine::source1;
        return engine::unknown;
    }

    model::snapshot dump_for(const game& host, const settings& config) {
        switch (host.family) {
#if defined(_WIN64)
        case engine::source2: {
            source2::wait_options waiting;
            waiting.timeout_ms = config.wait_ms;
            waiting.settle_polls = config.settle_polls;
            return source2::dump(waiting);
        }
#endif
        case engine::source1: {
            source1::wait_options waiting;
            waiting.timeout_ms = config.wait_ms;
            return source1::dump(waiting);
        }
        default:
            break;
        }
        core::logger::error("[ vamp ] " + host.process + " runs no engine this build knows -> source 2 games need gen.dll, 32-bit source 1 games need gen32.dll");
        return model::snapshot{};
    }

#pragma endregion
}

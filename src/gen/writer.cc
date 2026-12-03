#include "writer.hh"
#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace gen {
#pragma region text writer

    bool writer::save(const std::string& path) const {
        std::error_code failure;
        std::filesystem::path target(path);
        if (target.has_parent_path()) std::filesystem::create_directories(target.parent_path(), failure);
        FILE* stream = nullptr;
        if (fopen_s(&stream, path.c_str(), "wb") || !stream) return false;
        std::size_t written = buffer.empty() ? 0 : std::fwrite(buffer.data(), 1, buffer.size(), stream);
        std::fclose(stream);
        return written == buffer.size();
    }

#pragma endregion

#pragma region filesystem

    bool ensure_directory(const std::string& path) {
        std::error_code failure;
        std::filesystem::create_directories(path, failure);
        return !failure;
    }

    cleanup clear_dump(const std::string& folder, const std::vector<std::string>& owned) {
        cleanup out;
        std::error_code failure;
        out.was_present = std::filesystem::is_directory(folder, failure);
        if (!out.was_present) return out;

        for (const auto& entry : std::filesystem::directory_iterator(folder, failure)) {
            const std::string name = entry.path().filename().string();
            if (std::find(owned.begin(), owned.end(), name) == owned.end()) { ++out.foreign; continue; }

            std::error_code removal;
            const std::uintmax_t removed = std::filesystem::remove_all(entry.path(), removal);
            if (removal) ++out.locked;
            else out.removed += static_cast<std::size_t>(removed);
        }
        return out;
    }

    std::size_t count_strays(const std::string& folder, const std::vector<std::string>& written) {
        const auto normal = [](const std::filesystem::path& path) { return path.lexically_normal().make_preferred().wstring(); };
        std::vector<std::wstring> known;
        known.reserve(written.size());
        for (const std::string& path : written) known.push_back(normal(path));

        std::size_t out = 0;
        std::error_code failure;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(folder, failure)) {
            if (!entry.is_regular_file(failure)) continue;
            if (std::find(known.begin(), known.end(), normal(entry.path())) == known.end()) ++out;
        }
        return out;
    }

    [[nodiscard]] std::vector<std::string> copy_headers(const std::string& from, const std::string& into) {
        std::vector<std::string> out;
        std::error_code failure;
        if (from.empty() || !std::filesystem::is_directory(from, failure)) return out;
        if (!ensure_directory(into)) return out;
        for (const auto& entry : std::filesystem::directory_iterator(from, failure)) {
            if (failure) break;
            if (!entry.is_regular_file(failure)) continue;
            std::filesystem::path source = entry.path();
            if (source.extension() != ".hh" && source.extension() != ".h" && source.extension() != ".hpp") continue;
            std::filesystem::path target = std::filesystem::path(into) / source.filename();
            std::filesystem::copy_file(source, target, std::filesystem::copy_options::overwrite_existing, failure);
            if (!failure) out.push_back(source.filename().string());
        }
        std::sort(out.begin(), out.end());
        return out;
    }

    [[nodiscard]] std::string join(const std::string& left, const std::string& right) {
        if (left.empty()) return right;
        if (right.empty()) return left;
        char tail = left.back();
        if (tail == '\\' || tail == '/') return left + right;
        return left + "\\" + right;
    }

#pragma endregion
}

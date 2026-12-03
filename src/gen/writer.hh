#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace gen {
#pragma region text writer

    struct writer {
        std::string buffer;
        int depth = 0;

        void push() { ++depth; }
        void pop() { if (depth > 0) --depth; }

        void indent() { buffer.append(static_cast<std::size_t>(depth) * 4, ' '); }
        void blank() { buffer.push_back('\n'); }
        void raw(std::string_view text) { buffer.append(text); }

        void line(std::string_view text) {
            if (text.empty()) { blank(); return; }
            indent();
            buffer.append(text);
            buffer.push_back('\n');
        }

        void open(std::string_view head) { line(head); push(); }
        void close(std::string_view tail = "}") { pop(); line(tail); }

        void region(std::string_view name) {
            buffer.append("#pragma region ");
            buffer.append(name);
            buffer.push_back('\n');
            blank();
        }

        void end_region() {
            buffer.append("#pragma endregion\n");
            blank();
        }

        [[nodiscard]] bool save(const std::string& path) const;
    };

#pragma endregion

#pragma region filesystem

    struct cleanup {
        bool was_present = false;
        std::size_t removed = 0;
        std::size_t foreign = 0;
        std::size_t locked = 0;
    };

    bool ensure_directory(const std::string& path);
    [[nodiscard]] cleanup clear_dump(const std::string& folder, const std::vector<std::string>& owned);
    [[nodiscard]] std::size_t count_strays(const std::string& folder, const std::vector<std::string>& written);
    [[nodiscard]] std::string join(const std::string& left, const std::string& right);
    [[nodiscard]] std::vector<std::string> copy_headers(const std::string& from, const std::string& into);

#pragma endregion
}

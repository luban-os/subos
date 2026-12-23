// luban.subos.core.path: paths as the definitions write them -- names between single slashes, no `.` and no
// `..`, so that whether one is in another is a question about text. Used here only; `luban.subos.core` does
// not bring it.
export module luban.subos.core.path;

import std;

export namespace luban::subos {
// `a/b`: not empty, no slash at either end, every name a real one.
constexpr bool plain_path(std::string_view path) {
    for (std::size_t from = 0;;) {
        const auto end  = std::min(path.find('/', from), path.size());
        const auto name = path.substr(from, end - from);
        if (name.empty() || name == "." || name == ".." || name.find('\0') != name.npos) return false;
        if (end == path.size()) return true;
        from = end + 1;
    }
}

constexpr bool absolute_path(std::string_view path) {
    return path == "/" || (path.starts_with('/') && plain_path(path.substr(1)));
}

// What is left of `path` below `directory`: nothing when it is not in it, empty when it is it.
constexpr std::optional<std::string_view> below(std::string_view path, std::string_view directory) {
    if (path == directory) return std::string_view{};
    if (directory.empty()) return path;
    if (!path.starts_with(directory)) return std::nullopt;
    path.remove_prefix(directory.size());
    if (directory.ends_with('/')) return path;                 // the root
    if (!path.starts_with('/')) return std::nullopt;           // `/work2` is not in `/work`
    return path.substr(1);
}

// Whether one of `directories` is `path` or holds it. Many volumes take `Secrets` and `secrets` for one
// name, so letters are compared without their case: this is asked of what must stay hidden or unwritten,
// where taking two names for one is the safe mistake.
constexpr char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; }

inline std::string folded(std::string_view path) {
    return path | std::views::transform(lower) | std::ranges::to<std::string>();
}

inline bool covered(std::string_view path, const std::vector<std::string>& directories) {
    return std::ranges::any_of(directories, [p = folded(path)](const auto& d) { return below(p, folded(d)).has_value(); });
}

}  // namespace luban::subos

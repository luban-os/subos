// luban.subos.core.path: paths as the definitions write them -- names between single slashes, no `.` and no
// `..`, beneath `/` or beneath a volume (`C:/work`) where names are, so that whether one is in another is a
// question about text. Used here only; `luban.subos.core` does not bring it.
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

// How much of `path` is its root: `/`, or a volume where names are beneath one, `C:/`; 0 where it has none.
constexpr std::size_t root_of(std::string_view path) {
    if (path.starts_with('/')) return 1;
    const char volume = path.size() > 2 && path[1] == ':' && path[2] == '/' ? path[0] : '\0';
    return (volume >= 'A' && volume <= 'Z') || (volume >= 'a' && volume <= 'z') ? 3 : 0;
}

constexpr bool absolute_path(std::string_view path) {
    const auto root = root_of(path);
    return root != 0 && (path.size() == root || plain_path(path.substr(root)));
}

constexpr bool is_root(std::string_view path) { return !path.empty() && root_of(path) == path.size(); }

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

// Many volumes take `Secrets` and `secrets` for one name, and others do not. Whoever compares names says which mistake
// is the safe one: of what must stay hidden or unwritten, to take two names for one; of what claims to hide it, to take
// them for two.
constexpr char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; }

inline std::string folded(std::string_view path) {
    return path | std::views::transform(lower) | std::ranges::to<std::string>();
}

// As `below`, for a volume that takes them for one: the rest as `path` spells it.
inline std::optional<std::string_view> below_in_any_case(std::string_view path, std::string_view directory) {
    const auto p = folded(path), d = folded(directory);
    const auto rest = below(p, d);
    return rest ? std::optional{path.substr(path.size() - rest->size())} : std::nullopt;
}

// The names a place hides or only reads. One part is meant wherever it stands in the place, several are read from its top;
// in a part `*` stands for any letters and `?` for one. What lies beneath is meant with it. Whatever else reads like more
// than a name in a list of files elsewhere (`!`, `**`, `[`, `{`, `\`) would mean nothing here, and is none.
constexpr bool plain_name(std::string_view name) {
    return plain_path(name) && !name.starts_with('!') && !name.contains("**") && name.find_first_of("[]{}\\") == name.npos;
}

// Whether `text`, one part of a path, is what a part of such a name stands for, in any case of letters.
constexpr bool like(std::string_view part, std::string_view text) {
    std::size_t p = 0, t = 0, star = part.npos, resume = 0;
    while (t < text.size()) {
        if (p < part.size() && part[p] == '*') star = p++, resume = t;
        else if (p < part.size() && (part[p] == '?' || lower(part[p]) == lower(text[t]))) ++p, ++t;
        else if (star != part.npos) p = star + 1, t = ++resume;
        else return false;
    }
    while (p < part.size() && part[p] == '*') ++p;
    return p == part.size();
}

// What such a name of a place is in the directory `at` within it: nothing where it means nothing there, empty where it
// means all of that.
constexpr std::optional<std::string_view> name_within(std::string_view name, std::string_view at) {
    const bool anywhere = !name.contains('/');
    const auto whole    = name;
    while (!at.empty()) {
        const auto n = std::min(name.find('/'), name.size()), a = std::min(at.find('/'), at.size());
        const bool is = like(name.substr(0, n), at.substr(0, a));
        if (is && n == name.size()) return std::string_view{};
        if (!is && !anywhere) return std::nullopt;
        if (is) name.remove_prefix(n + 1);
        at.remove_prefix(std::min(a + 1, at.size()));
    }
    return anywhere ? whole : name;
}

// Whether all of the directory `at` is meant by one of `names`: of what must stay so.
inline bool covered(std::string_view at, const std::vector<std::string>& names) {
    return std::ranges::any_of(names, [&](const auto& name) {
        const auto rest = name_within(name, at);
        return rest && rest->empty();
    });
}
// Whether `path` is what one of `names` says, or lies beneath it, in whatever way they are read: by its own letters.
inline bool stated(std::string_view path, const std::vector<std::string>& names) {
    return std::ranges::any_of(names, [&](const auto& name) { return below(path, name).has_value(); });
}

}  // namespace luban::subos

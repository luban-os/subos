// luban.subos.core.environment: what a program finds around it, as data, and the rule between an environment
// and one made inside it.
//
// An environment says three things: what is there, how strong its boundary is at least, and what becomes of what
// was changed. It does not say who may use it, or why; that is for whoever starts it. Everything here is
// a function of its arguments: nothing is opened, started or asked of the system.
export module luban.subos.core.environment;

import std;

export namespace luban::subos {

// What a program finds beside the places it is given.
enum class Finds : std::uint8_t {
    given,       // nothing: the places are all there is
    all          // what whoever starts it finds; a place covers what is there
};

// How strong the boundary is, weakest first.
enum class Isolation : std::uint8_t {
    agreed,      // the program is told; nothing stops it
    kernel,      // the kernel it runs on stops it
    separate     // it runs on another kernel
};

// What can be reached, least first.
enum class Network : std::uint8_t {
    none,
    named,       // the hosts named, through a connection whoever started it answers
    all
};

// What becomes of what was changed.
enum class Changes : std::uint8_t { discard, branch, keep };

// How long it stays, shortest first.
enum class Life : std::uint8_t { run, task, agent };

// The kernel a program runs on.
enum class Kernel : std::uint8_t {
    outer,       // the one outside
    own_linux    // a Linux of its own
};

// A directory the program finds.
struct Place {
    // The absolute path it is found at.
    std::string at;
    // Where it comes from, in the words of whoever starts the environment: a kind, a colon, a path
    // (`xfs:app`, `host:/srv/docs`). It is not opened here. One place is part of another when the kinds
    // are the same and its path is in the other's.
    std::string from;
    bool write { false };
    // Names in it that are not there for the program, and names that cannot be written where it can be: `keys`, wherever it
    // stands in the place, `docs/api` from its top; `*` for any letters of a part, `?` for one.
    std::vector<std::string> hidden;
    std::vector<std::string> read_only;
    bool operator==(const Place&) const = default;
};

// A limit not stated is none of its own: the one outside still holds for all that is inside.
struct Limits {
    std::optional<std::uint64_t>        memory_bytes;
    std::optional<std::uint32_t>        processors;
    std::optional<std::chrono::seconds> time;
    bool operator==(const Limits&) const = default;
};

struct Environment {
    std::string name;

    // What is there.
    Kernel                   kernel { Kernel::outer };
    Finds                    finds { Finds::given };
    std::vector<Place>       places;
    std::vector<std::string> tools;      // packages, readable
    std::vector<std::string> devices;
    Network                  network { Network::none };
    // With Network::named: `example.org`, `*.example.org` for all below it, or `*` for every one, each of which is then
    // reached through whoever answers for it and in no other way.
    std::vector<std::string> hosts;

    // How strong its boundary is, at least: a plan holds it as well as it can be held here (Plan::boundary).
    Isolation isolation { Isolation::kernel };
    Limits    limits;

    // What it leaves behind.
    Changes changes { Changes::branch };
    Life    life { Life::task };
    bool operator==(const Environment&) const = default;
};

struct Problem {
    std::string where;    // `places[/work].from`, `network`
    std::string what;     // for the person who wrote the definition
    std::string help {};  // what would make it go through, where there is such a thing
};

// What is wrong with a definition by itself; empty when nothing is. The functions below expect one
// without problems, and say them first when there are any.
std::vector<Problem> problems(const Environment& environment);

// Where `inner` would allow more than `outer` does: a program inside must not get, by making an
// environment, what it does not have. Empty when `inner` may be made inside `outer`. Nothing is
// narrowed silently: what is found here is why the start is refused. An outer environment that finds all
// has every directory of the host as well, by its path, but for those its own places take the names of. `own`: where `inner` has a directory that is made for it alone, which gives nothing of the one
// outside, and which covers what it stands over.
std::vector<Problem> wider(const Environment& outer, const Environment& inner, const std::vector<std::string>& own = {});

}  // namespace luban::subos

module :private;

import luban.subos.core.path;

namespace luban::subos {

namespace {

bool host_name(std::string_view name) {
    if (name == "*") return true;
    if (name.starts_with("*.")) name.remove_prefix(2);
    const auto part = [](auto&& label) {
        const std::string_view l {label};
        return !l.empty() && l.size() <= 63 && l.front() != '-' && l.back() != '-'
            && std::ranges::all_of(l, [](char c) {
                   return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
               });
    };
    return !name.empty() && name.size() <= 253 && std::ranges::all_of(name | std::views::split('.'), part);
}

}  // namespace

std::vector<Problem> problems(const Environment& e) {
    std::vector<Problem> found;
    const auto say = [&](std::string where, std::string what) { found.push_back({std::move(where), std::move(what)}); };

    if (e.name.empty()) say("name", "is not stated");

    std::set<std::string_view> seen;
    for (const auto& p : e.places) {
        const auto here = std::format("places[{}]", p.at);
        if (!absolute_path(p.at)) say(here, "is not a path from a root, `/` or a volume's `C:/`, without `.`, `..` or a slash at its end");
        if (!seen.insert(p.at).second) say(here, "is there twice");
        const auto colon = p.from.find(':');
        if (colon == p.from.npos || colon == 0 || colon + 1 == p.from.size())
            say(here + ".from", "is not a kind, a colon and a path");
        else if (const std::string_view path = std::string_view{p.from}.substr(colon + 1); !absolute_path(path) && !plain_path(path))
            say(here + ".from", "has a path with `.`, `..`, an empty name or a slash at its end");
        for (const auto& [paths, name] : {std::pair{&p.hidden, "hidden"}, {&p.read_only, "read_only"}})
            for (const auto& path : *paths)
                if (!plain_name(path))
                    say(std::format("{}.{}[{}]", here, name, path),
                        "is not a name in it: parts between single slashes, in which `*` stands for any letters and `?` for one, and nothing else for more than itself");
    }

    for (const auto& [list, name] : {std::pair{&e.tools, "tools"}, {&e.devices, "devices"}})
        if (std::ranges::contains(*list, std::string{})) say(name, "has one without a name");

    if (e.network == Network::named && e.hosts.empty()) say("hosts", "are not stated, and the network is for the hosts named");
    if (e.network != Network::named && !e.hosts.empty()) say("hosts", "are stated, and the network is not for the hosts named");
    for (const auto& h : e.hosts)
        if (!host_name(h)) say(std::format("hosts[{}]", h), "is not a host's name in small letters, `*.` and one, or `*`");

    if ((e.kernel == Kernel::outer) != (e.isolation != Isolation::separate))
        say("isolation", e.kernel == Kernel::outer ? "asks for another kernel, and the kernel stated is the outer one"
                                                   : "is weaker than what a kernel of its own gives");
    if (e.finds == Finds::all && e.isolation != Isolation::agreed)
        say("finds", "is all that is outside, and a boundary is of what is given");
    if (e.limits.memory_bytes == 0) say("limits.memory", "is nothing");
    if (e.limits.processors == 0) say("limits.processors", "is nothing");
    if (e.limits.time && e.limits.time->count() <= 0) say("limits.time", "is nothing");
    return found;
}

}  // namespace luban::subos

namespace luban::subos {

namespace {

struct Source { std::string_view kind, path; };

Source source_of(const Place& p) {
    const std::string_view from {p.from};
    const auto colon = from.find(':');
    return {from.substr(0, colon), from.substr(colon + 1)};
}

// Where `inner` is a part of `outer`, what it would give that `outer` does not. `others` are the places beside
// `outer`: one within it has its name there, and what it covers is not to be had. `taken`: names within `inner` that
// something else stands at.
std::vector<Problem> wider_place(const Place& outer, const Place& inner, std::string_view part, const std::vector<Place>& others,
                                 const std::vector<std::string>& taken) {
    std::vector<Problem> found;
    const auto here = std::format("places[{}]", inner.at);
    const auto name = part.empty() ? outer.at : std::format("{}{}{}", outer.at, is_root(outer.at) ? "" : "/", part);
    for (const auto& q : others) {
        if (const auto within = below(q.at, outer.at); !within || within->empty()) continue;
        if (below_in_any_case(name, q.at)) found.push_back({here, std::format("is another directory outside, at {}", q.at)});
        else if (const auto rest = below_in_any_case(q.at, name); rest && !stated(*rest, inner.hidden) && !stated(*rest, taken))
            found.push_back({std::format("{}/{}", here, *rest), "would be shown; another directory is there outside"});
    }
    if (inner.write && !outer.write) found.push_back({here, "could be written; outside it can only be read"});
    if (covered(part, outer.hidden)) found.push_back({here, "is hidden outside"});
    if (inner.write && outer.write && covered(part, outer.read_only))
        found.push_back({here, "could be written; outside it can only be read"});

    // What is hidden or read-only further in must be stated again.
    const auto again = [&](const std::vector<std::string>& outside, auto&& is_stated, std::string_view what) {
        for (const auto& one : outside)
            if (const auto rest = name_within(one, part); rest && !rest->empty() && !is_stated(*rest))
                found.push_back({std::format("{}/{}", here, *rest), std::string{what}});
    };
    again(outer.hidden, [&](std::string_view p) { return stated(p, inner.hidden); }, "would be shown; it is hidden outside");
    if (inner.write && outer.write)
        again(outer.read_only, [&](std::string_view p) { return stated(p, inner.read_only) || stated(p, inner.hidden); },
              "could be written; outside it can only be read");
    return found;
}

bool host_given(const std::vector<std::string>& outer, std::string_view host) {
    return std::ranges::any_of(outer, [&](std::string_view given) {
        // `*.example.org` gives every name below example.org, and itself; not example.org.
        return given == "*" || host == given || (given.starts_with("*.") && host.ends_with(given.substr(1)));
    });
}

void missing(std::vector<Problem>& found, std::string_view name, const std::vector<std::string>& outer,
             const std::vector<std::string>& inner) {
    for (const auto& one : inner)
        if (!std::ranges::contains(outer, one))
            found.push_back({std::format("{}[{}]", name, one), "is not in the environment outside"});
}

}  // namespace

std::vector<Problem> wider(const Environment& outer, const Environment& inner, const std::vector<std::string>& own) {
    if (auto wrong = problems(outer); !wrong.empty()) return wrong;
    if (auto wrong = problems(inner); !wrong.empty()) return wrong;

    std::vector<Problem> found;
    const auto by_its_path = [&](std::string_view path) {
        return outer.finds == Finds::all && absolute_path(path)
            && std::ranges::none_of(outer.places, [&](const Place& o) { return below_in_any_case(path, o.at) || below_in_any_case(o.at, path); });
    };
    for (const auto& p : inner.places) {
        const auto [kind, path] = source_of(p);
        std::vector<std::string> taken;
        const auto takes = [&](std::string_view at) { if (const auto rest = below(at, p.at); rest && !rest->empty()) taken.emplace_back(*rest); };
        for (const auto& q : inner.places) takes(q.at);
        for (const auto& at : own) takes(at);
        // The program may use any of the outer places that hold it; the closest answer is said.
        std::optional<std::vector<Problem>> best;
        for (const auto& o : outer.places) {
            const auto [outer_kind, outer_path] = source_of(o);
            const auto part = kind == outer_kind ? below(path, outer_path) : std::nullopt;
            if (!part) continue;
            auto here = wider_place(o, p, *part, outer.places, taken);
            if (!best || here.size() < best->size()) best = std::move(here);
        }
        if (best) std::ranges::move(*best, std::back_inserter(found));
        else if (!by_its_path(path)) found.push_back({std::format("places[{}]", p.at), std::format("{} is not in the environment outside", p.from)});
    }
    if (inner.finds > outer.finds) found.push_back({"finds", "is all of the host's, and outside only what is given"});
    // Where all is found inside as well, a name that no place takes is the host's own directory.
    if (inner.finds == Finds::all && outer.finds == Finds::all)
        for (const auto& o : outer.places)
            if (!std::ranges::contains(inner.places, o.at, &Place::at) && std::ranges::none_of(own, [&](const auto& at) { return below(o.at, at).has_value(); }))
                found.push_back({std::format("places[{}]", o.at), "is another directory outside, and is not stated: the host's own would be found"});

    missing(found, "tools", outer.tools, inner.tools);
    missing(found, "devices", outer.devices, inner.devices);

    if (inner.network > outer.network) {
        found.push_back({"network", outer.network == Network::none ? "there is none outside" : "outside it is for the hosts named"});
    } else if (outer.network == Network::named) {
        for (const auto& h : inner.hosts)
            if (!host_given(outer.hosts, h)) found.push_back({std::format("hosts[{}]", h), "cannot be reached from the environment outside"});
    }

    if (inner.isolation < outer.isolation && outer.kernel == Kernel::outer)
        found.push_back({"isolation", "is weaker than outside"});
    if (inner.life > outer.life) found.push_back({"life", "is longer than that of the environment outside"});

    const auto more = [&](std::string_view name, const auto& outside, const auto& inside) {
        if (outside && inside && *inside > *outside) found.push_back({std::format("limits.{}", name), "is more than outside"});
    };
    more("memory", outer.limits.memory_bytes, inner.limits.memory_bytes);
    more("processors", outer.limits.processors, inner.limits.processors);
    more("time", outer.limits.time, inner.limits.time);
    return found;
}

}  // namespace luban::subos

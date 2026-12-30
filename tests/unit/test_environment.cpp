// luban.subos.environment: what is wrong with a definition, and that an environment made inside another
// is never wider.
import std;
import luban.subos.core;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace luban::subos;

namespace {

Environment work() {
    Environment e;
    e.name    = "work";
    e.places  = {{.at = "/home/me/app", .from = "xfs:app", .write = true, .hidden = {"secrets"}, .read_only = {"tests"}},
                 {.at = "/docs", .from = "host:/srv/docs"}};
    e.tools   = {"xim:git", "xim:gcc@16.1.0"};
    e.devices = {"gpu"};
    e.network = Network::named;
    e.hosts   = {"api.example.org", "*.mirror.example.org"};
    e.limits  = {.memory_bytes = 8ull << 30, .processors = 4, .time = std::chrono::hours{2}};
    return e;
}

std::vector<std::string> where(const std::vector<Problem>& problems) {
    return problems | std::views::transform(&Problem::where) | std::ranges::to<std::vector>();
}

// What `change` makes of the same environment, asked for inside it.
std::vector<std::string> inside_work(const std::function<void(Environment&)>& change) {
    auto inner = work();
    change(inner);
    return where(wider(work(), inner));
}

using Said = std::vector<std::string>;

}  // namespace

UTest Environment__ADefinitionThatCannotBeMeantIsSaid{"Environment.ADefinitionThatCannotBeMeantIsSaid", tag{"subos"}, clause{"SUBOS-DEFINITION-PROBLEMS"}, [] {
    expect(problems(work()).empty());
    expect(eq(where(problems(Environment{})), Said{"name"}));
    const auto with = [](const std::function<void(Environment&)>& change) {
        auto e = work();
        change(e);
        return where(problems(e));
    };
    for (const auto at : {"", "work", "/work/", "//work", "/work/../etc", "/./work", "/work//src", "C:", "C:work", "C:/work/", "C:\\work", "1:/work"})
        expect(eq(with([&](auto& e) { e.places[1].at = at; }), Said{std::format("places[{}]", at)})) << at;
    // From the root, or from a volume's where names are beneath volumes.
    for (const auto at : {"/", "/work", "C:/", "d:/work/src"})
        expect(with([&](auto& e) { e.places[1].at = at; }).empty()) << at;
    expect(eq(with([](auto& e) { e.places[1].at = "/home/me/app"; }), Said{"places[/home/me/app]"}));
    for (const auto from : {"", "xfs", ":app", "xfs:", "xfs:../app", "host:/srv/", "host://srv", "xfs:a//b"})
        expect(eq(with([&](auto& e) { e.places[1].from = from; }), Said{"places[/docs].from"})) << from;
    for (const auto path : {"", "/tests", "tests/", "../app", "a/./b"}) {
        expect(eq(with([&](auto& e) { e.places[1].hidden = {path}; }), Said{std::format("places[/docs].hidden[{}]", path)}));
        expect(eq(with([&](auto& e) { e.places[1].read_only = {path}; }), Said{std::format("places[/docs].read_only[{}]", path)}));
    }
    for (const auto host : {"", "**", "*.", "Example.org", "example..org", "-a.org", "a b", "a.*.org", "example.org/x"})
        expect(eq(with([&](auto& e) { e.hosts = {host}; }), Said{std::format("hosts[{}]", host)})) << host;
    expect(eq(with([](auto& e) { e.hosts.clear(); }), Said{"hosts"}));
    expect(eq(with([](auto& e) { e.network = Network::none; }), Said{"hosts"}));
    expect(eq(with([](auto& e) { e.tools.emplace_back(); }), Said{"tools"}));
    expect(eq(with([](auto& e) { e.isolation = Isolation::separate; }), Said{"isolation"}));
    expect(eq(with([](auto& e) { e.kernel = Kernel::own_linux; }), Said{"isolation"}));
    expect(with([](auto& e) { e.kernel = Kernel::own_linux, e.isolation = Isolation::separate; }).empty());
    expect(eq(with([](auto& e) { e.limits = {0, 0, std::chrono::seconds{0}}; }),
              Said{"limits.memory", "limits.processors", "limits.time"}));
}};

UTest Environment__WhatIsNotOutsideIsNotGivenInside{"Environment.WhatIsNotOutsideIsNotGivenInside", tag{"subos"}, clause{"SUBOS-NEVER-WIDER"}, [] {
    expect(inside_work([](auto&) {}).empty());
    // Less is always given.
    expect(inside_work([](auto& e) {
        e.places    = {{.at = "/src", .from = "xfs:app/src", .hidden = {"secrets"}}};
        e.tools     = {"xim:git"};
        e.devices   = {};
        e.network   = Network::none;
        e.hosts     = {};
        e.limits    = {.memory_bytes = 1ull << 30};
        e.life      = Life::run;
        e.changes   = Changes::discard;
    }).empty());
    // A limit that is not stated is not more: the one outside holds for both.
    expect(inside_work([](auto& e) { e.limits = {}; }).empty());

    expect(eq(inside_work([](auto& e) { e.places.push_back({.at = "/etc", .from = "host:/etc"}); }), Said{"places[/etc]"}));
    expect(eq(inside_work([](auto& e) { e.places[1].from = "host:/srv"; }), Said{"places[/docs]"}));
    expect(eq(inside_work([](auto& e) { e.places[1].from = "host:/srv/docs2"; }), Said{"places[/docs]"}));
    expect(eq(inside_work([](auto& e) { e.places[1].from = "xfs:docs"; }), Said{"places[/docs]"}));
    expect(eq(inside_work([](auto& e) { e.places[1].write = true; }), Said{"places[/docs]"}));
    expect(eq(inside_work([](auto& e) { e.tools.push_back("xim:curl"); }), Said{"tools[xim:curl]"}));
    expect(eq(inside_work([](auto& e) { e.devices.push_back("camera"); }), Said{"devices[camera]"}));
    expect(eq(inside_work([](auto& e) { e.isolation = Isolation::agreed; }), Said{"isolation"}));
    expect(eq(inside_work([](auto& e) { e.life = Life::agent; }), Said{"life"}));
    expect(eq(inside_work([](auto& e) { e.limits = {9ull << 30, 5, std::chrono::hours{3}}; }),
              Said{"limits.memory", "limits.processors", "limits.time"}));
    // A kernel of its own is a stronger boundary.
    expect(inside_work([](auto& e) { e.kernel = Kernel::own_linux, e.isolation = Isolation::separate; }).empty());
    // Everything that is wider is said, not the first of it.
    expect(eq(inside_work([](auto& e) { e.places[1].write = true, e.tools = {"xim:curl"}, e.network = Network::all, e.hosts = {}; }),
              Said{"places[/docs]", "tools[xim:curl]", "network"}));
    // A definition that is wrong is not compared.
    expect(eq(inside_work([](auto& e) { e.name.clear(); }), Said{"name"}));
}};

// What nothing holds has the host's directories; one its own place took the name of it has not.
UTest Environment__WhereNothingIsHeldAPathIsHad{"Environment.WhereNothingIsHeldAPathIsHad", tag{"subos"}, clause{"SUBOS-NEVER-WIDER"}, [] {
    const auto asked = [](std::string_view outer, std::vector<Place> has, std::string from) {
        auto e = *preset(outer), inner = *preset("branch");
        inner.places = has;
        inner.places.push_back({.at = "/work", .from = std::move(from), .write = true});
        e.places     = std::move(has);
        return wider(e, inner) | std::views::transform(&Problem::where) | std::ranges::to<Said>();
    };
    const Place app {.at = "/home/me/app", .from = "xfs:/home/me/app", .write = true};
    const Said no {"places[/work]"};
    expect(asked("direct", {}, "xfs:/home/me/app").empty() && asked("direct", {}, "host:/srv").empty());
    expect(asked("branch", {app}, "xfs:/home/me/app/src").empty() && asked("branch", {app}, "xfs:/home/me/other").empty());
    expect(eq(asked("branch", {app}, "host:/home/me/app"), no)) << "the original, which it finds nowhere";
    expect(eq(asked("branch", {app}, "host:/home/me/app/src"), no) && eq(asked("branch", {app}, "host:/home/me"), no));
    expect(eq(asked("direct", {}, "xim:gcc"), no)) << "no path of the host's";
    expect(eq(asked("confined", {app}, "xfs:/home/me/other"), (Said{"places[/work]", "finds", "network", "isolation"})));
    // Nor may one inside forget what stands for it: it would find the original.
    auto outer = *preset("branch"), inner = *preset("direct");
    outer.places = {app};
    inner.life   = outer.life;
    expect(eq(wider(outer, inner) | std::views::transform(&Problem::where) | std::ranges::to<Said>(), Said{"places[/home/me/app]"}));
    inner.places = {app};
    expect(wider(outer, inner).empty());
}};

// A place within another has its name: what it covers is not to be had by naming where that comes from.
UTest Environment__WhatAnotherPlaceCoversIsNotGivenInside{"Environment.WhatAnotherPlaceCoversIsNotGivenInside", tag{"subos"}, clause{"SUBOS-NEVER-WIDER"}, [] {
    const auto asked = [](std::string from, std::vector<std::string> hidden = {}) {
        auto e = *preset("confined"), inner = e;
        e.places     = {{.at = "/docs", .from = "host:/srv/docs"}, {.at = "/docs/keys", .from = "empty:keys"}};
        inner.places = {{.at = "/work", .from = std::move(from), .hidden = std::move(hidden)}};
        return wider(e, inner) | std::views::transform(&Problem::where) | std::ranges::to<Said>();
    };
    expect(eq(asked("host:/srv/docs/public"), Said{}));
    expect(eq(asked("host:/srv/docs/keys"), Said{"places[/work]"}));
    expect(eq(asked("host:/srv/docs/keys/mine"), Said{"places[/work]"}));
    expect(eq(asked("host:/srv/docs"), Said{"places[/work]/keys"}));
    expect(eq(asked("host:/srv/docs", {"keys"}), Said{}));
    // Hidden by another name it is not hidden: only a volume takes the two for one, and what is asked for by its name there.
    expect(eq(asked("host:/srv/docs", {"KEYS"}), Said{"places[/work]/keys"}));
    expect(eq(asked("host:/srv/docs/Keys"), Said{"places[/work]"}));
    // Something else may stand there inside as well: of the inner one's own, or another place.
    auto e = *preset("confined"), inner = e;
    e.places     = {{.at = "/docs", .from = "host:/srv/docs"}, {.at = "/docs/keys", .from = "empty:keys"}, {.at = "/etc", .from = "host:/etc"}};
    inner.places = {{.at = "/work", .from = "host:/srv/docs"}};
    const auto own = [&](std::vector<std::string> at) { return wider(e, inner, at).empty(); };
    expect(own({"/work/keys"}) && !own({}) && !own({"/work/keys/deeper"}) && !own({"/work/KEYS"}) && !own({"/other/keys"}) && !own({"/work"}));
    inner.places.push_back({.at = "/work/keys", .from = "host:/etc"});
    expect(own({}));
}};

// What a list of names means in a place is the same outside and inside, wherever the inner one begins.
UTest Environment__ANameIsMeantWhereverItStands{"Environment.ANameIsMeantWhereverItStands", tag{"subos"}, clause{"SUBOS-NEVER-WIDER"}, clause{"SUBOS-PLACES-AS-STATED"}, [] {
    const auto asked = [](std::vector<std::string> outside, std::string from, std::vector<std::string> inside = {}) {
        auto e = *preset("confined"), inner = e;
        e.places     = {{.at = "/app", .from = "xfs:app", .write = true, .hidden = std::move(outside)}};
        inner.places = {{.at = "/x", .from = std::move(from), .hidden = std::move(inside)}};
        return wider(e, inner) | std::views::transform(&Problem::where) | std::ranges::to<Said>();
    };
    const Said itself {"places[/x]"};
    expect(eq(asked({"keys"}, "xfs:app/src"), Said{"places[/x]/keys"}) && asked({"keys"}, "xfs:app/src", {"keys"}).empty());
    expect(eq(asked({"keys"}, "xfs:app/src/keys"), itself) && eq(asked({"keys"}, "xfs:app/src/Keys/old"), itself));
    expect(eq(asked({"*.pem"}, "xfs:app"), Said{"places[/x]/*.pem"}) && eq(asked({"*.pem"}, "xfs:app/certs.pem/a"), itself) && asked({"*.pem"}, "xfs:app/src", {"*.pem"}).empty());
    expect(eq(asked({"*/keys"}, "xfs:app/src"), Said{"places[/x]/keys"}) && eq(asked({"s?c/*/keys"}, "xfs:app/src"), Said{"places[/x]/*/keys"}));
    expect(asked({"docs/keys"}, "xfs:app/src").empty()) << "one of several parts is read from the top";
    // Of what is hidden nothing is shown again, and what is hidden by other words is not taken for it.
    expect(eq(asked({"keys"}, "xfs:app", {"src/keys"}), Said{"places[/x]/keys"}) && eq(asked({"src/keys"}, "xfs:app", {"keys"}), Said{"places[/x]/src/keys"}));
    for (const auto* none : {"!keys", "**/keys", "[ab]", "{a,b}", "a\\b", "/keys", "keys/"})
        for (const auto list : {&Place::hidden, &Place::read_only}) {
            auto e = work();
            e.places[0].*list = {none};
            expect(eq(problems(e).size(), 1uz)) << none;
        }
}};

UTest Environment__WhatIsHiddenOrReadOnlyStaysSo{"Environment.WhatIsHiddenOrReadOnlyStaysSo", tag{"subos"}, clause{"SUBOS-NEVER-WIDER"}, [] {
    const auto app = [](auto&& change) {
        return inside_work([&](auto& e) { e.places.resize(1), change(e.places[0]); });
    };
    expect(eq(app([](auto& p) { p.hidden = {}; }), Said{"places[/home/me/app]/secrets"}));
    expect(eq(app([](auto& p) { p.hidden = {"secrets/old"}; }), Said{"places[/home/me/app]/secrets"}));
    expect(eq(app([](auto& p) { p.read_only = {}; }), Said{"places[/home/me/app]/tests"}));
    expect(app([](auto& p) { p.read_only = {}, p.hidden = {"secrets", "tests"}; }).empty());
    expect(app([](auto& p) { p.read_only = {}, p.write = false; }).empty());
    // Asked for by its own path, in another place.
    expect(eq(app([](auto& p) { p = {.at = "/x", .from = "xfs:app/secrets/keys"}; }), Said{"places[/x]"}));
    expect(eq(app([](auto& p) { p = {.at = "/x", .from = "xfs:app/tests/unit", .write = true, .hidden = {"secrets"}}; }), Said{"places[/x]"}));
    expect(app([](auto& p) { p = {.at = "/x", .from = "xfs:app/tests/unit", .hidden = {"secrets"}}; }).empty());
    // A volume may take these for the same name, and may not: what is outside stays so by either, and is stated by its own.
    expect(eq(app([](auto& p) { p = {.at = "/x", .from = "xfs:app/Secrets"}; }), Said{"places[/x]"}));
    expect(eq(app([](auto& p) { p.hidden = {"Secrets"}; }), Said{"places[/home/me/app]/secrets"}));
    expect(eq(app([](auto& p) { p.read_only = {"TESTS"}; }), Said{"places[/home/me/app]/tests"}));
    auto large = work();
    large.places[0].hidden = {"Secrets"};
    expect(wider(large, large).empty()) << "a name with large letters is stated by itself";
    expect(app([](auto& p) { p = {.at = "/x", .from = "xfs:app/secrets2", .hidden = {"secrets"}}; }).empty());
}};

UTest Environment__AHostIsReachedOnlyWhereItIsOutside{"Environment.AHostIsReachedOnlyWhereItIsOutside", tag{"subos"}, clause{"SUBOS-NEVER-WIDER"}, [] {
    const auto asked = [](std::string host) { return inside_work([&](auto& e) { e.hosts = {host}; }).empty(); };
    for (const auto given : {"api.example.org", "a.mirror.example.org", "a.b.mirror.example.org", "*.mirror.example.org", "*.eu.mirror.example.org"})
        expect(asked(given)) << given;
    for (const auto refused : {"example.org", "mirror.example.org", "x.api.example.org", "*.example.org", "badmirror.example.org", "api.example.org.evil.net", "*"})
        expect(!asked(refused)) << refused;
    // Where every host is named, each is; and the whole network is still more.
    auto every = work();
    every.hosts = {"*"};
    auto within = every;
    for (const auto host : {"example.org", "*.example.org", "*"}) {
        within.hosts = {host};
        expect(wider(every, within).empty()) << host;
    }
    within.network = Network::all, within.hosts = {};
    expect(!wider(every, within).empty());
}};

// The rule against what it is for: in a small world of files, every file an inner environment can read
// or write is one the outer can, on a volume that tells the case of letters and on one that does not. Where the outer has
// one place, the rule refuses nothing else.
UTest Environment__InASmallWorldNothingMoreCanBeReadOrWritten{"Environment.InASmallWorldNothingMoreCanBeReadOrWritten", tag{"subos"}, clause{"SUBOS-NEVER-WIDER"}, [] {
    std::mt19937 random {20261223};
    const auto below = [&](unsigned n) { return random() % n; };
    std::vector<std::string> world {"p"};
    for (std::size_t from = 0, depth = 0; depth < 4; ++depth)
        for (const auto end = world.size(); from < end; ++from)
            for (const auto name : {"/a", "/b"}) world.push_back(world[from] + name);

    const auto in    = [](std::string_view path, std::string_view of) { return path == of || path.starts_with(std::string{of} + "/"); };
    const auto parts = [](std::string_view path) {
        return path | std::views::split('/') | std::views::transform([](auto&& p) { return std::string{std::string_view{p}}; }) | std::ranges::to<std::vector>();
    };
    // Names of this world have one letter each, so that what a part of a name stands for is written down here again.
    const auto same = [](const std::string& part, const std::string& letter, bool fold) {
        return part == "*" || part == "?" || part == letter || (fold && part == "A" && letter == "a");
    };
    const auto meant = [&](std::string_view file, const std::vector<std::string>& names, bool fold) {
        const auto path = parts(file);
        return std::ranges::any_of(names, [&](const std::string& n) {
            const auto name = parts(n);
            if (name.size() == 1) return std::ranges::any_of(path, [&](const auto& part) { return same(name[0], part, fold); });
            return path.size() >= name.size() && std::ranges::all_of(std::views::zip(name, path), [&](const auto& both) { return same(std::get<0>(both), std::get<1>(both), fold); });
        });
    };
    const auto held = [&](const Environment& e, const std::vector<std::string>& own, bool fold, bool to_write) {
        const auto folded = [&](std::string text) { return fold ? text | std::views::transform([](char c) { return c == 'A' ? 'a' : c; }) | std::ranges::to<std::string>() : text; };
        std::set<std::string> files;
        for (const auto& f : world)
            for (const auto& p : e.places) {
                const auto from = folded(p.from.substr(4));
                if (!in(f, from)) continue;
                const auto rest = f == from ? std::string{} : f.substr(from.size() + 1);
                if (!rest.empty() && (meant(rest, p.hidden, fold) || (to_write && meant(rest, p.read_only, fold)))) continue;
                if (to_write && !p.write) continue;
                // Something else further in has the name.
                const auto name = p.at + f.substr(from.size());
                if (std::ranges::none_of(e.places, [&](const Place& q) { return q.at != p.at && in(q.at, p.at) && in(name, folded(q.at)); })
                    && std::ranges::none_of(own, [&](const std::string& at) { return at != p.at && in(at, p.at) && in(name, folded(at)); }))
                    files.insert(f);
            }
        return files;
    };
    const auto some_path = [&](unsigned most, bool name) {
        std::string path;
        // Now and then a name that is in no file here, and that some volume takes for one that is.
        for (auto n = 1 + below(most); n > 0; --n) {
            const auto odd = below(name ? 12 : 8);
            path += std::format("{}{}", path.empty() ? "" : "/", odd == 0 ? "A" : name && odd == 1 ? "*" : name && odd == 2 ? "?" : below(2) ? "a" : "b");
        }
        return path;
    };
    static constexpr std::string_view names[] = {"/0", "/1", "/0/a", "/0/a/b", "/1/b"};
    const auto make = [&](std::size_t places) {
        Environment e;
        e.name = "e";
        for (std::size_t i = 0; i < places; ++i) {
            Place p {.at = std::string{names[below(5)]}, .from = "xfs:p", .write = below(3) != 0};
            if (std::ranges::contains(e.places, p.at, &Place::at)) continue;
            if (below(2)) p.from += "/" + some_path(2, false);
            for (auto n = below(3); n > 0; --n) p.hidden.push_back(some_path(2, true));
            for (auto n = below(3); n > 0; --n) p.read_only.push_back(some_path(2, true));
            e.places.push_back(std::move(p));
        }
        return e;
    };

    int given = 0, refused = 0;
    for (int round = 0; round < 15'000; ++round) {
        const auto outer = make(1 + below(2)), inner = make(1 + below(2));
        std::vector<std::string> own;
        for (auto n = below(3); n > 1; --n)
            if (const std::string at {names[below(5)]}; !std::ranges::contains(inner.places, at, &Place::at)) own.push_back(at);
        const auto less_where = [&](bool fold) {
            return std::ranges::includes(held(outer, {}, fold, false), held(inner, own, fold, false))
                && std::ranges::includes(held(outer, {}, fold, true), held(inner, own, fold, true));
        };
        const bool less = less_where(false) && less_where(true);
        const bool allowed = wider(outer, inner, own).empty();
        expect(!allowed || less) << round;
        // What covers a part of the inner's own is not counted in its favour.
        const bool plain = own.empty() && std::ranges::none_of(inner.places, [&](const Place& p) {
            return std::ranges::any_of(inner.places, [&](const Place& q) { return q.at != p.at && in(q.at, p.at); });
        });
        // Nor is a name that says the same as another in other words, or that is in no file, taken for it.
        const auto written = [](const Environment& e, auto&& are) {
            return std::ranges::all_of(e.places, [&](const Place& p) { return !p.from.contains('A') && std::ranges::all_of(p.hidden, are) && std::ranges::all_of(p.read_only, are); });
        };
        const auto of_letters = [](std::size_t length) { return [length](const std::string& n) { return n.size() == length && n.find_first_of("A*?") == n.npos; }; };
        const bool alike = (written(outer, of_letters(1)) && written(inner, of_letters(1))) || (written(outer, of_letters(3)) && written(inner, of_letters(3)));
        if (outer.places.size() == 1 && plain && alike) expect(eq(allowed, less)) << round;
        ++(allowed ? given : refused);
    }
    expect(gt(given, 1'000));
    expect(gt(refused, 1'000));
}};

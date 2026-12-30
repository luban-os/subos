// luban.subos.core.running: an environment from its first start to its end. It is opened with a plan and the
// directories of its places, which the caller keeps open until it is closed; each start is a unit of its own,
// and the program that starts them is in none.
export module luban.subos.core.running;

import std;
export import openkal.process;
import luban.subos.core.environment;
import luban.subos.core.plan;
import luban.subos.core.unit;

export namespace luban::subos {

// The directory of one place of the environment. Whether it can be written is the place's to say.
struct Given {
    std::string at;
    kal_dir     directory;
};

// A program and where it starts, named as the environment finds them.
struct Program {
    std::string              path;         // absolute; outside every place only where all else is found (Finds::all)
    std::vector<std::string> arguments;    // the first is the name it is told it has; empty: its path
    std::vector<std::string> variables;    // NAME=value, all it has: nothing of the supervisor's is inherited
    std::string              work;         // the directory it starts in; empty: the first place that can be written,
                                           // else the first; where the supervisor is when there are no places
};

// Where the program's three streams go; a zero one is the supervisor's own (openkal).
using Streams = kal_spawn_streams;

class Running {
public:
    // Refused with everything that does not fit; nothing is started by opening.
    static std::expected<Running, std::vector<Problem>> open(Plan plan, std::vector<Given> given);

    Running(Running&&) noexcept;
    Running& operator=(Running&&) noexcept;
    ~Running();    // releases what it holds; what runs goes on

    // A refused start has started nothing.
    std::expected<Unit, Failure> start(const Program& program, const Streams& streams = {});

    const Plan&                     plan() const;
    // The places a program finds at another name than theirs, when it does not take them from openkal.
    const std::vector<std::string>& elsewhere() const;

    // No more starts, and every unit started here is ended.
    void close();

private:
    struct State;
    explicit Running(std::unique_ptr<State> state);
    std::unique_ptr<State> state_;
};

// Whether a directory that a confined program writes can have a part it is held off, or only reads. A system that holds a directory
// with all beneath it (openkal-linux, where there is no namespace) refuses the start. The first call asks it, by one of nothing.
bool holds_parts();
// Whether a confined program is held by where a file lies, and not by what it is shown. A directory that is handed to it once it
// runs is of no use to it then; a file that is open is.
bool holds_by_place();

}  // namespace luban::subos

module :private;

import openkal.fs;
import luban.subos.core.path;
import luban.subos.core.abilities;

namespace luban::subos {

namespace {

// A directory this module opened, and releases.
class Opened {
public:
    explicit Opened(kal_dir d) : dir_(d) {}
    Opened(Opened&& o) noexcept : dir_(std::exchange(o.dir_, kal_dir{})) {}
    Opened& operator=(Opened&& o) noexcept { std::swap(dir_, o.dir_); return *this; }
    ~Opened() { if (dir_.h != 0) kal::fs::close(dir_); }
    kal_dir get() const { return dir_; }
private:
    kal_dir dir_;
};

// A directory and the name it is granted under.
struct Shown {
    std::string at;
    kal_dir     directory;
    bool        write;
};

// What is at `name` beneath `d`: nothing, or the node. What cannot be read is not nothing.
std::expected<std::optional<kal_node_info>, int> look(kal_dir d, std::string_view name, bool follow) {
    kal_node_info info = kal::fs::info_for_caller();
    const int e = kal_fs_info(d, name.data(), name.size(), follow ? 0 : kal::fs::no_resolve,
                              kal::fs::field::kind | kal::fs::field::identity, &info);
    if (e == kal_err_not_found || e == kal_err_not_directory) return std::nullopt;
    if (e != kal_ok) return std::unexpected(e);
    if (info.kind == kal_node_absent) return std::nullopt;
    return info;
}

// Where `path` is among the directories the supervisor holds.
struct Within {
    kal_dir     base;
    std::string rest;    // `.` for the directory itself
};
std::optional<Within> among_own(std::string_view path) {
    const auto at = kal::fs::locate(path.data(), path.size());
    if (at.base.h == 0) return std::nullopt;
    return Within{at.base, at.rest == path.size() ? "." : std::string{path.substr(at.rest)}};
}

// Whether the supervisor finds `directory` itself at the name `at`.
bool is_at(std::string_view at, kal_dir directory) {
    const auto own = among_own(at);
    if (!own) return false;
    const auto there = look(own->base, own->rest, true), given = look(directory, ".", true);
    return there && given && *there && *given && std::ranges::equal((*there)->identity, (*given)->identity)
        && std::ranges::any_of((*given)->identity, [](auto byte) { return byte != 0; });
}

// The order in which grants are stated: a directory before every one beneath it.
std::string order_key(std::string_view at) {
    std::string key {at == "/" ? std::string_view{} : at};
    std::ranges::replace(key, '/', '\x01');
    return key;
}

// The directories everything the supervisor finds is beneath: `/`; or each volume, and the root of the network's names.
struct Top {
    std::string name;    // as the supervisor has it, and gives it on: a volume is `C:`
    std::string at;      // the path that is: `C:/`
    kal_dir     directory;
};
std::vector<Top> own_tops() {
    constexpr std::string_view kNetwork = "//";
    std::vector<Top> all;
    for (kal_uintptr i = 0; i < kal_fs_preopen_count(); ++i) {
        std::string name(4096, '\0');
        kal_uintptr length = 0;
        kal_dir     directory {};
        if (kal_fs_preopen(i, &directory, name.data(), name.size(), &length) != kal_ok || length > name.size()) continue;
        name.resize(length);
        std::string at = name;
        std::ranges::replace(at, '\\', '/');
        if (at.size() == 2 && at[1] == ':') at += '/';
        if (absolute_path(at) || at == kNetwork) all.push_back({std::move(name), std::move(at), directory});
    }
    const auto beneath_another = [&](const Top& t) {
        return std::ranges::any_of(all, [&](const Top& other) { return other.at != t.at && t.at != kNetwork && below(t.at, other.at); });
    };
    return all | std::views::filter([&](const Top& t) { return !beneath_another(t); }) | std::ranges::to<std::vector>();
}

// The deepest of `shown` that holds `path`, and what is left of the path in it.
std::optional<std::pair<const Shown*, std::string>> holding(const std::vector<Shown>& shown, std::string_view path) {
    std::optional<std::pair<const Shown*, std::string>> found;
    for (const auto& s : shown)
        if (const auto rest = below(path, s.at)) found = {&s, std::string{*rest}};    // later ones are deeper
    return found;
}

}  // namespace

struct Running::State {
    Plan                     plan;
    std::vector<Shown>       shown;        // the places and what covers parts of them, in the order of grants
    std::vector<Opened>      opened;
    std::vector<std::string> elsewhere;
    std::vector<Unit>        units;
    bool                     closed { false };

    std::vector<Problem> wrong;
    void say(std::string where, std::string what, std::string help = {}) {
        wrong.push_back({std::move(where), std::move(what), std::move(help)});
    }

    std::optional<kal_dir> keep(int error, kal_dir d) {
        if (error != kal_ok) return std::nullopt;
        opened.emplace_back(d);
        return d;
    }
    std::optional<kal_dir> open_below(kal_dir d, std::string_view path) {
        kal_dir out {};
        const std::string_view name = path.empty() ? "." : path;
        return keep(kal_fs_open_dir(d, name.data(), name.size(), &out), out);
    }
    std::optional<kal_dir> read_only(kal_dir d) {
        kal_dir_rights rights {};
        rights.self_size = sizeof rights;
        rights.flags     = kal::fs::dir_read_only.bits;
        kal_dir out {};
        return keep(kal_fs_dir_attenuate(d, &rights, &out), out);
    }

    // A part of a writable place that is only to be read: a directory granted over it.
    void cover(const Place& place, kal_dir directory, const std::string& path) {
        const auto where = std::format("places[{}].read_only[{}]", place.at, path);
        for (std::size_t end = 0; end != path.npos;) {
            end = path.find('/', end + 1);
            const auto node = look(directory, path.substr(0, end), false);
            if (!node || !*node || (*node)->kind != kal_node_directory)
                return say(where, "has no directory of its own there to hold: only a directory, reached through no link, is held");
        }
        const auto sub  = open_below(directory, path);
        const auto held = sub ? read_only(*sub) : std::nullopt;
        if (!held) return say(where, "cannot be held read-only here");
        shown.push_back({place.at + (is_root(place.at) ? "" : "/") + path, *held, false});
    }

    void place(const Place& p, kal_dir directory) {
        const auto where = std::format("places[{}]", p.at);
        const auto self  = look(directory, ".", true);
        if (!self || !*self || (*self)->kind != kal_node_directory) return say(where, "was given no directory that can be read");
        for (const auto& path : p.hidden)
            if (path.find_first_of("*?") != path.npos) continue;    // it says which names, and is none a directory could hold
            else if (const auto node = look(directory, path, false); !node || *node)
                say(std::format("{}.hidden[{}]", where, path), "is in the directory given for the place",
                    "give a directory that does not hold it: what is in a directory cannot be kept from a program");
        const bool only_read = kal::fs::has(directory, kal::fs::read_only);
        if (p.write && only_read) return say(where, "can only be read through what was given, and the environment writes it");
        if (p.write || only_read) shown.push_back({p.at, directory, p.write});
        else if (const auto held = read_only(directory)) shown.push_back({p.at, *held, false});
        else return say(where, "cannot be held read-only here");
        if (!p.write) return;
        for (const auto& path : p.read_only) cover(p, directory, path);
    }

    // Where all else is found a place covers a directory that is there; otherwise one that another grant holds.
    void names_are_there() {
        for (std::size_t i = 0; i < shown.size(); ++i) {
            const auto& s = shown[i];
            bool beneath = false, there = false;
            for (std::size_t k = 0; k < i; ++k)
                if (const auto rest = below(s.at, shown[k].at); rest && !rest->empty()) {
                    beneath = true;
                    const auto node = look(shown[k].directory, *rest, true);
                    there = node && *node && (*node)->kind == kal_node_directory;
                }
            if (beneath && !there)
                say(std::format("places[{}]", s.at), "is beneath another place, which has no directory there for it");
            if (beneath || plan.only_places()) continue;
            const auto own  = among_own(s.at);
            const auto node = own ? look(own->base, own->rest, true) : std::nullopt;
            if (!own || !node || !*node || (*node)->kind != kal_node_directory)
                say(std::format("places[{}]", s.at), "has no directory at its name; where all else is found, a place covers one that is there");
        }
    }

    void moved() {
        for (const auto& s : shown)
            if (!is_at(s.at, s.directory)) elsewhere.push_back(s.at);
        if (plan.elsewhere_accepted) return;
        for (const auto& at : elsewhere)
            say(std::format("places[{}]", at), "would be at its name only for a program that takes it from openkal",
                "accept it (Plan::elsewhere_accepted), or ask for a machine");
    }

    void fill(const std::vector<Given>& given) {
        const auto& places = plan.environment.places;
        for (const auto& g : given) {
            if (!std::ranges::contains(places, g.at, &Place::at))
                say(std::format("given[{}]", g.at), "is for no place of the environment, which gives nothing it does not state");
            if (std::ranges::count(given, g.at, &Given::at) > 1) say(std::format("given[{}]", g.at), "is given twice");
        }
        std::vector<const Place*> in_order;
        for (const auto& p : places) in_order.push_back(&p);
        std::ranges::sort(in_order, {}, [](const Place* p) { return order_key(p->at); });
        for (const auto* p : in_order) {
            const auto it = std::ranges::find(given, p->at, &Given::at);
            if (it == given.end()) say(std::format("places[{}]", p->at), "was given no directory");
            else place(*p, it->directory);
        }
        std::ranges::stable_sort(shown, {}, [](const Shown& s) { return order_key(s.at); });
        for (std::size_t i = 1; i < shown.size(); ++i)
            if (shown[i].at == shown[i - 1].at)
                say(std::format("places[{}]", shown[i].at), "is stated both as a place and as a part of one that is only read");
        if (!wrong.empty()) return;
        if (plan.view) names_are_there();
        else moved();
    }

    // --- one start ------------------------------------------------------------------------------

    // The directory and the rest by which the supervisor names what the environment finds at `path`.
    std::expected<Within, Failure> resolve(std::string_view path, std::string_view what) const {
        if (const auto in = holding(shown, path)) return Within{in->first->directory, in->second.empty() ? "." : in->second};
        if (plan.only_places()) return std::unexpected(Failure{Cause::refused, std::format("{} {} is not in the environment", what, path)});
        if (auto own = among_own(path)) return std::move(*own);
        return std::unexpected(Failure{Cause::not_found, std::format("{} {} is not there", what, path)});
    }

    std::string work_of(const Program& program) const {
        if (!program.work.empty()) return program.work;
        const auto& places = plan.environment.places;
        if (places.empty()) return {};
        const auto it = std::ranges::find(places, true, &Place::write);
        return it != places.end() ? it->at : places.front().at;
    }
};

Running::Running(std::unique_ptr<State> state) : state_(std::move(state)) {}
Running::Running(Running&&) noexcept            = default;
Running& Running::operator=(Running&&) noexcept = default;
Running::~Running()                             = default;

std::expected<Running, std::vector<Problem>> Running::open(Plan plan, std::vector<Given> given) {
    if (plan.machine)
        return std::unexpected(std::vector<Problem>{
            {"kernel", "is another one: the plan is two layers, and the outer one is what is opened here", "open Plan::machine->outer"}});
    auto state = std::make_unique<State>(State{.plan = std::move(plan)});
    state->fill(given);
    if (!state->wrong.empty()) return std::unexpected(std::move(state->wrong));
    return Running{std::move(state)};
}

const Plan&                     Running::plan() const { return state_->plan; }
const std::vector<std::string>& Running::elsewhere() const { return state_->elsewhere; }

void Running::close() {
    state_->closed = true;
    for (auto& unit : state_->units) {
        // A unit that could not be ended is not waited for.
        if (unit.stop()) static_cast<void>(unit.wait());
    }
    state_->units.clear();
}

}  // namespace luban::subos

namespace luban::subos {

std::expected<Unit, Failure> Running::start(const Program& program, const Streams& streams) {
    auto& s = *state_;
    const auto& plan = s.plan;
    const auto refused = [](Cause cause, std::string what) { return std::unexpected(Failure{cause, std::move(what)}); };
    if (s.closed) return refused(Cause::refused, "the environment is closed");

    const auto file = s.resolve(program.path, "the program");
    if (!file) return std::unexpected(file.error());

    // Where it starts, and the grants: the places in their order, led by the directory it starts in, which is
    // the one a program that asks openkal takes itself to be in.
    const std::string work = s.work_of(program);
    std::vector<Opened> opened;
    kal_dir in = kal::fs::working();
    if (!work.empty()) {
        const auto at = s.resolve(work, "the directory to start in");
        if (!at) return std::unexpected(at.error());
        kal_dir d {};
        if (const int e = kal_fs_open_dir(at->base, at->rest.data(), at->rest.size(), &d); e != kal_ok)
            return std::unexpected(detail::failure(e, std::format("opening {}", work)));
        opened.emplace_back(d);
        in = d;
    }
    std::vector<kal_preopen> grants;
    for (const auto& shown : s.shown) grants.push_back({shown.directory, shown.at.data(), shown.at.size()});
    if (!grants.empty() && !work.empty() && work != s.shown.front().at && holding(s.shown, work)) {
        const auto own = among_own(work);
        const auto node = own ? look(own->base, own->rest, true) : std::nullopt;
        const bool nameable = !plan.view || plan.only_places() || (own && node && *node);
        // Beneath a root that is the program's own it comes after the place it is in, which that root need not have.
        const auto after = is_root(s.shown.front().at) ? holding(s.shown, work)->first - s.shown.data() + 1 : 0;
        if (nameable) grants.insert(grants.begin() + after, {in, work.data(), work.size()});
    }
    // A program that asks openkal for its directories has these and no others: where all else is found, what
    // the supervisor finds is among them, last and beneath no place, so that a place has its name before it.
    const auto tops = !grants.empty() && !plan.only_places() ? own_tops() : std::vector<Top>{};
    for (const auto& t : tops)
        if (!holding(s.shown, t.at)) grants.push_back({t.directory, t.name.data(), t.name.size()});

    const std::vector<std::string> arguments = program.arguments.empty() ? std::vector{program.path} : program.arguments;
    std::vector<const char*> argv, envp;
    std::vector<kal_uintptr> argv_lens, envp_lens;
    for (const auto& a : arguments) argv.push_back(a.data()), argv_lens.push_back(a.size());
    for (const auto& v : program.variables) envp.push_back(v.data()), envp_lens.push_back(v.size());

    const auto can = abilities();
    kal::process::spawn_flags flags {};
    if (plan.view) flags = flags | kal::process::grant_names_flag;
    if (plan.confine) flags = flags | kal::process::confine_flag;
    if (plan.network == Cut::own_network) flags = flags | kal::process::own_network_flag;
    if (plan.network == Cut::no_network) flags = flags | kal::process::no_network_flag;
    if (plan.images) flags = flags | kal::process::starts_images_flag;
    if (can.foreground) flags = flags | kal::process::foreground_flag;

    kal_job job {};
    kal_spawn how {};
    how.base        = file->base;
    how.work        = in;
    how.job         = &job;
    how.grants      = grants.empty() ? nullptr : grants.data();
    how.grant_count = grants.size();

    kal_process child {};
    const auto spawn = [&](kal::process::spawn_flags with) {
        how.flags = with.bits;
        job = {};
        return kal_process_spawn(&how, file->rest.data(), file->rest.size(), argv.data(), argv_lens.data(), argv.size(),
                                 envp.data(), envp_lens.data(), envp.size(), &streams, &child);
    };
    auto belonging = plan.belonging;
    int e = spawn(plan.keep ? flags | kal::process::keep_unit_flag : flags);
    if (e == kal_err_not_supported && plan.keep) {
        // A unit cannot be kept where this program runs, although the implementation keeps them elsewhere.
        e = spawn(flags);
        if (belonging == Belonging::kept || !can.units_hold) belonging = Belonging::grouped;
    }
    if (e != kal_ok) {
        auto why = detail::failure(e, "the start was refused");
        // An implementation that holds a directory with all beneath it says no more than that.
        if (e == kal_err_not_supported && plan.confine)
            for (const auto& [part, whole] : parts_of_written(plan.environment) | std::views::take(1))
                why.what += std::format("; {} may not be able to be held to less here, for {} is written", part, whole);
        if (e == kal_err_not_supported && !plan.confine && plan.network != Cut::not_cut)
            why.what += "; the network is cut here only of a program that is given nothing but its places";
        return std::unexpected(std::move(why));
    }

    std::optional<std::chrono::nanoseconds> time;
    if (plan.environment.limits.time) time = *plan.environment.limits.time;
    const kal_stream input = streams.in.h != 0 ? streams.in : kal_stdin();
    std::optional<kal_stream> terminal;
    if (can.foreground && kal::properties(input).has(kal::stream_prop::interactive)) terminal = input;
    Unit unit {{job, child, belonging, time, terminal}};

    if (const auto bytes = plan.environment.limits.memory_bytes) {
        const int limited = kal_process_job_limit(job, kal::process::limit_memory, *bytes);
        // One that has already ended is past any limit.
        const bool ended = limited != kal_ok && [&] { const auto over = unit.wait(std::chrono::nanoseconds{0}); return over && *over; }();
        if (limited != kal_ok && !ended) {
            static_cast<void>(unit.stop());
            static_cast<void>(unit.wait());
            return std::unexpected(detail::failure(limited, "the memory limit could not be placed, and the unit was ended"));
        }
    }
    std::erase_if(s.units, [](const Unit& before) { return before.empty(); });    // nothing there is left to end
    s.units.push_back(unit);
    return unit;
}

bool holds_parts() {
    static const bool known = [] {
        namespace fs = std::filesystem;
        const auto can = abilities();
        if (!can.confines || !can.grants) return false;
        std::error_code none;
        const auto      temporary = fs::canonical(fs::temp_directory_path(none), none);
        const auto      at        = temporary / std::format("luban-parts-{:x}", std::random_device{}() * 0x100000001ull ^ static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
        struct Gone {
            const fs::path& at;
            ~Gone() { std::error_code left; fs::remove_all(at, left); }
        } gone {at};
        for (const auto* name : {"part", "over"}) fs::create_directories(at / name, none);
        for (const auto* name : {"part/one", "none"}) std::ofstream{at / name} << "no program\n";
        std::string whole = at.string();
        std::ranges::replace(whole, '\\', '/');
        Environment e;
        e.name      = "parts";
        e.finds     = Finds::given;
        e.isolation = Isolation::kernel;
        e.places    = {{.at = whole, .from = "host:" + whole, .write = true}, {.at = whole + "/part", .from = "host:" + whole + "/over"}};
        auto made = plan(e, can);
        if (!made) return false;
        made->elsewhere_accepted = true;
        std::vector<Opened> opened;
        std::vector<Given>  given;
        for (const auto& [place, name] : {std::pair{whole, whole}, {whole + "/part", whole + "/over"}}) {
            const auto own = among_own(name);
            kal_dir    d {};
            if (!own || kal_fs_open_dir(own->base, own->rest.data(), own->rest.size(), &d) != kal_ok) return false;
            opened.emplace_back(d);
            given.push_back({place, d});
        }
        auto running = Running::open(std::move(*made), std::move(given));
        if (!running) return false;
        const auto unit = running->start({.path = whole + "/none"});
        return unit || unit.error().cause != Cause::unsupported;
    }();
    return known;
}

bool holds_by_place() { return abilities().confines && (!abilities().names || !holds_parts()); }

}  // namespace luban::subos

// luban.subos.core.plan: how an environment is held with the abilities there are, or everything that is
// missing. A function of its two arguments; nothing is opened or started. What is stated as a bound is held
// or the environment is refused: nothing is weakened here, and what is held otherwise than it reads is said.
export module luban.subos.core.plan;

import std;
import luban.subos.core.environment;
import luban.subos.core.abilities;

export namespace luban::subos {

// How the network is cut off.
enum class Cut : std::uint8_t {
    not_cut,
    own_network,    // the program's own, with its loopback and nothing else
    no_network      // none at all, the loopback neither
};

// Who is known to be in a unit, at best.
enum class Belonging : std::uint8_t {
    grouped,   // a program leaves by the ordinary step of a background service: may be incomplete
    kept,      // no ordinary step leaves; a program that sets out to may
    held       // none leaves by any step of its own
};

// Another kernel: two layers, each started in the ordinary way (design 5.8). `outer` is where the program
// that runs the machine runs; `inner` is planned inside the machine, by whoever starts it there.
struct Layers {
    Environment outer;
    Environment inner;
};

struct Plan {
    Environment environment;

    Isolation boundary { Isolation::agreed };    // as strong as can be made here, and no weaker than the environment asks for
    bool      view { false };       // each place is found at its name, however a program opens files
    bool      confine { false };    // nothing but the places is found, and no program outside is reached
    bool      root { false };       // nothing but the places is found, for the root is the program's own; nothing holds it to that
    bool      only_places() const { return confine || root; }
    Cut       network { Cut::not_cut };
    bool      keep { false };       // a kept unit is asked for
    bool      images { false };     // images are started as programs
    Belonging belonging { Belonging::grouped };
    Held      memory_held { Held::no };

    std::optional<Layers> machine;  // for another kernel; nothing above holds then

    std::vector<Problem> notes;     // what is held otherwise than it reads, and what is left to the caller

    // Without `view`, a place is at its name only for a program that takes it from openkal; another finds it
    // where the given directory is. With `confine` it finds nothing beside the places all the same. A start where that moves a
    // place is refused unless the caller sets this.
    bool elsewhere_accepted { false };
};

std::expected<Plan, std::vector<Problem>> plan(const Environment& environment, const Abilities& abilities);

// The parts of written directories that are to be held to less: what is only read there, and what another directory covers.
struct Part {
    std::string at, of;
};
std::vector<Part> parts_of_written(const Environment& environment);

}  // namespace luban::subos

module :private;

import luban.subos.core.path;

namespace luban::subos {

namespace {

constexpr std::string_view kMachine = "ask for a machine: kernel = own_linux, isolation = separate";

struct Planning {
    const Environment& e;
    const Abilities&   a;
    Plan               plan;
    std::vector<Problem> missing {};

    void refuse(std::string where, std::string what, std::string help) {
        missing.push_back({std::move(where), std::move(what), std::move(help)});
    }
    void note(std::string where, std::string what, std::string help = {}) {
        plan.notes.push_back({std::move(where), std::move(what), std::move(help)});
    }

    // Only what is given (design 5.3, `confined` and `system`): held by the kernel wherever it can be, and where it cannot and
    // need not, found under a root of the program's own. The boundary is of files, programs and the network. At which name a
    // directory is found is none of it: a program that does not find one there finds less, not more (`places`).
    void boundary() {
        if (e.finds == Finds::all) return;
        const bool whole = std::ranges::any_of(e.places, [](const Place& p) { return is_root(p.at); });
        const bool can = a.confines && a.holds_off_programs && (a.names || !whole);
        // What need not be held is not, where a system's own directory could not be written but for its parts.
        const bool held = can && (e.isolation != Isolation::agreed || !a.holds_parts || parts_of_written(e).empty() || a.holds_parts());
        if (e.isolation == Isolation::agreed && !held && a.names && a.roots) {
            plan.root = true;
            note("isolation", "is agreed: the program finds what it is given, and nothing holds it to that",
                 std::format("where the system keeps a boundary from ordinary programs, an administrator prepares it once; or {}", kMachine));
            if (!whole)
                refuse("places", "none is at `/`: without a boundary, what is not given is found unless the root is", "give a directory for `/`");
            return;
        }
        plan.confine  = true;
        plan.boundary = Isolation::kernel;
        if (whole && !a.names)
            refuse("places[/]", "nothing here gives a program a root of its own",
                   std::format("where the system keeps this from ordinary programs, an administrator prepares it once; or {}", kMachine));
        if (!a.confines)
            refuse("isolation", "nothing here holds a program to what it is given", std::string{kMachine});
        if (!a.holds_off_programs)
            refuse("isolation", "a program held to its places here could still end the person's other programs",
                   std::string{kMachine});
        if (e.places.empty())
            refuse("places", "none is stated, and a confined program finds nothing else, not even what it needs to run",
                   "give the directories its programs need: the system's, read-only, and the project");
    }

    void places() {
        plan.view = a.names && (plan.confine || plan.root || !e.places.empty());
        if (!e.places.empty() && !a.grants) refuse("places", "no program can be given a directory here", std::string{kMachine});
        for (const auto& p : e.places)
            if (is_root(p.at) && !plan.only_places())
                refuse(std::format("places[{}]", p.at), "the root is covered only where nothing else is found", "state finds = given, or name directories");
        if (plan.view || e.places.empty()) return;
        note("places", "are at their names only for a program that takes them from openkal; another finds them where the "
                       "given directory is",
             std::format("accept it (Plan::elsewhere_accepted), or {}", kMachine));
        if (plan.confine) return;    // a part that is only read is held so, or the start is refused
        for (const auto& p : e.places)
            if (p.write && !p.read_only.empty())
                note(std::format("places[{}].read_only", p.at), "is agreed, and not held for a program that opens files itself");
    }

    void network() {
        if (e.network == Network::all) return;
        if (a.own_network) {
            plan.network = Cut::own_network;
            if (e.network == Network::named)
                note("hosts", "are reached only through a connection that whoever starts the environment gives and answers");
        } else if (e.network == Network::named) {
            refuse("network", "nothing here gives a program a network of its own, so hosts cannot be named",
                   std::format("state network = none, or {}", kMachine));
        } else if (a.no_network) {
            plan.network = Cut::no_network;
            note("network", "is cut altogether: the program has no loopback either");
        } else {
            refuse("network", "nothing here keeps a program off the network",
                   std::format("state network = all, or {}", kMachine));
        }
    }

    void limits() {
        if (e.limits.memory_bytes) {
            plan.memory_held = a.memory;
            if (a.memory == Held::no)
                refuse("limits.memory", "nothing here holds a unit to a number of bytes",
                       "state no limit, or ask for a machine with that much memory");
            if (a.memory == Held::by_watching)
                note("limits.memory", "is held by the supervisor watching: a program may pass it for a moment, and a supervisor that ends holds it no more");
        }
        if (e.limits.processors)
            refuse("limits.processors", "nothing holds a unit to a number of processors",
                   "state none, or ask for a machine, which has as many as it is given");
        if (e.limits.time)
            note("limits.time", "is held by the supervisor while it waits for the program: a supervisor that ends takes it along");
    }

    void unit() {
        if (!a.units) refuse("unit", "no set of programs that end together can be formed here", std::string{kMachine});
        plan.keep      = a.kept_units;
        plan.belonging = a.units_hold || (a.kept_units && plan.confine && a.holds_off_programs) ? Belonging::held
                         : a.kept_units                                                        ? Belonging::kept
                                                                                               : Belonging::grouped;
        if (plan.belonging == Belonging::grouped)
            note("unit", "a program that makes itself a background service leaves the unit: who is in it may be incomplete, "
                         "and ending it may leave such a program running");
    }

    void left_to_the_caller() {
        for (const auto& t : e.tools)
            note(std::format("tools[{}]", t), "is there only as far as whoever starts the environment gives it as a place");
        for (const auto& d : e.devices)
            note(std::format("devices[{}]", d), "is there only if whoever starts the environment gives it, as a connection or a handle");
    }

    std::expected<Plan, std::vector<Problem>> here() {
        boundary();
        places();
        network();
        limits();
        unit();
        left_to_the_caller();
        plan.images = a.images && plan.view;
        if (!missing.empty()) return std::unexpected(std::move(missing));
        return std::move(plan);
    }
};

// The program that runs the machine: confined to what the machine shares, off the network, holding a
// connection to what runs a processor. Where no boundary can be made around it, that is said, and the
// machine's own is the only one.
Plan layered(const Environment& e, const Abilities& a) {
    Environment outer {.name      = e.name + ".machine",
                       .places    = e.places,
                       .devices   = {"processor"},
                       .network   = Network::none,
                       .isolation = Isolation::kernel,
                       .limits    = {.time = e.limits.time},
                       .changes   = e.changes,
                       .life      = e.life};
    Plan out {.environment = e, .boundary = Isolation::separate};
    if (!Planning{outer, a, {.environment = outer}}.here()) {
        outer.finds     = Finds::all;
        outer.isolation = Isolation::agreed;
        if (!a.own_network && !a.no_network) outer.network = Network::all;
        out.notes.push_back({"isolation", "nothing here confines the program that runs the machine: the machine is the only boundary", {}});
    }
    out.machine = Layers{std::move(outer), e};
    return out;
}

}  // namespace

std::expected<Plan, std::vector<Problem>> plan(const Environment& environment, const Abilities& abilities) {
    if (auto wrong = problems(environment); !wrong.empty()) return std::unexpected(std::move(wrong));
    if (environment.kernel != Kernel::outer) return layered(environment, abilities);
    return Planning{environment, abilities, {.environment = environment}}.here();
}

std::vector<Part> parts_of_written(const Environment& environment) {
    std::vector<Part> out;
    for (const auto& whole : environment.places) {
        if (!whole.write) continue;
        for (const auto& name : whole.read_only) out.push_back({std::format("{}/{}", whole.at, name), whole.at});
        for (const auto& part : environment.places)
            if (part.at != whole.at && below(part.at, whole.at)) out.push_back({part.at, whole.at});
    }
    return out;
}

}  // namespace luban::subos

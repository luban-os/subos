// What a program finds, run for real: a place at the name of another directory, what is only read, and a
// program that finds nothing but what it is given. The same probe is run inside and out.
import std;
import luban.subos.core;
import luban.subos.test.support;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace luban::subos;
using namespace support;

namespace {

std::string said(const std::vector<Problem>& problems) {
    std::string out;
    for (const auto& p : problems) out += std::format("\n  {}: {}{}{}", p.where, p.what, p.help.empty() ? "" : " -- ", p.help);
    return out;
}

// A preset and the directories of its places, opened as they are added.
struct Places {
    Environment        environment;
    std::deque<Dir>    dirs;
    std::vector<Given> given;

    explicit Places(std::string_view of) : environment(*preset(of)) {}
    Places& add(const fs::path& directory, const std::string& at, bool write = false) {
        dirs.emplace_back(directory);
        environment.places.push_back({.at = at, .from = "host:" + at, .write = write});
        given.push_back({at, dirs.back().get()});
        return *this;
    }
    Places& add(const fs::path& directory, bool write = false) { return add(directory, directory.string(), write); }
    // What this program is made of, which one started with places loads itself from.
    Places& own() {
        for (const auto& dir : own_directories())
            if (!std::ranges::contains(environment.places, dir.string(), &Place::at)) add(dir);
        return *this;
    }
    // What a program needs to run where nothing else is found.
    Places& system() {
        for (const auto& d : needed()) add(d, d.string());
        return *this;
    }
    Place& last() { return environment.places.back(); }

    std::expected<Running, std::vector<Problem>> open(const Abilities& with = abilities(), bool elsewhere = false) const {
        auto made = plan(environment, with);
        if (!made) return std::unexpected(made.error());
        made->elsewhere_accepted = elsewhere;
        return Running::open(std::move(*made), given);
    }
};

Running opened(std::expected<Running, std::vector<Problem>> running) {
    if (!running) expect(fatal(false)) << said(running.error());
    return std::move(*running);
}
std::vector<std::string> where(const std::expected<Running, std::vector<Problem>>& running) {
    if (running) return {};
    return running.error() | std::views::transform(&Problem::where) | std::ranges::to<std::vector>();
}
using Said = std::vector<std::string>;

// Runs the probe where `work` says.
void run_probe(Running& running, const std::string& work, std::vector<std::string> steps) {
    const auto argv = self("probe", std::move(steps));
    auto unit = running.start({.path = argv.front(), .arguments = argv, .work = work});
    if (!unit) expect(fatal(false)) << unit.error().what;
    const auto end = unit->wait();
    expect(fatal(end.has_value() && end->how == Exit::How::returned && end->status == 0));
}

std::map<std::string, std::string> answers_in(const std::string& report) {
    std::map<std::string, std::string> answers;
    std::istringstream lines{report};
    for (std::string line; std::getline(lines, line);) {
        const auto equals = line.find('=');
        if (equals != line.npos) answers[line.substr(0, equals)] = line.substr(equals + 1);
    }
    return answers;
}

// Runs the probe and says what it reported into the directory `report`.
std::map<std::string, std::string> seen_by(Running& running, const std::string& work, const fs::path& report,
                                           std::vector<std::string> steps) {
    std::error_code e;
    fs::remove(report / "report", e);
    run_probe(running, work, std::move(steps));
    return answers_in(read(report / "report"));
}

// What a file beneath a directory handle holds, or nothing.
std::string held_in(kal_dir d, std::string_view name) {
    kal_file f {};
    if (kal::fs::open_file(d, name.data(), name.size(), kal::fs::open::read, &f) != kal_ok) return {};
    std::string out;
    std::array<char, 256> part {};
    for (kal_intptr n; (n = kal_stream_read(kal::fs::stream_of(f), part.data(), part.size())) > 0;)
        out.append(part.data(), static_cast<std::size_t>(n));
    kal::fs::close(f);
    return out;
}

// A project and a branch of it, and a directory outside both.
struct Project {
    fs::path here, project, branch, outside;
    Project() : here(scratch_dir()), project(here / "project"), branch(here / "branch"), outside(here / "outside") {
        write(project / "seen", "original");
        write(project / "tests" / "t", "a test");
        write(branch / "seen", "branched");
        write(branch / "tests" / "t", "a test");
        write(outside / "secret", "secret");
    }
};

// A system: the root is its own, held as `with` allows.
void a_root_of_its_own(const Abilities& with, Isolation boundary) {
    const Project p;
    const fs::path root = p.here / "root";
    write(root / "seen", "its own root");
    for (const char* own : {"proc", "dev"}) fs::create_directories(root / own);
    for (const auto& dir : needed()) fs::create_directories(root / dir.relative_path());
    Places places{"system"};
    places.add(root, "/", true).system();
    auto running = opened(places.open(with));
    expect(running.plan().boundary == boundary);
    const std::string secret = "read:" + (p.outside / "secret").string();
    auto answers = seen_by(running, "/", root, {"read:/seen", "write:/made", secret});
    expect(eq(answers["read:/seen"], std::string{"its own root"}) && eq(answers["write:/made"], std::string{"yes"}));
    expect(eq(answers[secret], std::string{}));
    expect(fs::exists(root / "made"));

    // A directory over a part of it, and one in that to start in, which the root itself does not have.
    fs::create_directories(root / "work");
    fs::create_directories(p.branch / "deep");
    write(p.branch / "deep" / "there", "in the place");
    Places over{"system"};
    over.add(root, "/", true).add(p.branch, "/work", true).system();
    auto within = opened(over.open(with));
    auto found = seen_by(within, "/work/deep", root, {"read:/work/deep/there", "read:/seen", "write:/work/deep/new"});
    // It says what it found at a name without a directory: an image takes that from the root, a program of the system from where it starts.
    if (found.empty()) found = answers_in(read(p.branch / "deep" / "report"));
    expect(eq(found["read:/work/deep/there"], std::string{"in the place"}) && eq(found["read:/seen"], std::string{"its own root"}));
    expect(eq(found["write:/work/deep/new"], std::string{"yes"}) && fs::exists(p.branch / "deep" / "new") && !fs::exists(root / "work" / "deep"));
}

}  // namespace

UTest Views__ABranchTakesTheNameOfTheProject{"Views.ABranchTakesTheNameOfTheProject", tag{"subos"}, clause{"SUBOS-BRANCH"}, [] {
    const Project p;
    const std::string at = p.project.string(), seen = "read:" + at + "/seen", made = "write:" + at + "/made-by-name";
    Places places{"branch"};
    places.add(p.branch, at, true).own();

    if (abilities().names) {
        auto running = opened(places.open());
        expect(running.elsewhere().empty());
        auto answers = seen_by(running, at, p.branch, {"read:seen", seen, "write:made", made});
        expect(eq(answers["read:seen"], std::string{"branched"}) && eq(answers[seen], std::string{"branched"}));
        expect(fs::exists(p.branch / "made") && fs::exists(p.branch / "made-by-name"));
        expect(!fs::exists(p.project / "made") && !fs::exists(p.project / "made-by-name"));
        expect(eq(read(p.project / "seen"), std::string{"original"}));
        // The rest is as the supervisor finds it, also for a program that takes its directories from openkal, as an
        // image does.
        const std::string outside = "read:" + (p.outside / "secret").string();
        expect(eq(seen_by(running, at, p.branch, {outside})[outside], std::string{"secret"}));
    }

    // Where no name is shown, it works at another path, and only when the caller says it may.
    auto without = abilities();
    without.names = false;
    fs::remove(p.branch / "made");
    const auto refused = places.open(without);
    expect(eq(where(refused), Said{std::format("places[{}]", at)}));
    auto running = opened(places.open(without, true));
    expect(std::ranges::contains(running.elsewhere(), at));
    const std::string outside = "read:" + (p.outside / "secret").string();
    auto answers = seen_by(running, at, p.branch, {"read:seen", "write:made", outside});
    expect(eq(answers["read:seen"], std::string{"branched"}) && eq(answers[outside], std::string{"secret"}));
    expect(fs::exists(p.branch / "made") && !fs::exists(p.project / "made"));
}};

UTest Views__ADirectoryKeptApartIsSeenAtTheProjectsName{"Views.ADirectoryKeptApartIsSeenAtTheProjectsName", tag{"subos"}, clause{"SUBOS-BRANCH"}, [] {
    const Project p;
    fs::create_directories(p.here / "kept");
    const Dir base{p.project}, kept{p.here / "kept"};
    if (!kal::fs::has(kept.get(), kal::fs::apart) || !abilities().names) skip("no directory is kept apart here, or none is shown at a name");
    kal_dir apart {};
    const int e = kal_fs_dir_apart(base.get(), kept.get(), &apart);
    if (e == kal_err_not_supported) skip("these two directories cannot be kept apart");
    expect(fatal(e == kal_ok)) << e;
    const Dir held{apart};
    const std::string at = p.project.string(), seen = "read:" + at + "/seen", made = "write:" + at + "/made",
                      test = "write:" + at + "/tests/t";

    auto environment = *preset("branch");
    environment.places = {{.at = at, .from = "xfs:project", .write = true, .read_only = {"tests"}}};
    Places places{"branch"};
    places.environment = environment;
    places.given = {{at, held.get()}};
    places.own();
    auto running = opened(places.open());
    run_probe(running, at, {seen, made, test});
    auto answers = answers_in(held_in(held.get(), "report"));
    expect(eq(answers[seen], std::string{"original"}) && eq(answers[made], std::string{"yes"}));
    expect(eq(answers[test], std::string{"no"}));
    expect(eq(held_in(held.get(), "made"), std::string{"written\n"}));
    expect(eq(held_in(held.get(), "tests/t"), std::string{"a test"}));
    // The project itself is as it was.
    expect(!fs::exists(p.project / "report") && !fs::exists(p.project / "made"));
}};

UTest Views__WhatIsOnlyReadStaysSoWithinWhatIsWritten{"Views.WhatIsOnlyReadStaysSoWithinWhatIsWritten", tag{"subos"}, clause{"SUBOS-PLACES-AS-STATED"}, [] {
    if (!abilities().names) skip("nothing here puts a directory at a name, so a part of one cannot be covered");
    const Project p;
    write(p.here / "reference" / "r", "reference");
    const std::string at = p.branch.string();
    Places places{"branch"};
    places.add(p.branch, true);
    places.last().read_only = {"tests"};
    places.add(p.here / "reference");
    places.own();
    auto running = opened(places.open());
    const std::string test = "write:" + at + "/tests/new", inside = "write:tests/newer",
                      reference = "write:" + (p.here / "reference").string() + "/new", own = "write:" + at + "/own";
    auto answers = seen_by(running, at, p.branch, {test, inside, reference, own, "read:tests/t"});
    expect(eq(answers[test], std::string{"no"}) && eq(answers[inside], std::string{"no"}));
    expect(eq(answers[reference], std::string{"no"}) && eq(answers[own], std::string{"yes"}));
    expect(eq(answers["read:tests/t"], std::string{"a test"}));
    expect(!fs::exists(p.branch / "tests" / "new") && !fs::exists(p.here / "reference" / "new"));
}};

UTest Views__WhatDoesNotFitTheEnvironmentIsNotOpened{"Views.WhatDoesNotFitTheEnvironmentIsNotOpened", tag{"subos"}, clause{"SUBOS-PLACES-AS-STATED"}, [] {
    const Project p;
    write(p.branch / "secrets" / "key", "key");
    const std::string at = p.branch.string(), here = std::format("places[{}]", at);
    const auto opening = [&](const std::function<void(Places&)>& change) {
        Places places{"branch"};
        places.add(p.branch, true);
        change(places);
        return where(places.open(abilities(), true));
    };
    expect(opening([](Places&) {}).empty());
    expect(eq(opening([](Places& s) { s.last().hidden = {"secrets"}; }), Said{here + ".hidden[secrets]"}));
    expect(opening([](Places& s) { s.last().hidden = {"not-there"}; }).empty());
    expect(opening([](Places& s) { s.last().hidden = {"*.pem", "deep/?ey"}; }).empty()) << "which names these are is the giver's to know";
    expect(eq(opening([](Places& s) { s.last().read_only = {"absent"}; }), Said{here + ".read_only[absent]"}));
    expect(eq(opening([](Places& s) { s.last().read_only = {"seen"}; }), Said{here + ".read_only[seen]"}));
    expect(eq(opening([](Places& s) { s.given.clear(); }), Said{here}));
    expect(eq(opening([](Places& s) { s.environment.places.clear(); }), Said{std::format("given[{}]", at)}));
    expect(eq(opening([](Places& s) { s.given.push_back(s.given.front()); }), Said{std::format("given[{}]", at), std::format("given[{}]", at)}));
    if (kal::fs::has(Dir{p.here}.get(), kal::fs::links)) {
        std::error_code e;
        fs::create_directory_symlink(p.outside, p.branch / "link", e);
        if (!e) expect(eq(opening([](Places& s) { s.last().read_only = {"link"}; }), Said{here + ".read_only[link]"}));
    }
}};

UTest Views__AConfinedProgramFindsOnlyWhatItIsGiven{"Views.AConfinedProgramFindsOnlyWhatItIsGiven", tag{"subos"}, clause{"SUBOS-CONFINED"}, [] {
    Places places{"confined"};
    const Project p;
    places.system().add(p.branch, true);
    const auto can = abilities();
    if (!can.confines || !can.holds_off_programs) {
        expect(!places.open().has_value());
        skip("no program can be held to what it is given here");
    }
    const Listening listening;
    expect(fatal(listening.port() != 0));
    // A program outside, which the confined one is told of.
    Places outside_of{"direct"};
    auto outside = opened(outside_of.open());
    const auto counter = self("count", {(p.here / "counter").string()});
    auto other = outside.start({.path = counter.front(), .arguments = counter});
    expect(fatal(other.has_value()));
    const auto id = other->members().value().programs.at(0).id;

    const std::string at = p.branch.string(), secret = "read:" + (p.outside / "secret").string(),
                      beside = "write:" + (p.outside / "new").string(), system = "write:/usr/subos-probe",
                      connect = "connect:" + std::to_string(listening.port()), reach = "reach:" + std::to_string(id);
    const std::vector<std::string> steps{"read:seen", "write:made", secret, beside, system, connect, "loopback:", reach};

    // Unconfined, the probe does all of it, but writing what is the system's.
    Places direct{"direct"};
    auto free = opened(direct.open());
    auto control = seen_by(free, p.branch.string(), p.branch, steps);
    expect(eq(control[secret], std::string{"secret"}) && eq(control[beside], std::string{"yes"}));
    expect(eq(control[connect], std::string{"yes"}) && eq(control[reach], std::string{"yes"}));
    fs::remove(p.outside / "new");
    fs::remove(p.branch / "made");

    auto running = opened(places.open());
    expect(running.plan().boundary == Isolation::kernel && running.plan().view == can.names);
    auto answers = seen_by(running, at, p.branch, steps);
    expect(eq(answers["read:seen"], std::string{"branched"}) && eq(answers["write:made"], std::string{"yes"}));
    expect(eq(answers[secret], std::string{}) && eq(answers[beside], std::string{"no"}));
    expect(eq(answers[system], std::string{"no"}));
    expect(eq(answers[connect], std::string{"no"}));
    expect(eq(answers["loopback:"], std::string{running.plan().network == Cut::own_network ? "yes" : "no"}));
    expect(eq(answers[reach], std::string{"no"}));
    expect(fs::exists(p.branch / "made") && !fs::exists(p.outside / "new"));

    // A program, or a directory to start in, that is not in the environment is not started.
    const auto program = running.start({.path = (p.outside / "secret").string()});
    expect(!program.has_value() && program.error().cause == Cause::refused);
    const auto argv = self("exit", {"0"});
    const auto elsewhere = running.start({.path = argv.front(), .arguments = argv, .work = p.outside.string()});
    expect(!elsewhere.has_value() && elsewhere.error().cause == Cause::refused);
    write(p.here / "counter.end", "end");
}};

// A part that is only read, in a place that is written: held as well, or the start is refused.
UTest Views__APartThatIsOnlyReadIsHeldOrRefused{"Views.APartThatIsOnlyReadIsHeldOrRefused", tag{"subos"}, clause{"SUBOS-CONFINED"}, [] {
    const auto can = abilities();
    if (!can.confines || !can.holds_off_programs) skip("no program can be held to what it is given here");
    const Project p;
    Places places{"confined"};
    places.system().add(p.branch, true).last().read_only = {"tests"};
    auto running = opened(places.open());
    const auto argv = self("probe", {"write:made", "write:tests/new", "write:tests/t", "read:tests/t"});
    auto unit = running.start({.path = argv.front(), .arguments = argv, .work = p.branch.string()});
    // Whoever makes an environment can know before.
    expect(eq(unit.has_value(), holds_parts()));
    if (!unit) {
        expect(unit.error().what.contains("tests")) << unit.error().what;
        return;
    }
    expect(unit->wait().has_value());
    auto answers = answers_in(read(p.branch / "report"));
    expect(eq(answers["write:made"], std::string{"yes"}) && eq(answers["read:tests/t"], std::string{"a test"}));
    expect(eq(answers["write:tests/new"], std::string{"no"}) && eq(answers["write:tests/t"], std::string{"no"}));
    expect(eq(read(p.branch / "tests" / "t"), std::string{"a test"}));
}};

UTest Views__ASystemOfItsOwnHasItsOwnRoot{"Views.ASystemOfItsOwnHasItsOwnRoot", tag{"subos"}, clause{"SUBOS-SYSTEM-ROOT"}, [] {
    const auto can = abilities();
    if (!can.names || !can.confines || !can.holds_off_programs) skip("no program is held to a root of its own here");
    a_root_of_its_own(can, Isolation::kernel);
}};

// Where nothing can hold a program to what it is given, it finds the same: what it is given and nothing else.
UTest Views__ARootOfItsOwnNeedsNoBoundary{"Views.ARootOfItsOwnNeedsNoBoundary", tag{"subos"}, clause{"SUBOS-SYSTEM-ROOT"}, [] {
    auto can = abilities();
    if (!can.names || !can.roots) skip("nothing here gives a program a root of its own without a boundary");
    can.confines = can.holds_off_programs = false;
    a_root_of_its_own(can, Isolation::agreed);
}};

UTest Views__WithoutANetworkThereIsNone{"Views.WithoutANetworkThereIsNone", tag{"subos"}, clause{"SUBOS-NETWORK"}, [] {
    Places places{"direct"};
    places.environment.network = Network::none;
    const auto can = abilities();
    if (!can.own_network && !can.no_network) {
        expect(!places.open().has_value());
        skip("nothing here keeps a program off the network");
    }
    const Project p;
    const Listening listening;
    expect(fatal(listening.port() != 0));
    const std::string connect = "connect:" + std::to_string(listening.port());
    auto running = opened(places.open());
    // A container of Windows is cut off, and holds its programs to their places as well: one that is to have the rest is refused.
    const auto argv = self("exit", {"0"});
    if (const auto first = running.start({.path = argv.front(), .arguments = argv, .work = p.branch.string()}); !first) {
        expect(first.error().cause == Cause::unsupported && first.error().what.contains("only of a program that is given nothing but its places")) << first.error().what;
        return;
    }
    auto answers = seen_by(running, p.branch.string(), p.branch, {connect, "loopback:"});
    expect(eq(answers[connect], std::string{"no"}));
    expect(eq(answers["loopback:"], std::string{can.own_network ? "yes" : "no"}));
}};

UTest Views__AnImageIsStartedAsAProgramIs{"Views.AnImageIsStartedAsAProgramIs", tag{"subos"}, clause{"SUBOS-IMAGES"}, [] {
    const auto argv = self("exit", {"7"});
    if (!abilities().images || argv.size() == mcpplibs::mtest::self_command().size() || !fs::exists("/bin/sh")) skip("nothing here starts images as programs");
    if (mcpplibs::mtest::self_command().size() < 2) skip("this test program is not an image");
    const Project p;
    // A shell, which knows nothing of images, starts this one.
    Places places{"branch"};
    places.add(p.branch, true).own();
    auto running = opened(places.open());
    std::string command = "exec";
    for (std::size_t i = 1; i < argv.size(); ++i) command += " '" + argv[i] + "'";
    auto unit = running.start({.path = "/bin/sh", .arguments = {"sh", "-c", command}});
    expect(fatal(unit.has_value())) << (unit ? "" : unit.error().what);
    const auto end = unit->wait();
    expect(fatal(end.has_value()));
    expect(eq(end->status, 7)) << end->status;
}};

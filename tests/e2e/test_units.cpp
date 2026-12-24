// A unit of programs, run for real: what its holder can do with it, and what ends it. Every case starts
// this program again through luban.subos.core, directly, and judges what happens.
import std;
import luban.subos.core;
import luban.subos.test.support;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace luban::subos;
using namespace support;

namespace {

template <class T>
T must(std::expected<T, Failure> result, std::source_location at = std::source_location::current()) {
    if (!result) expect(fatal(false)) << std::format("{}:{}: {}", at.file_name(), at.line(), result.error().what);
    return std::move(*result);
}
void must(std::expected<void, Failure> result, std::source_location at = std::source_location::current()) {
    if (!result) expect(fatal(false)) << std::format("{}:{}: {}", at.file_name(), at.line(), result.error().what);
}

Program program(std::vector<std::string> argv) { return {.path = argv.front(), .arguments = std::move(argv)}; }
Program again(std::string_view name, std::vector<std::string> args = {}) { return program(self(name, std::move(args))); }

// The preset `direct`, with limits.
Running direct(Limits limits = {}) {
    auto e = *preset("direct");
    e.limits = limits;
    auto made = plan(e, abilities());
    expect(fatal(made.has_value()));
    auto running = Running::open(std::move(*made), {});
    expect(fatal(running.has_value()));
    return std::move(*running);
}

void end_counter(const fs::path& counter) { write(counter.string() + ".end", "end"); }
bool counts(const fs::path& counter, std::uintmax_t at_least = 3) {
    return eventually([&] { return size_of(counter) >= at_least; });
}
// Whether it still counts after `from` was read.
bool goes_on(const fs::path& counter) {
    const auto from = size_of(counter);
    return eventually([&] { return size_of(counter) > from; }, seconds{5});
}
// Whether nothing is added for a while: many times the step of a counter.
bool stays(const fs::path& counter) {
    const auto from = size_of(counter);
    return !eventually([&] { return size_of(counter) != from; }, milliseconds{250});
}

std::size_t listed(const Unit& unit) { return must(unit.members()).programs.size(); }

// Starts a counter in a unit of its own, says where it is found and ends without ending it. Where a kept
// unit can be sent, it goes to whoever is at the other end of the supervisor's input.
const child kSupervisor{"supervisor", [](std::vector<std::string> a) {
    auto running = direct();
    auto unit = running.start(again("count", {a.at(0)}));
    if (!unit) return 1;
    const auto reference = unit->reference();
    write(a.at(1), reference ? *reference : "none");
    if (a.at(2) == "send") {
        kal_conn conn {};
        char byte = 'u';
        kal_handle carried {kal::kind::job, unit->job().h};
        kal_message m {sizeof(kal_message), &byte, 1, &carried, 1};
        kal_uintptr sent = 0;
        if (kal_conn_adopt(kal_stdin(), (kal::conn::messages | kal::conn::messages_with_handles).bits, &conn) != kal_ok) return 2;
        if (kal_conn_send(conn, &m, &sent) != kal_ok) return 4;
    }
    return 0;
}};

}  // namespace

UTest Unit__AProgramIsStartedAsItIsDescribed{"Unit.AProgramIsStartedAsItIsDescribed", tag{"subos"}, clause{"SUBOS-START"}, [] {
    auto running = direct();
    auto five = must(running.start(again("exit", {"5"})));
    const auto end = must(five.wait());
    expect(end.how == Exit::How::returned && end.status == 5) << end.status;
    // Asked again, the same answer.
    expect(eq(must(five.wait()).status, 5));

    const auto here = scratch_dir();
    auto told = again("tell", {"one two", "three"});
    told.variables = {"SUBOS_A=given"};
    told.work = here.string();
    auto unit = must(running.start(told));
    expect(eq(must(unit.wait()).status, 0));
    expect(eq(read(here / "told"), std::string{"one two\nthree\ngiven\nno HOME\n"}));
}};

UTest Unit__ARefusedStartStartsNothing{"Unit.ARefusedStartStartsNothing", tag{"subos"}, clause{"SUBOS-START-REFUSED"}, [] {
    auto running = direct();
    const auto here = scratch_dir();
    const auto missing = running.start(program({(here / "not-there").string()}));
    expect(fatal(!missing.has_value()));
    expect(missing.error().cause == Cause::not_found) << missing.error().what;

    write(here / "text", "no program\n");
    const auto text = running.start(program({(here / "text").string()}));
    expect(fatal(!text.has_value()));
    expect(text.error().cause == Cause::not_program || text.error().cause == Cause::permission) << text.error().what;

    auto nowhere = again("count", {(here / "counter").string()});
    nowhere.work = (here / "not-a-directory").string();
    const auto refused = running.start(nowhere);
    expect(fatal(!refused.has_value()));
    expect(refused.error().cause == Cause::not_found) << refused.error().what;
    expect(!eventually([&] { return fs::exists(here / "counter"); }, milliseconds{200}));
}};

UTest Unit__PauseStopsEveryProgramAndResumeLetsThemRun{"Unit.PauseStopsEveryProgramAndResumeLetsThemRun", tag{"subos"}, clause{"SUBOS-UNIT-PAUSE"}, [] {
    if (!abilities().pauses) skip("nothing here pauses a unit");
    auto running = direct();
    const auto here = scratch_dir();
    // Two programs, one started by the other.
    auto unit = must(running.start(again("family", {(here / "counter").string()})));
    expect(fatal(counts(here / "counter")));
    must(unit.pause());
    expect(stays(here / "counter"));
    must(unit.pause());
    expect(stays(here / "counter"));
    must(unit.resume());
    expect(goes_on(here / "counter"));
    must(unit.resume());
    end_counter(here / "counter");
    expect(eq(must(unit.wait()).status, 0));
    // A unit whose programs have ended is paused and let run as nothing, or says it cannot be.
    const auto after = unit.pause();
    expect(after.has_value() || after.error().cause != Cause::unsupported);
    static_cast<void>(unit.resume());
}};

UTest Unit__APausedUnitIsEndedWithoutBeingResumed{"Unit.APausedUnitIsEndedWithoutBeingResumed", tag{"subos"}, clause{"SUBOS-UNIT-STOP"}, [] {
    if (!abilities().pauses) skip("nothing here pauses a unit");
    auto running = direct();
    const auto here = scratch_dir();
    auto unit = must(running.start(again("family", {(here / "counter").string()})));
    expect(fatal(counts(here / "counter")));
    must(unit.pause());
    must(unit.stop());
    expect(must(unit.wait()).how == Exit::How::terminated);
    expect(stays(here / "counter"));
    // Nothing is left to end, and asking again is not an error.
    must(unit.stop());
    must(unit.ask_stop());
}};

UTest Unit__AProgramAskedToEndEndsAsItWill{"Unit.AProgramAskedToEndEndsAsItWill", tag{"subos"}, clause{"SUBOS-UNIT-STOP"}, [] {
    if (!abilities().asks_to_end || !kal::process::has(kal::process::stop_requested)) skip("nothing here asks a program to end");
    auto running = direct();
    const auto here = scratch_dir();

    auto obeys = must(running.start(again("obey", {(here / "obeys").string()})));
    expect(fatal(eventually([&] { return fs::exists(here / "obeys"); })));
    expect(!must(obeys.wait(milliseconds{20})).has_value());
    must(obeys.ask_stop());
    const auto ended = must(obeys.wait());
    expect(ended.how == Exit::How::returned && ended.status == 7) << ended.status;

    auto ignores = must(running.start(again("ignore", {(here / "ignores").string()})));
    expect(fatal(eventually([&] { return fs::exists(here / "ignores"); })));
    must(ignores.ask_stop());
    expect(!must(ignores.wait(milliseconds{200})).has_value());
    must(ignores.stop());
    expect(must(ignores.wait()).how == Exit::How::terminated);

    // A paused program learns of the request when it runs again.
    if (!abilities().pauses) return;
    auto paused = must(running.start(again("obey", {(here / "paused").string()})));
    expect(fatal(eventually([&] { return fs::exists(here / "paused"); })));
    must(paused.pause());
    must(paused.ask_stop());
    expect(!must(paused.wait(milliseconds{100})).has_value());
    must(paused.resume());
    expect(eq(must(paused.wait()).status, 7));
}};

UTest Unit__OneWaitsWhileOthersActOnIt{"Unit.OneWaitsWhileOthersActOnIt", tag{"subos"}, clause{"SUBOS-UNIT-STOP"}, [] {
    auto running = direct();
    const auto here = scratch_dir();
    for (int round = 0; round < 8; ++round) {
        const auto counter = here / std::format("counter{}", round);
        auto unit = must(running.start(again("count", {counter.string()})));
        std::optional<Exit> ended;
        std::thread waits {[&] { ended = must(unit.wait()); }};
        expect(fatal(counts(counter)));
        std::vector<std::thread> others;
        for (int i = 0; i < 3; ++i)
            others.emplace_back([&unit] {
                for (int k = 0; k < 20; ++k) {
                    static_cast<void>(unit.members());
                    static_cast<void>(unit.empty());
                    static_cast<void>(unit.ask_stop());    // this program takes no requests, or it ends by one
                }
            });
        must(unit.stop());
        for (auto& t : others) t.join();
        waits.join();
        expect(fatal(ended.has_value()));
        expect(ended->how == Exit::How::terminated);
        must(unit.stop());    // of one that has ended: nothing is left to do
    }
}};

// Its supervisor waits, and so does whoever ends all that runs: each is told how it ended, and its handle is released once.
UTest Unit__SeveralMayWaitForIt{"Unit.SeveralMayWaitForIt", tag{"subos"}, clause{"SUBOS-UNIT-STOP"}, [] {
    auto running = direct();
    for (int round = 0; round < 20; ++round) {
        const auto start = again("exit", {"3"});
        auto       unit  = must(running.start(start));
        std::vector<std::future<int>> waits;
        for (int i = 0; i < 4; ++i)
            waits.push_back(std::async(std::launch::async, [unit]() mutable {
                const auto exit = unit.wait();
                return exit ? exit->status : -1;
            }));
        for (auto& one : waits) expect(eq(one.get(), 3)) << round;
        expect(unit.empty());
    }
}};

UTest Unit__MembersAndUsageAreThoseOfTheUnit{"Unit.MembersAndUsageAreThoseOfTheUnit", tag{"subos"}, clause{"SUBOS-UNIT-MEMBERS"}, [] {
    auto running = direct();
    const auto here = scratch_dir();
    auto unit = must(running.start(again("family", {(here / "counter").string()})));
    // Another unit is not counted with this one.
    auto other = must(running.start(again("count", {(here / "other").string()})));
    expect(fatal(counts(here / "counter") && counts(here / "other")));

    const auto members = must(unit.members());
    if (members.listed) {
        expect(eq(members.programs.size(), 2uz));
        for (const auto& m : members.programs) expect(m.id != 0 && (!m.name || !m.name->empty()));
    } else {
        expect(eq(members.programs.size(), 1uz));
    }
    if (abilities().measures) {
        const auto usage = must(unit.usage());
        expect(eq(usage.programs, 2u) && gt(usage.memory_bytes, std::uint64_t{0}));
        expect(eq(usage.processor.has_value(), abilities().processor_time));
    }
    end_counter(here / "counter");
    expect(eq(must(unit.wait()).status, 0));
    if (members.listed) expect(eventually([&] { return unit.empty(); }) && listed(unit) == 0);
    expect(!other.empty());
    if (abilities().measures) expect(eq(must(unit.usage()).programs, 0u));
    must(other.stop());
}};

UTest Unit__WhatMadeItselfABackgroundServiceIsTheUnitsWhereItKeeps{"Unit.WhatMadeItselfABackgroundServiceIsTheUnitsWhereItKeeps", tag{"subos"}, clause{"SUBOS-UNIT-KEPT"}, [] {
    auto running = direct();
    const auto here = scratch_dir();
    auto unit = must(running.start(again("detach", {(here / "counter").string()})));
    expect(eq(must(unit.wait()).status, 0));
    // The program that was started has ended, and what it started goes on.
    expect(fatal(counts(here / "counter")));
    if (unit.belonging() != Belonging::grouped) {
        if (must(unit.members()).listed) expect(eq(listed(unit), 1uz));
        must(unit.stop());
        expect(eventually([&] { return stays(here / "counter"); }));
    } else {
        // Said by the plan and by the unit; the program ends here by the file it watches.
        expect(!abilities().kept_units || must(unit.members()).belonging == Belonging::grouped);
        must(unit.stop());
    }
    end_counter(here / "counter");
    expect(eventually([&] { return stays(here / "counter"); }));
}};

UTest Unit__AReferenceSaysWhetherTheUnitHasAProgram{"Unit.AReferenceSaysWhetherTheUnitHasAProgram", tag{"subos"}, clause{"SUBOS-UNIT-REFERENCE"}, [] {
    auto running = direct();
    const auto here = scratch_dir();
    auto unit = must(running.start(again("count", {(here / "counter").string()})));
    expect(fatal(counts(here / "counter")));
    const auto reference = unit.reference();
    if (!reference) {
        expect(reference.error().cause == Cause::unsupported) << reference.error().what;
        must(unit.stop());
        skip("no reference of a unit can be made here");
    }
    expect(must(observe(*reference)) == Seen::occupied);
    must(unit.stop());
    static_cast<void>(must(unit.wait()));
    expect(eventually([&] { return must(observe(*reference)) == Seen::empty; }));
    const auto nonsense = observe("not a reference");
    expect(!nonsense.has_value() || *nonsense == Seen::unobservable || *nonsense == Seen::unknown);
}};

UTest Unit__AGuardThatEndsFirstLeavesTheUnitRunning{"Unit.AGuardThatEndsFirstLeavesTheUnitRunning", tag{"subos"}, clause{"SUBOS-UNIT-GUARD"}, [] {
    const auto here = scratch_dir();
    const bool send = abilities().transfers;
    kal_conn mine {}, theirs {};
    Streams streams {};
    if (send) {
        expect(fatal(kal_conn_pair((kal::conn::messages | kal::conn::messages_with_handles).bits, &mine, &theirs) == kal_ok));
        streams.in = kal::stream_of(kal_handle{kal::kind::conn, theirs.h});
    }
    auto running = direct();
    auto supervisor = must(running.start(again("supervisor", {(here / "counter").string(), (here / "reference").string(), send ? "send" : "keep"}), streams));
    if (send) kal::close(kal_handle{kal::kind::conn, theirs.h});
    const auto ended = must(supervisor.wait());
    expect(fatal(ended.how == Exit::How::returned && ended.status == 0)) << ended.status;
    // The supervisor is gone; what it held goes on.
    expect(fatal(counts(here / "counter")));
    expect(goes_on(here / "counter"));
    // A reference to it says so, or that it cannot be told any more where the name of a unit goes with its
    // last holder. That the unit is empty it does not say.
    const std::string reference = read(here / "reference");
    if (reference != "none") {
        const auto seen = must(observe(reference));
        expect(seen == Seen::occupied || seen == Seen::unobservable) << static_cast<int>(seen);
    }

    if (send) {
        char byte = 0;
        kal_handle carried {};
        kal_message m {sizeof(kal_message), &byte, 1, &carried, 1};
        const int e = kal_conn_recv(mine, &m);
        kal::close(kal_handle{kal::kind::conn, mine.h});
        if (e == kal_ok && carried.kind == kal::kind::job) {
            auto received = Unit::received(kal_job{carried.h});
            if (reference != "none") expect(must(observe(reference)) == Seen::occupied);    // it has a holder
            expect(ge(listed(received), 1uz));
            expect(!received.wait().has_value());
            must(received.pause());
            expect(stays(here / "counter"));
            must(received.stop());
            expect(stays(here / "counter"));
        } else {
            // A unit that could not be kept is not sent, and the supervisor said so by its status.
            expect(e != kal_ok) << e;
        }
    }
    end_counter(here / "counter");
    expect(eventually([&] { return stays(here / "counter"); }));
}};

UTest Unit__TheGuardEndsAUnitWhoseTimeHasPassed{"Unit.TheGuardEndsAUnitWhoseTimeHasPassed", tag{"subos"}, clause{"SUBOS-UNIT-LIMITS"}, [] {
    auto running = direct({.time = seconds{1}});
    const auto here = scratch_dir();
    const auto begun = std::chrono::steady_clock::now();
    auto unit = must(running.start(again("family", {(here / "counter").string()})));
    expect(!must(unit.wait(milliseconds{50})).has_value());
    const auto ended = must(unit.wait());
    const auto took = std::chrono::steady_clock::now() - begun;
    expect(ended.how == Exit::How::time);
    expect(took >= milliseconds{900} && took < seconds{15});
    expect(stays(here / "counter"));
    // Within its time, a program ends as it does, however late it is waited for; and what its holder ended
    // was not ended by the time.
    auto quick = must(running.start(again("exit", {"0"})));
    auto held = must(running.start(again("count", {(here / "held").string()})));
    expect(fatal(counts(here / "held")));
    must(held.stop());
    std::this_thread::sleep_for(milliseconds{1100});
    expect(must(quick.wait()).how == Exit::How::returned);
    expect(must(held.wait()).how == Exit::How::terminated);
}};

UTest Unit__AUnitPastItsMemoryIsEnded{"Unit.AUnitPastItsMemoryIsEnded", tag{"subos"}, clause{"SUBOS-UNIT-LIMITS"}, [] {
    if (abilities().memory == Held::no) skip("nothing here holds a unit to a number of bytes");
    auto running = direct({.memory_bytes = 64u << 20});
    auto big = must(running.start(again("hold", {"512"})));
    const auto ended = must(big.wait());
    expect(ended.how == Exit::How::memory) << ended.status;
}};

UTest Unit__ClosingEndsEverythingStartedThere{"Unit.ClosingEndsEverythingStartedThere", tag{"subos"}, clause{"SUBOS-UNIT-STOP"}, [] {
    auto running = direct();
    const auto here = scratch_dir();
    auto one = must(running.start(again("family", {(here / "one").string()})));
    auto two = must(running.start(again("count", {(here / "two").string()})));
    expect(fatal(counts(here / "one") && counts(here / "two")));
    if (abilities().pauses) must(two.pause());
    running.close();
    expect(must(one.wait()).how == Exit::How::terminated && must(two.wait()).how == Exit::How::terminated);
    expect(stays(here / "one") && stays(here / "two"));
    const auto after = running.start(again("exit", {"0"}));
    expect(!after.has_value() && after.error().cause == Cause::refused);
}};

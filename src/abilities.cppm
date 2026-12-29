// luban.subos.core.abilities: what can be done here. Every answer is one of openkal's claims about the
// implementation under this program; no system is named and nothing is tried.
export module luban.subos.core.abilities;

import std;

export namespace luban::subos {

// How a limit on a unit's memory is held.
enum class Held : std::uint8_t {
    no,
    by_watching,    // observed and ended: a program may pass it for a moment
    by_the_system   // cannot be passed
};

struct Abilities {
    // A unit: a set of programs started together, and ended together.
    bool units { false };
    bool asks_to_end { false };      // a program that takes requests over is asked, and ends as it will
    bool kept_units { false };       // no ordinary step of a program takes it out of its unit
    bool units_hold { false };       // no step of its own at all does
    bool lists_members { false };
    bool pauses { false };
    bool measures { false };         // how many programs and how much memory
    bool processor_time { false };
    Held memory { Held::no };
    bool observes { false };         // a reference of a unit, to find it again
    bool transfers { false };        // a kept unit can be sent to another program

    // What a start can show the started program.
    bool grants { false };           // directories, by handle
    bool names { false };            // ... found at their names by any means
    bool roots { false };            // ... under a root of the program's own, though nothing holds it to that
    bool confines { false };         // ... and nothing else of the file system
    bool holds_off_programs { false };  // and, with both, no program outside
    bool own_network { false };      // a network that holds its loopback and nothing else
    bool no_network { false };       // no network at all
    bool images { false };           // images are started as programs are
    bool foreground { false };       // the unit can be given the terminal
};

Abilities abilities();

}  // namespace luban::subos

module :private;

import openkal.process;
import openkal.conn;

namespace luban::subos {

Abilities abilities() {
    namespace process = kal::process;
    const auto claimed = process::properties();
    const auto has = [&](process::props one) { return claimed.has(one); };
    return {
        .units              = has(process::job),
        .asks_to_end        = has(process::terminate_asks),
        .kept_units         = has(process::keep_unit),
        .units_hold         = has(process::unit_held),
        .lists_members      = has(process::job_members),
        .pauses             = has(process::job_pause),
        .measures           = has(process::job_usage),
        .processor_time     = has(process::job_cpu),
        .memory             = has(process::job_limit_hard)         ? Held::by_the_system
                              : has(process::job_limit_supervised) ? Held::by_watching
                                                                   : Held::no,
        .observes           = has(process::job_observe),
        .transfers          = has(process::keep_unit) && kal::conn::has(kal::conn::jobs),
        .grants             = has(process::grant_dir),
        .names              = has(process::grant_names),
        .roots              = has(process::grant_root),
        .confines           = has(process::confine),
        .holds_off_programs = has(process::confine_programs),
        .own_network        = has(process::own_network),
        .no_network         = has(process::no_network),
        .images             = has(process::starts_images),
        .foreground         = has(process::foreground),
    };
}

}  // namespace luban::subos

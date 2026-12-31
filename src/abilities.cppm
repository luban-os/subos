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

    bool (*holds_parts)() { nullptr };    // `subos::holds_parts`, asked where it matters; null: yes
};

Abilities abilities();

// Whether a directory that a confined program writes can have a part it is held off, or only reads. A system that holds a directory
// with all beneath it (openkal-linux, where there is no namespace) refuses the start. The first call asks it, by one of nothing.
bool holds_parts();
// Whether a confined program is held by where a file lies, and not by what it is shown. A directory that is handed to it once it
// runs is of no use to it then; a file that is open is.
bool holds_by_place();

}  // namespace luban::subos

module :private;

import openkal.process;
import openkal.conn;
import openkal.fs;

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
        .holds_parts        = &holds_parts,
    };
}

bool holds_parts() {
    static const bool known = [] {
        namespace process = kal::process;
        namespace fs      = std::filesystem;
        if (!process::has(process::confine) || !process::has(process::grant_dir)) return false;
        std::error_code none;
        const auto random = std::random_device{}() * 0x100000001ull ^ static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto at     = fs::canonical(fs::temp_directory_path(none), none) / std::format("luban-parts-{:x}", random);
        struct Gone {
            const fs::path& at;
            ~Gone() { std::error_code left; fs::remove_all(at, left); }
        } gone {at};
        for (const auto* name : {"part", "over"}) fs::create_directories(at / name, none);
        for (const auto* name : {"part/one", "none"}) std::ofstream{at / name} << "no program\n";
        std::string whole = at.string();
        std::ranges::replace(whole, '\\', '/');
        const auto part = whole + "/part";
        kal_dir    written {}, over {};
        const auto base = kal::fs::locate(whole.data(), whole.size());
        if (base.base.h == 0 || kal_fs_open_dir(base.base, whole.data() + base.rest, whole.size() - base.rest, &written) != kal_ok) return false;
        int e = kal_fs_open_dir(written, "over", 4, &over);
        if (e == kal_ok) {
            const kal_preopen grants[] {{written, whole.data(), whole.size()}, {over, part.data(), part.size()}};
            const char*       word    = "none";
            const kal_uintptr length  = 4;
            kal_spawn how {};
            how.base = how.work = written;
            how.grants          = grants;
            how.grant_count     = std::size(grants);
            how.flags           = (process::has(process::grant_names) ? process::confine_flag | process::grant_names_flag : process::confine_flag).bits;
            kal_process never {};
            e = kal_process_spawn(&how, word, length, &word, &length, 1, nullptr, nullptr, 0, nullptr, &never);
            if (e == kal_ok) kal::process::close(never);
            kal::fs::close(over);
        }
        kal::fs::close(written);
        return e != kal_err_not_supported;
    }();
    return known;
}

bool holds_by_place() {
    // KAL_CONN_PROP_DIRS_CONFINED (openkal 0.27.8), by its number: this module is built over an older one as well, whose systems with a
    // boundary by names use such a directory and claim nothing.
    constexpr kal::conn::props kUses {kal_uintptr{1} << 5};
    if (kal::conn::has(kUses)) return false;
    return kal::process::has(kal::process::confine) && (!kal::process::has(kal::process::grant_names) || !holds_parts());
}

}  // namespace luban::subos

// luban.subos.core.unit: a set of programs that end together, and what its holder does with it. The holder
// is not in the unit, so that pausing or ending the unit leaves it running.
export module luban.subos.core.unit;

import std;
export import openkal.process;
import luban.subos.core.abilities;
import luban.subos.core.plan;

export namespace luban::subos {

enum class Cause : std::uint8_t {
    refused,        // what is asked does not go with the environment: nothing was done
    unsupported,    // nothing here does it
    not_found,
    not_program,
    permission,
    invalid,
    failed
};

struct Failure {
    Cause       cause;
    std::string what;    // for a person
};

// How a program ended.
struct Exit {
    enum class How : std::uint8_t {
        returned,      // it ended itself, with `status`
        terminated,    // something ended it
        memory,        // its unit passed the memory limit
        time           // its unit passed the time limit, and the supervisor ended it
    };
    How how;
    int status;        // of one that returned, its own; of another, the environment's number for what ended it
                       // (a signal's), 0 where it has none
};

struct Member {
    std::uint64_t              id;      // what the environment calls it; may be given again once it has ended
    std::optional<std::string> name;    // for a person; absent where the environment keeps none
};

struct Members {
    std::vector<Member> programs;
    Belonging           belonging;    // `grouped`: there may be more than these
    bool                listed;       // false: nothing lists a unit here, and this is the program started, at most
};

struct Usage {
    std::uint32_t                           programs { 0 };
    std::uint64_t                           memory_bytes { 0 };
    std::optional<std::chrono::nanoseconds> processor;   // absent where it is not counted, or the unit has ended
};

// What a reference says of its unit (openkal clause 7.18).
enum class Seen : std::uint8_t {
    occupied,
    empty,
    unknown,        // may be answered later
    unobservable    // never will be, from here
};

// A unit's reference: a value to keep, and to ask with later, by this program or another. It only observes.
using Reference = std::string;
std::expected<Seen, Failure> observe(std::string_view reference);

// A copy of a Unit is the same unit. Releasing the last one ends nothing. While one thread waits for the
// program, others may do everything else.
class Unit {
public:
    // What a start gives its unit (Running::start).
    struct Start {
        kal_job                                 job;
        std::optional<kal_process>              first;       // the program started, the caller's to wait for
        Belonging                               belonging;
        std::optional<std::chrono::nanoseconds> time;        // from now
        std::optional<kal_stream>               terminal;    // whose foreground the unit was given
    };
    explicit Unit(Start start);

    // A unit that another program guarded and sent here in a message (`job`). Everything but waiting for a
    // program is the holder's. Only a kept unit is sent.
    static Unit received(kal_job job);

    // Waits for the program that was started to end; what it started may still be in the unit. Where the
    // environment states a time, this is what holds it: the unit is ended when it has passed. Several may wait at once.
    std::expected<Exit, Failure> wait();
    // The same, for at most `up_to`; nothing when it still runs.
    std::expected<std::optional<Exit>, Failure> wait(std::chrono::nanoseconds up_to);

    std::expected<void, Failure> pause();       // when it returns, no program of the unit runs
    std::expected<void, Failure> resume();
    // Asks the program that was started to end. What it started is its to pass this on to. A paused program
    // learns of it when it is resumed.
    std::expected<void, Failure> ask_stop();
    // Ends every program of the unit, paused or not.
    std::expected<void, Failure> stop();
    // Another limit from now on. One below what the unit uses ends it, where the system holds it.
    std::expected<void, Failure> limit_memory(std::uint64_t bytes);

    bool                              empty() const;       // no program is in it; false where that cannot be told
    std::expected<Members, Failure>   members() const;
    std::expected<Usage, Failure>     usage() const;
    std::expected<Reference, Failure> reference() const;   // taken while the unit has a program
    kal_job                           job() const;         // to send to another program (KAL_KIND_JOB)
    Belonging                         belonging() const;

private:
    struct State;
    std::shared_ptr<State> state_;
};

namespace detail {
// `doing` what answered `error`, as a failure.
Failure failure(int error, std::string_view doing);
}

}  // namespace luban::subos

module :private;

import openkal.fs;
import openkal.time;
import openkal.timeout;

// Of openkal 0.27.4. An image that names one other than weakly is refused by a runner of before it, whatever the program
// does there. Named so, it starts there and finds nothing at the name: what uses one asks first.
extern "C" {
[[gnu::weak]] kal_intptr kal_process_name(kal_process, char*, kal_uintptr);
[[gnu::weak]] int kal_process_job_members(kal_job, kal_u64*, kal_uintptr, kal_uintptr*);
[[gnu::weak]] int kal_process_job_pause(kal_job);
[[gnu::weak]] int kal_process_job_resume(kal_job);
[[gnu::weak]] int kal_process_job_reference(kal_job, char*, kal_uintptr, kal_uintptr*);
}

namespace luban::subos {

namespace detail {

Failure failure(int error, std::string_view doing) {
    struct Named { int error; Cause cause; std::string_view text; };
    static constexpr Named named[] = {
        {kal_err_invalid, Cause::invalid, "it was asked in a way that is not allowed"},
        {kal_err_again, Cause::failed, "it could not be done now"},
        {kal_err_io, Cause::failed, "the environment reported a failure"},
        {kal_err_no_memory, Cause::failed, "there is no memory left"},
        {kal_err_no_space, Cause::failed, "there is no room left, or what was given is too large"},
        {kal_err_permission, Cause::permission, "it is not permitted"},
        {kal_err_not_supported, Cause::unsupported, "it cannot be done here"},
        {kal_err_closed, Cause::failed, "the other end is closed"},
        {kal_err_not_found, Cause::not_found, "something that was named is not there"},
        {kal_err_not_program, Cause::not_program, "it is not a program this environment can start"},
        {kal_err_is_directory, Cause::not_program, "it is a directory"},
        {kal_err_not_directory, Cause::not_found, "something named as a directory is not one"},
    };
    const auto it = std::ranges::find(named, error, &Named::error);
    if (it == std::end(named)) return {Cause::failed, std::format("{}: error {}", doing, error)};
    return {it->cause, std::format("{}: {}", doing, it->text)};
}

}  // namespace detail

namespace {

std::unexpected<Failure> said(int error, std::string_view doing) { return std::unexpected(detail::failure(error, doing)); }
std::unexpected<Failure> said(Cause cause, std::string what) { return std::unexpected(Failure{cause, std::move(what)}); }

std::uint64_t id_of(kal_process p) {
    kal_program_info info{};
    info.self_size = sizeof info;
    return kal_process_info(p, kal::process::info::id, &info) == kal_ok ? info.id : 0;
}

std::optional<std::string> name_of(kal_process p) {
    if (kal_process_name == nullptr) return std::nullopt;
    char text[256];
    const kal_intptr n = kal_process_name(p, text, sizeof text);
    if (n < 0) return std::nullopt;
    return std::string(text, std::min<std::size_t>(static_cast<std::size_t>(n), sizeof text));
}

// The identifiers in a unit at one moment.
std::expected<std::vector<kal_u64>, int> identifiers(kal_job job) {
    std::vector<kal_u64> ids(64);
    for (;;) {
        kal_uintptr count = 0;
        if (const int e = kal_process_job_members(job, ids.data(), ids.size(), &count); e != kal_ok) return std::unexpected(e);
        const bool all = count <= ids.size();
        ids.resize(count);
        if (all) return ids;
        ids.resize(count + 16);
    }
}

}  // namespace

struct Unit::State {
    std::mutex                   lock;     // of what is below, but for the job; not held while waiting
    Start                        start;
    std::optional<std::uint64_t> until;    // on the monotonic clock
    std::optional<Exit>          exit;
    int                          waiting { 0 };    // how many wait by the program's handle

    explicit State(Start s) : start(s) {
        if (start.time) until = kal_time_monotonic() + static_cast<std::uint64_t>(start.time->count());
    }
    State(const State&)            = delete;
    State& operator=(const State&) = delete;
    ~State() {
        if (start.first) kal::process::close(*start.first);
        kal::process::close(start.job);
    }

    // No program is in the unit. What cannot be read is not empty.
    bool empty() const {
        if (kal::process::has(kal::process::job_members)) {
            const auto ids = identifiers(start.job);
            return ids && ids->empty();
        }
        return false;
    }

    // The program's handle, for as long as whoever has this waits by it: several may at once, and the last of them releases
    // the handle of a program that has ended.
    class Waiting {
    public:
        explicit Waiting(State& of) : of_(of) {
            const std::scoped_lock held{of_.lock};
            first_ = of_.start.first;
            ++of_.waiting;
        }
        ~Waiting() {
            const std::scoped_lock held{of_.lock};
            if (--of_.waiting > 0 || !of_.exit || !of_.start.first) return;
            // An ended program counts among its unit's until its handle is released.
            kal::process::close(*of_.start.first);
            of_.start.first.reset();
            of_.take_back_terminal();
        }
        Waiting(const Waiting&) = delete;
        Waiting& operator=(const Waiting&) = delete;
        explicit    operator bool() const { return first_.has_value(); }
        kal_process operator*() const { return *first_; }

    private:
        State&                     of_;
        std::optional<kal_process> first_;
    };
    std::optional<Exit> known() {
        const std::scoped_lock held{lock};
        return exit;
    }
    std::optional<std::uint64_t> deadline() {
        const std::scoped_lock held{lock};
        return until;
    }

    // Taken back where the unit has no program left; a unit that still has one keeps it. Under the lock.
    void take_back_terminal() {
        if (start.terminal && kal_process_job_foreground(*start.terminal, nullptr) == kal_ok) start.terminal.reset();
    }

    Exit ended(int status, int terminated, bool by_time = false) {
        using How = Exit::How;
        const std::scoped_lock held{lock};
        if (exit) return *exit;    // another waited as well, and was told first
        exit = Exit{terminated == 0                                ? How::returned
                    : terminated == kal::process::terminated_limit ? How::memory
                    : by_time                                      ? How::time
                                                                   : How::terminated,
                    status};
        return *exit;
    }

    std::expected<std::optional<Exit>, Failure> end_for_time(kal_process first) {
        const int stopped = kal_process_job_terminate(start.job);
        if (stopped != kal_ok && !empty()) return said(stopped, "ending the unit whose time has passed");
        int status = 0, terminated = 0;
        if (const int e = kal_process_wait(first, &status, &terminated); e != kal_ok) return said(e, "waiting for the program");
        return ended(status, terminated, true);
    }
};

Unit::Unit(Start start) : state_(std::make_shared<State>(start)) {}

Unit Unit::received(kal_job job) { return Unit{Start{job, std::nullopt, Belonging::kept, std::nullopt, std::nullopt}}; }

std::expected<std::optional<Exit>, Failure> Unit::wait(std::chrono::nanoseconds up_to) {
    auto& s = *state_;
    if (const auto exit = s.known()) return exit;
    const State::Waiting first{s};
    if (!first) return said(Cause::unsupported, "waiting for a program: the unit's was not started by this one");
    const std::uint64_t span = up_to.count() > 0 ? static_cast<std::uint64_t>(up_to.count()) : 0;
    const std::uint64_t begun = kal_time_monotonic();
    for (;;) {
        const std::uint64_t now = kal_time_monotonic();
        const std::uint64_t spent = now - begun;
        // No bound is zero, which openkal takes for none.
        std::uint64_t bound = spent < span ? span - spent : 1;
        if (const auto until = s.deadline()) bound = now < *until ? std::min(bound, *until - now) : 1;
        int status = 0, terminated = 0;
        // Asked first: a program that ended within its time is not one the time ended, however late it is asked.
        const int e = kal_timeout_wait_process(*first, bound, &status, &terminated);
        if (e == kal_ok) return s.ended(status, terminated);
        if (e != kal_err_again) return said(e, "waiting for the program");
        if (const auto until = s.deadline(); until && kal_time_monotonic() >= *until) return s.end_for_time(*first);
        if (spent >= span) return std::optional<Exit>{};
    }
}

std::expected<Exit, Failure> Unit::wait() {
    auto& s = *state_;
    if (const auto exit = s.known()) return *exit;
    const State::Waiting first{s};
    if (!first) return said(Cause::unsupported, "waiting for a program: the unit's was not started by this one");
    if (!s.deadline()) {
        int status = 0, terminated = 0;
        if (const int e = kal_process_wait(*first, &status, &terminated); e != kal_ok) return said(e, "waiting for the program");
        return s.ended(status, terminated);
    }
    for (;;) {
        auto ended = wait(std::chrono::hours{1});
        if (!ended) return std::unexpected(std::move(ended.error()));
        if (*ended) return **ended;
    }
}

std::expected<void, Failure> Unit::pause() {
    if (!kal::process::has(kal::process::job_pause)) return said(Cause::unsupported, "nothing here pauses a unit");
    if (const int e = kal_process_job_pause(state_->start.job); e != kal_ok) return said(e, "pausing the unit");
    return {};
}

std::expected<void, Failure> Unit::resume() {
    if (!kal::process::has(kal::process::job_pause)) return said(Cause::unsupported, "nothing here pauses a unit");
    if (const int e = kal_process_job_resume(state_->start.job); e != kal_ok) return said(e, "letting the unit run");
    return {};
}

std::expected<void, Failure> Unit::ask_stop() {
    auto& s = *state_;
    const std::scoped_lock held{s.lock};    // the program's handle is not released meanwhile
    if (s.exit) return {};
    if (!s.start.first) return said(Cause::unsupported, "asking a unit to end: its program was not started by this one");
    if (!kal::process::has(kal::process::terminate_asks)) return said(Cause::unsupported, "nothing here asks a program to end");
    if (const int e = kal_process_terminate(*s.start.first); e != kal_ok) return said(e, "asking the program to end");
    return {};
}

std::expected<void, Failure> Unit::stop() {
    auto& s = *state_;
    if (const int e = kal_process_job_terminate(s.start.job); e != kal_ok && !s.empty()) return said(e, "ending the unit");
    const std::scoped_lock held{s.lock};
    s.until.reset();    // ended by its holder, not by its time
    s.take_back_terminal();
    return {};
}

std::expected<void, Failure> Unit::limit_memory(std::uint64_t bytes) {
    if (const int e = kal_process_job_limit(state_->start.job, kal::process::limit_memory, bytes); e != kal_ok && !state_->empty())
        return said(e, "limiting the unit's memory");
    return {};
}

bool Unit::empty() const { return state_->empty(); }

std::expected<Members, Failure> Unit::members() const {
    auto& s = *state_;
    Members out{{}, s.start.belonging, kal::process::has(kal::process::job_members)};
    if (!out.listed) {
        const std::scoped_lock held{s.lock};
        if (s.start.first) out.programs.push_back({id_of(*s.start.first), name_of(*s.start.first)});
        return out;
    }
    const auto ids = identifiers(s.start.job);
    if (!ids) return said(ids.error(), "listing the unit");
    for (const kal_u64 id : *ids) {
        kal_process p{};
        const bool open = kal::process::has(kal::process::open_id) && kal_process_open_id(id, &p) == kal_ok;
        out.programs.push_back({id, open ? name_of(p) : std::nullopt});
        if (open) kal::process::close(p);
    }
    return out;
}

std::expected<Usage, Failure> Unit::usage() const {
    const auto& s = *state_;
    if (!kal::process::has(kal::process::job_usage)) return said(Cause::unsupported, "nothing here measures a unit");
    kal_job_usage u{};
    u.self_size = sizeof u;
    const int e = kal_process_job_usage(s.start.job, &u);
    if (e != kal_ok && s.empty()) return Usage{};
    if (e != kal_ok) return said(e, "measuring the unit");
    Usage out{u.members, u.memory_bytes, std::nullopt};
    if (kal::process::has(kal::process::job_cpu)) out.processor = std::chrono::nanoseconds{u.cpu_ns};
    return out;
}

std::expected<Reference, Failure> Unit::reference() const {
    if (kal_process_job_reference == nullptr) return said(Cause::unsupported, "nothing here refers to a unit");
    Reference out(256, '\0');
    for (;;) {
        kal_uintptr used = 0;
        const int e = kal_process_job_reference(state_->start.job, out.data(), out.size(), &used);
        if (e == kal_ok) return out.substr(0, used);
        if (e != kal_err_no_space || out.size() >= 4096) return said(e, "taking the unit's reference");
        out.resize(out.size() * 2);
    }
}

kal_job   Unit::job() const { return state_->start.job; }
Belonging Unit::belonging() const { return state_->start.belonging; }

std::expected<Seen, Failure> observe(std::string_view reference) {
    kal_job job{};
    const int opened = kal_process_job_open(reference.data(), reference.size(), &job);
    if (opened == kal_err_not_supported) return Seen::unobservable;
    if (opened != kal_ok) return said(opened, "opening the reference");
    kal_u32 state = kal::process::job_state::unknown;
    const int e = kal_process_job_observe(job, reference.data(), reference.size(), &state);
    kal::process::close(job);
    if (e != kal_ok) return said(e, "observing the unit");
    if (state == kal::process::job_state::occupied) return Seen::occupied;
    return state == kal::process::job_state::empty ? Seen::empty : Seen::unknown;
}

}  // namespace luban::subos

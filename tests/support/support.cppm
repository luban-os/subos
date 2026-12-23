// What the tests share. A case starts this test program again as a child, which does one thing and says
// what it saw in a file; the environment is what stands between the two.
export module luban.subos.test.support;

import std;
export import openkal.process;
export import openkal.fs;
export import openkal.conn;
export import mcpplibs.mtest;

export namespace support {

using mcpplibs::mtest::expect, mcpplibs::mtest::fatal, mcpplibs::mtest::skip, mcpplibs::mtest::temp_dir;
namespace fs = std::filesystem;
using std::chrono::milliseconds, std::chrono::seconds;

// Asks until it holds, for at most ten seconds: a wait for what happens, not for a time.
bool eventually(const std::function<bool()>& holds, milliseconds most = seconds{10}) {
    const auto end = std::chrono::steady_clock::now() + most;
    while (!holds()) {
        if (std::chrono::steady_clock::now() > end) return false;
        std::this_thread::sleep_for(milliseconds{5});
    }
    return true;
}

void write(const fs::path& file, std::string_view text) {
    fs::create_directories(file.parent_path());
    std::ofstream{file, std::ios::binary} << text;
}
std::string read(const fs::path& file) {
    std::ifstream in{file, std::ios::binary};
    return {std::istreambuf_iterator<char>{in}, {}};
}
std::uintmax_t size_of(const fs::path& file) {
    std::error_code e;
    const auto n = fs::file_size(file, e);
    return e ? 0 : n;
}

// An owned directory handle of a directory the guard names by `path`.
class Dir {
public:
    explicit Dir(const fs::path& path) {
        const std::string name = path.string();
        std::array<char, 4096> text {};
        std::size_t longest = 0;
        kal_dir base {};
        std::string rest;
        bool found = false;
        for (kal_uintptr i = 0; i < kal_fs_preopen_count(); ++i) {
            kal_dir d {};
            kal_uintptr n = 0;
            if (kal_fs_preopen(i, &d, text.data(), text.size(), &n) != kal_ok || n == 0 || n > text.size()) continue;
            std::string_view top {text.data(), n};
            while (!top.empty() && (top.back() == '/' || top.back() == '\\')) top.remove_suffix(1);
            if (!name.starts_with(top) || (found && top.size() < longest)) continue;
            auto left = std::string_view{name}.substr(top.size());
            while (!left.empty() && (left.front() == '/' || left.front() == '\\')) left.remove_prefix(1);
            base = d, longest = top.size(), rest = left.empty() ? "." : std::string{left}, found = true;
        }
        if (!found || kal_fs_open_dir(base, rest.data(), rest.size(), &dir_) != kal_ok)
            expect(fatal(false)) << "no directory " << name;
    }
    explicit Dir(kal_dir d) : dir_(d) {}
    Dir(Dir&& o) noexcept : dir_(std::exchange(o.dir_, kal_dir{})) {}
    ~Dir() { if (dir_.h != 0) kal::fs::close(dir_); }
    kal_dir get() const { return dir_; }
private:
    kal_dir dir_ {};
};

// The name a place of `path` is given: its own, where the form of this environment's names allows it.
std::string at_of(const fs::path& path) {
    const std::string s = path.string();
    return s.starts_with('/') ? s : "/t/" + path.filename().string();
}

// --- what a case starts --------------------------------------------------------------------------

// This test program again, as the child `name`, given `args`.
std::vector<std::string> self(std::string_view name, std::vector<std::string> args = {}) {
    return mcpplibs::mtest::child_command(name, args);
}

// The directories this program needs to start where nothing but what is given is found: the system's, those
// of the files it has mapped where the environment tells them, and its own. They are data of the caller's,
// which these tests are.
std::vector<fs::path> needed() {
    std::vector<fs::path> all;
    for (const char* top : {"/usr", "/bin", "/sbin", "/lib", "/lib32", "/lib64", "/etc"}) all.emplace_back(top);
    std::ifstream maps{"/proc/self/maps"};
    for (std::string line; std::getline(maps, line);)
        if (const auto at = line.find('/'); at != line.npos) {
            // A package's libraries are reached through more than one of its directories, so the package is given.
            auto dir = fs::path{line.substr(at)}.parent_path();
            if ((dir.filename() == "lib" || dir.filename() == "lib64") && dir.parent_path() != "/") dir = dir.parent_path();
            all.push_back(dir);
        }
    for (const auto& part : mcpplibs::mtest::self_command()) all.push_back(fs::path{part}.parent_path());

    std::ranges::sort(all);
    std::vector<fs::path> out;
    for (const auto& dir : all) {
        std::error_code e;
        const auto holds = [&](const fs::path& top) { return dir == top || dir.string().starts_with(top.string() + "/"); };
        if (!dir.empty() && fs::is_directory(dir, e) && std::ranges::none_of(out, holds)) out.push_back(dir);
    }
    return out;
}

// A listener at the loopback, and its port; 0 where none could be opened.
class Listening {
public:
    Listening() {
        const auto opened = kal::conn::listen(kal::conn::stream, kal::conn::at(loopback()));
        if (opened.e != kal_ok) return;
        listener_ = opened.l;
        const auto bound = kal::conn::local(listener_);
        if (bound.e == kal_ok) port_ = static_cast<std::uint16_t>(bound.ep.port);
    }
    Listening(const Listening&) = delete;
    ~Listening() { if (port_ != 0) kal::conn::close(listener_); }
    std::uint16_t port() const { return port_; }
    static const kal_endpoint& loopback(std::uint16_t port = 0) {
        static kal_endpoint at {};
        at.addr[0] = 127, at.addr[3] = 1, at.addr_len = 4, at.port = port;
        return at;
    }
private:
    kal_listener  listener_ {};
    std::uint16_t port_ { 0 };
};

bool connects(std::uint16_t port) {
    const auto opened = kal::conn::open(kal::conn::stream, kal::conn::at(Listening::loopback(port)));
    if (opened.e == kal_ok) kal::conn::close(opened.c);
    return opened.e == kal_ok;
}

// --- what a child does ---------------------------------------------------------------------------

constexpr std::string_view kStopFile = ".end";

// Appends a byte to `file` every five milliseconds, until `file.end` is there, for twenty seconds.
int count(const fs::path& file) {
    for (int i = 0; i < 4000; ++i) {
        std::ofstream{file, std::ios::app} << '.';
        if (fs::exists(file.string() + std::string{kStopFile})) return 0;
        std::this_thread::sleep_for(milliseconds{5});
    }
    return 3;
}

// Starts this program again through openkal, in the unit `job` names, with `flags`.
int start_again(const std::vector<std::string>& arguments, kal_job* job, kal_uintptr flags, kal_process& child) {
    std::vector<const char*> argv;
    std::vector<kal_uintptr> lens;
    for (const auto& a : arguments) argv.push_back(a.data()), lens.push_back(a.size());
    const std::string& path = arguments.front();
    const std::string rest = path.substr(path.rfind('/', path.size()) + 1);
    const std::string dir = path.substr(0, path.size() - rest.size() - 1);
    const Dir base{fs::path{dir.empty() ? "/" : dir}};
    kal_spawn how {};
    how.base = base.get();
    how.work = base.get();
    how.job = job;
    how.flags = flags;
    const kal_spawn_streams streams {};
    return kal_process_spawn(&how, rest.data(), rest.size(), argv.data(), lens.data(), argv.size(), nullptr, nullptr, 0,
                             &streams, &child);
}

// Ends when a request to end has arrived; with `obeys` false, never for that.
int asked(const fs::path& ready, bool obeys) {
    const kal_u32* word = kal_process_stop_requested();
    if (!word) return 9;
    write(ready, "ready");
    for (int i = 0; i < 4000; ++i) {
        if (__atomic_load_n(word, __ATOMIC_ACQUIRE) != 0 && obeys) return 7;
        std::this_thread::sleep_for(milliseconds{5});
    }
    return 3;
}

}  // namespace support

namespace support {

using mcpplibs::mtest::child;

const child kExit{"exit", [](std::vector<std::string> a) { return std::stoi(a.at(0)); }};

// What it was given: its arguments and variables, into a file made in the directory it starts in.
const child kTell{"tell", [](std::vector<std::string> a) {
    std::ofstream out{"told", std::ios::binary};
    for (const auto& s : a) out << s << '\n';
    out << std::getenv("SUBOS_A") << '\n' << (std::getenv("HOME") ? "has HOME" : "no HOME") << '\n';
    return 0;
}};

const child kCount{"count", [](std::vector<std::string> a) { return count(a.at(0)); }};
const child kObey{"obey", [](std::vector<std::string> a) { return asked(a.at(0), true); }};
const child kIgnore{"ignore", [](std::vector<std::string> a) { return asked(a.at(0), false); }};

// Starts a counter in the same unit and waits for it.
const child kFamily{"family", [](std::vector<std::string> a) {
    kal_process p {};
    if (start_again(self("count", a), nullptr, 0, p) != kal_ok) return 1;
    int status = 0, terminated = 0;
    kal_process_wait(p, &status, &terminated);
    return status;
}};

// Starts a counter as a background service does --- in a unit of its own, without a terminal --- and ends.
const child kDetach{"detach", [](std::vector<std::string> a) {
    kal_process p {};
    kal_job own {};
    const bool apart = kal::process::has(kal::process::no_terminal);
    const kal_uintptr quiet = (kal::process::null_in_flag | kal::process::null_out_flag | kal::process::null_err_flag).bits;
    const kal_uintptr flags = quiet | (apart ? kal::process::no_terminal_flag.bits : 0);
    return start_again(self("count", a), &own, flags, p) == kal_ok ? 0 : 1;
}};

// Tries what its arguments name, and says what happened in the file `report`, where it starts:
//   read:<path>     what the file holds, or nothing
//   write:<path>    a line is added
//   connect:<port>  a connection to a listener at the loopback
//   loopback:       a connection to a listener of its own there
//   reach:<id>      a program is found by its identifier
const child kProbe{"probe", [](std::vector<std::string> a) {
    std::ofstream report{"report", std::ios::binary};
    for (const auto& step : a) {
        const auto colon = step.find(':');
        const std::string what = step.substr(0, colon), on = step.substr(colon + 1);
        std::string answer;
        if (what == "read") answer = read(on);
        if (what == "write") {
            std::ofstream out{on, std::ios::app};
            out << "written\n";
            out.close();
            answer = out ? "yes" : "no";
        }
        if (what == "connect") answer = connects(static_cast<std::uint16_t>(std::stoi(on))) ? "yes" : "no";
        if (what == "loopback") {
            const Listening own;
            answer = own.port() != 0 && connects(own.port()) ? "yes" : "no";
        }
        if (what == "reach") {
            kal_process p {};
            const bool there = kal_process_open_id(std::stoull(on), &p) == kal_ok;
            if (there) kal::process::close(p);
            answer = there ? "yes" : "no";
        }
        report << step << '=' << answer << '\n';
    }
    return 0;
}};

// Writes through `args[0]` MiB of memory, eight at a time, and holds it.
const child kHold{"hold", [](std::vector<std::string> a) {
    std::vector<std::unique_ptr<std::byte[]>> held;
    for (int i = 0; i < std::stoi(a.at(0)) / 8; ++i) {
        held.push_back(std::make_unique<std::byte[]>(8u << 20));
        std::memset(held.back().get(), 1, 8u << 20);
        std::this_thread::sleep_for(milliseconds{5});
    }
    std::this_thread::sleep_for(seconds{20});
    return 77;
}};

}  // namespace support

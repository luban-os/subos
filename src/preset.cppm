// luban.subos.core.preset: the ways an environment is commonly made, as data. A preset states how strong the
// boundary is and what becomes of changes; the directories, tools and limits are whoever starts it to add.
export module luban.subos.core.preset;

import std;
import luban.subos.core.environment;

export namespace luban::subos {

// `direct`, `branch`, `confined`, `system` and `machine`, in this order. Each has its name and no places.
const std::vector<Environment>& presets();

// The preset of that name.
std::optional<Environment> preset(std::string_view name);

}  // namespace luban::subos

module :private;

namespace luban::subos {

const std::vector<Environment>& presets() {
    static const std::vector<Environment> all {
        // All of what the supervisor finds, and changes take effect at once.
        {.name = "direct", .finds = Finds::all, .network = Network::all, .isolation = Isolation::agreed, .changes = Changes::keep, .life = Life::agent},
        // The same, but for the directories the caller names: a branch of each takes their place. It keeps a
        // program from changing a project by mistake and from nothing else.
        {.name = "branch", .finds = Finds::all, .network = Network::all, .isolation = Isolation::agreed, .changes = Changes::branch},
        // Only what is given, and held to it.
        {.name = "confined", .network = Network::none, .isolation = Isolation::kernel, .changes = Changes::branch},
        // A root of its own, given as the place `/`, which stays. It is held to it where that can be done.
        {.name = "system", .network = Network::none, .isolation = Isolation::agreed, .changes = Changes::keep, .life = Life::agent},
        // Another kernel.
        {.name = "machine", .kernel = Kernel::own_linux, .network = Network::none, .isolation = Isolation::separate,
         .changes = Changes::keep, .life = Life::agent},
    };
    return all;
}

std::optional<Environment> preset(std::string_view name) {
    const auto& all = presets();
    const auto it = std::ranges::find(all, name, &Environment::name);
    if (it == all.end()) return std::nullopt;
    return *it;
}

}  // namespace luban::subos

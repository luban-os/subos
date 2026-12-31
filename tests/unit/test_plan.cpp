// luban.subos.plan: how an environment is held with given abilities, and that what cannot be held is refused
// in full. The abilities here are made by hand, so that every system's answers are asked on every system.
import std;
import luban.subos.core;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace luban::subos;

namespace {

Abilities everything() {
    return {.units = true, .asks_to_end = true, .kept_units = true, .units_hold = false, .lists_members = true, .pauses = true,
            .measures = true, .processor_time = true, .memory = Held::by_the_system, .observes = true, .transfers = true,
            .grants = true, .names = true, .roots = true, .confines = true, .holds_off_programs = true, .own_network = true,
            .no_network = true, .images = true, .foreground = true};
}
// An environment that claims what every system claims: units and grants, and nothing that shows or holds.
Abilities little() {
    return {.units = true, .asks_to_end = true, .lists_members = true, .pauses = true, .measures = true, .grants = true};
}

// Android's: a program is given names, and nothing holds it.
Abilities names_alone() {
    return {.units = true, .asks_to_end = true, .lists_members = true, .pauses = true, .measures = true, .observes = true,
            .grants = true, .names = true, .roots = true, .no_network = true, .images = true};
}

Environment confined() {
    auto e = *preset("confined");
    e.places = {{.at = "/usr", .from = "host:/usr"}, {.at = "/work", .from = "xfs:app", .write = true}};
    return e;
}

std::vector<std::string> where(const std::vector<Problem>& problems) {
    return problems | std::views::transform(&Problem::where) | std::ranges::to<std::vector>();
}
bool noted(const Plan& p, std::string_view at) { return std::ranges::contains(p.notes, at, &Problem::where); }

using Said = std::vector<std::string>;

}  // namespace

UTest Plan__ThePresetsAreData{"Plan.ThePresetsAreData", tag{"subos"}, clause{"SUBOS-PRESETS"}, [] {
    std::vector<std::string> names;
    for (const auto& e : presets()) {
        names.push_back(e.name);
        expect(problems(e).empty()) << e.name;
    }
    expect(eq(names, Said{"direct", "branch", "confined", "system", "machine"}));
    expect(!preset("none").has_value());
    // What each says of itself (design 5.3).
    expect(preset("direct")->finds == Finds::all && preset("direct")->isolation == Isolation::agreed && preset("direct")->changes == Changes::keep);
    expect(preset("branch")->finds == Finds::all && preset("branch")->isolation == Isolation::agreed && preset("branch")->changes == Changes::branch);
    for (const auto* one : {"confined", "system", "machine"}) expect(preset(one)->finds == Finds::given) << one;
    expect(preset("confined")->isolation == Isolation::kernel && preset("confined")->network == Network::none);
    expect(preset("system")->isolation == Isolation::agreed && preset("system")->changes == Changes::keep);
    expect(preset("machine")->kernel == Kernel::own_linux && preset("machine")->isolation == Isolation::separate);
}};

UTest Plan__DirectNeedsNothingButUnits{"Plan.DirectNeedsNothingButUnits", tag{"subos"}, clause{"SUBOS-PLAN-COMPLETE"}, [] {
    const auto p = plan(*preset("direct"), little());
    expect(fatal(p.has_value()));
    expect(!p->view && !p->confine && p->network == Cut::not_cut && !p->keep && !p->images);
    expect(p->belonging == Belonging::grouped && noted(*p, "unit"));
    const auto none = plan(*preset("direct"), Abilities{});
    expect(fatal(!none.has_value()));
    expect(eq(where(none.error()), Said{"unit"}));
}};

UTest Plan__ABranchIsAtItsNameOnlyWhereNamesAreShown{"Plan.ABranchIsAtItsNameOnlyWhereNamesAreShown", tag{"subos"}, clause{"SUBOS-PLAN-COMPLETE"}, [] {
    auto e = *preset("branch");
    e.places = {{.at = "/work", .from = "xfs:app", .write = true, .read_only = {"tests"}}};
    const auto shown = plan(e, everything());
    expect(fatal(shown.has_value()));
    expect(shown->view && !shown->confine && shown->keep && !noted(*shown, "places"));
    const auto not_shown = plan(e, little());
    expect(fatal(not_shown.has_value()));
    expect(!not_shown->view && noted(*not_shown, "places") && noted(*not_shown, "places[/work].read_only"));
    expect(!not_shown->elsewhere_accepted);
}};

UTest Plan__WhatIsMissingIsSaidInFull{"Plan.WhatIsMissingIsSaidInFull", tag{"subos"}, clause{"SUBOS-PLAN-COMPLETE"}, [] {
    auto e = confined();
    e.limits = {.memory_bytes = 1u << 30, .processors = 2};
    const auto none = plan(e, Abilities{});
    expect(fatal(!none.has_value()));
    expect(eq(where(none.error()), Said{"isolation", "isolation", "places", "network", "limits.memory",
                                        "limits.processors", "unit"}));
    for (const auto& p : none.error()) expect(!p.help.empty() || p.where == "places") << p.where;
    // Everything an implementation could claim does not hold a number of processors.
    const auto most = plan(e, everything());
    expect(fatal(!most.has_value()));
    expect(eq(where(most.error()), Said{"limits.processors"}));

    auto less = everything();
    less.holds_off_programs = false;
    expect(eq(where(plan(confined(), less).error()), Said{"isolation"}));

    auto nothing_given = *preset("confined");
    expect(eq(where(plan(nothing_given, everything()).error()), Said{"places"}));

    auto root = *preset("branch");
    root.places = {{.at = "/", .from = "xfs:root", .write = true}};
    expect(eq(where(plan(root, everything()).error()), Said{"places[/]"}));

    auto wrong = confined();
    wrong.places[0].at = "usr";
    expect(eq(where(plan(wrong, everything()).error()), Said{"places[usr]"}));
}};

// The boundary stated is the least: the plan makes the strongest there is here, and says which.
UTest Plan__TheBoundaryIsAsStrongAsItCanBe{"Plan.TheBoundaryIsAsStrongAsItCanBe", tag{"subos"}, clause{"SUBOS-BOUNDARY"}, [] {
    auto system = *preset("system");
    system.places = {{.at = "/", .from = "xfs:root", .write = true}, {.at = "/work", .from = "xfs:app", .write = true}};
    const auto held = plan(system, everything());
    expect(fatal(held.has_value()));
    expect(held->boundary == Isolation::kernel && held->confine && !held->root && held->only_places() && !noted(*held, "isolation"));

    const auto agreed = plan(system, names_alone());
    expect(fatal(agreed.has_value()));
    expect(agreed->boundary == Isolation::agreed && !agreed->confine && agreed->root && agreed->only_places() && agreed->view && agreed->images);
    expect(noted(*agreed, "isolation") && agreed->network == Cut::no_network);

    // Where a directory is held with all beneath it, a system that is written could have no part: what need not be held is found so.
    auto by_place = everything();
    by_place.holds_parts = [] { return false; };
    const auto found = plan(system, by_place);
    expect(fatal(found.has_value()));
    expect(found->boundary == Isolation::agreed && found->root && noted(*found, "isolation"));
    auto stated = system;
    stated.isolation = Isolation::kernel;
    expect(plan(stated, by_place)->boundary == Isolation::kernel);

    // Without a root of its own the host's would be found, and nothing would say so.
    auto rootless = system;
    rootless.places.erase(rootless.places.begin());
    expect(plan(rootless, everything()).has_value());
    expect(eq(where(plan(rootless, names_alone()).error()), Said{"places"}));

    // What asks for a boundary is refused without one, and so is a system where nothing gives a name.
    expect(eq(where(plan(confined(), names_alone()).error()), Said{"isolation", "isolation"}));
    expect(std::ranges::contains(where(plan(system, little()).error()), "isolation"));

    // A program is held to directories that no name can be given to: macOS and Windows. A root of its own is another thing.
    auto nameless = everything();
    nameless.names = nameless.roots = nameless.images = false;
    const auto by_path = plan(confined(), nameless);
    expect(fatal(by_path.has_value()));
    expect(by_path->boundary == Isolation::kernel && by_path->confine && by_path->only_places() && !by_path->view && !by_path->images);
    expect(noted(*by_path, "places") && by_path->network == Cut::own_network && !by_path->elsewhere_accepted);
    expect(eq(where(plan(system, nameless).error()), Said{"places[/]"}));

    expect(plan(*preset("direct"), everything())->boundary == Isolation::agreed);
    expect(plan(*preset("machine"), everything())->boundary == Isolation::separate);
    auto wrong = *preset("direct");
    wrong.isolation = Isolation::kernel;
    expect(eq(where(problems(wrong)), Said{"finds"}));
}};

UTest Plan__TheNetworkIsCutAsFarAsStated{"Plan.TheNetworkIsCutAsFarAsStated", tag{"subos"}, clause{"SUBOS-NETWORK"}, [] {
    auto e = confined();
    expect(plan(e, everything())->network == Cut::own_network);
    auto no_own = everything();
    no_own.own_network = false;
    const auto cut = plan(e, no_own);
    expect(fatal(cut.has_value()));
    expect(cut->network == Cut::no_network && noted(*cut, "network"));

    e.network = Network::named, e.hosts = {"example.org"};
    const auto named = plan(e, everything());
    expect(fatal(named.has_value()));
    expect(named->network == Cut::own_network && noted(*named, "hosts"));
    // Hosts need a loopback that is the program's own.
    expect(eq(where(plan(e, no_own).error()), Said{"network"}));

    // What is stated is held, or refused, whatever the boundary.
    auto agreed = *preset("direct");
    agreed.network = Network::none;
    expect(plan(agreed, everything())->network == Cut::own_network);
    expect(eq(where(plan(agreed, little()).error()), Said{"network"}));
}};

UTest Plan__LimitsAndWhatIsLeftToTheCallerAreSaid{"Plan.LimitsAndWhatIsLeftToTheCallerAreSaid", tag{"subos"}, clause{"SUBOS-PLAN-COMPLETE"}, [] {
    auto e = confined();
    e.limits  = {.memory_bytes = 1u << 30, .time = std::chrono::seconds{5}};
    e.tools   = {"xim:git"};
    e.devices = {"gpu"};
    auto watched = everything();
    watched.memory = Held::by_watching;
    const auto p = plan(e, watched);
    expect(fatal(p.has_value()));
    expect(p->memory_held == Held::by_watching && noted(*p, "limits.memory") && noted(*p, "limits.time"));
    expect(noted(*p, "tools[xim:git]") && noted(*p, "devices[gpu]"));
    expect(p->view && p->confine && p->keep && p->images && p->belonging == Belonging::held);
    watched.kept_units = false;
    expect(plan(e, watched)->belonging == Belonging::grouped);
    watched.units_hold = true;
    expect(plan(e, watched)->belonging == Belonging::held);
}};

UTest Plan__AnotherKernelIsTwoLayers{"Plan.AnotherKernelIsTwoLayers", tag{"subos"}, clause{"SUBOS-MACHINE-LAYERS"}, [] {
    auto e = *preset("machine");
    e.places = {{.at = "/work", .from = "xfs:app", .write = true}};
    e.limits = {.memory_bytes = 4ull << 30, .processors = 4, .time = std::chrono::hours{1}};
    const auto p = plan(e, everything());
    expect(fatal(p.has_value() && p->machine.has_value()));
    const auto& [outer, inner] = *p->machine;
    expect(eq(outer.name, std::string{"machine.machine"}));
    expect(outer.kernel == Kernel::outer && outer.isolation == Isolation::kernel && outer.network == Network::none);
    expect(eq(outer.places.size(), 1uz) && eq(outer.devices, Said{"processor"}));
    expect(!outer.limits.memory_bytes && !outer.limits.processors && outer.limits.time.has_value());
    expect(eq(inner.limits.processors.value_or(0), 4u) && inner.kernel == Kernel::own_linux);
    expect(p->notes.empty());
    // The two layers are what is opened, not the plan for both.
    const auto opened = Running::open(*p, {});
    expect(!opened.has_value() && where(opened.error()) == Said{"kernel"});
    const auto held = plan(outer, everything());
    expect(fatal(held.has_value()));
    expect(held->confine && held->network == Cut::own_network);

    // Where no boundary can be made around it, the machine's own is the only one, and that is said.
    const auto bare = plan(e, little());
    expect(fatal(bare.has_value() && bare->machine.has_value()));
    expect(noted(*bare, "isolation") && bare->machine->outer.isolation == Isolation::agreed && bare->machine->outer.finds == Finds::all);
    expect(plan(bare->machine->outer, little()).has_value());
}};

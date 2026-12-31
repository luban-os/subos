# Architecture

subos answers what a program finds around it, how strong that boundary is, and how it is started and ended, for a
program that starts others on somebody's behalf. The one idea: an environment is data, and before anything runs it is
either planned with every bound it states held, or refused with everything that is missing.

## The problem

- Systems differ in what they can hold, and what a system cannot do must not look done.
- An environment made inside another must not be a way to get more than the outer one gives.
- What one start set going is more than one process, and is ended, paused and counted as one.
- The directories come from stores, branches and machines that the code here should not have to know.

## The model

| Term | Definition |
|---|---|
| environment | `Environment`: what is there, how strong the boundary is, what becomes of what was changed |
| place | a directory found at an absolute path; `from` is the caller's word for its origin, and is never opened |
| preset | `direct`, `branch`, `confined`, `system` or `machine`: an `Environment` without places |
| found | `Finds`: `given` (the places and nothing else) or `all` (what the supervisor finds, with the places over it) |
| boundary | `Isolation`: `agreed` (the program is told), `kernel` (it is stopped), `separate` (another kernel). An environment states the least, a plan the one that was made |
| abilities | what openkal claims can be done here (`Abilities`); nothing is tried and no system is named |
| plan | how an environment is held with those abilities, with notes on what is held otherwise than it reads |
| unit | one start and all that it starts |
| supervisor | the program that opens an environment and starts in it; it is in no unit |

## Parts

Each line uses only lines below it. `import luban.subos.core;` brings every module but `path`.

```
running
unit
plan            preset
environment     abilities
path            openkal
```

| Part (`luban.subos.core.*`, in `src/`) | What it answers | Uses |
|---|---|---|
| `running` | an environment from its first start to `close`: grants and starts | unit, plan, environment, path |
| `unit` | wait, ask to end, end, pause, limit, list and refer to a set of programs | plan, abilities |
| `plan` | how it is held here, or everything that is missing | environment, abilities, path |
| `preset` | the five presets as data | environment |
| `environment` | the data; the `problems` of a definition; where one is `wider` than another | path |
| `abilities` | openkal's claims as one struct | openkal |
| `path` | whether one path is in another, as text; the patterns of names | none |

## How it goes

1. The caller takes `preset(name)` or writes an `Environment`, and adds places, hosts and limits.
2. Inside another environment, the caller calls `wider(outer, inner)` and gets every way the inner one gives more.
3. `plan(environment, abilities())` checks the definition (`problems`), then the boundary, places, network, limits
   and unit. It returns a `Plan`, or every `Problem` with where, what and what would help.
4. `Running::open(plan, given)` takes an open directory for each place, makes the read-only handles, and returns all
   that does not fit. Nothing is started.
5. `Running::start(program, streams)` resolves the program and its directory, spawns it into a new unit with the
   places as grants, then sets the memory limit and returns a `Unit`.
6. `Unit::wait` (which holds the time limit), `ask_stop` and `stop` end it; `Running::close` ends all started there.

What cannot be held is said where it is found: by `plan` (refused, or a note), by `open` (`Running::elsewhere`,
refused unless `Plan::elsewhere_accepted`) and by the unit (`belonging`, `Members::listed`, `Seen::unobservable`).

The caller's part: open the directories and keep them open while the `Running` lives; give directories that do not
hold what a place hides; give tools and devices; answer the connection for named hosts; call `wider`; act on
`changes` and `life`; for `machine`, run it and plan the inner environment there; decide and record who may.

## Decisions

| Decision | Because | Instead of |
|---|---|---|
| Checking and planning are functions of arguments | nothing is opened to learn the answer | checking at a start |
| What cannot be held refuses the plan | nothing that is stated as a bound is weakened | a weaker boundary |
| Inside is refused, never narrowed | whoever asked learns what does not fit; nothing changes unsaid | intersecting |
| Directories arrive as handles | a branch of `xfs` is a directory: `xfs` is not imported | paths, stores |
| `machine` plans as two environments | each starts the ordinary way: `mvm` is not imported | a machine API |
| The supervisor is not in the unit | pausing or ending the unit leaves it running | joining it |

Each preset, the network, the unit and the limits are described in [environments.md](environments.md).

## What holds it

The CI gate (`mtest gate`) fails when a requirement of `tests/ledgers/requirements.txt` has no passing case.

| Guarantee | Requirement, or check, and where |
|---|---|
| A definition that cannot be meant is reported | `SUBOS-DEFINITION-PROBLEMS`, `tests/unit/test_environment.cpp` |
| Inside gives nothing that outside does not | `SUBOS-NEVER-WIDER`, `tests/unit/test_environment.cpp` |
| A plan holds what is stated or says all that is missing | `SUBOS-PLAN-COMPLETE`, `tests/unit/test_plan.cpp` |
| A refused start has started nothing (the memory limit: below) | `SUBOS-START-REFUSED`, `tests/e2e/test_units.cpp` |
| The boundary is the strongest there is here, and no weaker than stated | `SUBOS-BOUNDARY`, `tests/unit/test_plan.cpp` |
| A confined program finds what it is given and nothing else | `SUBOS-CONFINED`, `tests/e2e/test_views.cpp` |
| No import of `xfs`, `mvm`, `ohal` or `luban`; no platform code | `tools/lint.py`, `tools/allowed.txt` |

## Limits

- `plan` and `open` do not call `wider`: an environment inside another is held to it only by a caller that asks.
- For `machine`, an outer layer that cannot be confined runs unconfined; a note says the machine is the only boundary.
- A `hidden` name is looked for only at the path as written: what a pattern or a name deeper in means is the giver's.
- A `read_only` part of a written place must be a directory there: a file or a pattern is refused at `open`.
- The time limit holds only while the supervisor waits for the program; what that leaves running has none.
- The memory limit is placed just after a program has started; where that fails, the unit is ended.
- A start hands over directories and three streams; no connection or device has a parameter of its own.

| | Linux | macOS | Windows |
|---|---|---|---|
| `confined` | with namespaces, or with Landlock from Linux 6.2 on | by the sandbox, at the paths where things lie | in an AppContainer |
| `system` | with namespaces | refused | refused |
| A place at its name, for any program | with namespaces | no | no |
| `network` other than `all` | `none`; `named` with namespaces, or confined | `none`; `named` confined | confined |
| Memory limit | by watching | by watching | by the system |
| Who is in a unit, at best | `held` confined, else `kept` | `grouped` | `held` |

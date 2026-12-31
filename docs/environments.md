# Environments

An environment is data: what is there, how strong the boundary is at least, what becomes of what was changed. Nothing is
opened by writing one down. `plan` says how it is held with what openkal claims here, or everything that is
missing; `Running` holds it; every start in it is a unit of its own.

```cpp
import luban.subos.core;
using namespace luban::subos;

auto environment = *preset("branch");
environment.places = {{.at = "/home/me/app", .from = "xfs:app", .write = true}};
auto made    = plan(environment, abilities());            // or why not, in full
auto running = Running::open(*made, {{"/home/me/app", branch_of_the_project}});
auto unit    = running->start({.path = "/usr/bin/make"}); // or why not; nothing has run then
auto end     = unit->wait();
```

`from` is the caller's word for where a directory comes from and is not read here: the caller opens it and gives
a handle for each place. The handles stay the caller's, and stay open while the `Running` does. What `plan` holds
otherwise than it reads is in `Plan::notes`.

## The presets

| Preset | Found | Boundary, at least | Changes | Needs |
|---|---|---|---|---|
| `direct` | all the supervisor finds | agreed | at once | units |
| `branch` | the same, with a branch in each named directory's place | agreed | in the branch | units, and grants for the places; to be at the same name, grants at their names |
| `confined` | only the places | the kernel | the places' | units, grants at their names, confinement, programs outside held off, a network cut |
| `system` | only the places, one of them at `/` | agreed; the kernel wherever `confined` can be made | stay | units, grants at their names, a root of the program's own, a network cut |
| `machine` | another kernel | separate | stay | two layers, below |

A preset has no directories: the caller adds them, the system's ones included.

**Three things are told apart.** `finds` says whether a program finds what it is given or all that the supervisor finds;
`isolation` how strong the boundary has to be; and `Plan::boundary` how strong the one is that was made, which is the
strongest there is here. An environment that finds all has no boundary to state.

### direct

Every program the supervisor could start, with everything it finds. **Held:** nothing. The unit still ends, is paused
and counted together.

### branch

Each place is found at its name (`KAL_SPAWN_GRANT_NAMES`, without confinement), and everything else as the supervisor
finds it. **Held:** writes to a place go to the directory given for it; a place that is not written cannot be;
a `read_only` part cannot be written. **Not held:** anything else. Other directories are written, the network and
keys are reached, and a service of the system starts what it is asked to. It keeps a project from being changed
by mistake; it is no boundary.

A program that takes its directories from openkal, as an ok image does, is given the places and nothing else of
the supervisor's. An image started with places loads itself from one of them, so the caller gives the directory it and
its loader are in.

**Where no name can be shown**, the plan has `view == false`, and a place is at its name only for a program that
takes it from openkal. Another program starts in the given directory, at that directory's own path, and finds the
original at the place's name. `open` refuses such a start unless the caller sets `Plan::elsewhere_accepted`;
`Running::elsewhere` says which places these are. A `read_only` part is then only agreed for programs that open
files themselves.

### confined

Only the places are found (`KAL_SPAWN_CONFINE`), with what an implementation adds for a program to run at all: a null
device, random numbers, a terminal, what it is told of itself. **Held:** no other
file is read or written; no program outside is seen or ended (`KAL_PROCESS_PROP_CONFINE_PROGRAMS`); the network is
cut. **Not held:** a fault of the kernel; what a program outside does when asked over a connection the caller gave;
processor share and number. The caller gives what the programs need to run: the system's directories and the
packages, read-only.

The boundary is of files, programs and the network, and all three are held or the plan is refused. Names are no part of it:
where none can be claimed (macOS, Windows), `view == false`, and a program that opens a place's name itself finds nothing
there, or what a library leads it to. The caller gives a place at its own path then, or accepts it (`elsewhere_accepted`).

**Part of a written place that is held to less** (`read_only`, or a place within it): held, or the start is refused. A system
that holds a directory with all beneath it, as Linux does where it gives no namespace, refuses; `holds_parts()` tells before.

A program, or a directory to start in, that is in no place is refused.

### system

As `confined`, with the place `/` as the root, which is written and stays. Where nothing can hold a program (Android,
or a Linux that keeps this from ordinary programs), it finds the same places and nothing else, by a root of its own
(`KAL_PROCESS_PROP_GRANT_ROOT`), and nothing holds it to them: `Plan::boundary` is `agreed`, and a note says so. A program
that sets out to reaches whatever its owner may. The root holds a directory for every
other place, and `proc` and `dev`. A program starts in the directory it is given; one that takes its directories from
openkal has the root first among them, and reads a name that begins at no root from there.

### machine

`plan` answers two environments (`Plan::machine`) and `open` refuses the plan itself:

- **outer**: where the program that runs the machine runs. The same places, `processor` as a device, no network,
  confined, the environment's time limit. Where it cannot be confined here, it is not, and the plan says that the
  machine is the only boundary.
- **inner**: the environment as stated, to be planned inside the machine by whoever starts it there. Its memory
  and processors are the machine's size.

## Places

- A place is a directory at a path from a root: `/work`, or `C:/work` where names are beneath volumes. Places are
  granted parent before child; a place inside another covers that part.
- `write = false` is held by handing over a read-only handle.
- `hidden` and `read_only` are lists of names. One part (`keys`, `*.pem`) is meant wherever it stands in the place, several
  (`docs/api`) are read from its top; `*` stands for any letters of a part and `?` for one, and nothing else for more than
  itself: `!`, `**`, `[`, `{` and `\` are refused, since a list that reads like more than it does hides nothing.
- `read_only` parts of a written place are held by granting each over it, from its top. A part that is not a directory of
  its own there, or is reached through a link, is refused: it could not be held. One of the same name further in is held
  only by whoever gives the directory.
- `hidden` names are not taken out of a directory: the directory given for the place does not hold them (a branch
  made without them), and whoever gives it answers for that. One that holds such a name at the path it says is refused.
- A directory kept apart (`kal_fs_dir_apart`) is given like any other: it is found at the place's name with what
  was written into it, and the original stays as it was.
- A given directory with no place, or a place with no directory, is refused.

## The network

| Stated | Held by | Without it |
|---|---|---|
| `all` | nothing | — |
| `named` | a network of the program's own; the caller gives a connection and answers it, by host | refused |
| `none` | a network of the program's own: it and what it starts reach one another on the loopback | no network at all, the loopback neither; without that, refused |

What is stated is held or refused, whatever the boundary.

## A unit

Every start is a unit, and the supervisor is not in it.

| | |
|---|---|
| `wait` | the end of the program that was started: its status, or that it was ended, by a limit or otherwise |
| `ask_stop` | asks that program; what it started is its to pass it on to. A paused one learns of it when resumed; one that takes no requests is ended. Refused where no program hears of a request (`Abilities::asks_to_end`) |
| `stop` | ends every program of the unit, paused or not |
| `pause`, `resume` | when `pause` returns, no program of the unit runs |
| `members`, `usage` | those of this unit |
| `reference` | a value to find the unit again with; `observe` says whether a program is in it |
| `job` | the unit, to send to another program in a message; `Unit::received` takes it. Kept units only |

The order of stopping is the caller's: `ask_stop`, `wait` for as long as it chooses, `stop`. While one thread waits,
others may do the rest.

**Who is in it** (`Unit::belonging`):

| | |
|---|---|
| `held` | no program leaves by any step of its own: kept, and confined with programs outside held off |
| `kept` | no ordinary step takes a program out; one that sets out to may |
| `grouped` | a program that makes itself a background service leaves: `stop` does not reach it |

A kept unit is asked for wherever it is claimed; where this program cannot keep one, the unit is `grouped` and
says so. A program that a service of the system starts when asked is in no unit of the asker's.

A supervisor that ends ends nothing: the unit runs on, and a program the job was sent to still pauses and ends it. Its
reference still observes it, except where the name of a unit goes with its last holder (Windows): `observe` then says
that it cannot be told, never that the unit is empty.

## Limits

| Limit | Held by |
|---|---|
| memory | openkal's limit on the unit: by the system, or by watching from the supervisor (`Plan::memory_held`) |
| time | the supervisor, while it waits for the program; the unit is then ended. A supervisor that does not wait holds none |
| processors | nothing: a plan that states a number is refused. A machine has as many as it is given |

## Left to the caller

`tools` and `devices` name what the environment has; the caller gives tools as places, and devices by its own means,
since a start hands over directories and streams alone; the plan notes each. `changes` and `life` say what the caller does with the
directories afterwards. Whether an environment made inside another is allowed is `wider`'s to say, before `plan`. A name
the outer one hides or only reads stays so wherever the inner place begins and whatever the case of its letters, since a
volume may take two for one; that the inner one hides it too, or only reads it, counts by its own letters alone, since a
volume may not. A directory made for the inner one alone, which `wider` is told of, covers what it stands over.

A terminal the supervisor holds in its foreground is given to the unit and taken back when it has no program left.

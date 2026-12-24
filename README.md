# subos

Environments: what a program finds around it, how strong the boundary is, and what becomes of what it changed.

A part of [Luban OS](https://github.com/luban-os/luban) and the implementation of
[opensubos](https://github.com/openlifa/opensubos). C++23 modules over
[openkal](https://github.com/openkal-org/openkal): one image runs on Linux, macOS and Windows.

> **Status: in development.** Interfaces may change. The systems of xlings and of `luban new` are still made by
> [base](https://github.com/luban-os/base/tree/main/subos).

```cpp
auto environment = *preset("branch");                               // import luban.subos.core;
environment.places = {{.at = "/home/me/app", .from = "xfs:app", .write = true}};
auto made    = plan(environment, abilities());                      // how it is held here, or all that is missing
auto running = Running::open(*made, {{"/home/me/app", branch_of_the_project}});
auto unit    = running->start({.path = "/usr/bin/make"});           // its programs end, pause and are counted together
```

| Package | What it holds |
|---|---|
| `luban.subos-core` | the definition and its checks, five presets, the plan, and environments that run, pause and end |

## What it is not

- Not a judge: who may have what, and what is written down of it, is decided by whoever uses it.
- Not a store: it does not know where a directory comes from. It is given one.
- Not a machine: where another kernel is wanted, [mvm](https://github.com/luban-os/mvm) gives it.
- Not more than the system holds: what a preset does not hold somewhere is said before anything starts.

## Documents

[Architecture](docs/architecture.md) | [environments: each preset, what it holds and what it does not](docs/environments.md)

## Build and test

```bash
xlings install                          # the tools of .xlings.json
mcpp test                               # natively
mcpp test --target x86_64-openkal       # the same tests as an ok image
```

## License

Apache-2.0.

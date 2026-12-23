# subos

Environments: what a program finds around it, how strong the boundary is, and what becomes of what it changed.

A part of [Luban OS](https://github.com/luban-os/luban) and the implementation of
[opensubos](https://github.com/openlifa/opensubos). A C++23 module library over
[openkal](https://github.com/openkal-org/openkal): one image runs on Linux, macOS and Windows.

> **Status: in development.** The environments xlings and Luban make today are in
> [base](https://github.com/luban-os/base/tree/main/subos) and move here with their history.

| An environment says | For example |
|---|---|
| what is there | this project, these tools, these hosts, no other directory |
| how strong the boundary is | agreed; held by the kernel; a kernel of its own |
| what it leaves behind | nothing; a branch to look at; everything |

| Package | What it holds |
|---|---|
| `luban.subos-core` | `import luban.subos.core;`: the definition and its checks, the presets, `plan`, and environments that are started, paused and ended |

How each preset is held, and what it does not hold: [docs/environments.md](docs/environments.md).

## What it is not

- It does not decide who may have what, or write down who did what. Luban does.
- It does not know where a directory comes from. It is given one.
- It does not build machines. When another kernel is wanted, [mvm](https://github.com/luban-os/mvm) does.

## Build and test

```bash
xlings install                          # the tools of .xlings.json
mcpp test                               # natively
mcpp test --target x86_64-openkal       # the same tests as an ok image
```

## License

Apache-2.0.

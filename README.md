# subos

Environments: what a program finds around it, how strong the boundary is, and what becomes of what it
changed.

The implementation of [opensubos](https://github.com/openlifa/opensubos), and a part of
[Luban OS](https://github.com/luban-os/luban). C++23, on [openkal](https://github.com/openkal-org/openkal).

> **Status: being designed.** There is no code here yet. The environments xlings and Luban make today are
> in [base](https://github.com/luban-os/base/tree/main/subos) and will move here with their history.

## An environment says three things

| | For example |
|---|---|
| what is there | this project, these tools, these hosts, no other directory |
| how strong the boundary is | agreed; held by the kernel; a kernel of its own |
| what it leaves behind | nothing; a branch to look at; everything |

From running straight on the host to a virtual machine, all are described this way, and starting,
pausing and stopping mean the same in each.

## What it does

| | |
|---|---|
| check | an environment made inside another is never wider; what cannot be held here is refused, not weakened |
| start | directories appear where the program expects them; it is inside the boundary from its first instruction |
| hold | all a program starts belongs to its run, and pauses and stops with it |

## What it does not

- It does not decide who may have what, or write down who did what. Luban does.
- It does not know where a directory comes from. It is given one.
- It does not build machines. When another kernel is wanted, [mvm](https://github.com/luban-os/mvm) does.

## Its parts

| Part | What it is |
|---|---|
| `luban.subos` | the library: the definition, the checks, the start |
| `luban.subos-keeper` | the program outside: keeps a run's terminal and its exit status |
| `luban.subos-inside` | the program inside: starts what is asked for; the same one in a machine |

## Where it stands

```
luban, xlings ──> subos ──> openkal
```

## License

Apache-2.0.

# AGENTS.md

`luban-os/subos` owns environments and nothing else ([README.md](README.md)).

- **It answers one question**: what a program finds around it, how strong the boundary is, how it is started and
  ended. It does not know where a directory comes from, who asked, or why it is allowed, and writes no record:
  it reports to its caller.
- **What it is given are handles** (`kal_dir`, streams, connections) and plain data. Never import `xfs`, `mvm`,
  `ohal` or `luban`: luban puts them together.
- **Never wider.** An environment made inside another gives nothing the outer one does not have; what is asked
  beyond it is refused, not narrowed.
- **Refused before anything starts.** What cannot be held here is stated in full, and nothing runs meanwhile.

## Code

- C++23 modules, `import std;`. **A module is one `.cppm`**: the exported interface first, then
  `module :private;` with every implementation, the declarations nothing else needs and the imports only they
  need. No implementation unit. Before the fragment: no preprocessor directive, unnamed namespace,
  namespace-scope `static` or using directive.
- **No platform code**: no header, no preprocessor branch, no question about which system this is. The code
  asks what can be done here (`kal_props`, `kal_fs_props`) and takes the other way where it cannot.
- What can fail returns `std::expected`; a refusal states what is missing and what helps. "Could not read" is
  never "empty", and doing less is never silent.
- Types are `PascalCase`, functions and variables `snake_case`, constants `kName`, members end in `_`. Loops
  nest at most two levels. A comment states why, not what the next line does.
- Dependencies are the standards and general libraries `tools/allowed.txt` lists.

## Tests, documents, changes

- Tests are mcpplibs.mtest programs (`tests/unit`, `tests/e2e`); a case names the requirement of
  `tests/ledgers/` it meets with `clause{"ID"}`, works in a temporary directory of its own, and waits for
  events, not for time.
- One image for each processor is built once and runs on Linux, macOS and Windows (`.github/workflows/ci.yml`).
- Each package has a `README.md` of at most 50 lines. `docs/` states what is implemented, in declarative sentences; what is
  planned is not in it.
- Every change is a pull request; commits are `<type>: <description>`, English, without attribution lines.
  `python3 -I tools/lint.py` checks what can be checked; the file is the same in `xfs`, `subos` and `mvm`.

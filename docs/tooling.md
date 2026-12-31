# Tooling and packages

## Building and installing

Linux (x86-64, arm64), macOS (Apple silicon), and Windows (x86-64, MSYS2) are supported. Building requires a C compiler, LLVM 23, `curl`, `unzip`, `zlib`, `zstd`, `git`, `tar`, and `ssh-keygen` for library operations.

```sh
make cvc5       # download cvc5 1.5.0 for this system
make            # dynamic LLVM linkage
make static     # or make STATIC=1: static release build
make STATIC=1 test
sudo make install
```

`make install` installs `sven` under `$(PREFIX)/bin` and the standard library under `$(PREFIX)/lib/sven/std` (default `PREFIX=/usr/local`). Set `LLVM_CONFIG` to select a specific LLVM installation. The compiler reads `SVEN_HOME` as a directory containing `lib/std`; otherwise it looks beside the executable (`lib/std`, then `../lib/sven/std`).

## Commands

`sven <command> [options]`

| Command | Effect |
| --- | --- |
| `new <name> [--lib]` | Create a package directory with `sven.toml`, `.gitignore`, and `src/main.sven` (or `src/lib.sven` with `--lib`). The name must be an identifier other than `std`. |
| `build [--release] [--emit-llvm]` | Verify and compile the current package. |
| `run [--release] [-- args]` | Build and execute an application; arguments after `--` are passed to the program. Libraries cannot be run. |
| `verify [file.sven]` | Check proofs without compiling. Without a file, verifies the current package. |
| `compile <file.sven> [-o out] [--release] [--emit-llvm]` | Compile a standalone file with a `main` function. The default output name is the file's basename without `.sven`. |
| `clean` | Remove `build`, `.sven/build`, `.sven/tmp`, and `dist`; installed dependencies are kept. |
| `install [user/repo[@tag]] [--allow fn,fn]` | Install dependencies; with a spec, add it to `sven.toml` first. |
| `update [name] [--accept-new-signer]` | Move dependencies to newer release/tag versions and re-resolve. |
| `remove <name>` | Remove a dependency and its `[allow]` entry, update the lock, and prune unused installs. |
| `tree` | Print the resolved dependency tree with versions, origins, and cycles. |
| `audit [--offline]` | Check lock integrity, tags, signatures, and extern permissions. |
| `package [--sign <ssh-key>]` | Verify and package a library into `dist/`. |
| `version`, `help` | Print the version or usage. |

Commands that operate on a package search for `sven.toml` in the current directory and then its parents. `--explain` and `--emit-smt <file>` are accepted wherever verification runs (`build`, `run`, `verify`, `compile`).

`build` writes `build/<name>` for an application or `build/<name>.o` for a library, plus `build/<name>.stamp` for change detection. `--emit-llvm` also writes `build/<name>.ll`; `compile --emit-llvm` writes `<output>.ll`. Debug code is generated at `-O0`; `--release` uses `-O2`. Linking uses `SVEN_LINKER` if set, otherwise the system `cc` (`gcc` on Windows).

## Packages and manifests

A package is identified by `sven.toml`:

```toml
[package]
name = "app"
version = "0.1.0"
entry = "src/main.sven"

[dependencies]
math = "../math"
util = "https://github.com/example/util/tree/v1.0.0"

[allow]
util = ["malloc", "free"]
```

- `name` is a valid identifier other than `std`; `version` defaults to `0.0.0`; `entry` defaults to `src/main.sven`.
- The manifest reader supports `[section]` headers, `[[array-of-tables]]`, strings, string arrays, and bare values; it is not a full TOML implementation.
- A library's code root is `src/` when that directory exists, otherwise the package root. `import math;` loads `math.sven`; `import math.vector;` loads `vector.sven`. Every `.sven` file in a library root is checked when the library is built.
- A library cannot import files outside its package directory. Import paths and package files are subject to that boundary.
- A package with a missing `entry` is built as a library from `lib.sven`; a package with a `main` function builds as an application.

Dependencies are resolved transitively by package name. Local path dependencies resolve relative to the depending package; downloaded libraries cannot depend on local paths. Dependency names must be valid identifiers other than `std`, and the dependency package's manifest name must match the name in the parent manifest.

Remote sources must be GitHub release URLs (`https://github.com/owner/repo/releases/tag/TAG`, which require the `sven-package.tar.gz` release assets) or tag URLs (`https://github.com/owner/repo/tree/TAG`, which download the source archive for the tag). `sven install owner/repo[@tag]` adds the normalized repository name (`-` and `.` become `_`), chooses the latest GitHub release or highest version tag when no tag is given, and prefers release assets when available. Newly fetched libraries are verified and built before being kept; a failed build rolls back fetched installs and manifest edits.

`sven.lock` is generated with `version = 1` and one `[[package]]` entry per dependency, recording name, source, version, commit, checksum, signer when signed, and dependency names. Installed remote packages live under `.sven/deps/<name>`. Builds and installs compare installed trees with the locked checksum and refuse modifications; `sven install` restores a modified install and `sven update` refreshes it after review.

`update` advances remote dependency URLs to the newest version; if a dependency currently uses a release package, it stays on the current tag when the newest tag has no release package. Changing a signer requires `--accept-new-signer`. Pinned tags whose commits moved are rejected on install; `update` warns and records the new commit.

## Packaging and security

`sven package` verifies the library, stages package files in `.sven/tmp/package/<name>`, and creates:

- `dist/sven-package.tar.gz`
- `dist/sven-package.tar.gz.sha256`
- `dist/sven-package.tar.gz.sig` when `--sign <ssh-key>` is passed

Signing uses `ssh-keygen -Y sign -n sven`; attach the archive, checksum, and optional signature to a GitHub release tagged `v<version>`. Package contents exclude hidden files/directories and top-level `build/` and `dist/`. Only `.sven` files, `sven.toml`, and files whose names start with `README` or `LICENSE` are included; symbolic links are rejected for those paths. When a fetched archive is extracted, Sven rejects files over 2 MiB, archives over 16 MiB, archives with more than 2000 entries, links/special files, and unsafe paths.

Fetched release archives must match their `.sha256`. Signatures use `ssh-keygen -Y check-novalidate -n sven`; the signer fingerprint is stored in `sven.lock`. A change from a previously recorded signer is refused until the user runs `sven update ... --accept-new-signer`. Source-tag installs are pinned to the tag commit and cannot switch commits while locked. The `SVEN_GITHUB_MIRROR` environment variable replaces `https://github.com` for package operations.

The consuming root package must list each `extern` C function a dependency uses in its `[allow]` table; when a package is built directly, its own externs are granted permission for the build. Externs in libraries other than `std` cannot have postconditions or refined return types, and `std` externs are trusted. `sven audit` reports missing lock entries or installs, modified trees, moved upstream tags (unless `--offline`), unsigned remote packages (warning), and ungranted C calls; it exits nonzero when problems are found.

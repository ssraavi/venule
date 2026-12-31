# What to take from Transfuse, and a smaller Venule

A plan, written on 2026-12-31 for Venule 0.3.0, after comparing it with
Transfuse 0.20.0 (`s-kris/transfuse`, main at `c41760e`). Its author has said
that reuse is okay. Each item below is one branch and one pull request, in
the order of the table. Sizes were measured on Linux x64 with Blood 0.0.28
and Clang 19.

## Order

| # | Item | Branch | Effort | Saves or adds |
|---|---|---|---|---|
| S0 | Build flags | `build/smaller` (pushed) | done | -2.3 MB |
| T1 | No local file paths from imports | `fix/import-file-paths` | 0.5 day | security |
| T2 | Digest and NTLM sign-ins | `feature/digest-ntlm` | 1 day | two sign-ins |
| S1 | A trimmed wgpu that reserves less memory | `build/small-wgpu` | 1 day | -4.8 MB |
| T3 | Replies in other charsets | `feature/reply-charsets` | 1 day | readable text |
| T4 | A Sent tab | `feature/sent-tab` | 1-2 days | one tab |
| S2 | The system's SQLite on Linux and macOS | `build/system-sqlite` | 2-3 days | -2.4 MB |
| T5 | Windows, installers and `.proto` paths | `ci/platforms` | 3-5 days | packages |
| S3 | A Vulkan renderer on Linux | `build/linux-vulkan` | done | -2.9 MB |
| T6 | Postman backup zip, curl `--json`, text settings | one branch each | 2-3 days | small |
| S4 | Packed shaders on macOS | `build/mac-small` | 1 day | about -0.2 MB |

## Linux size along the way

| After | Program | Graphics library | Total |
|---|---|---|---|
| 0.3.0 today | 14.4 MB | 7.7 MB (stock wgpu) | 22.1 MB |
| S0 | 12.1 MB | 7.7 MB | 19.8 MB |
| S1 | 12.1 MB | 2.9 MB (trimmed wgpu) | 15.0 MB |
| S2 | about 9.7 MB | 2.9 MB | about 12.6 MB |
| S3 | 9.6 MB | none | 9.6 MB |

Of the 12.1 MB after S0: Blood's SQLite 2.4 MB, data tables 2.3 MB (such as
Brotli's dictionary and text tables), Preview's page drawing and pictures
about 2.2 MB, Venule's own code 1.2 MB, QuickJS 0.5 MB and the window
library 0.5 MB. Preview and scripts stay: they are features, not waste.

## Rules for every branch

- Start from `main`, one commit or a few, each ending in `[skip ci]`, under
  SSR's name, with no AI attribution anywhere. SSR opens the pull requests.
- GitHub Actions minutes are used up until January 1, so checks run locally:
  `blood test`, `packaging/build.sh`, and `tests/drive-linux.sh` under Xvfb.
- The look stays exactly as it is. A branch that touches the window brings
  before and after pictures from `tests/drive-linux.sh` at the same window
  sizes. New parts reuse what is there: menus from `menu_items`, tabs from
  the reply's tab row, rows from `one_row`, settings rows from the Settings
  page, and colours from `style.blood`.

## T1: No local file paths from imports

**Transfuse:** an imported collection or a pasted curl command can't name a
file of your computer. The path is left out and listed, and you choose the
file yourself.

**Venule today:** the paths come along. A Postman form file's `src`
(`rows_of` in `postman.blood`), a Postman file body, and curl's `-d @file`
and `-F name=@file` (`shell.blood`) are kept, and go out on Send, in a run,
with `venule run` and after an AI tool's `import_file`. A shared collection
could upload `~/.ssh/id_rsa`.

**Change:** every importer keeps the field as a file field with no file, and
adds a line such as "Upload: choose the file again" to the import's To check
list. That covers Postman, Insomnia, Bruno, HAR, `.http` files (`< path`) and
curl. A file field with no file already fails with its name (gap A2).

**UI:** no new parts. The To check list exists.

**Tests:** for each importer, a field with a path comes in as a file field
with an empty path and a note, and a run of it sends nothing from the disk.

## T2: Digest and NTLM sign-ins

**Transfuse:** Digest and NTLM in the Auth tab, sent by curl itself, and
NTLM as Negotiate on Windows, whose curl has no NTLM.

**Venule today:** `AuthKind` has neither, and a Postman `digest` or `ntlm`
sign-in is lost.

**Change:** add `Digest` and `Ntlm` at the end of `AuthKind`, so stored
values keep their meaning. They use the fields of Basic, with the password
in the keychain. `net.blood` writes `digest` or `ntlm` (`negotiate` on
Windows) and `user = name:password` into curl's settings. Postman import and
export map `digest` and `ntlm`. Code: curl gets `--digest` or `--ntlm`, and
the other languages say what to add. AI tools see `(secret)`.

**UI:** two more lines in the existing Auth menu, with the fields of Basic.

**Tests:** curl settings for both. `tests/server.py` gets a Digest page,
sent to with a right and a wrong password. NTLM needs a Windows server, so
it is tested by hand once.

## S1: A trimmed wgpu that reserves less memory

Blood draws with Metal on macOS and Direct3D 12 on Windows by itself. Only
Linux needs wgpu-native, a library from the wgpu project, over Vulkan.

**Change:** `packaging/linux/wgpu.sh` builds wgpu-native v29.0.1.1 in Docker
with only `vulkan` and `wgsl`, `opt-level=z`, fat LTO, one codegen unit,
`panic=abort` and stripped symbols. That makes it 2.9 MB in place of 7.7 MB,
with the same code. It also sets
`memory_hints: wgt::MemoryHints::MemoryUsage` in `src/conv.rs`, as Blood's
`ui` README suggests, so it reserves 8 and 4 MiB at first in place of 128 and
64 MiB. CI builds it once and keeps it by version and script hash.

**UI:** none.

**Tests:** `tests/drive-linux.sh` passes with it. Memory when idle is
measured before and after.

S3 later takes wgpu out, but S1 helps until then and is a fallback after.

## T3: Replies in other charsets

**Transfuse:** replies follow the server's `charset`, such as `windows-1251`,
`ISO-8859-1`, `Shift_JIS`, `GBK` and UTF-16.

**Venule today:** every reply is read as UTF-8 (`from_utf8_lossy` in
`net.blood`), so those show as `�`. Only Preview's pages follow the charset.

**Change:** decode with Preview's own decoder
(`third_party/page/markup/encoding.blood`), which is in the app already, so
the app grows by almost nothing. It goes by `Content-Type`, then by a byte
order mark. The reply view, search, history, scripts (`pm.response.text()`)
and AI tools get the text. Hex and Save keep the bytes as they came.

**UI:** none.

**Tests:** `tests/server.py` sends the same text in five charsets, and the
reply, a script and `venule run` show it right each time.

## T4: A Sent tab

**Transfuse:** a tab beside the reply shows what went to the server, after
variables, sign-in and cookies were filled in: the address, every header and
the body, for each step of a redirect, with passwords and tokens hidden.

**Venule today:** a reply has timing, but nothing shows the request as sent.

**Change:** curl reports the headers it sends (its verbose `>` lines), and
`net.blood` keeps them for each hop. The body is what Venule gave curl.
Secrets are hidden as for AI tools: sign-in headers, cookies and the values
of Secret variables. History keeps the hidden version with the reply.

**UI:** one tab, Sent, after Headers in the reply's tab row, drawn like the
Headers tab. Nothing else moves.

**Tests:** a redirect shows two hops. A request with a Secret variable never
shows its value. Pictures of the reply tabs before and after.

## S2: The system's SQLite on Linux and macOS

Blood's own SQLite (`bsqlite`) is the largest single part, 2.4 MB. macOS
always has `libsqlite3`, and Linux has it as `libsqlite3-0`.

**Change:** a small module with the calls that `store*.blood` uses (open,
prepare, bind, step, column, finish) over C's `sqlite3_*` on Linux and macOS,
and over `bsqlite` on Windows. The file format is SQLite's either way, so
databases move between them. First check which SQL features the store uses
against the system's SQLite on Ubuntu 24.04 and macOS 15.

**UI:** none.

**Tests:** all store and backup tests with both modules, and one database
opened by each in turn.

## T5: Windows, installers and `.proto` paths

**Transfuse:** a workflow builds, tests and drives the app on Windows,
macOS and Linux, and makes `.deb`, `.rpm`, `.AppImage`, `.msi` and an
installer for Windows.

**Venule today:** the Windows code has never run. Releases are a `.tar.gz`
and a Mac `.dmg`.

**Change, in steps:**

1. Jobs for Windows and macOS in a new workflow, started by hand and by
   release tags, so they don't run on every push.
2. A Windows driver like `tests/drive-linux.sh`, in PowerShell. Fix what it
   finds, at least curl's settings, file dialogs, paths and keys.
3. `.proto` imports: refuse absolute paths, drive letters, `\\` network
   paths and `..` that leave the folder, on every system. On Windows a
   network path can make the computer contact a server chosen by whoever
   wrote the file.
4. `packaging/linux/pack.sh` for `.deb` (xz), `.rpm` (zstd) and `.AppImage`
   (zstd level 22), with `curl`, `libsqlite3-0` (after S2) and Vulkan as
   needs. Then a `.zip` and an installer for Windows.

**UI:** none. Windows may show what needs fixing, and fixes keep the look.

**Tests:** each job runs `blood test` and its driver. Each package is
installed on a clean machine of its kind and started.

## S3: A Vulkan renderer on Linux

Done on `build/linux-vulkan`. Transfuse draws through wgpu on Linux too, so
it had no Vulkan code to take. Blood's Android renderer draws with its own
shaders, which would not give the same pixels as the Linux ones.

**Change:** Venule keeps a copy of Blood's `ui` in `third_party/blood-ui`,
with what is changed listed in its README. `ui/linux/vk_linux.c`,
`vk_pipe_linux.c` and `vk_frame_linux.c` take the place of `wgpu_linux.c`,
2,200 lines in all. They open `libvulkan.so.1` when a window opens, make
Wayland and X11 surfaces, and draw in `wgpu_linux.c`'s order. The shaders are
Blood's own, compiled to SPIR-V once with the options wgpu uses, so nothing
compiles shaders while the app starts. The best home for the change is still
a pull request to `anomalyco/blood`, and the copy goes once Blood has it.

**Size:** the program grows by 30 KB, to 9.64 MB, and the 2.9 MB library no
longer goes with it: 12.5 MB in all becomes 9.6 MB. The window takes 8 MB
less memory, 149 MB in place of 157 MB right after it starts.

**Tests:** 160 tests pass. Against a build of Blood's own `ui`, under Xvfb
with Mesa's lavapipe: the 18 pictures of `tests/drive-linux.sh`, 32 more of
every page, menu and setting in the dark and light theme, four window
sizes, and a headless frame with boxes, text and a picture are the same to
the pixel. Only a clock, a time in ms and the program's own path differ.
Not tried here: Wayland, a translucent window, and Intel, AMD and Nvidia
drivers.

## T6: Smaller items

- **Postman backup zip** (`feature/postman-backup-zip`, 1-2 days): the zip
  that Postman's Export Data sends. Every collection comes in, and its
  environments are picked as for one collection, in the same import page.
  This needs a zip reader: the inflate in Blood's `image` package if it can
  be called, or a small one.
- **curl `--json`** (`fix/curl-json-accept`, an hour): a pasted
  `curl --json` gets `Accept: application/json` unless it sets its own, as
  curl does.
- **Text settings** (`feature/text-settings`, 1 day): wrap long lines, and
  indent JSON by 2 or 4 spaces or a tab, as rows on Settings, General.

## S4: Packed shaders on macOS

Blood's `ui` keeps its Metal shaders as arrays in C headers, about 166 KB.
Packed with LZMA and unpacked by the system's Compression framework the
first time, through clang's `-ivfsoverlay`, the package itself stays as it
is. With LLVM's `ld64.lld`, `packaging/build.sh` already does the rest on a
Mac. This needs a Mac to measure and test, so it is last.

## What Venule keeps as it is

Venule does these better than Transfuse, so nothing is taken from it here:
JavaScript tests and scripts in place of check rules, secrets in the
keychain in place of plain files, the limits on AI tools, mock servers with
rules, a runner that sends up to 50 at once with JUnit results, more
import formats, encrypted backups, and curl's settings sent through stdin.

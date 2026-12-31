<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)"
      srcset="docs/brand/venule-lockup-dark.svg">
    <img alt="Venule, REST client" height="96"
      src="docs/brand/venule-lockup-light.svg">
  </picture>
</h1>

A desktop REST and API client written in [Blood](https://blood-lang.org). It
works offline, needs no account and keeps your requests on your computer.

![Venule showing a reply](docs/venule.gif)

> **Early version.** Tested on Linux x64 and on macOS 26 with Apple silicon.
> The Windows code has never been run.

## Download

Get it from [the releases](https://github.com/ssraavi/venule/releases/latest).

**Mac** with Apple silicon, macOS 15 or newer: unpack the zip and move
`Venule.app` to Applications. It isn't signed with an Apple Developer ID, so
macOS doesn't open it at first. If you trust it, allow it once:

```sh
xattr -dr com.apple.quarantine /Applications/Venule.app
```

**Linux** x64, Ubuntu 24.04 or as new, with a Vulkan driver:

```sh
sudo apt install curl zenity libsecret-tools openssl libsqlite3-0
tar xzf venule-0.4.0-linux-x64.tar.gz
./venule-0.4.0-linux-x64/venule
```

## What it does

- **Requests:** query, headers and JSON, text, form, multipart, file and
  GraphQL bodies, with a timeout, redirects and certificate checks per
  request, and any method you type
- **GraphQL:** names from the schema are offered as you type, and its types
  can be looked through and searched
- **Other protocols:** WebSocket, live event streams, and gRPC with the
  schema from the server's reflection or a `.proto` file. On Linux and macOS
  a call can stay open while messages go both ways.
- **Tabs** that are still there after a restart, and a command palette
- **Folders:** nested, with a sign-in and variables for everything inside.
  Drag requests and folders to put them in order, or duplicate them.
- **Search** in names, addresses, headers, bodies and scripts, or for a tag
  with `#name`
- **Variables:** `{{name}}` from an environment, folders, the workspace or
  the globals of every workspace. The nearest one wins: environment, then
  inner to outer folders, then workspace, then globals. Names are offered
  as you type `{{`, and a value in a reply can be saved as one.
- **Environments** in groups, for every collection or for only one
- **Sign-ins:** bearer, basic, Digest, NTLM, API key, AWS Signature V4 and
  OAuth 2.0 with client credentials, a password, a refresh token or the
  browser (PKCE). On Windows, NTLM goes as Negotiate, as its curl has no NTLM.
- **Scripts** in JavaScript before a request and after its reply, with the
  common parts of Postman's `pm`: `pm.test`, `pm.expect`, `pm.response`,
  `pm.environment` and more. They can send other requests, send theirs
  again and choose the next request of a run, as shown
  [below](#scripts-that-send-requests).
- **Runner:** a whole folder, many times or once for each row of a CSV or
  JSON file, up to 50 side by side, with results as JUnit XML or JSON.
  Click a result to see its reply and tests. Also on the command line.
- **Replies:** readable JSON, filters, hex, how long each part of the call
  took, and web pages in your browser with their scripts turned off. Text is
  read in the charset that the server names, such as `windows-1251`,
  `Shift_JIS`, `GBK` or UTF-16, and Save keeps the bytes as they came. Sent
  shows each request as it went, after a redirect too, with its variables,
  sign-in and cookies filled in and its secrets hidden. Long lines can wrap,
  and JSON can be indented by 2 or 4 spaces or a tab.
- **Mock servers** on your computer, from a folder or from scratch
- **Workspace settings:** a proxy, a client certificate, headers for every
  request and cookies
- **History:** the last 500 requests of each workspace, or as many as you
  choose, with their replies. Search it, or pick two to see what changed.
- **Import:** Postman, also the zip that its Export Data makes with every
  collection and environment, OpenAPI 3 and Swagger 2, HAR, Insomnia, Bruno,
  `.http` files, curl commands and Restman's database. You see what is in it
  first, and choose what to keep, replace or skip. A file to upload that an
  import or a pasted curl command names is left out, and you choose it
  yourself.
- **Export:** Postman v2.1, OpenAPI, HAR and curl, without secrets
- **Code:** cURL, JavaScript, Python, Go, Rust, PHP, Java, C# and Ruby
- **Plugins** in JavaScript that write code, import or export
- **Sync** with a folder of readable files, for Git, without secrets
- **Backup** of everything, encrypted with a password
- **Text tools:** Base64, URLs, JSON, JWT, hashes, hex and times

| Keys | Does |
|---|---|
| Enter in the address, or Ctrl-Enter anywhere | Sends |
| Ctrl-K | Finds a command or a request |
| Ctrl-N or Ctrl-T | Opens a new request in a tab |
| Ctrl-W | Closes the tab |
| Ctrl-S | Saves. Changes to saved requests also save themselves. |
| Escape | Cancels |

Use Command instead of Ctrl on a Mac. Command-Shift-W closes the window there.
Settings, at the bottom left, has a page to change the shortcuts. Its General
page has the text size, and can look for a newer version on GitHub, which it
only does when you ask or turn it on.

Preview, beside a reply's other tabs, shows pictures, and JSON as tables. What
is inside a value opens with a click, and the line above leads back. Web pages
and SVG are drawn there by the layout and paint parts of
[Blood Browser](https://github.com/context-dot-dev/blood-browser), which are
built into Venule. A page shows at once, and again when what it links to has
come: its style sheets, pictures and web fonts. They are fetched with the
proxy and certificate check of the request, and none of its headers, cookies
or sign-in. Each file gets 4 seconds and 10 MB, and a page at most 300 files.
Scripts don't run, and frames stay empty. Open in browser shows a page in
yours.

Everything works without a mouse. Tab goes from one thing to the next, the
arrows go through lists, menus and tabs, Enter opens and Escape closes. On the
edge between a request and its reply, the arrows move it.

## Scripts that send requests

`pm.sendRequest` sends a saved request of the same collection by its name, or
a request that the script writes out, and gives its reply to a callback, or
as a promise for `await`. A saved request goes with its own sign-in, scripts
and tests, and what its scripts set is there from the reply on. A written-out
request has no sign-in of its own, and its `{{variables}}` are filled in. Both
go through the workspace's proxy, certificates and shared headers, in the
window, with `venule run` and over MCP.

`pm.execution.retry({max: 3, delay: 500, after: 'Get token'})`, in the script
after the reply, sends the request again with the variables as they are now,
up to `max` more times. With `after`, it sends that saved request first, and
stops if it fails. `pm.info.attempt` is 1 the first time.
`pm.execution.setNextRequest('Name')` picks the next request of a folder run,
and `null` ends this turn of it.

A token that ran out, fetched again before one more try:

```js
// The script after the reply of the query.
if (pm.response.code === 400 || pm.response.code === 401) {
  pm.execution.retry({max: 1, after: 'Get token'});
}
```

Here "Get token" is a saved `POST {{base}}/token/` with a form body of
`grant_type=client_credentials`, `client_id={{client_id}}` and
`client_secret={{client_secret}}`, and this script after its reply:

```js
pm.environment.set('access_token', pm.response.json().access_token);
```

The same with `pm.sendRequest`, which also lets the script look at the reply:

```js
if (pm.response.code === 400) {
  pm.sendRequest('Get token', (err, res) => {
    if (!err && res.code === 200) pm.execution.retry({max: 1});
  });
}
```

Or a written-out request, with Postman's fields:

```js
const res = await pm.sendRequest({
  url: '{{base}}/token/', method: 'POST',
  body: {mode: 'urlencoded', urlencoded: [
    {key: 'grant_type', value: 'client_credentials'},
    {key: 'client_id', value: '{{client_id}}'},
    {key: 'client_secret', value: '{{client_secret}}'}]}
});
pm.environment.set('access_token', res.json().access_token);
```

A script runs without the network, so when it sends a request, Venule sends
it and runs the script again from the start with the reply. The script should
send the same requests each time, and `Math.random` and `Date.now` give the
same values each time for that. A script can send 10 requests, they can go 3
deep, a request can be sent again 10 times, and `setNextRequest` can choose
1000 requests in one turn. A request with a secret in it goes only over HTTPS,
or to this computer, to a host that a request of the collection goes to.

## On the command line

```sh
venule run "My collection" --environment Staging --junit results.xml
venule run collection.json --data users.csv --bail
venule run collection.json --folder "Users / Admin" --method GET --dry-run
```

A request with a `{{name}}` that has no value fails instead of going out;
`--allow-unset` sends it as it is. `--dry-run` shows what each request would
send, and sends nothing. The exit status is 1 if a request or a test failed,
and 2 for a mistake. `venule run --help` lists the options.

## With AI tools

Claude Code, Cursor and other tools that speak MCP can use your saved requests:
find them, look at them, send them and run a collection; make, change, move
and delete requests, folders, environments and variables; and import and
export files.
Settings, AI tools has what to copy. For Claude Code it is:

```sh
claude mcp add venule -- /path/to/venule mcp
```

- They get `(secret)` in place of secrets: variables marked **Secret**, sign-ins
  and headers such as `Authorization`. Requests still use the real ones.
- They can't send a saved request to another server than its own. A request
  they add or change can use a secret only to go over HTTPS to a server that
  its collection already uses, and they can't change a variable that says
  where such a request goes.
- The first time one wants to save a request that uses a secret, Venule asks
  you once, with **Allow** in the window or under Settings, AI tools, for
  each workspace.
- A file field they add has no file. You choose it in Venule.
- What they send is in the history, and shows in an open window.
- A reply goes to the AI tool as it came, without the secrets Venule knows. A
  token that a server gives out in a reply is not one of those.

To test an MCP server, choose `MCP` as the method and type its address. **Get
its tools** asks what it can do, and Send calls the tool you choose. This works
over HTTP, not with servers that are started as a program.

## Where things are kept

- Requests, environments and history are in one SQLite file: in
  `~/.local/share/venule` on Linux, `~/Library/Application Support/Venule` on
  macOS and `%APPDATA%\Venule` on Windows. Set `VENULE_HOME` to use another
  folder.
- Sign-in secrets and variables marked **Secret** go to the system keychain,
  not to that file. This needs `secret-tool` on Linux. Without a keychain, and
  always on Windows, they last until you quit.
- Replies are stored in the history as they came, and headers as you typed
  them. A token in either one is in the file.

Requests are sent by the system's `curl`, because Blood's own TLS is early and
unaudited.

Secure WebSockets go through `openssl` for the same reason. Scripts and
plugins run in QuickJS, in a process of their own that has no files and no
network, for up to a few seconds.

If macOS keeps Venule from a file in Documents, Desktop or Downloads, allow
the folder in System Settings, Privacy & Security, Files and Folders. If you
start Venule from a terminal, it is the terminal that needs this.

## Build

You need Blood 0.0.28 and Clang 19 or newer. On Linux you also need a Vulkan
driver, `wgpu-native` v29 in `/usr/local` and the development packages listed
in [the workflow](.github/workflows/check.yml).

```sh
blood test
packaging/build.sh
```

That puts the app in `build/venule`, as small as it gets. With LLVM's linker
beside your Clang, `ld.lld` on Linux or `ld64.lld` on a Mac, the C code is
built for size and the whole program is optimized at once. On Linux that
makes it about 2.3 MB smaller. Without the linker it builds as before.

On Linux, `packaging/linux/wgpu.sh FOLDER` builds the graphics library that
goes with the app, in Docker: wgpu-native with only Vulkan and WGSL, built
for size, 2.9 MB in place of 7.7 MB. It also reserves GPU memory in small
blocks, 8 and 4 MiB at first in place of 128 and 64 MiB. Without Docker,
`packaging/linux/wgpu-build.sh FOLDER` does the same with your Rust, Clang
and git.

At run time, Linux needs `curl` and the system's SQLite (`libsqlite3-0`),
plus `zenity` for file dialogs and `secret-tool` for secrets and `openssl`
for secure WebSockets. A Mac needs OpenSSL from Homebrew for those, as its
own can't check a server's name. SQLite comes with macOS. On Windows, Venule
uses Blood's own SQLite, built into the app.

To make a `.deb`, an `.rpm` and an `.AppImage` in `build/` from a release
folder like the one the workflow makes, with `dpkg-deb`, `rpmbuild` and
`appimagetool` where you have them:

```sh
packaging/linux/pack.sh build/venule-linux
```

On Windows, `packaging\windows\pack.ps1 build\venule.exe` makes a `.zip`,
and with Inno Setup 6 an installer that needs no administrator.
`tests\drive-windows.ps1` uses the window as the Linux driver does. The
Platforms workflow, started by hand or by a release tag, builds and tests on
all three systems and installs each Linux package on a clean machine.

To make `build/Venule.app` on a Mac, with its icon:

```sh
packaging/macos/bundle.sh
```

To make it and put it in `build/Venule-VERSION.dmg`, with a link to
Applications to drag it to:

```sh
packaging/macos/dmg.sh
```

To use the real window like a person would, on a virtual screen:

```sh
pip install -r tests/requirements.txt
python3 tests/server.py &
python3 tests/ws_server.py &
python3 tests/grpc_server.py &
xvfb-run -a -s '-screen 0 1280x840x24' dbus-run-session -- \
  tests/drive-linux.sh build/venule /tmp/pictures
```

## Source

| File | Holds |
|---|---|
| `model`, `vars`, `call`, `aws`, `oauth` | Requests and their calls |
| `net`, `socket`, `grpc`, `mcp_call`, `live`, `remote`, `mock`, `news` | The network, and curl |
| `script`, `native`, `flow`, `lanes` | Scripts, and running many requests |
| `shell`, `postman`, `formats`, `export`, `tree`, `incoming`, `files` | Import and export |
| `graphql` | GraphQL schemas |
| `codegen`, `tools` | Code in nine languages, and the text tools |
| `preview` | Replies as pictures, pages and tables |
| `store*`, `vault`, `backup` | The database, the keychain, sync and backup |
| `code` | The text editor |
| `app`, `update`, `more`, `places`, `organize`, `tabs`, `tasks`, `suggest`, `keys`, `engine` | What the window does |
| `view*`, `style`, `icons`, `pick` | What it shows |
| `cli`, `main` | The command line, and the start |
| `serve` | What AI tools can use |

## License

[MIT](LICENSE). What Venule is built with keeps its own licenses, which are in
[THIRD_PARTY_LICENSES](THIRD_PARTY_LICENSES). Both files go with every copy of
the app.

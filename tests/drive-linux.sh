#!/bin/bash
# Uses Venule like a person would, on a virtual screen, beside
# tests/server.py, tests/ws_server.py and tests/grpc_server.py. Run it as:
#   xvfb-run -a -s '-screen 0 1280x840x24' dbus-run-session -- \
#     tests/drive-linux.sh build/venule /tmp/pictures
set -eu
app=$(realpath "$1") out=$2 here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"
HOME=$(mktemp -d) VENULE_HOME=$(mktemp -d)
export HOME VENULE_HOME
export NO_PROXY=localhost,127.0.0.1 no_proxy=localhost,127.0.0.1
# Stands in for the browser. It goes on until the sign-in is over, as some
# browsers do.
mkdir "$HOME/bin"
printf '#!/bin/sh\ncurl -sL "$1" > "$HOME/browser"\n' > "$HOME/bin/xdg-open"
chmod +x "$HOME/bin/xdg-open"
PATH=$HOME/bin:$PATH
printf pw | gnome-keyring-daemon --unlock --components=secrets >/dev/null 2>&1
openbox 2>/dev/null & wm=$!
pid=
trap 'kill $wm $pid 2>/dev/null || true' EXIT
sleep 1

start() {
    "$app" & pid=$!
    win=
    for _ in $(seq 60); do
        win=$(xdotool search --onlyvisible --name '^Venule$' | head -1) || true
        [ -z "$win" ] || break
        sleep .5
    done
    [ -n "$win" ] || fail 'opening the window'
    xdotool windowactivate --sync "$win"
    # An empty window has next to no colors.
    for _ in $(seq 60); do
        [ "$(page %k)" -lt 8 ] || break
        sleep .5
    done
    still
}
# A number for what the page shows, below its first two lines.
page() {
    import -window root png:- |
        convert png:- -crop 900x640+300+130 +repage -format "$1" info:
}
# Waits until the page looks different from before.
changed() {
    for _ in $(seq 50); do
        [ "$(page '%#')" = "$1" ] || { still; return; }
        sleep .1
    done
    fail "$2"
}
# Waits until the page stays the same, but not for ever: a caret blinks.
still() {
    local was='' now
    for _ in $(seq 10); do
        now=$(page '%#')
        [ "$now" != "$was" ] || return 0
        was=$now
        sleep .2
    done
}
shot() { import -window root "$out/$1.png"; }
click() {
    xdotool mousemove --window "$win" "$1" "$2"
    sleep .2; xdotool click 1; sleep .6
}
key() { xdotool key --clearmodifiers "$1"; sleep .5; }
say() { xdotool type --delay 25 "$1"; sleep .4; }
paste() { xclip -selection clipboard < "$1"; key ctrl+v; }
# What the reply pane holds, by way of the clipboard.
reply() {
    click 800 600; key ctrl+a; key ctrl+c
    timeout 5 xclip -o -selection clipboard
}
fail() { shot failed; echo "FAILED: $1"; exit 1; }
# Picks a command or a request by its name.
find_() {
    local was
    was=$(page '%#'); key ctrl+k; changed "$was" 'opening the palette'
    was=$(page '%#'); say "$1"; changed "$was" "finding $1"
    key Return; sleep .6
}
import_() {
    find_ import; click 700 200; paste "$1"
    # The first click shows what is in it, the second one imports it.
    click 1180 71; sleep 1; click 1180 71; sleep 1
}
# Picks the method that is this far down the menu.
method() { click 360 152; click 360 "$1"; }
has() { reply | grep -qF -- "$1" || fail "$2"; }

start
import_ "$here/collection.json"
shot import

click 120 169                           # Users comes in folded
click 150 192                           # Users / Add a user
key ctrl+Return; sleep 1
has '日本語 é' 'sending an imported body'
has '"X-Shop": "1"' 'sending an imported header'
shot sent

click 44 132; click 293 68              # A new environment
shot environment
click 420 155; say token; click 700 155; say s3cr3t-value
click 1180 161; sleep 1.5               # Plain becomes secret
shot secret
click 1123 24; shot menu; click 1123 93 # Use it
click 44 80; click 150 192; key ctrl+Return; sleep 1
has 'Bearer s3cr3t-value' 'the folder sign-in with a secret variable'
click 614 468; sleep .5; shot code      # Code
click 369 468

click 150 220; key ctrl+Return; sleep 1
has 'Basic YWRhOmh1bnRlcjItc2VjcmV0' 'a request with its own sign-in'
click 150 136; shot folder

key ctrl+n; click 700 152
printf %s "curl -X PATCH 'localhost:8765/c?q=1' -d a=1" |
    xclip -selection clipboard
key ctrl+v
shot curl
key ctrl+Return; sleep 1
has '"method": "PATCH"' 'a pasted curl command'
key ctrl+s; sleep .5

import_ "$here/scripts.json"
find_ 'GET First'; key ctrl+Return; sleep 1.5
has '"X-Pre": "yes"' 'a script before a request'
click 559 468; sleep .5; shot tests
has 'PASS  the status' 'a test after a reply'
click 369 468

find_ 'GET Browser'; click 547 196; click 598 278; sleep 3; shot oauth
key ctrl+Return; sleep 1.5
has 'Bearer for-authorization_code-c0de' 'signing in through the browser'
find_ 'GET Client'; key ctrl+Return; sleep 1.5
has 'Bearer for-client_credentials' 'signing in with client credentials'

key ctrl+n; say localhost:8765/events; key ctrl+Return; sleep 1.7; shot live
so_far=$(reply)
case $so_far in
*'tick 7'*) fail 'an event stream came all at once' ;;
*'data: tick 0'*) ;;
*) fail 'an event stream while it still comes in' ;;
esac
key Escape

key ctrl+n; say ws://localhost:8766; method 406; key ctrl+Return; sleep 1
click 495 196; click 700 280; say 'hi there'; click 1180 238; sleep 1
shot socket
has '<- echo hi there' 'a WebSocket'
key ctrl+Return; sleep .5

key ctrl+n; say http://127.0.0.1:8768; method 436; click 495 196
click 472 238; sleep 1.5; key ctrl+Return; sleep 1.5; shot grpc
has '"sizes"' 'gRPC by way of reflection'

find_ 'mock servers'; click 1160 71; sleep .5; click 1167 71; sleep 1
curl -s http://127.0.0.1:4010/hello | grep -q '"ok"' || fail 'a mock server'
sleep .5; shot mock

find_ backup; click 700 138; say long-enough
click 1169 71; sleep 3; shot dialog
key ctrl+a; say "$VENULE_HOME/all.backup"; key Return; sleep 4; shot backup
head -c 200 "$VENULE_HOME/all.backup" >/dev/null || fail 'a backup'
if grep -q 'localhost' "$VENULE_HOME/all.backup"; then
    fail 'a backup that anyone can read'
fi
click 44 184; sleep .5; shot history

# Replies are kept as they came, and this server repeats what it got.
if sqlite3 "$VENULE_HOME/venule.db" 'SELECT data FROM requests
        UNION ALL SELECT vars FROM environments
        UNION ALL SELECT request FROM history
        UNION ALL SELECT value FROM settings' |
        grep -E 's3cr3t|hunter2|shh-secret|for-client'; then
    fail 'a secret in the database'
fi

xdotool key --clearmodifiers alt+F4; sleep 2
if kill -0 "$pid" 2>/dev/null; then fail 'closing'; fi
"$app" run Scripts | tee "$out/run.txt" | grep -q ', 0 failed. 2 tests, 0' ||
    fail 'the command line'
start
shot restarted
find_ 'Add a user'; key ctrl+Return; sleep 1
has 'Bearer s3cr3t-value' 'the secret after a restart'

# The first line of this reply ends with a yellow face, in colour.
key ctrl+n; say localhost:8765/text/utf-16; key ctrl+Return; sleep 1.5
shot emoji
yellow=$(convert "$out/emoji.png" -crop 300x22+380+520 +repage -fuzz 15% \
    -fill black +opaque '#fcc21b' -fill white -opaque '#fcc21b' \
    -format '%[fx:int(w*h*mean+.5)]' info:)
[ "$yellow" -ge 10 ] || fail "a colour emoji ($yellow yellow pixels)"
has 'Grüße 😀' 'the text of a reply with an emoji'
echo 'Everything worked'

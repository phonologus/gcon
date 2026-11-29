#!/bin/sh
# The web display server's HTTP side (graphics/design/design.md, "The
# web server"), with curl for a browser: a program (tests/web/web.icn)
# opens a window; the page is served with the windows in it; the secret
# and the Host are required; frames?all is the window, its title and
# its pixels; a long poll for frames answers when the program draws;
# posted events reach the program as Icon's; and the page is told when
# the program ends. The drawing itself is checked by graphics.sh,
# ref.sh and window.sh with GCONGRAPHICS naming this server.
#
#   tests/web.sh
#
# Needs gcon ($GCON, or built from $GCONSRC, default this checkout), the
# web server (../libexec/gcon-graphics-web), and curl.
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
vm=${VM:-$here/bin/gcon-vm}
src=$(cd "${GCONSRC:-$here/..}" && pwd) || exit 2
W=$src/libexec/gcon-graphics-web
command -v curl >/dev/null || { echo "web: no curl: not checked"; exit 0; }
[ -x "$W" ] || { echo "web: no web server ($W): not checked"; exit 0; }
tmp=$(mktemp -d)
pid=
trap '[ -n "$pid" ] && kill $pid 2>/dev/null; rm -rf "$tmp"' EXIT
if [ -z "${GCON:-}" ]; then
	${CC:-cc} -std=c11 -O2 -DGCON_VERSION='"test"' -I"$src/vm/src" -o "$tmp/gcon" "$src"/src/*.c "$src/vm/src/gen_tables.c" || exit 2
	GCON=$tmp/gcon
fi
cp "$here/tests/web/web.icn" "$tmp/"
(cd "$tmp" && "$GCON" build -o web web.icn) || exit 2
fail=0
bad() {
	echo "web: $*" >&2
	fail=1
}

# words FILE: a frames message as one unsigned 32-bit word a line
words() { od -A n -t u4 -v "$1" | tr -s ' ' '\n' | sed '/^$/d'; }

# item FILE KIND: the words of the first item of KIND in a frames
# message, its kind first (titles' bytes counted out)
item() {
	words "$1" | awk -v want="$2" '
	{ w[++n] = $1 }
	END {
		p = 2
		for (i = 0; i < w[1]; i++) {
			k = w[p]; s = p
			if (k == 1) p += 7 + int((w[p + 6] + 3) / 4)
			else if (k == 2) p += 6 + w[p + 4] * w[p + 5]
			else if (k == 3) p += 2
			else p += 1
			if (k == want) { for (j = s; j < p; j++) print w[j]; exit }
		}
	}'
}

(cd "$tmp" && GCONGRAPHICS=$W GCONWEB=file:$tmp/url "$vm" ./web >out 2>&1) &
pid=$!
i=0
while [ ! -s "$tmp/url" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
[ -s "$tmp/url" ] || { echo "web: the server gave no address" >&2; exit 1; }
U=$(cat "$tmp/url")
hostport=$(echo "$U" | cut -d/ -f3)
code() { curl -s -o "$tmp/body" -w '%{http_code}' "$@"; }

# the page, with the windows in it; and the guards
[ "$(code "$U")" = 200 ] || bad "the page: not 200"
grep -q 'window.initialFrames = "' "$tmp/body" || bad "the page came without its windows"
[ "$(code "http://$hostport/0123456789abcdef0123456789abcdef/")" = 404 ] || bad "a wrong secret: not 404"
[ "$(code -H 'Host: example.com' "$U")" = 403 ] || bad "a wrong Host: not 403"
[ "$(code -H "Host: localhost:${hostport#*:}" "$U")" = 200 ] || bad "Host localhost: not 200"
[ "$(code -H 'Host: localhost.example.com:80' "$U")" = 403 ] || bad "Host localhost.example.com: not 403"
[ "$(code "${U}nothing")" = 404 ] || bad "an unknown path: not 404"

# every window, whole: the window, then its pixels (a red rectangle at
# 10,10, 80 by 50, on white)
[ "$(code "${U}frames?all")" = 200 ] || bad "frames?all: not 200"
cp "$tmp/body" "$tmp/all"
set -- $(item "$tmp/all" 1)
[ "${2:-} ${3:-} ${4:-} ${5:-}" = "1 200 120 1" ] || bad "the window: id, size, visible: ${2:-} ${3:-} ${4:-} ${5:-}"
title=$(dd if="$tmp/all" bs=1 skip=32 count=8 2>/dev/null)
[ "$title" = "web test" ] || bad "the window's title: $title"
item "$tmp/all" 2 >"$tmp/px"
set -- $(head -6 "$tmp/px")
[ "${2:-} ${3:-} ${4:-} ${5:-} ${6:-}" = "1 0 0 200 120" ] || bad "the pixels: id, area: ${2:-} ${3:-} ${4:-} ${5:-} ${6:-}"
pixel() { sed -n "$((7 + $2 * 200 + $1))p" "$tmp/px"; }
[ "$(pixel 20 20)" = 16711680 ] || bad "pixel 20,20: $(pixel 20 20), not red"
[ "$(pixel 150 100)" = 16777215 ] || bad "pixel 150,100: $(pixel 150 100), not white"

# a long poll, answered when the program draws: "d" draws a blue
# square at 100,10, 20 by 20
curl -s -o "$tmp/poll" "${U}frames" &
cpid=$!
sleep 0.3
printf '1 1 100 5 5 0\n' | curl -s -o /dev/null --data-binary @- "${U}events"
wait $cpid
item "$tmp/poll" 2 >"$tmp/px2"
set -- $(head -6 "$tmp/px2")
x=${3:-0} y=${4:-0} w=${5:-0}
[ "$x" -le 100 ] && [ "$y" -le 10 ] && [ $((x + w)) -ge 120 ] || bad "the long poll's pixels: area ${3:-} ${4:-} ${5:-} ${6:-}"
[ "$(sed -n "$((7 + (15 - y) * w + 110 - x))p" "$tmp/px2")" = 255 ] || bad "after d, pixel 110,15 is not blue"

# the end: a page waiting is told (asking again, as the page does, after
# being told of the window's closing)
(for i in 1 2 3 4 5; do
	curl -s -o "$tmp/end.$i" "${U}frames" || break
	[ -n "$(item "$tmp/end.$i" 4)" ] && break
done) &
cpid=$!
sleep 0.3
printf '1 3 1 30 40 0\n1 4 1 30 40 0\n1 2 65361 0 0 1\n1 1 113 0 0 0\n' | curl -s -o /dev/null --data-binary @- "${U}events"
wait $cpid
wait $pid
status=$?
pid=
[ $status = 0 ] || bad "the program's exit status: $status"
told=
for f in "$tmp"/end.*; do [ -n "$(item "$f" 4)" ] && told=1; done
[ "$told" ] || bad "the page was not told the program ended"
printf 'event "d" at 5,5\nevent -1 at 30,40\nevent -4 at 30,40\nevent 65361 at 0,0\n' >"$tmp/want"
cmp -s "$tmp/out" "$tmp/want" || { bad "the program's events:"; diff "$tmp/want" "$tmp/out" >&2; }
[ $fail = 0 ] && echo "web: pass"
exit $fail

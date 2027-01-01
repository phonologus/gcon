#!/bin/sh
# The language server's test: gcon lsp is its own oracle. Sessions are
# made by tests/lspsession.c: basic (initialize, open a file, document
# symbols in both forms, formatting, semantic tokens, shutdown) and
# features (also hover, definition, references, highlights, signature
# help, completion, prepare rename and rename at every STEPth
# identifier, then workspace symbols).
#
#   - Golden: features sessions on probes in the repository (listed
#     below, each with its STEP; completion at every fifth position),
#     whose replies are recorded in src/tests/lsp/PATH.golden (the
#     repository's path written as ROOT); src/tests/lsp/docs.gcn hovers
#     the reference's entries (doc/ref).
#   - For every source file of the corpus (gcon's library and tests,
#     Gcon's, and Icon's, as .icn files: the Icon tree beside the
#     checkout, ../icn and the oracle's .icn probes): a basic session, and
#     for every tenth file a features session (FULL=1: every file, and
#     basic sessions in both symbol forms), must get a reply to every
#     request, with nothing on standard error and exit status 0.
#   - gcon's literals: the diagnostics for the probes in src/tests/lit
#     must be the errors gcon build reports.
#
#   src/tests/lsp.sh            check
#   src/tests/lsp.sh -update    rewrite the golden files
#
# JOBS workers share the corpus (default: one per CPU); SANITIZE=1
# builds gcon with the address and undefined-behaviour sanitizers.
set -u
# gcon exits without freeing what it built, as icont does: no leak checks
# (ASan makes them on Linux, by default)
export ASAN_OPTIONS=detect_leaks=0${ASAN_OPTIONS:+:$ASAN_OPTIONS}
here=$(cd "$(dirname "$0")/../.." && pwd)
gold=$here/src/tests/lsp
update=
[ "${1:-}" = -update ] && update=1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
CC=${CC:-cc}
if [ "${SANITIZE:-}" = 1 ]; then
	flags="-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all"
else
	flags="-O2"
fi
$CC -std=c11 $flags -DGCON_VERSION='"test"' -I"$here/vm/src" -o "$tmp/gcon" "$here"/src/*.c \
	"$here/vm/src/gen_tables.c" || exit 2
$CC -std=c11 -O1 -I"$here/vm/src" -o "$tmp/lspsession" "$here/src/tests/lspsession.c" "$here/src/json.c" \
	"$here/src/util.c" "$here/src/token.c" "$here/src/lexer.c" || exit 2
GCONROOT=$here
LC_ALL=C
export GCONROOT LC_ALL
unset IPATH LPATH
fail=0

# Golden sessions: FILE STEP.
gn=0 gfail=0
while read -r rel step; do
	gn=$((gn + 1))
	srcf=$here/$rel
	LSPCOMPLETE=5 "$tmp/lspsession" features "$srcf" "$step" >"$tmp/g.sess"
	"$tmp/gcon" lsp <"$tmp/g.sess" 2>&1 | "$tmp/lspsession" split |
		sed "s|$(cd "$tmp" && pwd -P)/mirror|ROOT|g; s|$tmp/mirror|ROOT|g; s|$here|ROOT|g" >"$tmp/g.out"
	want=$gold/$rel.golden
	if [ "$update" ]; then
		mkdir -p "$(dirname "$want")"
		cp "$tmp/g.out" "$want"
	elif ! cmp -s "$want" "$tmp/g.out"; then
		gfail=$((gfail + 1))
		echo "GOLDEN $rel"
		diff "$want" "$tmp/g.out" | cut -c1-300 | head -6
	fi
done <<'EOF'
src/tests/lsp/docs.gcn 1
src/tests/lsp/usets.gcn 2
src/tests/lsp/libgate.gcn 1
src/tests/lit/literals.gcn 3
src/tests/sema/builtins.icn 4
src/tests/sema/keywords.icn 3
src/tests/sema/redecl.icn 3
src/tests/sema/reach.icn 4
src/tests/sema/link2/a.icn 2
src/tests/sema/gconnames.icn 1
vm/tests/programs/link.gcn 2
src/tests/vet/selflink.gcn 3
EOF
if [ "$update" ]; then
	echo "lsp: $gn golden sessions rewritten"
else
	echo "lsp: $gn golden sessions, $gfail differ"
fi
fail=$((fail + gfail))

# The corpus.
# Icon's, as .icn files, read as Icon (the corpus, a link to each tree)
mkdir -p "$tmp/corpus/src/tests"
[ -d "$here/../icon" ] && ln -s "$here/../icon" "$tmp/corpus/icon"
[ -d "$here/../icn" ] && ln -s "$here/../icn" "$tmp/corpus/icn"
for d in pp sema compile; do ln -s "$here/src/tests/$d" "$tmp/corpus/src/tests/$d"; done
{
	find -L "$tmp/corpus" -name '*.icn' -not -path '*/.git/*'
	find "$here/lib" "$here/progs" "$here/experiments" "$here/vm/tests" "$here/src/tests" -name '*.gcn'
} | sort >"$tmp/list"

# check SESSION: run it, writing "ok N" (N requests answered) or a problem.
check() {
	"$tmp/gcon" lsp <"$1" 2>"$w.err" | "$tmp/lspsession" split >"$w.out"
	s=$?
	want=$(grep -o '"jsonrpc":"2.0","id":' "$1" | wc -l | tr -d ' ')
	got=$(grep -c '^{"jsonrpc":"2.0","id":' "$w.out")
	if [ "$s" != 0 ] || [ -s "$w.err" ] || [ "$want" != "$got" ]; then
		echo "PROBLEM $f ($2): status $s, $got of $want requests answered, $(head -1 "$w.err")"
	else
		echo "ok $got"
	fi
}

# work LIST OUT: run the sessions for LIST's files, results to OUT.
work() {
	w=$2.tmp
	n=0
	while read -r f; do
		n=$((n + 1))
		"$tmp/lspsession" basic "$f" 1 >"$w.sess" || continue
		check "$w.sess" basic
		if [ "${FULL:-}" = 1 ]; then
			"$tmp/lspsession" basic "$f" 0 >"$w.sess" && check "$w.sess" "basic, flat symbols"
		fi
		if [ "${FULL:-}" = 1 ] || [ $((n % 10)) = 0 ]; then
			"$tmp/lspsession" features "$f" "${STEP:-7}" >"$w.sess" && check "$w.sess" features
		fi
	done <"$1" >"$2"
}
jobs=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}
awk -v n="$jobs" -v d="$tmp" '{ print > (d "/part" (NR % n)) }' "$tmp/list"
for part in "$tmp"/part*; do
	work "$part" "$part.res" &
done
wait
cat "$tmp"/part*.res >"$tmp/results"
grep '^PROBLEM' "$tmp/results"
problems=$(grep -c '^PROBLEM' "$tmp/results")
echo "lsp: $(grep -c '^ok' "$tmp/results") corpus sessions," \
	"$(awk '/^ok / { n += $2 } END { print n + 0 }' "$tmp/results") requests answered; $problems problems"
fail=$((fail + problems))

# gcon's literals: the diagnostics are gcon build's errors.
lfail=0
for f in "$here"/src/tests/lit/*.gcn; do
	(cd "$(dirname "$f")" && "$tmp/gcon" build -o /dev/null "$(basename "$f")") 2>&1 |
		sed 's/^File [^;]*; Line //' >"$tmp/lit.build"
	"$tmp/lspsession" basic "$f" 1 | "$tmp/gcon" lsp 2>/dev/null | "$tmp/lspsession" errors >"$tmp/lit.lsp"
	if ! cmp -s "$tmp/lit.build" "$tmp/lit.lsp"; then
		echo "DIFF $f (diagnostics and gcon build)"
		diff "$tmp/lit.build" "$tmp/lit.lsp"
		lfail=$((lfail + 1))
	fi
done
echo "lsp: $(ls "$here"/src/tests/lit/*.gcn | wc -l | tr -d ' ') literal probes, $lfail differ from gcon build"
fail=$((fail + lfail))
# Linked files are found in the linking file's directory, then in the
# workspace folders (gcon help library): a file in sub/ links lib, which
# is only in the workspace's top directory; definition must reach it,
# with the folder named by workspaceFolders and by rootUri, and must not
# without one.
ws=$tmp/ws
mkdir -p "$ws/sub"
printf 'procedure helper()\n   return 1\nend\n' >"$ws/lib.gcn"
printf 'link lib\n\nprocedure main()\n   helper()\nend\n' >"$ws/sub/main.gcn"
# frame JSON: the message with its header.
frame() { printf 'Content-Length: %d\r\n\r\n%s' "$(printf '%s' "$1" | wc -c | tr -d ' ')" "$1"; }
# session INIT: the reply to definition at helper() in sub/main.gcn.
session() {
	text=$(awk '{ gsub(/"/, "\\\""); printf "%s\\n", $0 }' "$ws/sub/main.gcn")
	{
		frame "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"processId\":null,$1,\"capabilities\":{}}}"
		frame '{"jsonrpc":"2.0","method":"initialized","params":{}}'
		frame "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{\"uri\":\"file://$ws/sub/main.gcn\",\"languageId\":\"gcon\",\"version\":1,\"text\":\"$text\"}}}"
		frame "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"textDocument/definition\",\"params\":{\"textDocument\":{\"uri\":\"file://$ws/sub/main.gcn\"},\"position\":{\"line\":3,\"character\":4}}}"
		frame '{"jsonrpc":"2.0","id":3,"method":"shutdown"}'
		frame '{"jsonrpc":"2.0","method":"exit"}'
	} | (cd / && "$tmp/gcon" lsp 2>/dev/null) | "$tmp/lspsession" split | grep '"id":2,'
}
wfail=0
for init in "\"workspaceFolders\":[{\"uri\":\"file://$ws\",\"name\":\"ws\"}],\"rootUri\":null" "\"rootUri\":\"file://$ws\""; do
	session "$init" | grep -q "file://$ws/lib.gcn" || {
		echo "FAIL link lookup: lib.gcn not found through the workspace ($init)"
		wfail=$((wfail + 1))
	}
done
session '"rootUri":null' | grep -q 'lib.gcn' && {
	echo "FAIL link lookup: lib.gcn found with no workspace folder"
	wfail=$((wfail + 1))
}
echo "lsp: link lookup through workspace folders, $wfail problems"
# Hover on a built-in with a reference entry (doc/ref) shows the entry.
printf 'procedure main()\n   find("a", "b")\nend\n' >"$ws/hover.gcn"
text=$(awk '{ gsub(/"/, "\\\""); printf "%s\\n", $0 }' "$ws/hover.gcn")
{
	frame '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"processId":null,"rootUri":null,"capabilities":{}}}'
	frame '{"jsonrpc":"2.0","method":"initialized","params":{}}'
	frame "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{\"uri\":\"file://$ws/hover.gcn\",\"languageId\":\"gcon\",\"version\":1,\"text\":\"$text\"}}}"
	frame "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"textDocument/hover\",\"params\":{\"textDocument\":{\"uri\":\"file://$ws/hover.gcn\"},\"position\":{\"line\":1,\"character\":4}}}"
	frame '{"jsonrpc":"2.0","id":3,"method":"shutdown"}'
	frame '{"jsonrpc":"2.0","method":"exit"}'
} | GCONROOT=$here "$tmp/gcon" lsp 2>/dev/null | "$tmp/lspsession" split | grep '"id":2,' >"$tmp/hover"
hfail=0
grep -q 'generates the sequence of integer positions' "$tmp/hover" && grep -q 'gcon doc find' "$tmp/hover" || {
	echo "FAIL hover on find: not its reference entry"
	head -c 400 "$tmp/hover"
	hfail=1
}
echo "lsp: hover from the reference, $hfail problems"
# Hover on a reserved word: its control structure's entry, and whose it is.
printf 'procedure main()\n   if 1 then with &bytes do 1\nend\n' >"$ws/hover3.gcn"
text=$(awk '{ printf "%s\\n", $0 }' "$ws/hover3.gcn")
{
	frame '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"processId":null,"rootUri":null,"capabilities":{}}}'
	frame '{"jsonrpc":"2.0","method":"initialized","params":{}}'
	frame "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{\"uri\":\"file://$ws/hover3.gcn\",\"languageId\":\"gcon\",\"version\":1,\"text\":\"$text\"}}}"
	for at in '0,"character":2' '1,"character":9' '1,"character":14'; do
		frame "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"textDocument/hover\",\"params\":{\"textDocument\":{\"uri\":\"file://$ws/hover3.gcn\"},\"position\":{\"line\":$at}}}"
	done
	frame '{"jsonrpc":"2.0","id":3,"method":"shutdown"}'
	frame '{"jsonrpc":"2.0","method":"exit"}'
} | GCONROOT=$here "$tmp/gcon" lsp 2>/dev/null | "$tmp/lspsession" split | grep '"id":2,' >"$tmp/hover3"
{ sed -n 1p "$tmp/hover3" | grep -q '"value":"Icon reserved word"' &&
	sed -n 2p "$tmp/hover3" | grep -q 'select according to outcome.*Icon reserved word' &&
	sed -n 3p "$tmp/hover3" | grep -q 'evaluate with a step.*Gcon reserved word'; } || {
	echo "FAIL hover on procedure, then, with: not as reserved words"
	cut -c1-300 "$tmp/hover3"
	fail=$((fail + 1))
}
# Hover on a procedure of Gcon's own library (lib/gcon) shows its entry.
printf 'link unicode\n\nprocedure main()\n   uclass("L")\nend\n' >"$ws/hover2.gcn"
text=$(awk '{ gsub(/"/, "\\\""); printf "%s\\n", $0 }' "$ws/hover2.gcn")
{
	frame '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"processId":null,"rootUri":null,"capabilities":{}}}'
	frame '{"jsonrpc":"2.0","method":"initialized","params":{}}'
	frame "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{\"uri\":\"file://$ws/hover2.gcn\",\"languageId\":\"gcon\",\"version\":1,\"text\":\"$text\"}}}"
	frame "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"textDocument/hover\",\"params\":{\"textDocument\":{\"uri\":\"file://$ws/hover2.gcn\"},\"position\":{\"line\":3,\"character\":5}}}"
	frame '{"jsonrpc":"2.0","id":3,"method":"shutdown"}'
	frame '{"jsonrpc":"2.0","method":"exit"}'
} | GCONROOT=$here "$tmp/gcon" lsp 2>/dev/null | "$tmp/lspsession" split | grep '"id":2,' >"$tmp/hover2"
grep -q 'general category or script' "$tmp/hover2" && grep -q 'gcon doc uclass' "$tmp/hover2" || {
	echo "FAIL hover on uclass: not its reference entry"
	head -c 400 "$tmp/hover2"
	fail=$((fail + 1))
}
# A module of Gcon's library opened under another root (an editor's
# gcon from another checkout) is still a module, with no diagnostics.
mkdir "$tmp/otherroot"
"$tmp/lspsession" basic "$here/lib/gcon/gcon.gcn" 1 |
	GCONROOT=$tmp/otherroot "$tmp/gcon" lsp 2>/dev/null | "$tmp/lspsession" diags >"$tmp/otherroot.diags"
[ -s "$tmp/otherroot.diags" ] && {
	echo "FAIL lib/gcon/gcon.gcn under another root has diagnostics:"
	head -5 "$tmp/otherroot.diags"
	fail=$((fail + 1))
}
# Editing: a document of a large directory (the IPL's gprocs) changed
# again and again, with requests between the edits, closed and opened
# again: programs and resolutions are kept between edits and freed when
# the next comes (once made for every request, and never freed: 4 GB
# for lspsession's features session on dialog.gcn). Every request must
# be answered, without an error, nothing on standard error.
ed=$here/lib/gcon/gprocs/dialog.gcn
uri="file://$ed"
text=$(awk '{ gsub(/\\/, "\\\\"); gsub(/"/, "\\\""); gsub(/\t/, "\\t"); gsub(/\r/, ""); printf "%s\\n", $0 }' "$ed")
{
	frame '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"processId":null,"rootUri":null,"capabilities":{}}}'
	frame '{"jsonrpc":"2.0","method":"initialized","params":{}}'
	frame "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{\"uri\":\"$uri\",\"languageId\":\"gcon\",\"version\":1,\"text\":\"$text\"}}}"
	id=2
	for v in 2 3 4 5 6 7 8 9 10 11; do
		for at in '"line":70,"character":8' '"line":75,"character":3'; do
			for m in hover references completion; do
				frame "{\"jsonrpc\":\"2.0\",\"id\":$id,\"method\":\"textDocument/$m\",\"params\":{\"textDocument\":{\"uri\":\"$uri\"},\"position\":{$at},\"context\":{\"includeDeclaration\":true}}}"
				id=$((id + 1))
			done
		done
		frame "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didChange\",\"params\":{\"textDocument\":{\"uri\":\"$uri\",\"version\":$v},\"contentChanges\":[{\"text\":\"# edit $v\\n$text\"}]}}"
		frame "{\"jsonrpc\":\"2.0\",\"id\":$id,\"method\":\"workspace/symbol\",\"params\":{\"query\":\"Dialog\"}}"
		id=$((id + 1))
	done
	frame "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didClose\",\"params\":{\"textDocument\":{\"uri\":\"$uri\"}}}"
	frame "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{\"uri\":\"$uri\",\"languageId\":\"gcon\",\"version\":12,\"text\":\"$text\"}}}"
	frame "{\"jsonrpc\":\"2.0\",\"id\":$id,\"method\":\"textDocument/hover\",\"params\":{\"textDocument\":{\"uri\":\"$uri\"},\"position\":{\"line\":70,\"character\":8}}}"
	frame "{\"jsonrpc\":\"2.0\",\"id\":$((id + 1)),\"method\":\"shutdown\"}"
	frame '{"jsonrpc":"2.0","method":"exit"}'
} >"$tmp/edits.sess"
GCONROOT=$here "$tmp/gcon" lsp <"$tmp/edits.sess" 2>"$tmp/edits.err" | "$tmp/lspsession" split >"$tmp/edits.out"
st=$?
want=$(grep -o '"jsonrpc":"2.0","id":' "$tmp/edits.sess" | wc -l | tr -d ' ')
got=$(grep -c '^{"jsonrpc":"2.0","id":' "$tmp/edits.out")
efail=0
if [ $st != 0 ] || [ -s "$tmp/edits.err" ] || [ "$want" != "$got" ] || grep -q '"error":{' "$tmp/edits.out"; then
	echo "FAIL editing session: status $st, $got of $want requests answered, $(grep -c '"error":{' "$tmp/edits.out") errors; $(head -3 "$tmp/edits.err")"
	efail=1
fi
echo "lsp: editing session, $efail problems"
fail=$((fail + efail))
fail=$((fail + hfail))
fail=$((fail + wfail))
[ $fail -eq 0 ]

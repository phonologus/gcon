#!/bin/sh
# gcon-vm's suites under every build and mode its interpreter must keep
# correct (vm/design/design.md, "Quickening"): as built; GCONVMQUICK=off
# (every instruction by its generic handler); built with
# -DGCON_QUICKFAIL (every quickened guard misses, so every fallback
# runs); with the computed-goto loop (-DGCONVM_GOTO) and the switch loop
# (-DGCONVM_SWITCH), where the default is another; and the normal and
# QUICKFAIL builds under ASan and UBSan. The suites: programs.sh and
# expected.sh (VM), and steps.sh and graphemes.sh (GCONVM: the steps,
# which came after quickening was first written).
#
#   tests/vmbuilds.sh
#
# Needs a built gcon (this checkout's bin/gcon). Exits 1 if any fails.
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
top=$(cd "$here/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc=${CC:-cc}
flags="-std=gnu11 -ffp-contract=off -Wall -Wextra -Werror -I$top/deps/stb"
san="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer"
build() { # NAME FLAGS...
	n=$1
	shift
	# shellcheck disable=SC2086
	$cc $flags "$@" -o "$tmp/$n" "$here"/src/*.c -lm || { echo "vmbuilds: $n does not build"; exit 1; }
}
build quickfail -O2 -DGCON_QUICKFAIL
build switch -O2 -DGCONVM_SWITCH
build goto -O2 -DGCONVM_GOTO
# shellcheck disable=SC2086
build asan $san
# shellcheck disable=SC2086
build asan-quickfail $san -DGCON_QUICKFAIL
# the sanitized builds are slow (ustep takes 13 s under ASan in the
# Linux VM): a longer limit for each program than the suites' 10 s
TIMEOUT=${TIMEOUT:-60}
export TIMEOUT
# ishift asks for more memory than there is, expecting failure
ASAN_OPTIONS=detect_leaks=0:allocator_may_return_null=1
export ASAN_OPTIONS
status=0
run() { # NAME VM [ENV]
	for t in programs expected steps graphemes; do
		out=$(env ${3:-GCONVMTEST=1} VM="$2" GCONVM="$2" sh "$here/tests/$t.sh" 2>&1)
		s=$?
		printf '%-15s %-10s %s\n' "$1" "$t" "$(printf '%s\n' "$out" | tail -1)"
		[ $s -eq 0 ] || status=1
	done
}
run built "$top/libexec/gcon-vm"
run quickoff "$top/libexec/gcon-vm" GCONVMQUICK=off
run quickfail "$tmp/quickfail"
run goto "$tmp/goto"
run switch "$tmp/switch"
run asan "$tmp/asan"
run asan-quickfail "$tmp/asan-quickfail"
exit $status

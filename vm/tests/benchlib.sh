# benchlib.sh: the systems bmark.sh and shootout.sh compare, sourced by
# them. A system is a name, how to build a program (a command in which
# %s is the source file, one file needing nothing else, and %o the
# program to make) and how to run one (%o). The defaults: iconx (where
# found: $ICONBIN, or built by tools/iconx/build.sh), gcon (built from
# this checkout, or $GCON) and Jcon (where $JCONT names its jcont, with
# java on the PATH). Any other implementation of Icon is added with
#
#   -with NAME BUILD RUN    e.g. -with unicon 'unicon -s -o %o %s' '%o'
#
# and a default dropped with -no NAME. The first system is the one the
# others' times are divided by: iconx, where it is one.
#
# The caller sets here (vm/) and tmp (a directory of its own), calls
# bench_args "$@" (which sets rest to what is left, and record if
# -record is given, and passes any option in $bench_more to the caller
# in bench_opts), then bench_systems.

# bench_args parses -record, -with, -no and the caller's own options
# (named in bench_more), leaving the rest in rest.
bench_args() {
	record= bench_opts= bench_no= bench_with=0
	mkdir -p "$tmp/sys"
	while [ $# -gt 0 ]; do
		case $1 in
		-record) record=1 ;;
		-with)
			[ $# -ge 4 ] || { echo "$0: -with NAME BUILD RUN" >&2; exit 2; }
			bench_with=$((bench_with + 1))
			printf '%s\n' "$2" >"$tmp/sys/with.$bench_with.name"
			printf '%s\n' "$3" >"$tmp/sys/with.$bench_with.build"
			printf '%s\n' "$4" >"$tmp/sys/with.$bench_with.run"
			shift 3 ;;
		-no)
			[ $# -ge 2 ] || { echo "$0: -no NAME" >&2; exit 2; }
			bench_no="$bench_no $2"
			shift ;;
		-*)
			case " $bench_more " in
			*" $1 "*) bench_opts="$bench_opts $1" ;;
			*) echo "$0: unknown option $1" >&2; exit 2 ;;
			esac ;;
		*) break ;;
		esac
		shift
	done
	rest=$*
}

# bench_add NAME BUILD RUN: a system, unless dropped by -no.
bench_add() {
	case " $bench_no " in *" $1 "*) return ;; esac
	printf '%s\n' "$2" >"$tmp/sys/$1.build"
	printf '%s\n' "$3" >"$tmp/sys/$1.run"
	systems="$systems $1"
}

# bench_systems finds the defaults, and adds the -with systems.
bench_systems() {
	systems=
	ICONBIN=${ICONBIN:-$(sh "${GCONSRC:-$here/..}/tools/iconx/build.sh" 2>/dev/null)}
	[ -x "$ICONBIN/iconx" ] || ICONBIN=
	[ "$ICONBIN" ] && bench_add iconx "$ICONBIN/icont -s -o %o %s" "$ICONBIN/iconx %o"
	case " $bench_no " in
	*" gcon "*) ;;
	*)
		if [ -z "${GCON:-}" ]; then
			src=$(cd "${GCONSRC:-$here/..}" && pwd) || exit 2
			${CC:-cc} -std=c11 -O2 -DGCON_VERSION='"test"' -I"$src/vm/src" -o "$tmp/gcon" "$src"/src/*.c "$src/vm/src/gen_tables.c" || exit 2
			GCON=$tmp/gcon
		fi
		bench_add gcon "$GCON build -o %o %s" "${VM:-$here/bin/gcon-vm} %o" ;;
	esac
	[ "${JCONT:-}" ] && bench_add jcon "$JCONT -s -o %o %s" "%o"
	i=1
	while [ $i -le "$bench_with" ]; do
		bench_add "$(cat "$tmp/sys/with.$i.name")" "$(cat "$tmp/sys/with.$i.build")" "$(cat "$tmp/sys/with.$i.run")"
		i=$((i + 1))
	done
	[ "$systems" ] || { echo "$0: no system to run" >&2; exit 2; }
	[ "$record" ] && [ -z "$ICONBIN" ] && { echo "$0: -record needs iconx" >&2; exit 2; }
	${CC:-cc} -std=c11 -O1 -o "$tmp/besttime" "$here/tests/besttime.c" || exit 2
}

# bench_fill TEMPLATE OUT SRC: TEMPLATE with %o and %s filled in.
bench_fill() {
	printf '%s\n' "$1" | sed "s|%o|$2|g; s|%s|$3|g"
}

# bench_build SYSTEM NAME SRC: builds SRC as NAME.SYSTEM, reporting a
# failure (and returning 1) rather than stopping.
bench_build() {
	cmd=$(bench_fill "$(cat "$tmp/sys/$1.build")" "./$2.$1" "$3")
	sh -c "$cmd" </dev/null >"build.$1.log" 2>&1 && return 0
	echo "$0: $2: $1 could not build it: $(head -1 "build.$1.log")" >&2
	: >failed
	return 1
}

# bench_run SYSTEM NAME: the command that runs NAME under SYSTEM.
bench_run() {
	bench_fill "$(cat "$tmp/sys/$1.run")" "./$2.$1" ""
}

# bench_header and bench_row: the table, seconds for each system, then
# each one's time divided by the first's.
bench_header() {
	set -- $systems
	first=$1
	{
		printf '%-14s' program
		for s in $systems; do printf ' %9s' "$s s"; done
		shift
		for s in "$@"; do printf ' %9s' "$s/$first"; done
		printf '\n'
	}
}

bench_row() { # NAME TIME... (nanoseconds, or -)
	echo "$@" | awk '{
		printf "%-14s", $1
		for (i = 2; i <= NF; i++)
			printf " %9s", ($i == "-" ? "-" : sprintf("%.3f", $i / 1e9))
		for (i = 3; i <= NF; i++)
			printf " %9s", (($i == "-" || $2 == "-") ? "-" : sprintf("%.2f", $i / $2))
		printf "\n"
	}'
}

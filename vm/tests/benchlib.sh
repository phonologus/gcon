# benchlib.sh: the systems bmark.sh and shootout.sh compare, sourced by
# them. The defaults: iconx (where found: $ICONBIN, or built by
# tools/iconx/build.sh), gcon (built from this checkout, or $GCON) and
# Jcon (where $JCONT names its jcont, with java on the PATH). Another
# implementation of Icon is added by naming its compiler:
#
#   -with COMMAND           e.g. -with unicon, -with 'unicon -E'
#
# COMMAND, with any flags it needs, must build a program it can run as
# icont does: COMMAND -o PROGRAM FILE.icn, then ./PROGRAM. The column
# is named after the command (unicon). One that builds otherwise is
# described in full:
#
#   -system NAME BUILD RUN  BUILD a command in which %s is the source
#                           file and %o the program to make; RUN one in
#                           which %o is that program
#
# A dialect of Icon's, named by its compiler (Object Icon's oit), may
# need a few lines before each program: the suite's prelude for it,
# $bench_preludes/DIALECT.prelude (not .icn: it is not Icon 9.5); a suite
# whose programs a dialect cannot
# build names it in $bench_refuse ("DIALECT:why;"), and it is left out.
#
# A default is left out with -no NAME. The first system is the one the
# others' times are divided by: iconx, where it is one.
#
# The caller sets here (vm/) and tmp (a directory of its own), calls
# bench_args "$@" (which sets rest to what is left, record if -record
# is given, and bench_opts to any of the caller's own options, named in
# bench_more), then bench_systems.

# bench_args parses -record, -with, -system, -no and the caller's own
# options (named in bench_more), leaving the rest in rest.
bench_args() {
	record= bench_opts= bench_no= bench_with=0
	mkdir -p "$tmp/sys"
	while [ $# -gt 0 ]; do
		case $1 in
		-record) record=1 ;;
		-with)
			[ $# -ge 2 ] || { echo "$0: -with COMMAND" >&2; exit 2; }
			bench_with=$((bench_with + 1))
			# A relative path to the compiler is from here: the builds
			# are made in a directory of their own.
			cmd=$(printf '%s\n' "$2" | awk -v pwd="$PWD" '{ if ($1 ~ /\// && $1 !~ /^\//) $1 = pwd "/" $1; print }')
			printf '%s\n' "$cmd" | awk '{ n = split($1, p, "/"); print p[n] }' >"$tmp/sys/with.$bench_with.name"
			cp "$tmp/sys/with.$bench_with.name" "$tmp/sys/with.$bench_with.dialect"
			printf '%s -o %%o %%s\n' "$cmd" >"$tmp/sys/with.$bench_with.build"
			printf '%%o\n' >"$tmp/sys/with.$bench_with.run"
			shift ;;
		-system)
			[ $# -ge 4 ] || { echo "$0: -system NAME BUILD RUN" >&2; exit 2; }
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

# bench_add NAME BUILD RUN: a system, unless dropped by -no; a second of
# the same name is NAME-2, and so on.
bench_add() {
	case " $bench_no " in *" $1 "*) return ;; esac
	n=$1 k=2
	while case " $systems " in *" $n "*) true ;; *) false ;; esac; do
		n=$1-$k
		k=$((k + 1))
	done
	printf '%s\n' "$2" >"$tmp/sys/$n.build"
	printf '%s\n' "$3" >"$tmp/sys/$n.run"
	printf '%s\n' "${4:-}" >"$tmp/sys/$n.dialect"
	systems="$systems $n"
}

# bench_systems finds the defaults, and adds the -with and -system ones.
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
			# in a directory of its own: a program gcon builds runs through a
			# gcon beside it, as one built here, by another gcon, would
			mkdir -p "$tmp/gconbin"
			${CC:-cc} -std=c11 -O2 -DGCON_VERSION='"test"' -I"$src/vm/src" -o "$tmp/gconbin/gcon" "$src"/src/*.c "$src/vm/src/gen_tables.c" || exit 2
			GCON=$tmp/gconbin/gcon
		fi
		# the suites are Icon 9.5, which gcon reads presented as Gcon
		asgcn=$(cd "${GCONSRC:-$here/..}" && pwd)/tools/asgcn.sh
		bench_add gcon "f=%s; sh $asgcn \$f \${f%.icn}.gcn && $GCON build -o %o \${f%.icn}.gcn" "${VM:-$here/bin/gcon-vm} %o" ;;
	esac
	[ "${JCONT:-}" ] && bench_add jcon "$JCONT -s -o %o %s" "%o"
	i=1
	while [ $i -le "$bench_with" ]; do
		d=
		[ -f "$tmp/sys/with.$i.dialect" ] && d=$(cat "$tmp/sys/with.$i.dialect")
		case " ${bench_refuse:-} " in
		*" $d:"*)
			echo "$0: $(cat "$tmp/sys/with.$i.name"): not run: $(printf '%s\n' "$bench_refuse" | sed "s/.*$d://; s/;.*//")" >&2
			i=$((i + 1))
			continue ;;
		esac
		bench_add "$(cat "$tmp/sys/with.$i.name")" "$(cat "$tmp/sys/with.$i.build")" "$(cat "$tmp/sys/with.$i.run")" "$d"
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
	src=$3
	d=$(cat "$tmp/sys/$1.dialect" 2>/dev/null)
	# a dialect of Icon's (Object Icon's oit) may need a few lines first:
	# the suite's prelude for it, in a copy of the program under its own
	# name (Jcon names a class after its file)
	if [ -n "$d" ] && [ -n "${bench_preludes:-}" ] && [ -f "$bench_preludes/$d.prelude" ]; then
		mkdir -p "dialect.$1"
		cat "$bench_preludes/$d.prelude" "$3" >"dialect.$1/${3##*/}"
		src=dialect.$1/${3##*/}
	fi
	cmd=$(bench_fill "$(cat "$tmp/sys/$1.build")" "./$2.$1" "$src")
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

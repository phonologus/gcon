#!/bin/sh
# Generate the expected output of gcon's test programs from the reference
# implementation: for each FILE.gcn, FILE.std holds its standard output and,
# if it exits with a nonzero status, FILE.exit holds the status. If FILE.gcn
# has a line "#STDERR", its standard error is recorded too, in FILE.err. Standard
# input comes from FILE.dat and arguments from FILE.args (separated by
# white space), if they exist. Only a program that is Icon 9.5 too can be
# recorded this way (one using Gcon's additions is recorded from Gcon,
# checked by hand).
#
#   tools/iconx/expect.sh FILE.gcn...
#
# Each file is given to icont as Icon 9.5 source, FILE.icn ($include
# lines naming .gcn files renamed to match), and the source file names
# in iconx's messages are renamed back (tools/asgcn.sh -names; a
# program's own output of &file must be renamed by hand). Files a
# program links or includes are taken from lib/ beside it (all copied to
# where icont runs, the .gcn files as .icn; those translated to ucode
# with icont -c, for icont to link).
#
# Uses tools/iconx/build.sh to build icont and iconx if needed.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
bin=$("$here/build.sh")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# asicn FROM TO: a .gcn file as Icon 9.5 source
asicn() {
  sed -E 's/^([[:space:]]*\$include[[:space:]]*"[^"]*)\.gcn"/\1.icn"/' "$1" >"$2"
}
for f in "$@"; do
  base=${f%.gcn}
  name=$(basename "$base")
  rm -rf "$tmp"/*
  asicn "$f" "$tmp/$name.icn"
  lib=$(cd "$(dirname "$f")" && pwd)/lib
  if [ -d "$lib" ]; then
    for u in "$lib"/*; do
      b=$(basename "$u")
      case $b in
      *.gcn) asicn "$u" "$tmp/${b%.gcn}.icn"
        (cd "$tmp" && "$bin/icont" -s -c "${b%.gcn}.icn") ;;
      *) cp "$u" "$tmp/" ;;
      esac
    done
  fi
  if ! (cd "$tmp" && "$bin/icont" -s -o "$name" "$name.icn"); then
    # Translation or linking failed: no output, status 1.
    : >"$base.std"
    echo 1 >"$base.exit"
    echo "$f: translation failed, status 1"
    continue
  fi
  in=/dev/null
  [ -f "$base.dat" ] && in=$base.dat
  args=
  [ -f "$base.args" ] && args=$(cat "$base.args")
  set +e
  err=/dev/null
  grep -q '^#STDERR' "$f" && err=$base.err
  # shellcheck disable=SC2086
  "$tmp/$name" $args <"$in" >"$base.std" 2>"$err"
  status=$?
  set -e
  sh "$here/../asgcn.sh" -names "$base.std"
  [ "$err" = /dev/null ] || sh "$here/../asgcn.sh" -names "$err"
  rm -f "$base.exit"
  [ $status -ne 0 ] && echo $status >"$base.exit"
  echo "$f: status $status"
done

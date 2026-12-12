#!/bin/sh
# Check lib/ipl against lib/ipl/UPSTREAM: every file must have
# upstream's SHA-256, but those listed there as patched (by
# tools/ipl/patch.sh). build.sh runs it; a file changed by hand, or by
# a rename across the tree, fails the build.
#
#   tools/ipl/check.sh
set -eu
ipl=$(cd "$(dirname "$0")/../../lib/ipl" && pwd)
if command -v sha256sum >/dev/null 2>&1; then sha="sha256sum"; else sha="shasum -a 256"; fi
bad=$(cd "$ipl" && awk '$1 == "patched" { p[$2] = 1 } $1 == "sha256" { h[$3] = $2 }
	END { for (f in h) if (!(f in p)) print h[f] "  " f }' UPSTREAM | $sha -c - 2>/dev/null | grep -v ': OK$' || true)
if [ -n "$bad" ]; then
	echo "tools/ipl/check.sh: lib/ipl differs from lib/ipl/UPSTREAM:" >&2
	echo "$bad" | sed 's/^/  /' >&2
	exit 1
fi

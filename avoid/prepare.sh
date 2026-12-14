#!/usr/bin/env bash
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
checkout="${1:-upstream}"
revision=8eb72cb4c2c07a5006fa885344c2f7faf5a7e7c9
# Run deterministic search regression tests before fetching upstream.
exe="$(mktemp)"
trap 'rm -f "$exe"' EXIT
c++ -std=c++17 -Wall -Wextra -Werror -pedantic -I "$here/module" "$here/tests/test_search.cpp" -o "$exe"
"$exe"
c++ -std=c++17 -Wall -Wextra -Werror -pedantic -I "$here/module" "$here/tests/test_hammer.cpp" -o "$exe"
"$exe"
c++ -std=c++17 -Wall -Wextra -Werror -pedantic -I "$here/module" "$here/tests/test_hook_aim.cpp" -o "$exe"
"$exe"
c++ -std=c++17 -Wall -Wextra -Werror -pedantic -I "$here/module" "$here/tests/test_dummy.cpp" -o "$exe"
"$exe"
if [[ ! -d "$checkout/.git" ]]; then
  git init "$checkout"
  git -C "$checkout" remote add origin https://github.com/ddnet/ddnet.git
  git -C "$checkout" fetch --depth 1 origin "$revision"
  git -C "$checkout" checkout --detach FETCH_HEAD
  git -C "$checkout" submodule update --init --recursive --depth 1
fi
test "$(git -C "$checkout" rev-parse HEAD)" = "$revision"
python3 "$here/apply.py" "$checkout" --check
python3 "$here/apply.py" "$checkout"
git -C "$checkout" diff --check

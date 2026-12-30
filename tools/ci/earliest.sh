#!/usr/bin/env bash
# The unit tests' image under the earliest runner a home may have: tools/ci/earliest.sh <image>. A program of that home
# started by it links this library, and a runner refuses an image that names an operation it does not have, unless the
# image names it weakly. 0.8.5 is the floor of okrun in mcpp's data (modules/toolchain-model/data/builtin.toml).
set -euo pipefail
image="${1:?usage: earliest.sh <image>}"
version=0.8.5 sha256=4e588b379e470ff41519eff85d4546787423f4a781b5b274004f47b76221a1e3
name="okrun-$version-linux-x86_64"
at=$(mktemp -d); trap 'rm -rf "$at"' EXIT
curl -fsSL --retry 5 -o "$at/okrun.zip" "https://github.com/openkal-org/openkal-image/releases/download/$version/$name.zip"
echo "$sha256  $at/okrun.zip" | sha256sum -c --quiet
unzip -q "$at/okrun.zip" -d "$at"
chmod +x "$at/$name/bin/okrun" "$image"
"$at/$name/bin/okrun" "$image" || { echo "::error::$(basename "$image") does not run under okrun $version"; exit 1; }

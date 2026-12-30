#!/usr/bin/env bash

set -o errexit -o nounset -o pipefail

# Argument provided by reusable workflow caller, see
# https://github.com/bazel-contrib/.github/blob/d197a6427c5435ac22e56e33340dff912bc9334e/.github/workflows/release_ruleset.yaml#L72
TAG=$1
# The prefix is chosen to match what GitHub generates for source archives
PREFIX="lightrat-${TAG}"
ARCHIVE="lightrat-$TAG.tar.gz"
git archive --format=tar --prefix="${PREFIX}/" "${TAG}" | gzip > "$ARCHIVE"

# The archives created by binaries.yml have been downloaded by the reusable workflow, each in its own folder
find . -mindepth 2 -type f \( -name "${PREFIX}-*.tar.gz" -o -name "${PREFIX}-*.zip" \) -exec mv {} . \;
# Fails if there are no binaries
shasum -a 256 "$ARCHIVE" "${PREFIX}"-*.tar.gz "${PREFIX}"-*.zip > SHA256SUMS

cat << EOF
## Using Bzlmod with Bazel 8.5 or greater

\`\`\`starlark
# MODULE.bazel

bazel_dep(name = "lightrat", version = "${TAG}")
\`\`\`

\`\`\`starlark
# BUILD.bazel

load("@rules_cc//cc:defs.bzl", "cc_binary")
load("@rules_python//python:defs.bzl", "py_binary")

cc_binary(
    name = "example_cpp",
    srcs = ["example.cpp"],
    deps = ["@lightrat//lightrat"],
)

py_binary(
    name = "example_py",
    srcs = ["example.py"],
    main = "example.py",
    deps = ["@lightrat//bindings/python/lightrat"],
)
\`\`\`

## Using the pre-built C++ libraries

The archives below contain the headers and the static and shared libraries, built in release mode.

| Archive | Requirements |
| --- | --- |
| \`${PREFIX}-linux-x86_64.tar.gz\` | glibc 2.35 or later (e.g., Ubuntu 22.04) |
| \`${PREFIX}-linux-arm64.tar.gz\` | glibc 2.35 or later (e.g., Ubuntu 22.04) |
| \`${PREFIX}-macos-arm64.tar.gz\` | macOS 14 or later |
| \`${PREFIX}-windows-x86_64.zip\` | Visual Studio 2022 or later, building with \`/MD\` |

They include [GMP](https://gmplib.org/), distributed under the LGPLv3 or later: see the \`share/licenses\` folder.
The headers of GMP are not included and must be available on your machine: see [how to install them](https://github.com/TendTo/lightrat/blob/${TAG}/docs/Installation.md#gmp-headers).
For any other platform or compiler, build the library from source.

See [the examples](https://github.com/TendTo/lightrat/tree/main/examples) or [the documentation](https://tendto.github.io/lightrat/) for additional details.

## Changelog

$(awk -v ver=$TAG '
 /^#+ \[/ { if (p) { exit }; if ($2 == "["ver"]") { p=1; next} } p && NF
' docs/Changelog.md)

EOF

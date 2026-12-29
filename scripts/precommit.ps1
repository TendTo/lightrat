# Bazel needs the path of bash to analyse any test, even though the tests do not run it.
# Git for Windows includes it, but does not add it to the PATH
if (-not $env:BAZEL_SH) {
    $git = Get-Command git -ErrorAction SilentlyContinue
    if ($git) {
        $bash = Join-Path (Split-Path (Split-Path $git.Source)) "bin\bash.exe"
        if (Test-Path $bash) { $env:BAZEL_SH = $bash }
    }
}

bazel run --config=dbg //lightrat:lightrat_bin
bazel test --config=dbg //lightrat/...
bazel test --config=dbg //tests/...
bazel build --config=dbg --config=dwyu //lightrat
bazel test --config=py //bindings/python/lightrat/tests/...
bazel run --config=py //benchmarks:bench_python_fraction
bazel run --config=dbg //benchmarks:bench_hash
# Run examples
cd examples
bazel run //:example_cpp
bazel run '--@lightrat//tools:enable_python_build' //:example_py

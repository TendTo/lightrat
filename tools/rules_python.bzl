"""Macro with some preconfigurations for testing with pytest."""

load("@rules_python//python:defs.bzl", "py_binary", "py_test")

def pytest_test(name, srcs, deps = [], args = [], target_compatible_with = None, **kwargs):
    """Call pytest from a py_test rule, taking care of the common arguments and dependencies.

    Args:
        name: The name of the rule.
        srcs: The source files to test.
        deps: The dependencies of the rule.
        args: The arguments to pass to pytest.
        target_compatible_with: Compatibility requirements for the target.
        **kwargs: Additional arguments to pass to py_test.
    """
    py_test(
        name = name,
        srcs = ["//tools:pytest_main.py"] + srcs,
        main = "//tools:pytest_main.py",
        args = ["--capture=no"] + args + ["$(location :%s)" % x for x in srcs],
        python_version = "PY3",
        srcs_version = "PY3",
        deps = deps + ["@lightrat_pypi//pytest"],
        target_compatible_with = select({
            "//tools:python_build": [],
        }, "Add the `--config=py` flag to build the python bindings.") if target_compatible_with == None else target_compatible_with,
        **kwargs
    )

def lightrat_py_test(name, srcs = None, deps = [], args = [], size = "small", tags = [], **kwargs):
    """Call pytest from a py_test rule, taking care of the common arguments and dependencies.

    By default, sets size="small" because that indicates a unit test.
    If a list of srcs is not provided, it will be inferred from the name, by capitalizing each _-separated word and appending .py.
    For example, lightrat_py_test(name = "test_foo_bar") will look for TestFooBar.py.

    Args:
        name: The name of the rule.
        srcs: The source files to test.
        deps: The dependencies of the rule.
        args: The arguments to pass to pytest.
        size: The size of the test.
        tags: The tags to apply to the test. Ease of use for filtering tests.
        **kwargs: Additional arguments to pass to py_test.
    """
    if srcs == None:
        srcs = ["".join([word.capitalize() for word in name.split("_")]) + ".py"]
    pytest_test(
        name = name,
        srcs = srcs,
        args = args,
        deps = deps + ["//bindings/python/lightrat:lightrat_lib"],
        size = size,
        tags = tags + ["lightrat-python"],
        **kwargs
    )

def lightrat_py_benchmark(name, srcs = None, main = "", deps = [], tags = [], target_compatible_with = None, **kwargs):
    """Run the python benchmarks, taking care of the common arguments and dependencies.

    If a list of srcs is not provided, it will be inferred from the name, by capitalizing each _-separated word and appending .py.
    For example, lightrat_py_benchmark(name = "bench_foo_bar") will look for BenchFooBar.py.

    Args:
        name: The name of the rule.
        srcs: The source files to benchmark.
        main: Entrypoint for the benchmark.
        deps: The dependencies of the rule.
        tags: The tags to apply to the test. Ease of use for filtering tests.
        target_compatible_with: Compatibility requirements for the target.
        **kwargs: Additional arguments to pass to py_test.
    """
    if srcs == None:
        srcs = ["".join([word.capitalize() for word in name.split("_")]) + ".py"]
    py_binary(
        name = name,
        srcs = srcs,
        main = srcs[0] if main == "" and len(srcs) == 1 else main,
        target_compatible_with = select({
            "//tools:python_build": [],
        }, "Add the `--config=py` flag to build the python bindings.") if target_compatible_with == None else target_compatible_with,
        deps = deps + ["//bindings/python/lightrat:lightrat_lib"],
        tags = tags + ["lightrat-python"],
        **kwargs
    )

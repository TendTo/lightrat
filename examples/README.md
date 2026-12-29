# Examples

Some examples of how to use the lightrat library.

## Windows path limit

> [!WARNING]
> By default, Windows does not allow paths longer than 260 characters.
> Bazel creates deeply nested folders, and the paths are even longer when lightrat is a dependency of another project, as in these examples.
> Building the Python bindings can exceed the limit, while the C++ library is not affected.

When it happens, the build fails because some files cannot be found, even though they exist.
The error usually looks like one of these:

- `ModuleNotFoundError: No module named 'cxxheaderparser.parser'`
- `ImportError`, while running a Python tool or test
- `Filename too long`

There are two ways to solve it.

**Use a shorter output folder.** It does not require administrator privileges.
Pass it to every bazel command, before the name of the command,

```powershell
bazel --output_user_root=C:/bzl run --@lightrat//tools:enable_python_build //:example_py
```

or set it once for all your projects, by adding this line to the `.bazelrc` file in your home directory (`%USERPROFILE%\.bazelrc`).
It is also used when building the Python package with pip.

```bash
startup --output_user_root=C:/bzl
```

The first build in the new folder starts from scratch.

**Enable the long paths.** Run this command from a PowerShell with administrator privileges, then restart the computer.

```powershell
Set-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem LongPathsEnabled 1
```

## With bazel

Integrating the ligthrat library in a bazel project is pretty straightforward.
First, declare the dependency on lightrat in the `MODULE.bazel` file.
By default, bazel will look to the [Bazel central registry (BCR)](https://registry.bazel.build/home) index.
If the version you want is not there, consider overriding the dependency resolution with either this git repository or a local path.

```bzl
# MODULE.bazel

# From the BCR
bazel_dep(name = "lightrat", version = "...")

# To override with a git ref, add the following
git_override(
    module_name = "lightrat",
    commit = "...", # Commit hash you want to use
    remote = "https://github.com/TendTo/lightrat.git",
)

# To override with a local path, add the following
local_path_override(
    module_name = "lightrat",
    path = "..",
)
```

Then, add the lightrat dependency to your rules.

### CPP

```bzl
# BUILD.bazel
load("@rules_cc//cc:defs.bzl", "cc_binary")

cc_binary(
    name = "example_cpp",
    srcs = ["example.cpp"],
    deps = ["@lightrat//lightrat"],
)
```

```
bazel run //:example_cpp
```

### Python

```bzl
# BUILD.bazel
load("@rules_python//python:defs.bzl", "py_binary")

py_binary(
    name = "example_py",
    srcs = ["example.py"],
    main = "example.py",
    deps = ["@lightrat//bindings/python/lightrat"],
)
```

```
bazel run --@lightrat//tools:enable_python_build //:example_py
```

If it fails on Windows with a `ModuleNotFoundError`, see the [Windows path limit](#windows-path-limit).

## Without bazel

To use lightrat without bazel, you will need to build and install the library first.
You can also download it from the [releases](https://github.com/TendTo/lightrat/releases) and extract it in the build folder.

> [!IMPORTANT]
> The C++ example also needs the headers of GMP, `gmp.h` and `gmpxx.h`, which are not installed with lightrat.
> See [how to install them on each platform](../docs/Installation.md#gmp-headers).

### CPP

First, build lightrat.
The library will be located in the build folder.

```bash
# Linux / macOS
bazel run @lightrat//lightrat:install -- --destdir=$(pwd)/build
```

On Windows, use the _Developer PowerShell for VS_ with the x64 tools, so that `cl` is available.
The commands below expect `$env:VCPKG_ROOT` to be the folder of the vcpkg installation that provides GMP.

```powershell
# Windows
bazel run "@lightrat//lightrat:install" -- --destdir="$PWD\build"
```

You can either link lightrat dynamically,

```bash
# Linux
# g++ can be replaced with clang++
g++ -std=c++20 -Ibuild/include example.cpp -Lbuild/lib -llightrat -o example
LD_LIBRARY_PATH=build/lib ./example # `examples` needs to find build/lib/liblightrat.so
```

```powershell
# Windows
# lightrat.dll.lib is the import library of lightrat.dll
cl /EHsc /MD /std:c++20 /DLIGHTRAT_SHARED /Ibuild\include "/I$env:VCPKG_ROOT\installed\x64-windows-static-md\include" example.cpp /link build\lib\lightrat.dll.lib
$env:PATH = "$PWD\build\lib;$env:PATH" # `example` needs to find build\lib\lightrat.dll
.\example.exe
```

or statically

```bash
# Linux
# g++ can be replaced with clang++
g++ -std=c++20 -Ibuild/include example.cpp -Lbuild/lib -llightrat -o example -static
./example # `example` is NOT a dynamic executable
```

```powershell
# Windows
cl /EHsc /MD /std:c++20 /Ibuild\include "/I$env:VCPKG_ROOT\installed\x64-windows-static-md\include" example.cpp /link build\lib\lightrat.lib
.\example.exe # `example` does NOT need lightrat.dll
```

### Python

Install lightrat with pip.
We provide a pre-built version on [Pypi](https://pypi.org/project/lightrat/), but you can also build it from source.

```bash
# Install the pre-built version from pypi
pip install lightrat
# Build the python library from source
pip install ..
```

If you are using Python from the Microsoft Store, building from source may fail with `DLL load failed while importing _lightrat`.
It happens when the bazel server is started by that Python, so start it from the shell first.

```powershell
# Windows, with Python from the Microsoft Store
Push-Location ..
bazel shutdown
bazel info server_pid # Starts a new server
Pop-Location
pip install ..
```

You can check that the installation was successful by invoking the command

```bash
# Linux / macOS
python3 -m lightrat
# Windows
py -m lightrat
```

Finally, run the example script.

```bash
# Linux / macOS
python3 example.py
# Windows
py example.py
```

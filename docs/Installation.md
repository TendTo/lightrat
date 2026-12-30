# Installation

## Python

Pre-built wheels for Python 3.10 or later are published on [PyPI](https://pypi.org/project/lightrat/) for Linux, macOS and Windows:

```bash
pip install lightrat
# or
uv add lightrat
```

Check the installation with `python3 -m lightrat` (`py -m lightrat` on Windows).

If no wheel matches your platform, pip builds the package from source, which requires [Bazel](https://bazel.build/) on the `PATH` and may take a while.
The build can be tuned with environment variables:

| Variable                    | Effect                                                                                  |
| --------------------------- | --------------------------------------------------------------------------------------- |
| `LIGHTRAT_BAZEL_DISK_CACHE` | Bazel disk cache used by the build. Defaults to `~/.cache/bazel-lightrat-disk-cache-py` |
| `LIGHTRAT_BAZEL_SHUTDOWN`   | If set, shut the Bazel server down after the build                                      |

The Python bindings always use `lightrat::Rational<>`, with infinity and NaN enabled.
Building them from source, also as a Bazel dependency, downloads the Python package
[cxxheaderparser](https://pypi.org/project/cxxheaderparser/), which extracts their docstrings from the C++ headers.

## C++ with Bazel

Add lightrat to your `MODULE.bazel`:

```bzl
bazel_dep(name = "lightrat", version = "0.0.4")
```

and add `@lightrat//lightrat` to the `deps` of your target, then include `<lightrat/lightrat.hpp>`.
See the [examples](https://github.com/TendTo/lightrat/tree/main/examples) for a complete project, including how to depend on a commit or a local path instead of the registry.

To use the Python bindings from Bazel, add `@lightrat//bindings/python/lightrat` to the `deps` of a `py_binary` or `py_library`,
and enable them in your `.bazelrc`, since they are not built by default:

```bash
build --@lightrat//tools:enable_python_build
```

## C++ outside Bazel

### GMP headers

The headers of lightrat include `gmp.h` and `gmpxx.h`, which are **not** distributed with it.
The headers of [GMP](https://gmplib.org/) 6 must be available on your machine to compile a program that uses lightrat.
There is no need to link GMP, since the libraries of lightrat already contain it.

| Platform                                                                           | Command                                   | Additional compiler flag                            |
| ---------------------------------------------------------------------------------- | ----------------------------------------- | --------------------------------------------------- |
| Debian, Ubuntu                                                                     | `sudo apt install libgmp-dev`             |                                                     |
| Fedora                                                                             | `sudo dnf install gmp-devel`              |                                                     |
| macOS ([Homebrew](https://formulae.brew.sh/formula/gmp))                           | `brew install gmp`                        | `-I$(brew --prefix)/include`                        |
| Windows ([vcpkg](https://learn.microsoft.com/en-us/vcpkg/get_started/get-started)) | `vcpkg install gmp:x64-windows-static-md` | `/I<vcpkg>\installed\x64-windows-static-md\include` |

Replace `<vcpkg>` with the folder of your vcpkg installation.
Keep the `static-md` triplet: with the default one, `gmp.h` expects GMP to be in its own DLL, and programs that use GMP directly may fail to link `lightrat.lib`.
For other systems, see the [list of the packages of GMP](https://repology.org/project/gmp/versions),
or the [instructions to build it from source](https://gmplib.org/manual/Installing-GMP.html) in its manual.
In the latter case, configure it with `--enable-cxx` to also install `gmpxx.h`.

This is not needed when using lightrat from Bazel or Python.

### Pre-built libraries

The [releases](https://github.com/TendTo/lightrat/releases) from 0.0.4 onwards include the headers and the libraries, built in release mode, for the following platforms:

| Archive                                  | Requirements                                     |
| ---------------------------------------- | ------------------------------------------------ |
| `lightrat-<version>-linux-x86_64.tar.gz` | glibc 2.35 or later (e.g., Ubuntu 22.04)         |
| `lightrat-<version>-linux-arm64.tar.gz`  | glibc 2.35 or later (e.g., Ubuntu 22.04)         |
| `lightrat-<version>-macos-arm64.tar.gz`  | macOS 14 or later                                |
| `lightrat-<version>-windows-x86_64.zip`  | Visual Studio 2022 or later, building with `/MD` |

Extract the archive and use it in place of the `build` folder in the commands below.
If your platform or compiler is not supported, build the libraries from source.

### Build from source

Install the headers and libraries into a folder of your choice:

```bash
git clone https://github.com/TendTo/lightrat.git
cd lightrat
# Linux / macOS
bazel run //lightrat:install -- --destdir=$(pwd)/build
# Windows (PowerShell)
bazel run //lightrat:install -- --destdir="$PWD\build"
```

This produces:

- `include/lightrat/*.h`: the headers. Include `<lightrat/lightrat.hpp>` from C++ or `<lightrat/lightrat.h>` from C.
- `lib/liblightrat.a` and `lib/liblightrat.so` (`.dylib` on macOS, `lightrat.lib` and `lightrat.dll` on Windows, with its import library `lightrat.dll.lib`).
- `share/licenses`: the licences of lightrat and GMP.

Then compile your program, with the [headers of GMP](#gmp-headers) available on your machine:

```bash
# Static library: the program has no runtime dependency on lightrat
g++ -std=c++20 -Ibuild/include main.cpp build/lib/liblightrat.a -o example
./example

# Shared library: the loader must be able to find it at runtime
g++ -std=c++20 -Ibuild/include main.cpp -Lbuild/lib -llightrat -o example
LD_LIBRARY_PATH=build/lib ./example   # DYLD_LIBRARY_PATH on macOS
```

On Windows, link `lightrat.lib` for the static library, or `lightrat.dll.lib` for the shared one.
In the latter case, define `LIGHTRAT_SHARED` to use `lightrat_status_string`, and keep `lightrat.dll` in the folder of the program or on the `PATH`:

```bat
cl /EHsc /MD /std:c++20 /DLIGHTRAT_SHARED /Ibuild\include /I<vcpkg>\installed\x64-windows-static-md\include main.cpp /link build\lib\lightrat.dll.lib
```

Replace `g++` with `clang++` to use Clang. A compiler with C++20 support is required.

## Build options

The library is configured with the following Bazel flags.
Pass them on the command line, e.g., `bazel build //lightrat --//tools:enable_nan=False`.
From a module that depends on lightrat, prefix them with the repository name: `--@lightrat//tools:enable_nan=False`.

| Flag                          | Default | Effect                                                                                                                              |
| ----------------------------- | ------- | ----------------------------------------------------------------------------------------------------------------------------------- |
| `enable_infinity`             | `True`  | Defines `LIGHTRAT_INFINITY`. When disabled, the C API uses a Rational without infinity                                              |
| `enable_nan`                  | `True`  | Defines `LIGHTRAT_NAN`. When disabled, the C API uses a Rational without NaN                                                        |
| `enable_explicit_constructor` | `True`  | Sets `LIGHTRAT_EXPLICIT_CONSTRUCTOR` to `explicit`, or to nothing to allow implicit conversions to Rational                         |
| `enable_explicit_cast`        | `True`  | Sets `LIGHTRAT_EXPLICIT_CAST` to `explicit`, or to nothing to allow implicit conversions from Rational                              |
| `enable_thread_safe`          | `True`  | Defines `LIGHTRAT_THREAD_SAFE`, which guards the internal store of GMP values with a mutex. Always enabled for free-threaded Python |
| `enable_static_build`         | `False` | Link every target statically, including the C++ runtime                                                                             |
| `enable_dynamic_build`        | `False` | Link the targets dynamically                                                                                                        |
| `enable_python_build`         | `False` | Build the Python bindings. Prefer `--config=py`                                                                                     |

In C++, the `Infinity` and `NaN` template parameters of `lightrat::Rational` are chosen independently of these flags:
`lightrat::Rational<false, false>` is always available.
`LIGHTRAT_INFINITY`, `LIGHTRAT_NAN` and `LIGHTRAT_THREAD_SAFE` only affect how the library itself is compiled.

When using the installed headers outside Bazel, define `LIGHTRAT_EXPLICIT_CONSTRUCTOR` and `LIGHTRAT_EXPLICIT_CAST` before including them to change their default, `explicit`:

```bash
g++ -std=c++20 -DLIGHTRAT_EXPLICIT_CONSTRUCTOR= -DLIGHTRAT_EXPLICIT_CAST= -Ibuild/include main.cpp build/lib/liblightrat.a
```

The repository also defines some configurations in `.bazelrc`:

| Configuration    | Purpose                                                                                     |
| ---------------- | ------------------------------------------------------------------------------------------- |
| `--config=dbg`   | Debug build                                                                                 |
| `--config=opt`   | Optimized build with `-O3`                                                                  |
| `--config=bench` | Optimized static build for the benchmarks                                                   |
| `--config=py`    | Build the Python bindings                                                                   |
| `--config=msan`  | AddressSanitizer, LeakSanitizer and UndefinedBehaviorSanitizer (GCC, Clang)                 |
| `--config=tsan`  | ThreadSanitizer. Requires ASLR to be disabled, e.g., with `--run_under="setarch x86_64 -R"` |
| `--config=dwyu`  | Check that every target declares the dependencies it includes                               |

## Endianness

The compact representation stores the denominator in the same bytes as the tag bit of the GMP pointer,
so the order of the numerator and denominator in `lightrat_32_s` depends on the platform.

- **Little-endian** (x86, ARM64 and every MSVC target): nothing to do.
- **Big-endian with GCC, Clang or a compatible compiler**: detected automatically through `__BYTE_ORDER__`.
- **Big-endian with any other compiler**: define `LIGHTRAT_WORDS_BIGENDIAN`, both when building the library
  and when compiling code that includes its headers, since it changes the layout of `lightrat_t`.

If the layout is wrong, for example because `LIGHTRAT_WORDS_BIGENDIAN` is defined on a little-endian platform,
the library fails to compile with a static assertion instead of producing wrong results.

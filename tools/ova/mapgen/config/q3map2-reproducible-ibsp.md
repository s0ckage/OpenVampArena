# Reproducible IBSP builds

Two q3map2 stages grouped surfaces by shader pointer address. The IBSP writer also included the current local time. The patch uses stable shader names in both sorts and keeps the compiler version in the BSP marker.

Apply [the patch](q3map2-reproducible-ibsp.patch) to NetRadiant-custom revision `68ecbed64b7be78741878c730279b5471d978c7c`, the source for the pinned 20260114 release. Follow that revision's documented toolchain requirements and build only q3map2.

```sh
git clone https://github.com/Garux/netradiant-custom.git
cd netradiant-custom
git checkout --detach 68ecbed64b7be78741878c730279b5471d978c7c
git apply --check --unidiff-zero /path/to/q3map2-reproducible-ibsp.patch
git apply --unidiff-zero /path/to/q3map2-reproducible-ibsp.patch
```

On Windows use `make MAKEFILE_CONF=msys2-Makefile.conf DEPENDENCIES_CHECK=off DOWNLOAD_GAMEPACKS=no INSTALL_DLLS=no BUILD=release install/q3map2.exe` in the MINGW64 shell after installing the upstream compiler dependencies. With GCC 16, pass `CXXFLAGS="-include cstdint"` for this upstream revision. On Linux with GCC 14 and the upstream development libraries use `make CC=gcc-14 CXX=g++-14 DEPENDENCIES_CHECK=off DOWNLOAD_GAMEPACKS=no BUILD=release install/q3map2.x86_64`.

Use the same generator revision, compiler build, platform and build quality for byte-for-byte comparisons. For the dedicated worker or an explicit local `--once` build, supply the resulting binary and its actual SHA-256 using `--compiler` and `--compiler-sha256`. The stock compiler is still available through the regular installer. Preserve existing Pure packages when switching compiler builds. The map IDs and gameplay key calculation are independent of this patch.

The patched files retain their upstream GPL terms. Keep the pinned corresponding source, this patch and applicable library notices with any redistribution of the modified compiler.

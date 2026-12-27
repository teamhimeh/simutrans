# Third-party notices

Simutrans Pak 3D is an independent modification of Simutrans OTRP. The [architecture guide](docs/ARCHITECTURE.md) describes the changes.

## Engine and runtime resources

The engine is based on [Simutrans OTRP-KUTAv6 v64.2](https://github.com/teamhimeh/simutrans/commit/49d21d7572054ffde2c00146528142471f59e5fd). Copyright belongs to Hj. Malthaner, the Simutrans Team, OTRP contributors and the authors named in the source files. The engine and the C++ changes in this project use the [Artistic License](engine/LICENSE.txt).

The original source notices, including the credits for fonts, translations and music, are retained in [engine/LICENSE.txt](engine/LICENSE.txt) and [engine/simutrans/thanks.txt](engine/simutrans/thanks.txt). Squirrel has a [separate license](engine/simutrans/license_squirrel.txt).

## Runtime libraries

- [SDL3](https://github.com/libsdl-org/SDL) uses the [zlib license](docs/third-party/SDL3-LICENSE.txt). The macOS package includes the linked SDL3 library. The full Windows package uses the [SDL 3.4.16 MinGW SDK](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.16). The Windows EXE-only update statically links SDL3 built from the same release's source archive.
- [zstd](https://github.com/facebook/zstd) is distributed under its [BSD license](docs/third-party/zstd-LICENSE.txt).
- [libpng](https://www.libpng.org/pub/png/libpng.html) is distributed under the [PNG reference library license](docs/third-party/libpng-LICENSE.txt). macOS supplies the system zlib and bzip2 libraries.
- The full Windows package collects the imported runtime libraries and their notices. [MSYS2 package sources](https://github.com/msys2/MINGW-packages) cover the MINGW64 build.

The application includes notices in `Contents/Resources/Licenses` on macOS and `licenses/` on Windows.

## Optional examples and test data

The generated 3D models in this project are dedicated under CC0-1.0. Gameplay paksets are installed separately. Their original licenses apply.

- The optional tests can use [pak64 122.0](https://sourceforge.net/projects/simutrans/files/pak64/122-0/simupak64-122-0.zip/download). The [license notice](docs/third-party/pak64-LICENSE.txt) lists the Artistic License and GPLv3 artwork exceptions. The original sources and artwork are available from the [upstream repository](https://sourceforge.net/p/simutrans/code/HEAD/tree/pak64/).
- The project's [sample 3D meshes, materials and levels of detail](assets/pak3d/starter/LICENSE.txt) are dedicated under CC0-1.0. The shared material PNG was generated with OpenAI image generation. The project originally authored the test scenarios using the Simutrans engine and an external pakset.
- The [transport extension](assets/pak/transport/LICENSE.txt) includes project-authored definitions, icons and OBJ-derived thumbnails under CC0-1.0. The additional menu configuration derives from the original pak64 menu.

How to compile
--------------

Congratulations, you checked out the simutrans source. To compile it,
you have many options, either using Microsoft Visual C++ Express (which
is free in Version 7.0 or up) or some GCC variant including clang.

To compile you will need the following libraries:
libz (https://www.zlib.net/)
libpng (http://www.libpng.org/pub/png/)
libbz2.lib (compile from source from https://sourceware.org/bzip2/downloads.html)

The following are also recommendend, but optional
libfreetype (https://www.freetype.org/)
libminiupnpc (http://miniupnp.free.fr/ or https://miniupnp.tuxfamily.org/)
libzstd (https://github.com/facebook/zstd)

For the recommended SDL2-support you need
libSDL2 [better than libSDL] (https://libsdl.org/)
libSDL_mixer (https://www.libsdl.org/projects/SDL_mixer/)

The link for allegro lib is (but the allegro backend has not been
tested for a long time):
https://liballeg.org/old.html

To make life easier, you can follow the instructions to compile OpenTTD:
http://wiki.openttd.org/Category:Compiling_OpenTTD
A system set up for OpenTTD will also compile simutrans (except for
bzlib2, see below sections).

If you are on a MS Windows machine, download either MS VC Express or
MSYS2. MSVC is easy for debugging, MSYS2 is easy to set up (but it has to
be done on the command line).

The packages needed for MSYS2 are (install and build in the "MSYS2 UCRT64"
shell)
make
git
autoconf (only to run configure)
mingw-w64-ucrt-x86_64-gcc
mingw-w64-ucrt-x86_64-pkgconf
mingw-w64-ucrt-x86_64-zlib (required)
mingw-w64-ucrt-x86_64-bzip2 (required)
mingw-w64-ucrt-x86_64-libpng (required)
mingw-w64-ucrt-x86_64-freetype (optional, for scalable font support)
mingw-w64-ucrt-x86_64-brotli (only to link freetype statically)
mingw-w64-ucrt-x86_64-zstd (optional, for zstd compressed savegames)
mingw-w64-ucrt-x86_64-miniupnpc (optional, for easy server option)
mingw-w64-ucrt-x86_64-SDL2 (only if you want an SDL2 build)
mingw-w64-ucrt-x86_64-sdl3 (only if you want an SDL3 build)

For all other systems, it is recommended you get latest GCC 3.46 or higher
and matching zlib, libbzip2, and libpng and SDL or SDL2 library. For linux
systems you may have to use tools like apt-get, yast2, yum, ...

Typical package names are (ending may be also -devel)
libsdl2-dev or libsdl1.2-dev
zlib-dev
libpng-dev
libbz2-dev
libminiupnpc-dev
libfreetype-dev
Depending on your distribution, there may be also number needed, like
libfreetype2-dev or libminiupnpc6-dev

To build on Haiku you must use GCC4 (type "setarch x86" in the current
nightlies). To incorporate bz2lib, download make bz2lib and add them
manually (via FLAGS = -I/dwonloadeddir -L/downloadeddir). However, simutrans
has a Haikuporter package, which may build the lastest version.

You will also need git to get the source and autoconf to create configure.

Clone the latest source or check out a certain revision.
I recommend always to use the latest source, since it does not make any
sense to work with buggy code.

The address is:
https://github.com/teamhimeh/simutrans
The development branch is OTRP-KUTAv6.

A commandline would look like this:
git clone https://github.com/teamhimeh/simutrans.git

If everything is set up, you can run autoconf and then configure inside the
source directory. This should
create a config.default file with all the needed settings. Try to compile
using make. You can manually fine edit config.default to enable other
settings.

Typically you type into a command window:
autoconf
./configure
make

The executable compiled by this is located in the source directory,
i.e. "./sim" (if you write config.default by hand as described below, it is
in "build/default" unless you set PROGDIR). You can start it by this
cd simutrans
../sim -use_workdir
but you will need to add at least one pak to the simutrans directory.

You can run ./distribute.sh which will give you a zip file that contains
everything (minus a pak) needed to run simutrans.


IMPORTANT:
----------

If you want to contribute, read the coding guidelines in
documentation/coding_styles.txt


The following instructions are manual setup for GCC/Clang systems:
------------------------------------------------------------------

Go to the source directory.

Then copy the file config.template to config.default and edit
the file. You must define (i.e. uncomment by removing the leading # character)
at least the following variables:

- BACKEND (gdi, sdl, sdl2, sdl3, posix)
- OSTYPE (you should know it)

I recommend to uncomment #DEBUG=1 and #OPTIMISE = 1 (i.e. removing the #),
if you build for your own use.

For allegro or libsdl you may need to define the path of the config file
(or at least on win98 an empty path).

Finally type make. If you want a smaller program and do not care about error
messages, you can comment out #DEBUG=1 and run "strip sim" resp.
"strip sim.exe" after compile and linking.


The following instructions are for MS Visual C Express:
-------------------------------------------------------

Download Visual Express C++ (tested for 2012 upwards)
http://www.microsoft.com/express/Downloads/

For most libraries you will easily find binaries. A quick start for some of
them is the bundle used for OpenTTD:
https://www.openttd.org/en/download-openttd-useful/6.0

The bzip2 source tarball comes with an archive where you can easily build
your own libbz2.lib file.

For debugging, you have to set the correct working directory, i.e. the
directory where the pak/ folders are located and use the -use_workdir
command line option.

Nagoya, Oct 2018

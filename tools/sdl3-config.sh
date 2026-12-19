#!/bin/sh
sdl_prefix=${SIM3D_DEPS:-$(brew --prefix sdl3)}
case "$*" in
  *--cflags*) printf '%s\n' "-I$sdl_prefix/include" ;;
  *--libs*) printf '%s\n' "-L$sdl_prefix/lib -lSDL3" ;;
  *) exit 1 ;;
esac

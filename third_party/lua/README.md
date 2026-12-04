# Lua 5.4.9

Selected upstream sources from [Lua 5.4.9](https://www.lua.org/ftp/lua-5.4.9.tar.gz).
The upstream archive's SHA-256 is
`2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6`.

Soluthm builds the sources without modification in Lua's C++ exception mode so
protected Lua calls unwind the C++ host stack. It links the interpreter and the
base, math, string, table and UTF-8 libraries. The loader exposes a subset of
these libraries to skins.

See [LICENSE.txt](LICENSE.txt) and the [Lua 5.4 manual](https://www.lua.org/manual/5.4/).

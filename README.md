# extDB3
I have created this repository as an archive to download extDB3, since the repository was closed by bitbucket https://bitbucket.org/torndeco/extdb3/.

Both Linux x86 (`extDB3.so`) and Linux x64 (`extDB3_x64.so`) binaries are included (v1.034).

### Linux Requirements (v1.034+)
- As of **v1.034**, both `extDB3.so` (32-bit) and `extDB3_x64.so` (64-bit) are statically linked against `libstdc++`, `libgcc`, and MariaDB Connector/C with **no `libtbb2` / `libtbbmalloc2` / `libtbb2:i386` dependency**.
- No extra `apt` packages are required on modern Debian 12+, Ubuntu 22.04/24.04+, or container hosts (Pterodactyl/Docker).
- *(Note for legacy v1.031–v1.033 binaries on Debian 12+: `libtbb2` was removed and replaced by `libtbbmalloc2` — upgrade to v1.034 to avoid TBB altogether.)*

### Building on Linux (x64 & x86)
```bash
# 64-bit (extDB3_x64.so)
cmake -S . -B build-linux-x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux-x64 --parallel

# 32-bit (extDB3.so)
cmake -S . -B build-linux-x86 -DCMAKE_BUILD_TYPE=Release -DBUILD_32BIT=ON
cmake --build build-linux-x86 --parallel
```

# Description
extDB3 is an Arma3 Addon for connecting to Databases (currently only MariaDB/MySQL).
The main purpose for extDB3 is for persistent missions in Arma.
Note it will require some knowledge about SQF & SQL to use.
extDB3 is also designed to be flexible & secure at the same time.

### License
"extDB3 Addon" is distributed under GPLv3 or later
http://www.gnu.org/licenses/
Creative Commons Attribution-NonCommercial-NoDerivatives 4.0 International License https://creativecommons.org/licenses/by-nc-nd/4.0/

The extension (shared library) i.e extDB3.dll / extDB3.so source code is protected by copyright & is not available publicly under any license atm.
But you do have permission to alter/compile the source code for personal usage only.
If you wish to redistribute/repackage extDB3.dll / extDB3.so separately you need to ask and get permission first, unless you are covered by FLOSS Exception below.

### ~~ Arma Server Monetization
You have permission to use "extDB3 Addon" on a monetized arma server(s).
Please remember to share by donating to various authors that create content / tools that you are using.

### Donate link
https://www.paypal.com/cgi-bin/webscr?cmd=_s-xclick&hosted_button_id=2SUEFTGABTAM2

### Wiki
https://github.com/SteezCram/extDB3/wiki

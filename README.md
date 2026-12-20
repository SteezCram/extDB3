# extDB3
This is now the Official extDB3, since the repository was closed by bitbucket https://bitbucket.org/torndeco/extdb3/. and since the original maintainer torndeco abandoned the project. 

Both Linux (`extDB3.so`, `extDB3_x64.so`) and Windows (`extDB3.dll`, `extDB3_x64.dll`) x86 & x64 binaries are included (**v1.037**).

# Description
extDB3 is an Arma3 Addon for connecting to Databases (currently only MariaDB/MySQL).
The main purpose for extDB3 is for persistent missions in Arma.
Note it will require some knowledge about SQF & SQL to use.
extDB3 is also designed to be flexible & secure at the same time.

### Requirements (v1.034+ / v1.037)
- **Windows:** Both `extDB3.dll` (32-bit) and `extDB3_x64.dll` (64-bit) are statically linked (`/MT`, static MariaDB Connector/C, Windows Schannel TLS) with **no `tbbmalloc.dll` / `tbbmalloc_x64.dll`, `libmariadb.dll`, or VC++ Redistributable dependency**.
- **Linux:** Both `extDB3.so` (32-bit) and `extDB3_x64.so` (64-bit) are statically linked against `libstdc++`, `libgcc`, and MariaDB Connector/C with **no `libtbb2` / `libtbbmalloc2` / `libtbb2:i386` dependency**.
- No extra `apt` packages are required on modern Debian 12+, Ubuntu 22.04/24.04+, or container hosts (Pterodactyl/Docker).
- *(Note for legacy v1.031–v1.033 binaries on Debian 12+: `libtbb2` was removed and replaced by `libtbbmalloc2` — upgrade to v1.037 to avoid TBB altogether.)*

### Building from Source (Linux & Windows)
```bash
# Linux 64-bit (extDB3_x64.so)
cmake -S . -B build-linux-x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux-x64 --parallel

# Linux 32-bit (extDB3.so)
cmake -S . -B build-linux-x86 -DCMAKE_BUILD_TYPE=Release -DBUILD_32BIT=ON
cmake --build build-linux-x86 --parallel

# Windows 64-bit / 32-bit (Visual Studio 2022, static /MT)
cmake -S . -B build-win-x64 -G "Visual Studio 17 2022" -A x64 -DBOOST_ROOT=... -DMARIADB_INCLUDE_DIR=... -DMARIADB_LIBRARY=...
cmake --build build-win-x64 --config Release --parallel
```

### New Features in v1.035 – v1.037
- **Built-in SQF Function Library (`@extDB3/addons/extdb3.pbo`):**
  - `extDB3_fnc_isLoaded`, `extDB3_fnc_version` — check extension availability and version.
  - `extDB3_fnc_init` — one-call database + protocol setup (`["Database", "SQL", "main", "TEXT"] call extDB3_fnc_init`).
  - `extDB3_fnc_sync` — synchronous query returning `[_ok, _rowsOrError]`.
  - `extDB3_fnc_async` — fire-and-forget async query.
  - `extDB3_fnc_asyncWait` — scheduled (`spawn`) async query with automatic `[5]` multi-part assembly.
  - `extDB3_fnc_asyncCallback` — non-blocking native `ExtensionCallback` query (`[_query, { params ["_ok", "_rows", "_ctx"]; ... }, _ctx] call extDB3_fnc_asyncCallback`).
  - `extDB3_fnc_beGuid`, `extDB3_fnc_time`, `extDB3_fnc_dateAdd`, `extDB3_fnc_uptime`, `extDB3_fnc_strip`, `extDB3_fnc_lock`, `extDB3_fnc_reset`.
- **Clean ASCII Art Startup Banner & Optional TLS/SSL Config:**
  - Replaced legacy 2015–2020 startup notices and thread-dot spam with a clean `extDB3` ASCII art banner.
  - Non-TLS local MariaDB/XAMPP servers work out of the box on Connector/C 3.4+, with optional per-profile `SSL`, `SSL Verify`, `SSL CA`, `SSL Cert`, `SSL Key` keys in `extdb3-conf.ini`.
- **`RVExtensionArgs` Support (backwards-compatible with `RVExtension`):**
  - Utility: `"extDB3" callExtension ["VERSION", []]`, `["BEGUID", ["76561198012345678"]]`, `["LOCAL_TIME", []]`, `["UTC_TIME", []]`, `["UPTIME2", ["SECONDS"]]`, `["DATEADD", ["[2026,12,17,12,0,0]", "[1,0,0,0]"]]`, `["CALLBACK_STATUS", []]`
  - Setup: `["ADD_DATABASE", ["Database"]]`, `["ADD_DATABASE_PROTOCOL", ["Database", "SQL_CUSTOM", "custom", "custom.ini"]]`, `["LOCK", []]`
  - Queries (colon-safe for `SQL_CUSTOM` when passing parameters as separate array items):
    - `["SYNC", ["custom", "savePlayer", _uid, _nameWithColons, _cash]]`
    - `["ASYNC", ["custom", "logEvent", _uid, _msg]]`
    - `["ASYNC_SAVE", ["custom", "loadPlayer", _uid]]` (poll via `["GET", [_id]]` / `["GET_MULTI", [_id]]`)
    - `["ASYNC_CALLBACK", ["custom", "loadPlayer", _uid]]` (or `["ASYNC_CALLBACK_TAG", ["my_tag", "custom", "loadPlayer", _uid]]`)
- **Native Async Callbacks (`RVExtensionRegisterCallback`):**
  - Use `"extDB3" callExtension "3:<protocol>:<payload>"` or `RVExtensionArgs` `ASYNC_CALLBACK` / `ASYNC_CALLBACK_TAG`.
  - Delivers results directly to Arma's `ExtensionCallback` mission event handler (`_name = "extDB3"`, `_function = "extDB3_async"` or custom tag, `_data = "[<id>,<result>]"` — or `"[<id>,[5]]"` for multi-part fetch via `5:<id>`).
- **BattlEye GUID Lookup (`BEGUID`):**
  - Legacy: `"extDB3" callExtension "9:BEGUID:76561198012345678"` -> `[1,"2d3fe9abaa51e04aa876a7bcfe84e0d6"]`
  - Modern: `"extDB3" callExtension ["BEGUID", ["76561198012345678"]]`
- **Live Color Console (`[Log] Console = true` in `extdb3-conf.ini`):**
  - Opens a color console window on Windows (or colored ANSI stdout on Linux) streaming live SQL queries (`cyan`), info (`green`), warnings (`yellow`), and errors (`red`).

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

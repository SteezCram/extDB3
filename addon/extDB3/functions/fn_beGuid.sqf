/*
	Converts a SteamID64 string or player object to a 32-char BattlEye GUID.

	Params:
		_target  STRING|OBJECT  SteamID64 string or player unit

	Returns:
		STRING BattlEye GUID (or "" if invalid / not loaded)
*/
params [["_target", "", ["", objNull]]];

if !(call extDB3_fnc_isLoaded) exitWith { "" };

private _steamId = if (_target isEqualType objNull) then {
	if (isNull _target) then { "" } else { getPlayerUID _target }
} else {
	_target
};

if (_steamId isEqualTo "") exitWith { "" };

private _res = "extDB3" callExtension ["BEGUID", [_steamId]];
_res params [["_raw", ""], ["_code", 1]];
if (_code != 0) exitWith { "" };

private _parsed = parseSimpleArray _raw;
if (_parsed isEqualType [] && { count _parsed >= 2 } && { (_parsed select 0) isEqualTo 1 }) exitWith
{
	_parsed select 1
};

""

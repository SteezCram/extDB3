/*
	Returns server local or UTC timestamp array [Y, M, D, H, M, S].

	Params:
		_utc     BOOL          Use UTC time instead of local time (default: false)
		_offset  NUMBER|ARRAY  Optional hour offset or [Y,M,D,H,M,S] offset array for local time

	Returns:
		ARRAY [year, month, day, hour, minute, second] or []
*/
params [
	["_utc", false, [false]],
	["_offset", nil, [0, []]]
];

if !(call extDB3_fnc_isLoaded) exitWith { [] };

private _extRes = if (_utc) then {
	"extDB3" callExtension ["UTC_TIME", []]
} else {
	if (isNil "_offset") then {
		"extDB3" callExtension ["LOCAL_TIME", []]
	} else {
		"extDB3" callExtension ["LOCAL_TIME", [_offset]]
	}
};

private _parsed = parseSimpleArray (_extRes select 0);
if (_parsed isEqualType [] && { count _parsed >= 2 } && { (_parsed select 0) isEqualTo 1 }) exitWith
{
	_parsed select 1
};

[]

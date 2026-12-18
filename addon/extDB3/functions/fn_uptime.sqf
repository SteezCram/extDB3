/*
	Returns extDB3 uptime in the requested unit ("SECONDS", "MINUTES", or "HOURS").

	Params:
		_unit  STRING  "SECONDS" (default), "MINUTES", or "HOURS"

	Returns:
		NUMBER uptime (or -1 on failure)
*/
params [["_unit", "SECONDS", [""]]];

if !(call extDB3_fnc_isLoaded) exitWith { -1 };

private _extRes = "extDB3" callExtension ["UPTIME2", [toUpper _unit]];
private _parsed = parseSimpleArray (_extRes select 0);
if (_parsed isEqualType [] && { count _parsed >= 2 } && { (_parsed select 0) isEqualTo 1 }) exitWith
{
	_parsed select 1
};

-1

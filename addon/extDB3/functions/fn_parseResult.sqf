params [["_raw", "", [""]]];

if (_raw isEqualTo "") exitWith { [] };
if (_raw isEqualTo "[]") exitWith { [] };

private _parsed = parseSimpleArray _raw;
if (_parsed isNotEqualTo []) exitWith { _parsed };

private _firstChar = _raw select [0, 1];
if (_firstChar isEqualTo "[") exitWith
{
	private _compiled = call compile _raw;
	if (!isNil "_compiled" && { _compiled isEqualType [] }) exitWith { _compiled };
	[]
};

[]

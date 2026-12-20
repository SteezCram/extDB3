params [
	["_dateArray", [], [[]]],
	["_addArray", [], [[]]]
];

if !(call extDB3_fnc_isLoaded) exitWith { [] };
if (count _dateArray < 6 || { count _addArray < 4 }) exitWith { [] };

private _extRes = "extDB3" callExtension ["DATEADD", [_dateArray, _addArray]];
private _parsed = parseSimpleArray (_extRes select 0);
if (_parsed isEqualType [] && { count _parsed >= 2 } && { (_parsed select 0) isEqualTo 1 }) exitWith
{
	_parsed select 1
};

[]

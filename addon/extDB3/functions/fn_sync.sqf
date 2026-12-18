params [
	["_queryOrCall", "", [""]],
	["_params", [], [[]]],
	["_protocolId", "", [""]]
];

if !(call extDB3_fnc_isLoaded) exitWith { [false, "extDB3 not loaded"] };
if (_protocolId isEqualTo "") then { _protocolId = localNamespace getVariable ["extDB3_var_defaultProtocol", ""]; };
if (_protocolId isEqualTo "" || { _queryOrCall isEqualTo "" }) exitWith { [false, "Missing protocol or query"] };

private _args = [_protocolId, _queryOrCall];
if (_params isNotEqualTo []) then
{
	_args append _params;
};

private _extRes = "extDB3" callExtension ["SYNC", _args];
_extRes params [["_raw", ""], ["_code", 1]];

private _parsed = [_raw] call extDB3_fnc_parseResult;
if (_parsed isEqualType [] && { count _parsed >= 1 }) exitWith
{
	private _ok = (_parsed select 0) isEqualTo 1;
	private _data = if (count _parsed >= 2) then { _parsed select 1 } else { [] };
	[_ok, _data]
};

[_code == 0, _raw]

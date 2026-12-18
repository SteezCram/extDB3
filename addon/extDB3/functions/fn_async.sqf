params [
	["_queryOrCall", "", [""]],
	["_params", [], [[]]],
	["_protocolId", "", [""]]
];

if !(call extDB3_fnc_isLoaded) exitWith { false };
if (_protocolId isEqualTo "") then { _protocolId = localNamespace getVariable ["extDB3_var_defaultProtocol", ""]; };
if (_protocolId isEqualTo "" || { _queryOrCall isEqualTo "" }) exitWith { false };

private _args = [_protocolId, _queryOrCall];
if (_params isNotEqualTo []) then
{
	_args append _params;
};

private _extRes = "extDB3" callExtension ["ASYNC", _args];
(_extRes select 1) == 0

/*
	Queues a fire-and-forget async SQL or SQL_CUSTOM query (no result returned).

	Params:
		_queryOrCall  STRING  Raw SQL query or SQL_CUSTOM call name
		_params       ARRAY   Optional SQL_CUSTOM parameters (colon-safe) (default: [])
		_protocolId   STRING  Protocol handle (default: last initialized protocol)

	Returns:
		BOOL queued
*/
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

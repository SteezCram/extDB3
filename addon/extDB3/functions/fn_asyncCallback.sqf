/*
	Runs a non-blocking async query and delivers [BOOL ok, ANY rowsOrError, ANY callbackArgs]
	to _callback via native ExtensionCallback (falls back to asyncWait if unavailable).

	Params:
		_queryOrCall   STRING  Raw SQL query or SQL_CUSTOM call name
		_callback      CODE    Callback invoked as [_ok, _data, _callbackArgs] call _callback
		_callbackArgs  ANY     Optional context passed through to _callback (default: [])
		_params        ARRAY   Optional SQL_CUSTOM parameters (colon-safe) (default: [])
		_protocolId    STRING  Protocol handle (default: last initialized protocol)

	Returns:
		STRING ticketId (or "" on failure)
*/
params [
	["_queryOrCall", "", [""]],
	["_callback", {}, [{}]],
	["_callbackArgs", []],
	["_params", [], [[]]],
	["_protocolId", "", [""]]
];

if !(call extDB3_fnc_isLoaded) exitWith
{
	[false, "extDB3 not loaded", _callbackArgs] call _callback;
	""
};

if (_protocolId isEqualTo "") then { _protocolId = localNamespace getVariable ["extDB3_var_defaultProtocol", ""]; };
if (_protocolId isEqualTo "" || { _queryOrCall isEqualTo "" }) exitWith
{
	[false, "Missing protocol or query", _callbackArgs] call _callback;
	""
};

private _hasNativeCb = if (!isNil "extDB3_var_hasCallback") then { call extDB3_var_hasCallback } else { false };
if (!_hasNativeCb) exitWith
{
	[_queryOrCall, _callback, _callbackArgs, _params, _protocolId] spawn {
		params ["_q", "_cb", "_cbArgs", "_p", "_proto"];
		private _res = [_q, _p, _proto] call extDB3_fnc_asyncWait;
		_res params ["_ok", "_data"];
		[_ok, _data, _cbArgs] call _cb;
	};
	"fallback"
};

private _args = [_protocolId, _queryOrCall];
if (_params isNotEqualTo []) then
{
	_args append _params;
};

private _queued = "extDB3" callExtension ["ASYNC_CALLBACK", _args];
_queued params [["_queueRaw", ""], ["_queueCode", 1]];
private _queueParsed = [_queueRaw] call extDB3_fnc_parseResult;

if (_queueCode != 0 || { !(_queueParsed isEqualType []) } || { count _queueParsed < 2 } || { (_queueParsed select 0) isNotEqualTo 2 }) exitWith
{
	[false, _queueParsed param [1, _queueRaw], _callbackArgs] call _callback;
	""
};

private _ticket = _queueParsed select 1;
if !(_ticket isEqualType "") then { _ticket = str _ticket; };

private _callbacks = localNamespace getVariable ["extDB3_var_callbacks", createHashMap];
_callbacks set [_ticket, [_callback, _callbackArgs]];
localNamespace setVariable ["extDB3_var_callbacks", _callbacks];

_ticket

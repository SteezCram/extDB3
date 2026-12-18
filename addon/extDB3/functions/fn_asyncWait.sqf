/*
	Runs an async query in scheduled environment (spawn) and waits for the result.
	Automatically handles multi-part [5] responses.

	Params:
		_queryOrCall  STRING  Raw SQL query or SQL_CUSTOM call name
		_params       ARRAY   Optional SQL_CUSTOM parameters (colon-safe) (default: [])
		_protocolId   STRING  Protocol handle (default: last initialized protocol)
		_timeout      NUMBER  Max seconds to wait before aborting (default: 15)

	Returns:
		[BOOL ok, ANY rowsOrError]
*/
params [
	["_queryOrCall", "", [""]],
	["_params", [], [[]]],
	["_protocolId", "", [""]],
	["_timeout", 15, [0]]
];

if (!canSuspend) exitWith
{
	diag_log "[extDB3] extDB3_fnc_asyncWait must be called from a scheduled environment (spawn).";
	[false, "Must be called in scheduled environment"]
};

if !(call extDB3_fnc_isLoaded) exitWith { [false, "extDB3 not loaded"] };
if (_protocolId isEqualTo "") then { _protocolId = localNamespace getVariable ["extDB3_var_defaultProtocol", ""]; };
if (_protocolId isEqualTo "" || { _queryOrCall isEqualTo "" }) exitWith { [false, "Missing protocol or query"] };

private _args = [_protocolId, _queryOrCall];
if (_params isNotEqualTo []) then
{
	_args append _params;
};

private _queued = "extDB3" callExtension ["ASYNC_SAVE", _args];
_queued params [["_queueRaw", ""], ["_queueCode", 1]];
private _queueParsed = [_queueRaw] call extDB3_fnc_parseResult;

if (_queueCode != 0 || { !(_queueParsed isEqualType []) } || { count _queueParsed < 2 } || { (_queueParsed select 0) isNotEqualTo 2 }) exitWith
{
	[false, _queueParsed param [1, _queueRaw]]
};

private _ticket = _queueParsed select 1;
if !(_ticket isEqualType "") then { _ticket = str _ticket; };

private _deadline = diag_tickTime + (_timeout max 1);
private _raw = "";
private _sleepTime = 0.01;

while { diag_tickTime < _deadline } do
{
	private _poll = ("extDB3" callExtension ["GET", [_ticket]]) select 0;
	if (_poll isEqualTo "[3]") then
	{
		uiSleep _sleepTime;
		_sleepTime = (_sleepTime * 1.25) min 0.1;
	}
	else
	{
		if (_poll isEqualTo "[5]") then
		{
			private _chunks = [];
			while { true } do
			{
				private _part = ("extDB3" callExtension ["GET_MULTI", [_ticket]]) select 0;
				if (_part isEqualTo "") exitWith {};
				_chunks pushBack _part;
			};
			_raw = _chunks joinString "";
		}
		else
		{
			_raw = _poll;
		};
		break;
	};
};

if (_raw isEqualTo "") exitWith { [false, "Query timed out"] };

private _parsed = [_raw] call extDB3_fnc_parseResult;
if (_parsed isEqualType [] && { count _parsed >= 1 }) exitWith
{
	private _ok = (_parsed select 0) isEqualTo 1;
	private _data = if (count _parsed >= 2) then { _parsed select 1 } else { [] };
	[_ok, _data]
};

[false, _raw]

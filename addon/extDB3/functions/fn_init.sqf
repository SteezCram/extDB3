/*
	Connects a database profile from extdb3-conf.ini and attaches a protocol.

	Params:
		_profile        STRING  Section name in extdb3-conf.ini (e.g. "Database")
		_protocolType   STRING  "SQL" or "SQL_CUSTOM" (default: "SQL")
		_protocolId     STRING  Protocol handle name (default: _profile)
		_protocolOption STRING  Protocol option / custom ini (default: "TEXT" for SQL)
		_lock           BOOL    Lock extDB3 after setup (default: false)
		_lockCode       STRING  Optional unlock code when locking (default: "")

	Returns:
		[BOOL success, STRING protocolIdOrError]
*/
params [
	["_profile", "", [""]],
	["_protocolType", "SQL", [""]],
	["_protocolId", "", [""]],
	["_protocolOption", "", [""]],
	["_lock", false, [false]],
	["_lockCode", "", [""]]
];

if !(call extDB3_fnc_isLoaded) exitWith { [false, "extDB3 not loaded"] };
if (_profile isEqualTo "") exitWith { [false, "Missing database profile name"] };
if (_protocolId isEqualTo "") then { _protocolId = _profile; };
if (_protocolOption isEqualTo "" && { toUpper _protocolType isEqualTo "SQL" }) then { _protocolOption = "TEXT"; };

private _dbCall = "extDB3" callExtension ["ADD_DATABASE", [_profile]];
_dbCall params [["_dbRaw", ""], ["_dbCode", 1]];
private _dbParsed = [_dbRaw] call extDB3_fnc_parseResult;

// Allow re-init when the profile is already connected (e.g. Eden editor preview restart)
if (_dbCode != 0 && { !((_dbParsed param [1, ""]) isEqualTo "Already Connected to Database") }) exitWith
{
	[false, _dbParsed param [1, _dbRaw]]
};

private _protoArgs = if (_protocolOption isEqualTo "") then {
	[_profile, _protocolType, _protocolId]
} else {
	[_profile, _protocolType, _protocolId, _protocolOption]
};

private _protoCall = "extDB3" callExtension ["ADD_DATABASE_PROTOCOL", _protoArgs];
_protoCall params [["_protoRaw", ""], ["_protoCode", 1]];
private _protoParsed = [_protoRaw] call extDB3_fnc_parseResult;

if (_protoCode != 0 && { !((_protoParsed param [1, ""]) isEqualTo "Error Protocol Name Already Taken") }) exitWith
{
	[false, _protoParsed param [1, _protoRaw]]
};

localNamespace setVariable ["extDB3_var_defaultProtocol", _protocolId];

if (_lock) then
{
	[_lockCode] call extDB3_fnc_lock;
};

[true, _protocolId]

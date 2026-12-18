if (!isServer) exitWith
{
	extDB3_var_loaded = compileFinal "false";
	extDB3_var_version = compileFinal "";
	extDB3_var_hasCallback = compileFinal "false";
};

private _version = "extDB3" callExtension "9:VERSION";
if (_version isEqualTo "") then
{
	diag_log "[extDB3] Extension failed to load (extDB3_x64.dll / extDB3_x64.so not available).";
	extDB3_var_loaded = compileFinal "false";
	extDB3_var_version = compileFinal "";
	extDB3_var_hasCallback = compileFinal "false";
}
else
{
	private _cbStatus = ("extDB3" callExtension "9:CALLBACK_STATUS") isEqualTo "[1]";
	diag_log format ["[extDB3] Loaded v%1 (NativeCallbacks=%2)", _version, _cbStatus];

	extDB3_var_loaded = compileFinal "true";
	extDB3_var_version = compileFinal str _version;
	extDB3_var_hasCallback = compileFinal (if (_cbStatus) then { "true" } else { "false" });

	// Reset per-mission callback registry in localNamespace so clients cannot tamper with it
	localNamespace setVariable ["extDB3_var_callbacks", createHashMap];

	private _prevEh = missionNamespace getVariable ["extDB3_var_cbEH", -1];
	if (_prevEh >= 0) then
	{
		removeMissionEventHandler ["ExtensionCallback", _prevEh];
	};

	private _ehId = addMissionEventHandler ["ExtensionCallback", {
		params ["_name", "_function", "_data"];
		if (_name isNotEqualTo "extDB3") exitWith {};

		private _callbacks = localNamespace getVariable ["extDB3_var_callbacks", createHashMap];
		private _envelope = [_data] call extDB3_fnc_parseResult;
		if !(_envelope isEqualType [] && { count _envelope >= 2 }) exitWith {};

		_envelope params ["_rawTicket", "_payload"];
		private _ticketKey = if (_rawTicket isEqualType "") then { _rawTicket } else { str _rawTicket };

		if !(_ticketKey in _callbacks) exitWith {};

		private _entry = _callbacks deleteAt _ticketKey;
		_entry params ["_code", "_userArgs"];

		// Assemble multi-part response automatically when extension signals [5]
		if (_payload isEqualTo [5]) then
		{
			private _chunks = [];
			while { true } do
			{
				private _part = ("extDB3" callExtension ["GET_MULTI", [_ticketKey]]) select 0;
				if (_part isEqualTo "") exitWith {};
				_chunks pushBack _part;
			};
			_payload = [_chunks joinString ""] call extDB3_fnc_parseResult;
		};

		private _ok = false;
		private _resultData = [];
		if (_payload isEqualType [] && { count _payload >= 1 }) then
		{
			private _status = _payload select 0;
			_ok = (_status isEqualTo 1);
			if (count _payload >= 2) then
			{
				_resultData = _payload select 1;
			};
		}
		else
		{
			_resultData = _payload;
		};

		[_ok, _resultData, _userArgs] call _code;
	}];

	missionNamespace setVariable ["extDB3_var_cbEH", _ehId];
};

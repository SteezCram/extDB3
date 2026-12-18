/*
	Locks or unlocks extDB3 setup commands.

	Params:
		_lockCode  STRING  Optional lock/unlock passcode (default: "")
		_unlock    BOOL    When true, unlocks using _lockCode instead of locking (default: false)

	Returns:
		BOOL success
*/
params [
	["_lockCode", "", [""]],
	["_unlock", false, [false]]
];

if !(call extDB3_fnc_isLoaded) exitWith { false };

private _extRes = if (_unlock) then {
	"extDB3" callExtension ["UNLOCK", [_lockCode]]
} else {
	if (_lockCode isEqualTo "") then {
		"extDB3" callExtension ["LOCK", []]
	} else {
		"extDB3" callExtension ["LOCK", [_lockCode]]
	}
};

(_extRes select 1) == 0

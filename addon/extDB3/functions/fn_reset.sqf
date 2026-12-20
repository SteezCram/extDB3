if !(call extDB3_fnc_isLoaded) exitWith { false };

private _extRes = "extDB3" callExtension ["RESET", []];
if ((_extRes select 1) == 0) exitWith
{
	localNamespace setVariable ["extDB3_var_defaultProtocol", ""];
	localNamespace setVariable ["extDB3_var_callbacks", createHashMap];
	true
};

false

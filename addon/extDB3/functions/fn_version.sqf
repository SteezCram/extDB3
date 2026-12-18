if !(call extDB3_fnc_isLoaded) exitWith { "" };
if (!isNil "extDB3_var_version") exitWith { call extDB3_var_version };
"extDB3" callExtension "9:VERSION"

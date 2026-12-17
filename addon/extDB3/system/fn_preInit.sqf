diag_log "---------------------------------------------------------------------";
diag_log "---------------------------------------------------------------------";
private _result = "extDB3" callExtension "9:VERSION";
if (_result == "") then
{
	diag_log "extDB3 Failed to Load, Check Requirements @ https://github.com/SteezCram/extDB3/wiki/Installation";
	diag_log "";
	diag_log "If you are running this on a client, Battleye will randomly block extensions. Try disabling Battleye";
	extDB3_var_loaded = compileFinal "false";
} else {
	diag_log format ["extDB3 Loaded (v%1)", _result];
	extDB3_var_loaded = compileFinal "true";
};
diag_log "---------------------------------------------------------------------";
diag_log "---------------------------------------------------------------------";

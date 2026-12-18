/*
	Strips characters commonly used for SQL/protocol separator injection from untrusted text.

	Params:
		_text      STRING  Input string to sanitize
		_badChars  STRING  Characters to remove (default: `:"';\`)

	Returns:
		STRING sanitized text
*/
params [
	["_text", "", [""]],
	["_badChars", ":""';\", [""]]
];

if (_text isEqualTo "") exitWith { "" };

private _badCodes = toArray _badChars;
private _filtered = (toArray _text) select { !(_x in _badCodes) };
toString _filtered

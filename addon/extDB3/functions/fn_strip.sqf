params [
	["_text", "", [""]],
	["_badChars", ":""';\", [""]]
];

if (_text isEqualTo "") exitWith { "" };

private _badCodes = toArray _badChars;
private _filtered = (toArray _text) select { !(_x in _badCodes) };
toString _filtered

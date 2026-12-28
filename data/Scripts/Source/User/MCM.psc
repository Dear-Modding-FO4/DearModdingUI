Scriptname MCM Native Hidden

bool Function IsInstalled() native global
int Function GetVersionCode() native global
Function RefreshMenu() native global

int Function GetModSettingInt(string asModName, string asSetting) native global
bool Function GetModSettingBool(string asModName, string asSetting) native global
float Function GetModSettingFloat(string asModName, string asSetting) native global
string Function GetModSettingString(string asModName, string asSetting) native global

Function SetModSettingInt(string asModName, string asSetting, int aiValue) native global
Function SetModSettingBool(string asModName, string asSetting, bool abValue) native global
Function SetModSettingFloat(string asModName, string asSetting, float afValue) native global
Function SetModSettingString(string asModName, string asSetting, string asValue) native global

/* Console test for the tweak apply/revert semantics. It runs the exact
 * read/write/revert pattern used by TweaksState against a THROWAWAY registry
 * key it creates and deletes, so it touches zero real settings. It proves the
 * two cases that make "Revert" trustworthy:
 *   A) a value that was absent  -> apply writes it   -> revert deletes it.
 *   B) a value that existed (7)  -> apply overwrites   -> revert restores 7.
 * Not part of the main application. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>

static const wchar_t* kKey  = L"Software\\PerfBoosterSelfTest";
static const wchar_t* kName = L"TestValue";

/* Same three helpers TweaksState uses (kept local so this is standalone). */
static bool readDword(const wchar_t* subkey, const wchar_t* name, DWORD& out)
{
    DWORD data = 0, cb = sizeof(data);
    return RegGetValueW(HKEY_CURRENT_USER, subkey, name, RRF_RT_REG_DWORD,
                        nullptr, &data, &cb) == ERROR_SUCCESS ? (out = data, true) : false;
}
static bool writeDword(const wchar_t* subkey, const wchar_t* name, DWORD value)
{
    HKEY h = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subkey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &h, nullptr) != ERROR_SUCCESS)
        return false;
    LONG r = RegSetValueExW(h, name, 0, REG_DWORD, (const BYTE*)&value, sizeof(value));
    RegCloseKey(h);
    return r == ERROR_SUCCESS;
}
static bool deleteValue(const wchar_t* subkey, const wchar_t* name)
{
    HKEY h = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subkey, 0, KEY_SET_VALUE, &h) != ERROR_SUCCESS)
        return true;
    LONG r = RegDeleteValueW(h, name);
    RegCloseKey(h);
    return r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND;
}

int main()
{
    bool passA = false, passB = false;

    /* Start clean. */
    deleteValue(kKey, kName);

    /* --- Case A: value absent before apply. --- */
    DWORD tmp = 0;
    bool hadPrevA = readDword(kKey, kName, tmp);   /* record prior state */
    writeDword(kKey, kName, 0);                     /* apply */
    bool appliedA = readDword(kKey, kName, tmp) && tmp == 0;
    /* revert: it was absent, so delete restores absence. */
    if (!hadPrevA) deleteValue(kKey, kName);
    bool goneA = !readDword(kKey, kName, tmp);
    passA = (!hadPrevA) && appliedA && goneA;
    printf("Case A (was absent): applied=%d  revert->absent=%d  => %s\n",
           appliedA, goneA, passA ? "PASS" : "FAIL");

    /* --- Case B: value present (7) before apply. --- */
    writeDword(kKey, kName, 7);
    DWORD prevB = 0;
    bool hadPrevB = readDword(kKey, kName, prevB);  /* record prior state (7) */
    writeDword(kKey, kName, 0);                      /* apply */
    bool appliedB = readDword(kKey, kName, tmp) && tmp == 0;
    /* revert: restore the recorded previous value. */
    if (hadPrevB) writeDword(kKey, kName, prevB);
    bool restoredB = readDword(kKey, kName, tmp) && tmp == 7;
    passB = hadPrevB && prevB == 7 && appliedB && restoredB;
    printf("Case B (was 7):      applied=%d  revert->7=%d       => %s\n",
           appliedB, restoredB, passB ? "PASS" : "FAIL");

    /* Remove the throwaway key entirely - leave the registry as we found it. */
    RegDeleteKeyW(HKEY_CURRENT_USER, kKey);

    printf("RESULT: %s\n", (passA && passB)
           ? "PASS - revert restores the exact prior state (value and absence)"
           : "FAIL");
    return (passA && passB) ? 0 : 1;
}

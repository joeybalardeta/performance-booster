/* Read-only diagnostic: dumps every commonly-populated Win32_PhysicalMemory
 * string property, to see whether a friendlier name hides somewhere besides
 * Manufacturer/PartNumber. No writes of any kind. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wbemidl.h>
#include <cstdio>
#include <string>

static std::string bstrToUtf8(BSTR b)
{
    if (!b) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, b, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) return {};
    std::string s(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, b, -1, &s[0], len, nullptr, nullptr);
    return s;
}

static void printProp(IWbemClassObject* obj, const wchar_t* name)
{
    VARIANT v;
    VariantInit(&v);
    obj->Get(name, 0, &v, nullptr, nullptr);
    if (v.vt == VT_BSTR)
        printf("    %-16ls = '%s'\n", name, bstrToUtf8(v.bstrVal).c_str());
    else if (v.vt == VT_I4)
        printf("    %-16ls = %ld\n", name, v.lVal);
    else
        printf("    %-16ls = (vt=%d)\n", name, v.vt);
    VariantClear(&v);
}

int main()
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    CoInitializeSecurity(nullptr, -1, nullptr, nullptr, RPC_C_AUTHN_LEVEL_DEFAULT,
                         RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE, nullptr);

    IWbemLocator*  loc = nullptr;
    IWbemServices* svc = nullptr;
    CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_IWbemLocator, (void**)&loc);
    BSTR ns = SysAllocString(L"ROOT\\CIMV2");
    loc->ConnectServer(ns, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &svc);
    CoSetProxyBlanket(svc, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                      RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);

    BSTR lang  = SysAllocString(L"WQL");
    BSTR query = SysAllocString(L"SELECT * FROM Win32_PhysicalMemory");
    IEnumWbemClassObject* en = nullptr;
    svc->ExecQuery(lang, query, WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &en);

    IWbemClassObject* obj = nullptr;
    ULONG got = 0;
    int stick = 0;
    while (en->Next(WBEM_INFINITE, 1, &obj, &got) == S_OK && got) {
        printf("Stick %d:\n", stick++);
        printProp(obj, L"Manufacturer");
        printProp(obj, L"PartNumber");
        printProp(obj, L"BankLabel");
        printProp(obj, L"DeviceLocator");
        printProp(obj, L"Tag");
        printProp(obj, L"SerialNumber");
        printProp(obj, L"MemoryType");
        printProp(obj, L"SMBIOSMemoryType");
        printProp(obj, L"FormFactor");
        printProp(obj, L"TypeDetail");
        obj->Release();
    }

    en->Release();
    SysFreeString(lang);
    SysFreeString(query);
    svc->Release();
    SysFreeString(ns);
    loc->Release();
    CoUninitialize();
    return 0;
}

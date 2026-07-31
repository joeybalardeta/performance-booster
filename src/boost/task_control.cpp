#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <taskschd.h>
#include "boost/task_control.h"
#include "util/winstr.h"

namespace {
    /* Defined here rather than linked from taskschd.lib, which MinGW does not
     * ship a GUID library for. Must match task_manager.cpp. */
    const CLSID kClsidTaskScheduler =
        { 0x0f87369f, 0xa4e5, 0x4cfc, { 0xbd,0x3e,0x73,0xe6,0x15,0x45,0x72,0xdd } };
    const IID   kIidTaskService =
        { 0x2faba4c7, 0x4da9, 0x4013, { 0x96,0x97,0x20,0xcc,0x3f,0xd4,0x0f,0x85 } };

    void setErr(std::string* err, const std::string& text)
    {
        if (err) *err = text;
    }

    /* Flips one task's Enabled flag. Both public entry points funnel here
     * because enable and disable differ only in the value written. */
    bool setTaskEnabled(const std::string& path, bool enabled, std::string* err)
    {
        HRESULT          hrIni;
        ITaskService*    svc  = nullptr;
        IRegisteredTask* task = nullptr;
        ITaskFolder*     root = nullptr;
        bool             ok   = false;

        if (path.empty()) {
            setErr(err, "empty task path");
            return false;
        }

        hrIni = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

        if (CoCreateInstance(kClsidTaskScheduler, nullptr, CLSCTX_INPROC_SERVER,
                             kIidTaskService, (void**)&svc) == S_OK && svc) {
            VARIANT empty;
            VariantInit(&empty);

            if (svc->Connect(empty, empty, empty, empty) == S_OK) {
                BSTR rootPath = SysAllocString(L"\\");
                if (svc->GetFolder(rootPath, &root) == S_OK && root) {
                    std::wstring wpath = winstr::widen(path);
                    BSTR         bpath = SysAllocString(wpath.c_str());

                    HRESULT hr = root->GetTask(bpath, &task);
                    if (hr == S_OK && task) {
                        hr = task->put_Enabled(enabled ? VARIANT_TRUE : VARIANT_FALSE);
                        ok = (hr == S_OK);
                        if (!ok) setErr(err, winstr::errorText((unsigned long)hr));
                        task->Release();
                    } else {
                        setErr(err, winstr::errorText((unsigned long)hr));
                    }

                    SysFreeString(bpath);
                    root->Release();
                } else {
                    setErr(err, "cannot open the root task folder");
                }
                SysFreeString(rootPath);
            } else {
                setErr(err, "cannot connect to the Task Scheduler service");
            }
            svc->Release();
        } else {
            setErr(err, "Task Scheduler is unavailable");
        }

        if (SUCCEEDED(hrIni)) CoUninitialize();
        return ok;
    }
} /* namespace */

bool disableTask(const std::string& path, std::string* err)
{
    return setTaskEnabled(path, false, err);
} /* disableTask */

bool enableTask(const std::string& path, std::string* err)
{
    return setTaskEnabled(path, true, err);
} /* enableTask */

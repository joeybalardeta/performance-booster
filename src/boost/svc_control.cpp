#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsvc.h>
#include "boost/svc_control.h"
#include "util/winstr.h"

namespace {
    /* Stores a failure reason when the caller asked for one. */
    void setErr(std::string* err, const std::string& text)
    {
        if (err) *err = text;
    }

    /* Polls the service until it reaches the desired state or the timeout
     * elapses. Returns true only if the desired state was actually observed. */
    bool waitForState(SC_HANDLE svc, DWORD desired, DWORD timeoutMs)
    {
        SERVICE_STATUS_PROCESS ssp = {};
        DWORD needed = 0;
        DWORD waited = 0;

        /* Poll in short slices so a quick transition returns promptly. */
        while (waited < timeoutMs) {
            if (!QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO,
                                      (BYTE*)&ssp, sizeof(ssp), &needed))
                return false;
            if (ssp.dwCurrentState == desired) return true;
            Sleep(100);
            waited += 100;
        }
        return false;
    }

    /* Opens the SCM and one service with the given access; both handles are
     * returned so the caller can act and then close them. */
    bool openService(const std::string& name, DWORD access,
                     SC_HANDLE& scmOut, SC_HANDLE& svcOut, std::string* err)
    {
        scmOut = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (!scmOut) {
            setErr(err, winstr::errorText(GetLastError()));
            return false;
        }

        std::wstring wname = winstr::widen(name);
        svcOut = OpenServiceW(scmOut, wname.c_str(), access);
        if (!svcOut) {
            setErr(err, winstr::errorText(GetLastError()));
            CloseServiceHandle(scmOut);
            scmOut = nullptr;
            return false;
        }
        return true;
    }
} /* namespace */

/* Sends a stop control and waits for the service to report SERVICE_STOPPED. */
bool stopService(const std::string& name, std::string* err)
{
    SC_HANDLE      scm    = nullptr;
    SC_HANDLE      svc    = nullptr;
    SERVICE_STATUS status = {};
    bool           ok     = false;

    if (!openService(name, SERVICE_STOP | SERVICE_QUERY_STATUS, scm, svc, err))
        return false;

    /* Fire the stop, then confirm it actually reached the stopped state. A
     * service with running dependents refuses to stop - reported as failure. */
    if (!ControlService(svc, SERVICE_CONTROL_STOP, &status)) {
        setErr(err, winstr::errorText(GetLastError()));
    } else {
        ok = (status.dwCurrentState == SERVICE_STOPPED) ||
             waitForState(svc, SERVICE_STOPPED, 8000);
        if (!ok) setErr(err, "did not stop within 8s");
    }

    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return ok;
} /* stopService */

/* Starts the service and waits for it to report SERVICE_RUNNING. Treats an
 * already-running service as success. */
bool startService(const std::string& name, std::string* err)
{
    SC_HANDLE scm = nullptr;
    SC_HANDLE svc = nullptr;
    bool      ok  = false;

    if (!openService(name, SERVICE_START | SERVICE_QUERY_STATUS, scm, svc, err))
        return false;

    /* An already-running service returns ERROR_SERVICE_ALREADY_RUNNING - which
     * is exactly the state we want, so count it as success. */
    if (StartServiceW(svc, 0, nullptr)) {
        ok = waitForState(svc, SERVICE_RUNNING, 8000);
        if (!ok) setErr(err, "did not start within 8s");
    } else {
        DWORD e = GetLastError();
        if (e == ERROR_SERVICE_ALREADY_RUNNING) ok = true;
        else                                    setErr(err, winstr::errorText(e));
    }

    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return ok;
} /* startService */

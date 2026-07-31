/* Read-only check that SHQueryUserNotificationState resolves and returns a
 * sane state right now (no fullscreen app expected), plus the Steam
 * RunningAppID registry read. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <string>

int main()
{
    QUERY_USER_NOTIFICATION_STATE state;
    HRESULT hr = SHQueryUserNotificationState(&state);
    printf("SHQueryUserNotificationState: hr=0x%08lx  state=%d", (unsigned long)hr, (int)state);
    switch (state) {
    case QUNS_NOT_PRESENT:            printf(" (NOT_PRESENT)\n"); break;
    case QUNS_BUSY:                   printf(" (BUSY)\n"); break;
    case QUNS_RUNNING_D3D_FULL_SCREEN: printf(" (RUNNING_D3D_FULL_SCREEN)\n"); break;
    case QUNS_PRESENTATION_MODE:      printf(" (PRESENTATION_MODE)\n"); break;
    case QUNS_ACCEPTS_NOTIFICATIONS:  printf(" (ACCEPTS_NOTIFICATIONS)\n"); break;
    case QUNS_QUIET_TIME:             printf(" (QUIET_TIME)\n"); break;
    default:                          printf(" (unknown)\n"); break;
    }

    DWORD appId = 0, cb = sizeof(appId);
    LONG r = RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"RunningAppID",
                          RRF_RT_REG_DWORD, nullptr, &appId, &cb);
    printf("Steam RunningAppID: %s\n", r == ERROR_SUCCESS ? std::to_string(appId).c_str() : "(key/value not found)");

    return 0;
}

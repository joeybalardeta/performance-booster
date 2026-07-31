/* Read-only check of the four new tweaks (sysresponsiveness, powerthrottling,
 * coreparking, nagle): refresh() must find each item and report a plausible
 * value without ever calling apply()/revert() - no registry or power-plan
 * write happens here. */
#include <cstdio>
#include "tweaks/tweaks_state.h"

int main()
{
    TweaksState ts;
    ts.refresh();

    const char* keys[] = { "sysresponsiveness", "powerthrottling", "coreparking", "nagle" };
    int failures = 0;

    for (const char* k : keys) {
        const TweakItem* found = nullptr;
        for (const TweakItem& it : ts.items())
            if (it.key == k) { found = &it; break; }

        if (!found) {
            printf("FAIL: '%s' missing from items()\n", k);
            ++failures;
            continue;
        }
        printf("%-20s value='%-16s' optimal=%d applyable=%d  (%s)\n",
               found->key.c_str(), found->value.c_str(), found->optimal,
               found->applyable, found->label.c_str());
    }

    printf("\nRESULT: %s (read-only - no apply()/revert() called)\n",
           failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
} /* main */

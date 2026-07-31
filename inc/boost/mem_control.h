#pragma once

/* One-shot memory reclaim. Trims the working set of every process it can open
 * (except this one and the system idle/System processes) and purges the system
 * standby cache list, then reports how many MB of physical RAM became
 * available. There is nothing to revert - the RAM simply refills as it is
 * needed again - so this is an action, not a boost-mode toggle. Requires
 * Administrator for the standby-list purge (the app always runs elevated). */
unsigned long long trimMemory();

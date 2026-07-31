#pragma once
#include <vector>
#include <string>

/* One system setting the booster cares about, with its current value and
 * whether the app can apply/revert it. Unlike the process/service boost, these
 * settings are persistent: applying one leaves it applied until it is reverted
 * (or the machine changes it), independent of boost mode. */
struct TweakItem {
    std::string key;          /* stable id used to apply/revert (e.g. "gamedvr") */
    std::string label;        /* human-readable name */
    std::string value;        /* current value as text */
    bool        optimal;      /* is the current value already good for gaming? */
    bool        applyable;    /* can the app change this one? (some are info-only) */
    bool        appliedByApp; /* did the app change it this session? */
    std::string hint;         /* what applying does */
};

/* Previous TcpAckFrequency/TCPNoDelay values for one network adapter, recorded
 * so the Nagle tweak can restore each adapter exactly. */
struct NicPrevValue {
    std::string   subkey;             /* adapter key name (a GUID string) */
    bool          hadAck     = false;
    unsigned long ack        = 0;
    bool          hadNoDelay = false;
    unsigned long noDelay    = 0;
};

/* One registry value's previous state, for tweaks that write several values
 * under a single key (the MMCSS Games task profile). Records the type too, so a
 * revert restores a REG_SZ as a REG_SZ. */
struct RegPrevValue {
    std::string   name;              /* value name */
    bool          had      = false;  /* did it exist before? */
    bool          isString = false;  /* REG_SZ rather than REG_DWORD */
    unsigned long dword    = 0;
    std::string   str;
};

/* A setting the app has changed, recorded with enough to revert it exactly.
 * Stored with plain types only so this header stays free of <windows.h>. */
struct AppliedTweak {
    std::string   key;
    bool          isPower       = false; /* power plan vs registry DWORD */
    bool          hadPrev       = false; /* did the reg value exist before? */
    unsigned long prevValue     = 0;     /* previous REG_DWORD */
    unsigned char prevScheme[16] = {0};  /* previous power scheme GUID bytes
                                           * (isPower), or the scheme the core
                                           * parking value belongs to
                                           * (isCoreParking) */

    bool          isCoreParking = false; /* CPU core parking min-cores */
    unsigned long prevParkAc    = 0;     /* previous "min cores" AC value */
    unsigned long prevParkDc    = 0;     /* previous "min cores" DC value */

    bool                       isNic = false; /* per-adapter Nagle tweak */
    std::vector<NicPrevValue>  nicPrev;

    bool                       isMultiReg = false; /* several values, one key */
    std::vector<RegPrevValue>  regPrev;
};

/* Reads the current state of the tracked settings and can individually apply or
 * revert the ones flagged applyable. Applying records the previous value so a
 * revert restores it exactly (including deleting a value that was absent). */
class TweaksState {
public:
    void refresh();
    const std::vector<TweakItem>& items() const { return m_items; }

    int optimalCount() const;
    int appliedCount() const;

    /* Apply / revert a single setting by its stable key. Returns success and
     * refreshes the read-back values. */
    bool apply(const std::string& key);
    bool revert(const std::string& key);

private:
    bool isApplied(const std::string& key) const;

    /* The real work; apply/revert wrap these so every attempt - including the
     * failures - lands in the action log with a human-readable label. */
    bool applyOne(const std::string& key);
    bool revertOne(const std::string& key);
    std::string labelFor(const std::string& key) const;

    std::vector<TweakItem>    m_items;
    std::vector<AppliedTweak> m_applied;
};

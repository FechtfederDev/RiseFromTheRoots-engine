// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Register.h"
#include "RTTR_Assert.h"
#include "graphicsMod/core/Fallback.h"

namespace graphicsMod { namespace reg {

    namespace {
        struct Values
        {
            std::array<int, NUM_KEYS> values;
            unsigned version = 0;

            Values() { reset(); }
            void reset()
            {
                for(unsigned i = 0; i < NUM_KEYS; i++)
                    values[i] = ENTRIES[i].defaultValue;
            }
        };

        Values& values()
        {
            static Values v;
            return v;
        }

        constexpr bool areValid()
        {
            for(const Entry& e : ENTRIES)
            {
                if(e.minValue > e.maxValue || e.clamp(e.defaultValue) != e.defaultValue
                   || e.clamp(e.onValue) != e.onValue)
                    return false;
                if(e.onOff && (e.minValue != 0 || e.maxValue != 1))
                    return false;
            }
            return true;
        }
        static_assert(areValid(), "Every entry needs min <= default, onValue <= max, an on/off switch 0..1");

    } // namespace

    const Entry* find(const std::string& key)
    {
        for(const Entry& e : ENTRIES)
        {
            if(key == e.key)
                return &e;
        }
        return nullptr;
    }

    int value(Key key)
    {
        RTTR_Assert(static_cast<unsigned>(key) < NUM_KEYS);
        return values().values[static_cast<unsigned>(key)];
    }

    void set(Key key, int value)
    {
        RTTR_Assert(static_cast<unsigned>(key) < NUM_KEYS);
        int& v = values().values[static_cast<unsigned>(key)];
        value = entry(key).clamp(value);
        if(v != value)
        {
            v = value;
            values().version++;
        }
    }

    unsigned version() { return values().version; }

    void resetToDefaults()
    {
        values().reset();
        values().version++;
    }

    namespace {
        /// The key itself or the first key it depends on that failed, nullptr if none
        const Entry* failedOf(Key key)
        {
            if(!fallback::anyFailed())
                return nullptr;
            // dependsOn is a chain to a key without one (no cycles: the register test checks it)
            for(const Entry* e = &entry(key); e; e = find(e->dependsOn))
            {
                if(fallback::isFailed(e->key))
                    return e;
            }
            return nullptr;
        }
    } // namespace

    void fail(Key key, const std::string& error) { fallback::fail(entry(key).key, error); }

    bool isFailed(Key key) { return failedOf(key) != nullptr; }

    void clearFailure(Key key) { fallback::clear(entry(key).key); }

    std::string getError(Key key)
    {
        const Entry* e = failedOf(key);
        return e ? fallback::getError(e->key) : std::string();
    }

    const char* toString(Art art)
    {
        switch(art)
        {
            case Art::Switch: return "schalter";
            case Art::Stages: return "stufen";
            case Art::Internal: return "intern";
            case Art::Diagnosis: return "diagnose";
            case Art::Fixed: return "fest";
            case Art::Key: return "taste";
        }
        return "";
    }

    const char* toString(Status status)
    {
        switch(status)
        {
            case Status::Prototype: return "prototyp";
            case Status::Accepted: return "angenommen";
            case Status::Diagnosis: return "diagnose";
            case Status::Rejected: return "verworfen";
        }
        return "";
    }

}} // namespace graphicsMod::reg

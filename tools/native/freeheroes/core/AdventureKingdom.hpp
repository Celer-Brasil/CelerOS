/*
 * Copyright (C) 2020 Smirnov Vladimir / mapron1@gmail.com
 * SPDX-License-Identifier: MIT
 * See LICENSE file for details.
 */
#pragma once

namespace FreeHeroes::Core {

// ResourceAmount de LibraryResource.hpp, especializado para dois recursos.
struct ResourceAmount {
    int gold, wood;
    ResourceAmount &operator+=(ResourceAmount rh) {
        gold += rh.gold;
        wood += rh.wood;
        return *this;
    }
    bool spend(ResourceAmount cost) {
        if (gold < cost.gold || wood < cost.wood)
            return false;
        gold -= cost.gold;
        wood -= cost.wood;
        return true;
    }
};
struct AdventureKingdom {
    ResourceAmount currentResources;
    ResourceAmount weekIncome;
    ResourceAmount dayIncome;
    struct Date {
        int month = 1;
        int week = 1;
        int day = 1;
        int monthStart = true;
        int weekStart = true;
        void next() {
            day++;
            weekStart = false;
            monthStart = false;
            if (day > 7) {
                day = 1;
                week++;
                weekStart = true;
            }
            if (week > 4) {
                week = 1;
                month++;
                monthStart = true;
            }
        }
    };
    Date currentDate;
    void nextDay() {
        currentDate.next();
        currentResources += dayIncome;
        if (currentDate.weekStart)
            currentResources += weekIncome;
    }
};

} // namespace FreeHeroes::Core

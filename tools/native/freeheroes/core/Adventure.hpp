/*
 * Copyright (C) 2020 Smirnov Vladimir / mapron1@gmail.com
 * SPDX-License-Identifier: MIT
 * See LICENSE file for details.
 */
#pragma once
#include "AdventureKingdom.hpp"
#include <algorithm>
namespace FreeHeroes::Core {
// Subconjunto de AdventureArmy para tres tropas de velocidade fixa.
struct AdventureSquad {
    struct Stack {
        int count, speed;
        bool isValid() const { return count > 0; }
    } stacks[3];
    int armySpeed, fastestBattleSpeed;
};
struct AdventureHero {
    int experience, attack, defense, intelligence;
    int mana, thisDayMovePoints, movePointsRemain;
    struct {
        int maxMana, nextDayMovePoints, manaRegenAbs;
    } estimated;
    // GeneralEstimation.cpp: a campanha termina antes da parte exponencial.
    int level() const {
        constexpr int levelTable[] = {0,     1000,  2000,  3200,  4600,  6200, 8000,
                                      10000, 12200, 14700, 17500, 20600, 24320};
        int n = 1;
        while (n < 13 && experience >= levelTable[n])
            n++;
        return n;
    }
};
struct AdventureArmy {
    AdventureSquad squad;
    AdventureHero hero;
};
struct AdventureEstimation {
    static void calculateSquadSpeed(AdventureSquad &squad) {
        int fastestBattleSpeed = 0;
        int armySpeed = -1;
        for (auto &stack : squad.stacks) {
            if (!stack.isValid())
                continue;
            fastestBattleSpeed = std::max(fastestBattleSpeed, stack.speed);
            if (armySpeed == -1)
                armySpeed = stack.speed;
            else
                armySpeed = std::min(stack.speed, armySpeed);
        }
        if (armySpeed == -1)
            armySpeed = 0;
        squad.fastestBattleSpeed = fastestBattleSpeed;
        squad.armySpeed = armySpeed;
    }
    static void calculateHeroStatsAfterSquad(AdventureHero &hero, const AdventureSquad &squad) {
        hero.estimated.maxMana = hero.intelligence * 10;
        static constexpr int armySpeedToMovePoints[] = {1300, 1360, 1430, 1500, 1560, 1630,
                                                        1700, 1760, 1830, 1900, 1960};
        int as = squad.armySpeed;
        hero.estimated.nextDayMovePoints = as >= 11 ? 2000 : armySpeedToMovePoints[as];
    }
    static void calculateDayStart(AdventureHero &hero) {
        const int needRegenMana = std::max(hero.estimated.maxMana - hero.mana, 0);

        hero.mana = hero.mana + std::min(needRegenMana, hero.estimated.manaRegenAbs);

        hero.movePointsRemain = hero.estimated.nextDayMovePoints;
        hero.thisDayMovePoints = hero.movePointsRemain;
    }
};
} // namespace FreeHeroes::Core

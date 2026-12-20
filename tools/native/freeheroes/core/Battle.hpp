/*
 * Copyright (C) 2020 Smirnov Vladimir / mapron1@gmail.com
 * SPDX-License-Identifier: MIT
 * See LICENSE file for details.
 */
// Adaptacao de BattleManager.cpp, BattleStack.hpp e GeneralEstimation.cpp:
// combate fisico, sem efeitos de heroi, sorte, moral ou magia.
#pragma once
#include "Field.hpp"
#include "BonusRatio.hpp"
namespace FreeHeroes::Core {
constexpr int armySize = 3, stacks = armySize * 2;
enum Trait { Normal, Unlimited, Sharpshooter, FreeAttack, BattleMage, Pierce, Scorch };
struct Unit {
    const char *name;
    int minDamage, maxDamage, attack, defense, maxHealth, speed, shots;
    Trait trait = Normal;
};
struct RoundState {
    bool waited, finishedTurn, retaliated;
    int guardBonus;
};
struct BattleStack {
    Unit unit;
    BattlePosition pos;
    int count, health, shots;
    RoundState roundState;
    int effectiveHealth() const { return count ? (count - 1) * unit.maxHealth + health : 0; }
    void damageLoss(int damage) {
        const int targetMaxHealth = unit.maxHealth;
        const int remainEffHealth = effectiveHealth() - damage;
        count = remainEffHealth <= 0 ? 0 : ((remainEffHealth - 1) / targetMaxHealth) + 1;
        health = count ? remainEffHealth - (count - 1) * targetMaxHealth : 0;
    }
};
struct Plan {
    BattlePosition dest;
    int target = -1;
    bool ranged = false;
};
enum class Roll { Min, Max, Random };
struct BattleManager {
    BattleStack all[stacks];
    bool rocks[cells];
    BattleFieldPathFinder finder;
    int roundQueue[stacks], queueSize, round, winner;
    uint32_t seed;
    int current() const { return roundQueue[0]; }
    static bool enemy(int a, int b) { return (a < armySize) != (b < armySize); }
    int findStack(BattlePosition p) const {
        for (int i = 0; i < stacks; i++)
            if (all[i].count && all[i].pos == p)
                return i;
        return -1;
    }
    int turnOrder(int i) const {
        int speed = all[i].unit.speed, sameSpeedOrder = 0;
        for (int j = i / armySize * armySize; j < i; j++)
            if (all[j].count && all[j].unit.speed == speed)
                sameSpeedOrder++;
        int key = -speed * stacks + sameSpeedOrder * 2 + i / armySize;
        return all[i].roundState.waited ? -key : key;
    }
    void startNewRound() {
        round++;
        for (auto &stack : all)
            stack.roundState = {};
    }
    void updateState() {
        int alive[2] = {};
        queueSize = 0;
        for (int i = 0; i < stacks; i++)
            if (all[i].count)
                alive[i / armySize]++;
        if (!alive[0] || !alive[1]) {
            winner = alive[0] ? 1 : 2;
            return;
        }
        // Fila normal por velocidade, depois os que esperaram na ordem inversa.
        do {
            for (int i = 0; i < stacks; i++) {
                if (!all[i].count || all[i].roundState.finishedTurn)
                    continue;
                int k = queueSize++;
                while (k && turnOrder(roundQueue[k - 1]) > turnOrder(i)) {
                    roundQueue[k] = roundQueue[k - 1];
                    k--;
                }
                roundQueue[k] = i;
            }
            if (!queueSize)
                startNewRound();
        } while (!queueSize);
        bool obstacles[cells];
        for (int i = 0; i < cells; i++)
            obstacles[i] = rocks[i];
        for (auto &s : all)
            if (s.count)
                obstacles[s.pos.index()] = true;
        finder.floodFill(all[current()].pos, obstacles);
    }
    bool doWait() {
        auto &state = all[current()].roundState;
        if (state.waited)
            return false;
        state.waited = true;
        updateState();
        return true;
    }
    void doGuard() {
        auto &s = all[current()];
        s.roundState.guardBonus = std::max(1, s.unit.defense / 5);
        s.roundState.finishedTurn = true;
        updateState();
    }
    bool canShoot() const {
        auto &s = all[current()];
        if (!s.shots)
            return false;
        for (int i = 0; i < stacks; i++)
            if (enemy(current(), i) && all[i].count && s.pos.hexDistance(all[i].pos) == 1)
                return false;
        return true;
    }
    Plan approach(int target) const {
        auto &s = all[current()];
        if (canShoot())
            return {s.pos, target, true};
        BattlePosition dest;
        int best = cells;
        for (int i = 0; i < 6; i++) {
            auto p = finder.neighbour(all[target].pos, BattleDirection(i));
            int d = finder.distanceTo(p);
            if (d >= 0 && d < best) {
                best = d;
                dest = p;
            }
        }
        if (best <= s.unit.speed)
            return {dest, target};
        return {finder.fromStartTo(dest, s.unit.speed)};
    }
    Plan findPlanMove(BattlePosition p) const {
        int target = findStack(p);
        if (target >= 0 && enemy(current(), target))
            return approach(target);
        int d = finder.distanceTo(p);
        if (d > 0 && d <= all[current()].unit.speed)
            return {p};
        return {};
    }
    int calculatePhysicalBase(const BattleStack &s, Roll roll) {
        const int count = s.count, spread = s.unit.maxDamage - s.unit.minDamage;
        int total = s.unit.minDamage * count;
        if (!spread || roll == Roll::Min)
            return total;
        if (roll == Roll::Max)
            return total + spread * count;
        const int count1 = std::min(10, count);
        int extra = 0;
        for (int i = 0; i < count1; i++) {
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            extra += int(seed % unsigned(spread + 1));
        }
        return total + extra * count / count1;
    }
    // BattleManager::canRetaliate, rangedDenom e meleeAttackFactor.
    bool canRetaliate(int from, int to) const {
        auto &a = all[from], &d = all[to];
        return a.count && d.count && a.unit.trait != FreeAttack &&
               (d.unit.trait == Unlimited || !d.roundState.retaliated);
    }
    int fullDamageEstimate(int from, int to, bool ranged, Roll roll) {
        auto &attacker = all[from], &defender = all[to];
        auto trait = attacker.unit.trait;
        int defense = defender.unit.defense + defender.roundState.guardBonus;
        if (trait == Pierce)
            defense /= 2;
        const int attackPower = attacker.unit.attack - defense;
        // physicalConst (game_rules.fhdb.json). Uma unica truncagem apos os modificadores.
        BonusRatio increase{0, 1}, reduction{0, 1};
        if (attackPower > 0)
            increase = BonusRatio(1, 20) * std::min(60, attackPower);
        else if (attackPower < 0)
            reduction = BonusRatio(1, 40) * std::min(28, -attackPower);
        bool penalty = ranged ? trait != Sharpshooter && attacker.pos.hexDistance(defender.pos) > 10
                              : trait != BattleMage && attacker.unit.shots > 0;
        BonusRatio baseRoll(calculatePhysicalBase(attacker, roll), 1);
        BonusRatio one(1, 1);
        auto result = baseRoll * (one + increase) * (one - reduction) * BonusRatio(1, penalty ? 2 : 1);
        return std::max(1, result.roundDownInt());
    }
    int strike(int from, int to, bool ranged) {
        int damage = fullDamageEstimate(from, to, ranged, Roll::Random);
        all[to].damageLoss(damage);
        // Fogo de area local, inclusive no contra-ataque. Nao aciona reacoes em cadeia.
        if (all[from].unit.trait == Scorch)
            for (int k = 0; k < stacks; k++)
                if (enemy(from, k) && all[k].count && all[k].pos.hexDistance(all[to].pos) == 1)
                    all[k].damageLoss(std::max(1, damage / 2));
        if (ranged)
            all[from].shots--;
        return damage;
    }
};
} // namespace FreeHeroes::Core

/*
 * Copyright (C) 2020 Smirnov Vladimir / mapron1@gmail.com
 * SPDX-License-Identifier: MIT
 * See LICENSE file for details.
 */
#pragma once

// Recorte do BonusRatio.hpp para dano fisico limitado a 99 unidades por pilha.
// Inteiros de 32 bits evitam divisao externa no RV32.
#include <numeric>
namespace FreeHeroes::Core {

class BonusRatio {
  public:
    BonusRatio() = default;
    constexpr BonusRatio(int n, int d) : m_num(n), m_denom(d) { simplifyRatio(); }

    constexpr bool isValid() const { return m_denom != 0; }

    constexpr int num() const noexcept { return m_num; }
    constexpr int denom() const noexcept { return m_denom; }

    constexpr int commonNumWith(const BonusRatio &other) const noexcept {
        auto lcm = std::lcm(m_denom, other.m_denom);
        return m_num * (lcm / m_denom);
    }

    constexpr BonusRatio operator*(const int &value) const noexcept {
        BonusRatio ret(m_num * value, m_denom);
        ret.simplifyRatio();
        return ret;
    }
    constexpr BonusRatio operator*(const BonusRatio &left) const noexcept {
        BonusRatio ret(m_num * left.m_num, m_denom * left.m_denom);
        ret.simplifyRatio();
        return ret;
    }
    constexpr BonusRatio operator-() const noexcept { return BonusRatio(-m_num, m_denom); }

    constexpr BonusRatio operator+(const BonusRatio &left) const noexcept {
        auto lcm = std::lcm(m_denom, left.m_denom);
        BonusRatio result(commonNumWith(left) + left.commonNumWith(*this), lcm);
        result.simplifyRatio();
        return result;
    }
    constexpr BonusRatio operator-(const BonusRatio &left) const noexcept { return *this + (-left); }
    constexpr void simplifyRatio() {
        int gcd = std::gcd(m_num, m_denom);
        m_num /= gcd;
        m_denom /= gcd;
        if (m_num < 0 && m_denom < 0) {
            m_num = -m_num;
            m_denom = -m_denom;
        }
    }

    constexpr int roundDown() const noexcept { return m_num / m_denom; }
    constexpr int roundDownInt() const noexcept { return static_cast<int>(roundDown()); }

  private:
    int m_num = 0;
    int m_denom = 0;
};

} // namespace FreeHeroes::Core

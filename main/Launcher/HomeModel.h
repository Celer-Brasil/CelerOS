#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

// Estado puro do launcher. So o catalogo visivel entra aqui: indices
// sao efemeros, os atalhos sobrevivem a reordenacao pelo pacote/caminho.
namespace launcher {

inline std::string fold(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        unsigned char ch = text[i];
        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        if (ch == 0xc3 && i + 1 < text.size()) {
            const unsigned char b = text[i + 1] | 0x20;
            if (b >= 0xa0 && b <= 0xa5) ch = 'a';
            else if (b == 0xa7) ch = 'c';
            else if (b >= 0xa8 && b <= 0xab) ch = 'e';
            else if (b >= 0xac && b <= 0xaf) ch = 'i';
            else if (b >= 0xb2 && b <= 0xb6) ch = 'o';
            else if (b >= 0xb9 && b <= 0xbc) ch = 'u';
            if (ch != 0xc3) ++i;
        }
        out += static_cast<char>(ch);
    }
    return out;
}

struct HomeModel {
    static constexpr int columns = 4;
    using Row = std::array<std::string, columns>;
    Row pins;
    // O indice visual aponta para uma das quatro chaves antigas. Trocar
    // dois favoritos exige um unico commit, sem janela com dois iguais.
    std::string order = "0123";
    static constexpr const char* orderKey = "home_order";
    static constexpr const char* pinKeys[] = {"home_pin0", "home_pin1", "home_pin2", "home_pin3"};

    template<class Read>
    void loadPins(Read read) {
        static constexpr const char* defaults[] = {"celeros.appstore", "celeros.terminal", "celeros.settings", "-"};
        order = read(orderKey, "0123");
        if (order.size() != columns || !std::is_permutation(order.begin(), order.end(), "0123"))
            order = "0123";
        for (int i = 0; i < columns; ++i) {
            const int index = order[i] - '0';
            pins[i] = read(pinKeys[index], defaults[index]);
        }
    }

    template<class Write>
    bool savePin(int slot, const std::string& key, Write write) {
        if (slot < 0 || slot >= columns || key.empty()) return false;
        if (pins[slot] == key) return true;
        if (key != "-") {
            for (int i = 0; i < columns; ++i) {
                if (pins[i] != key) continue;
                auto next = order;
                std::swap(next[i], next[slot]);
                if (!write(orderKey, next.c_str())) return false;
                order.swap(next);
                pins[i].swap(pins[slot]);
                return true;
            }
        }
        if (!write(pinKeys[order[slot] - '0'], key.c_str())) return false;
        pins[slot] = key;
        return true;
    }
    struct Recent { std::string key, time; };
    std::array<Recent, columns> recent;
    std::array<int, columns> visible{};
    std::array<int, 2 * columns> cells{};
    std::array<int8_t, 50> results{};  // mesmo teto do scan e do AppHostScreen
    std::string query;
    int matches = 0;
    int recentCount = 0;

    void remember(const std::string& key, const std::string& time = {}) {
        if (key.empty()) return;
        auto pos = std::find_if(recent.begin(), recent.end(), [&](const Recent& r) { return r.key == key; });
        if (pos == recent.end()) --pos;
        std::move_backward(recent.begin(), pos, pos + 1);
        recent.front() = {key, time};
    }

    void dismiss(int slot) {
        if (slot < 0 || slot >= recentCount) return;
        auto it = recent.begin() + visible[slot];
        std::move(it + 1, recent.end(), it);
        recent.back() = {};
    }

    int pinSlot(int entry) const {
        for (int i = 0; i < columns; ++i)
            if (cells[columns + i] == entry) return i;
        return -1;
    }

    // Previa sem alterar o catalogo, a ordem salva ou o hit test.
    int preview(int slot, int entry, int target) const {
        if (entry >= 0 && target >= 0 && target < columns) {
            if (slot == target) return entry;
            if (slot == pinSlot(entry)) return cells[columns + target];
        }
        return cells[columns + slot];
    }

    template<class Key, class Name>
    void refresh(int count, Key key, Name name) {
        cells.fill(-1);
        matches = 0;
        const auto term = fold(query);
        int history[columns] = {-1, -1, -1, -1};
        for (int i = 0; i < count; ++i) {
            const auto& id = key(i);
            for (int j = 0; j < columns; ++j) {
                if (id == pins[j]) cells[columns + j] = i;
                if (id == recent[j].key) history[j] = i;
            }
            if (!term.empty() && matches < static_cast<int>(results.size()) &&
                fold(name(i)).find(term) != std::string::npos) results[matches++] = i;
        }
        recentCount = 0;
        for (int i = 0; i < columns; ++i) {
            if (history[i] < 0) continue;
            visible[recentCount] = i;
            cells[recentCount++] = history[i];
        }
        int n = recentCount;
        const auto end = cells.begin() + recentCount;
        for (int i = 0; i < count && n < columns; ++i) {
            if (pinSlot(i) < 0 && std::find(cells.begin(), end, i) == end) cells[n++] = i;
        }
    }
};
}  // namespace launcher

#pragma once

// Caracteristicas de compilacao da placa (usadas em compile-time pela UI).
// OLED 128x64: UI pequena, fontes e icones compactos.
namespace BoardTraits {
constexpr int diagonalInches100 = 130;
constexpr bool largeUi = false;
}

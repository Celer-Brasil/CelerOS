#ifndef CELER_BOARDS_WAVESHARE_WATCH_TRAITS_H
#define CELER_BOARDS_WAVESHARE_WATCH_TRAITS_H

// Traços de compilacao do Waveshare AMOLED 2.06 (410x502): fontes de tela
// grande (UI::big ativa em runtime com 410 px de largura; flash de 32MB nao
// e restrição).
namespace BoardTraits {
constexpr int diagonalInches100 = 206;
constexpr bool largeUi = true;
}

#endif  // CELER_BOARDS_WAVESHARE_WATCH_TRAITS_H

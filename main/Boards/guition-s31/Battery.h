#pragma once
#include <cstdlib>

namespace Guition {
/** SOF confirma o host mesmo com a bateria baixa. Tensao alta so da uma
 *  pista de fonte externa: exigir tres amostras e usar histerese. O IP5306
 *  nao informa corrente de carga nem fim da carga nesta placa. */
class UsbDetection {
    int highSamples = 0;
public:
    int update(bool host, int cellMv) {
        if (host) {
            highSamples = 0;
            return 2;  // USB confirmado
        }
        if (cellMv < 4220 || cellMv > 4450) highSamples = 0;
        else if (highSamples < 3) highSamples = cellMv >= 4275 ? highSamples + 1 : 0;
        return highSamples == 3 ? 8 : 0;  // somente indicacao visual USB?
    }
};

/** Tensao 1S em mV. A resistencia interna varia entre chips, por isso a
 *  leitura com pull-down exige um par de referencia da propria placa. */
inline int batteryCellMv(int pinMv, int loadedMv, const char* reference) {
    int mv;
    if (*reference && !(reference[0] == '0' && reference[1] == 0)) {
        char* end;
        long cell = std::strtol(reference, &end, 10);
        if (*end != ',' || cell < 2500 || cell > 4450) return -1;
        long pin = std::strtol(end + 1, &end, 10);
        if (*end || pin < 200 || pin > 1800 || loadedMv < 100 || loadedMv >= 1900) return -1;
        mv = (loadedMv * cell + pin / 2) / pin;
    } else {
        // Ganho e divisor medidos pela Guition no JC1060F570C.
        if (pinMv < 0 || pinMv >= 1900) return -1;
        mv = (pinMv * 933LL * 2510 + 500000) / 1000000;
    }
    return mv >= 2500 && mv <= 4450 ? mv : -1;
}
}  // namespace Guition

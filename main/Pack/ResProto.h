#ifndef CELEROS_PACK_RES_PROTO_H
#define CELEROS_PACK_RES_PROTO_H

// Recursos da matilha (API 36): o protocolo de CONTROLE, header-only puro
// (compila no host; test/cpp exercita codec e leases).
//
// Cada no expoe recursos (mic, speaker, camera, canais de dados de apps) e
// qualquer membro pode abri-los. O controle viaja em envelopes do Pack
// (KIND_RES, unicast com dedup por msgId); o payload do envelope e:
//
//   [op u8][corpo]
//
//   DESCRIBE  cli->srv  []                       lista o que o no expoe
//   LIST      srv->cli  [n u8] n x [type u8][flags u8][nlen u8][nome]
//   OPEN      cli->srv  [req u8][nlen u8][nome][plen u8][params(plen)][link 8]
//   ACCEPT    srv->cli  [req u8][sid u16][leaseDs u16][transp u8][chan u8][mac 6][token u32]
//   link do cliente = [flags u8][chan u8][mac 6]: LINK_UP (ESP-NOW de pe),
//   LINK_LOCKED (canal preso: STA no AP ou sessoes ESP-NOW abertas)
//   REFUSE    srv->cli  [req u8][motivo u8]              (REASON_*)
//   KEEP      cli->srv  [sid u16]                         renova o lease
//   CLOSE     cli->srv  [sid u16]                         fim pedido (o servidor usa REVOKE)
//   REVOKE    srv->cli  [sid u16][motivo u8]              o dono tomou de volta
//   DATA      ambos     [sid u16][seq u16][bytes]         canal de dados
//
// Sessao = lease: o servidor devolve o recurso sozinho quando o cliente
// some (sem KEEP por leaseDs). O cliente renova a cada lease/4. A sessao e
// identificada por (no servidor, sid) — sid unico por servidor. KEEP de
// sessao desconhecida volta como REVOKE "expired" e o cliente reabre. O OPEN vai
// pelo NOME ("mic", "speaker", "camera" ou o canal do app): o cliente nao
// precisa do LIST antes de abrir.
//
// PLANO DE DADOS: o servidor escolhe o transporte da sessao com os enlaces
// dos dois lados (chooseTransport): ESP-NOW (DataLink.h, ate 1458 B por
// quadro, sem roteador) quando os dois o tem e cabem num canal comum; senao
// a propria malha (DATA no envelope, ate MAX_DATA bytes, taxa baixa).

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace resproto {

constexpr uint8_t OP_DESCRIBE = 1;
constexpr uint8_t OP_LIST = 2;
constexpr uint8_t OP_OPEN = 3;
constexpr uint8_t OP_ACCEPT = 4;
constexpr uint8_t OP_REFUSE = 5;
constexpr uint8_t OP_KEEP = 6;
constexpr uint8_t OP_CLOSE = 7;
constexpr uint8_t OP_REVOKE = 8;
constexpr uint8_t OP_DATA = 9;
// HELLO (so pelo ESP-NOW, broadcast a cada 5 s): [caps u8][nlen u8][nome].
// Presenca redundante com a malha: um no que mal transmite no BLE (esp32-cam
// com WiFi conectado: coex deixa ~0,3 quadro/s) ainda e achado por quem
// divide o canal com ele
constexpr uint8_t OP_HELLO = 10;

// DESCRIBE_META/LIST_META (API 38, recursos genericos): o cliente moderno
// pede o catalogo COM metadados (unidade/faixa de sensor, esquema de params
// de atuador) e o servidor responde o LIST com TLVs por entrada (abaixo).
// Um servidor velho ignora o op desconhecido e nao responde: o cliente
// repete uma vez e cai para o DESCRIBE simples (Resources::remotes).
// Firmware <= 37 so fala DESCRIBE/LIST.
constexpr uint8_t OP_DESCRIBE_META = 11;
constexpr uint8_t OP_LIST_META = 12;

// Tipos de recurso (o que o JS ve em type)
constexpr uint8_t TYPE_DATA = 0;
constexpr uint8_t TYPE_MIC = 1;
constexpr uint8_t TYPE_SPEAKER = 2;
constexpr uint8_t TYPE_CAMERA = 3;
// API 38: feature do hardware como recurso. GPIO e ATUADOR: exclusivo, so
// matilha privada, interruptor do dono res_share_gpio (default "0") e
// auto-off no fim do lease (params {"off":1}). SENSOR e leitura passiva:
// compartilhado, rate no params {"rate":ms} (0 = so quando o cliente pede).
constexpr uint8_t TYPE_GPIO = 4;
constexpr uint8_t TYPE_SENSOR = 5;

// flags do LIST
constexpr uint8_t FLAG_BUSY = 0x01;    // ja ha sessao aberta (exclusivo)
constexpr uint8_t FLAG_SHARED = 0x02;  // varias sessoes ao mesmo tempo (dados)
constexpr uint8_t FLAG_READY = 0x04;   // o provedor existe neste firmware

// motivos de REFUSE/REVOKE
constexpr uint8_t REASON_NOT_FOUND = 1;    // nome desconhecido
constexpr uint8_t REASON_BUSY = 2;         // exclusivo e ocupado
constexpr uint8_t REASON_POLICY = 3;       // dono desligou o compartilhamento
constexpr uint8_t REASON_UNSUPPORTED = 4;  // provedor ainda nao existe aqui
constexpr uint8_t REASON_FULL = 5;         // tabela de sessoes cheia
constexpr uint8_t REASON_LOCAL = 6;        // o app local tomou o recurso
constexpr uint8_t REASON_GONE = 7;         // recurso retirado (app saiu)
// sessao desconhecida no servidor (lease venceu sem KEEP, reboot): o
// cliente que ainda quer o recurso REABRE sozinho com o mesmo handle
constexpr uint8_t REASON_EXPIRED = 8;
// recurso de stream (mic/speaker/camera) sem canal ESP-NOW comum: a malha
// BLE (~100 B/s) nao leva audio nem imagem
constexpr uint8_t REASON_NO_LINK = 9;

constexpr size_t RES_NAME_MAX = 15;
constexpr size_t PARAMS_MAX = 48;
constexpr int LIST_MAX = 12;               // recursos por no
// Envelope do Pack: 430 B de payload; DATA = op + sid + seq = 5 B
constexpr size_t ENV_PAYLOAD = 430;
constexpr size_t MAX_DATA = ENV_PAYLOAD - 5;
// 20 s: na bancada (4848 + relogio, 2026-10-11) o lease de 10 s vencia a
// cada ~20 s — o KEEP esperava na fila do TX atras dos fragmentos de
// dados e chegava tarde. O KEEP sai a cada lease/4 e e urgente.
constexpr uint16_t LEASE_DS_DEFAULT = 200;

inline const char* typeName(uint8_t t) {
    switch (t) {
        case TYPE_MIC: return "mic";
        case TYPE_SPEAKER: return "speaker";
        case TYPE_CAMERA: return "camera";
        case TYPE_GPIO: return "gpio";
        case TYPE_SENSOR: return "sensor";
        default: return "data";
    }
}

inline const char* reasonName(uint8_t r) {
    switch (r) {
        case REASON_NOT_FOUND: return "notFound";
        case REASON_BUSY: return "busy";
        case REASON_POLICY: return "denied";
        case REASON_UNSUPPORTED: return "unsupported";
        case REASON_FULL: return "full";
        case REASON_LOCAL: return "local";
        case REASON_GONE: return "gone";
        case REASON_EXPIRED: return "expired";
        case REASON_NO_LINK: return "noLink";
        default: return "unknown";
    }
}

// Enlace ESP-NOW de um no (vai no OPEN; o servidor tem o seu)
constexpr uint8_t LINK_UP = 0x01;
constexpr uint8_t LINK_LOCKED = 0x02;
constexpr size_t LINK_LEN = 8;
struct Link {
    uint8_t flags = 0;
    uint8_t chan = 0;
    uint8_t mac[6] = {0};
};

constexpr uint8_t TRANSPORT_MESH = 0;
constexpr uint8_t TRANSPORT_ESPNOW = 1;
// Onda B: a sessao do PC (gateway USB, doc de design §8) — o cabo substitui
// o radio; o quadro de dados sai como KL_RES_DATA do HostLink e a MAC/token
// do lease nao sao usados no ar
constexpr uint8_t TRANSPORT_USB = 2;

// Decisao do servidor: ESP-NOW se os dois tem e existe um canal comum. Canal
// preso (AP/sessoes) manda; os dois presos em canais diferentes = malha.
// *chan = canal da sessao (o lado livre troca para ele).
inline uint8_t chooseTransport(const Link& srv, const Link& cli, uint8_t* chan) {
    *chan = 0;
    if (!(srv.flags & LINK_UP) || !(cli.flags & LINK_UP) || srv.chan == 0 || cli.chan == 0) {
        return TRANSPORT_MESH;
    }
    const bool sl = (srv.flags & LINK_LOCKED) != 0, cl = (cli.flags & LINK_LOCKED) != 0;
    if (sl && cl && srv.chan != cli.chan) return TRANSPORT_MESH;
    *chan = sl ? srv.chan : (cl ? cli.chan : srv.chan);
    return TRANSPORT_ESPNOW;
}

struct Entry {
    uint8_t type = TYPE_DATA;
    uint8_t flags = 0;
    char name[RES_NAME_MAX + 1] = {0};
};

// Metadados de um recurso (API 38): viajam no LIST_META como TLVs depois do
// nome; o struct e o mesmo do lado servidor (Local), do cache do cliente e
// do que o JS/PC veem. Tamanho enxuto de proposito: 12 entradas de LIST_MAX
// com meta cheio NAO cabem num envelope (430 B) — o servidor que nao couber
// cai para o LIST simples (handleDescribeMeta).
constexpr uint8_t TAG_UNIT = 1;    // ASCII curto: "%", "C", "kPa"
constexpr uint8_t TAG_RANGE = 2;   // [min f32][max f32] LE
constexpr uint8_t TAG_SCHEMA = 3;  // ASCII: JSON dos params do OPEN
constexpr uint8_t TAG_VER = 4;     // u8: versao do esquema

struct Meta {
    char unit[6] = {0};        // "" = sem unidade
    float rangeMin = 0.0f;
    float rangeMax = 0.0f;
    bool hasRange = false;
    char schema[24] = {0};     // "" = params livres
    uint8_t ver = 0;           // 0 = sem TAG_VER no fio
};

// --------------------------------------------------------------- escrita

class Writer {
public:
    Writer(uint8_t* buf, size_t cap) : m_b(buf), m_cap(cap) {}
    bool u8(uint8_t v) {
        if (m_n + 1 > m_cap) return fail();
        m_b[m_n++] = v;
        return true;
    }
    bool u16(uint16_t v) { return u8((uint8_t)(v >> 8)) && u8((uint8_t)v); }
    bool bytes(const void* p, size_t n) {
        if (m_n + n > m_cap) return fail();
        if (n > 0) memcpy(m_b + m_n, p, n);
        m_n += n;
        return true;
    }
    size_t size() const { return m_ok ? m_n : 0; }
    bool ok() const { return m_ok; }

private:
    bool fail() {
        m_ok = false;
        return false;
    }
    uint8_t* m_b;
    size_t m_cap;
    size_t m_n = 0;
    bool m_ok = true;
};

class Reader {
public:
    Reader(const uint8_t* buf, size_t len) : m_b(buf), m_len(len) {}
    bool u8(uint8_t* v) {
        if (m_pos + 1 > m_len) return false;
        *v = m_b[m_pos++];
        return true;
    }
    bool u16(uint16_t* v) {
        uint8_t h, l;
        if (!u8(&h) || !u8(&l)) return false;
        *v = (uint16_t)((h << 8) | l);
        return true;
    }
    bool bytes(const uint8_t** p, size_t n) {
        if (m_pos + n > m_len) return false;
        *p = m_b + m_pos;
        m_pos += n;
        return true;
    }
    // TLV do futuro (tag desconhecido): pula sem interpretar
    bool skip(size_t n) {
        if (m_pos + n > m_len) return false;
        m_pos += n;
        return true;
    }
    size_t left() const { return m_len - m_pos; }
    const uint8_t* rest() const { return m_b + m_pos; }

private:
    const uint8_t* m_b;
    size_t m_len;
    size_t m_pos = 0;
};

// ----------------------------------------------------------- mensagens

// HELLO [caps][nlen][nome] e, desde a API 41, [flags u8] opcional no fim
// (nos velhos param no nome e ignoram o resto). HELLO_HUNT: no fora de AP
// cacando o canal da matilha — quem ouve responde na hora.
constexpr uint8_t HELLO_HUNT = 0x01;

inline size_t encodeHello(uint8_t caps, const char* name, uint8_t* out, size_t cap, uint8_t flags = 0) {
    const size_t nl = strnlen(name, RES_NAME_MAX);
    Writer w(out, cap);
    w.u8(OP_HELLO);
    w.u8(caps);
    w.u8((uint8_t)nl);
    w.bytes(name, nl);
    if (flags != 0) w.u8(flags);
    return w.size();
}

// corpo depois do op; name com RES_NAME_MAX+1
inline bool decodeHello(const uint8_t* body, size_t len, uint8_t* caps, char* name,
                        uint8_t* flags = nullptr) {
    Reader r(body, len);
    uint8_t nl;
    const uint8_t* nm;
    if (!r.u8(caps) || !r.u8(&nl) || nl > RES_NAME_MAX || !r.bytes(&nm, nl)) return false;
    memcpy(name, nm, nl);
    name[nl] = '\0';
    if (flags != nullptr) {
        uint8_t f = 0;
        *flags = r.u8(&f) ? f : 0;
    }
    return true;
}

/** Destino de um CTRL do ESP-NOW. So comandos da rede primaria vao para a fila. */
enum class ControlRoute { Drop, Command, Presence, HuntOnly };

struct Hello {
    uint8_t caps, flags;
    char name[RES_NAME_MAX + 1];
};

/** A rede secundaria pode pedir resposta de caca, nunca renovar presenca ou abrir recursos. */
inline ControlRoute routeControl(const uint8_t* p, size_t len, bool primary, Hello& hello) {
    if (!len || len > ENV_PAYLOAD) return ControlRoute::Drop;
    if (p[0] != OP_HELLO) return primary ? ControlRoute::Command : ControlRoute::Drop;
    if (!decodeHello(p + 1, len - 1, &hello.caps, hello.name, &hello.flags)) return ControlRoute::Drop;
    if (primary) return ControlRoute::Presence;
    return (hello.flags & HELLO_HUNT) ? ControlRoute::HuntOnly : ControlRoute::Drop;
}

inline size_t encodeDescribe(uint8_t* out, size_t cap) {
    Writer w(out, cap);
    w.u8(OP_DESCRIBE);
    return w.size();
}

inline size_t encodeList(const Entry* e, int n, uint8_t* out, size_t cap) {
    if (n < 0 || n > LIST_MAX) return 0;
    Writer w(out, cap);
    w.u8(OP_LIST);
    w.u8((uint8_t)n);
    for (int i = 0; i < n; i++) {
        size_t nl = strnlen(e[i].name, RES_NAME_MAX);
        w.u8(e[i].type);
        w.u8(e[i].flags);
        w.u8((uint8_t)nl);
        w.bytes(e[i].name, nl);
    }
    return w.size();
}

// corpo depois do op; devolve quantas entradas (-1 = malformado)
inline int decodeList(const uint8_t* body, size_t len, Entry* out, int max) {
    Reader r(body, len);
    uint8_t n;
    if (!r.u8(&n) || n > LIST_MAX) return -1;
    int got = 0;
    for (int i = 0; i < n; i++) {
        Entry e;
        uint8_t nl;
        const uint8_t* nm;
        if (!r.u8(&e.type) || !r.u8(&e.flags) || !r.u8(&nl)) return -1;
        if (nl > RES_NAME_MAX || !r.bytes(&nm, nl)) return -1;
        memcpy(e.name, nm, nl);
        e.name[nl] = '\0';
        if (got < max) out[got++] = e;
    }
    return got;
}

// ------------------------------------------------- metadados (API 38)

inline size_t encodeDescribeMeta(uint8_t* out, size_t cap) {
    Writer w(out, cap);
    w.u8(OP_DESCRIBE_META);
    return w.size();
}

// f32 LE por bits (o codec e u16/u8; o float atravessa por memcpy — as
// pontas sao LE: ESP32 e host dos testes)
inline bool putF32(Writer& w, float f) {
    uint32_t u;
    memcpy(&u, &f, 4);
    return w.u16((uint16_t)(u & 0xFFFF)) && w.u16((uint16_t)(u >> 16));
}

inline bool getF32(Reader& r, float* f) {
    uint16_t lo, hi;
    if (!r.u16(&lo) || !r.u16(&hi)) return false;
    const uint32_t u = (uint32_t)lo | ((uint32_t)hi << 16);
    memcpy(f, &u, 4);
    return true;
}

// Tamanho dos TLVs de metadados de UMA entrada (0 se nao ha nada) — usam
// encodeListMeta e o catalogo da malha do gateway USB (UsbRes.h)
inline size_t metaTlvsLen(const Meta* M) {
    if (M == nullptr) return 0;
    const size_t ul = strnlen(M->unit, sizeof(M->unit));
    const size_t sl = strnlen(M->schema, sizeof(M->schema));
    size_t ml = 0;
    if (ul > 0) ml += 2 + ul;
    if (M->hasRange) ml += 2 + 8;
    if (sl > 0) ml += 2 + sl;
    if (M->ver != 0) ml += 2 + 1;
    return ml;
}

// Escreve SO os TLVs (sem o mlen) de uma entrada. false se o Writer falhou.
inline bool writeMetaTlvs(Writer& w, const Meta* M) {
    if (M == nullptr) return true;
    const size_t ul = strnlen(M->unit, sizeof(M->unit));
    const size_t sl = strnlen(M->schema, sizeof(M->schema));
    if (ul > 0 && !(w.u8(TAG_UNIT) && w.u8((uint8_t)ul) && w.bytes(M->unit, ul))) return false;
    if (M->hasRange && !(w.u8(TAG_RANGE) && w.u8(8) && putF32(w, M->rangeMin) &&
                         putF32(w, M->rangeMax))) {
        return false;
    }
    if (sl > 0 && !(w.u8(TAG_SCHEMA) && w.u8((uint8_t)sl) && w.bytes(M->schema, sl))) return false;
    if (M->ver != 0 && !(w.u8(TAG_VER) && w.u8(1) && w.u8(M->ver))) return false;
    return true;
}

// LIST_META: [op][n] n x { [type][flags][nlen][nome][mlen u8] mlen x TLV },
// TLV = [tag u8][len u8][valor]; so entram os campos nao vazios. O mlen
// cobre so os TLVs. Nao coube no envelope -> 0 (o servidor cai para o LIST
// simples; o cliente aceita os dois).
inline size_t encodeListMeta(const Entry* e, const Meta* m, int n, uint8_t* out, size_t cap) {
    if (n < 0 || n > LIST_MAX) return 0;
    Writer w(out, cap);
    w.u8(OP_LIST_META);
    w.u8((uint8_t)n);
    for (int i = 0; i < n; i++) {
        const size_t nl = strnlen(e[i].name, RES_NAME_MAX);
        const Meta* M = m != nullptr ? &m[i] : nullptr;
        const size_t ml = metaTlvsLen(M);
        w.u8(e[i].type);
        w.u8(e[i].flags);
        w.u8((uint8_t)nl);
        w.bytes(e[i].name, nl);
        w.u8((uint8_t)ml);  // meta cheio de uma entrada ~45 B: cabe em u8
        if (!writeMetaTlvs(w, M)) return 0;
    }
    return w.size();
}

// corpo depois do op; devolve quantas entradas (-1 = malformado). mout pode
// ser nullptr (so as Entries). TLV de tag desconhecido e pulado pelo len.
inline int decodeListMeta(const uint8_t* body, size_t len, Entry* out, Meta* mout, int max) {
    Reader r(body, len);
    uint8_t n;
    if (!r.u8(&n) || n > LIST_MAX) return -1;
    int got = 0;
    for (int i = 0; i < n; i++) {
        Entry e;
        Meta m;
        uint8_t nl, ml;
        const uint8_t* nm;
        if (!r.u8(&e.type) || !r.u8(&e.flags) || !r.u8(&nl)) return -1;
        if (nl > RES_NAME_MAX || !r.bytes(&nm, nl)) return -1;
        memcpy(e.name, nm, nl);
        e.name[nl] = '\0';
        if (!r.u8(&ml)) return -1;
        size_t left = ml;
        while (left > 0) {
            uint8_t tag, tl;
            if (!r.u8(&tag) || !r.u8(&tl) || (size_t)tl + 2 > left) return -1;
            switch (tag) {
                case TAG_UNIT: {
                    const uint8_t* u;
                    if (!r.bytes(&u, tl)) return -1;
                    const size_t c = tl < sizeof(m.unit) - 1 ? tl : sizeof(m.unit) - 1;
                    memcpy(m.unit, u, c);
                    m.unit[c] = '\0';
                    break;
                }
                case TAG_RANGE:
                    if (tl != 8 || !getF32(r, &m.rangeMin) || !getF32(r, &m.rangeMax)) return -1;
                    m.hasRange = true;
                    break;
                case TAG_SCHEMA: {
                    const uint8_t* s;
                    if (!r.bytes(&s, tl)) return -1;
                    const size_t c = tl < sizeof(m.schema) - 1 ? tl : sizeof(m.schema) - 1;
                    memcpy(m.schema, s, c);
                    m.schema[c] = '\0';
                    break;
                }
                case TAG_VER:
                    if (tl != 1 || !r.u8(&m.ver)) return -1;
                    break;
                default:
                    if (!r.skip(tl)) return -1;
            }
            left -= 2 + tl;
        }
        if (got < max) {
            out[got] = e;
            if (mout != nullptr) mout[got] = m;
            got++;
        }
    }
    return got;
}

inline size_t encodeOpen(uint8_t req, const char* name, const uint8_t* params, size_t plen,
                         const Link& link, uint8_t* out, size_t cap) {
    const size_t nl = strnlen(name, RES_NAME_MAX + 1);
    if (plen > PARAMS_MAX || nl == 0 || nl > RES_NAME_MAX) return 0;
    Writer w(out, cap);
    w.u8(OP_OPEN);
    w.u8(req);
    w.u8((uint8_t)nl);
    w.bytes(name, nl);
    w.u8((uint8_t)plen);
    w.bytes(params, plen);
    w.u8(link.flags);
    w.u8(link.chan);
    w.bytes(link.mac, 6);
    return w.size();
}

struct OpenReq {
    uint8_t req = 0;
    char name[RES_NAME_MAX + 1] = {0};
    const uint8_t* params = nullptr;
    uint8_t plen = 0;
    Link link;
};

// corpo depois do op
inline bool decodeOpen(const uint8_t* body, size_t len, OpenReq* out) {
    Reader r(body, len);
    uint8_t nl;
    const uint8_t* nm;
    if (!r.u8(&out->req) || !r.u8(&nl) || nl == 0 || nl > RES_NAME_MAX || !r.bytes(&nm, nl)) return false;
    memcpy(out->name, nm, nl);
    out->name[nl] = '\0';
    if (!r.u8(&out->plen) || out->plen > PARAMS_MAX || !r.bytes(&out->params, out->plen)) return false;
    const uint8_t* mac;
    if (!r.u8(&out->link.flags) || !r.u8(&out->link.chan) || !r.bytes(&mac, 6)) return false;
    memcpy(out->link.mac, mac, 6);
    return r.left() == 0;
}

struct Accept {
    uint8_t req = 0;
    uint16_t sid = 0;
    uint16_t leaseDs = 0;
    uint8_t transport = TRANSPORT_MESH;
    uint8_t chan = 0;
    uint8_t mac[6] = {0};   // MAC ESP-NOW do servidor
    uint32_t token = 0;     // vai em todo quadro ESP-NOW da sessao
};

inline size_t encodeAccept(const Accept& a, uint8_t* out, size_t cap) {
    Writer w(out, cap);
    w.u8(OP_ACCEPT);
    w.u8(a.req);
    w.u16(a.sid);
    w.u16(a.leaseDs);
    w.u8(a.transport);
    w.u8(a.chan);
    w.bytes(a.mac, 6);
    w.u16((uint16_t)(a.token >> 16));
    w.u16((uint16_t)a.token);
    return w.size();
}

// "chave":valor no JSON de params do OPEN (sem parser: o cliente monta;
// "fps":3 / "q":12 / {"pin":N} / {"off":1} / {"rate":ms}). Unica copia,
// compartilhada pelas pontas nativas (Resources, GpioRes...). params NAO e
// NUL-terminado: a copia com NUL antes do atoi e obrigatoria.
inline int paramInt(const uint8_t* params, size_t plen, const char* key, int def) {
    char k[16];
    snprintf(k, sizeof(k), "\"%s\":", key);
    const size_t kl = strlen(k);
    for (size_t i = 0; i + kl < plen; i++) {
        if (memcmp(params + i, k, kl) != 0) continue;
        char v[16];
        const size_t left = plen - (i + kl);
        snprintf(v, sizeof(v), "%.*s", (int)(left < sizeof(v) - 1 ? left : sizeof(v) - 1),
                 (const char*)params + i + kl);
        return atoi(v);
    }
    return def;
}

// A chave existe no JSON de params? (mesma copia do paramInt: chave sem
// valor nao conta). Usado para distinguir "ausente" de "0" nos limiares.
inline bool paramHas(const uint8_t* params, size_t plen, const char* key) {
    if (params == nullptr) return false;
    char k[16];
    snprintf(k, sizeof(k), "\"%s\":", key);
    const size_t kl = strlen(k);
    for (size_t i = 0; i + kl < plen; i++) {
        if (memcmp(params + i, k, kl) == 0) return true;
    }
    return false;
}

// float do params ("gt":25.5 / "h":1.5); def quando a chave nao existe
inline float paramFloat(const uint8_t* params, size_t plen, const char* key, float def) {
    if (!paramHas(params, plen, key)) return def;
    char k[16];
    snprintf(k, sizeof(k), "\"%s\":", key);
    const size_t kl = strlen(k);
    for (size_t i = 0; i + kl < plen; i++) {
        if (memcmp(params + i, k, kl) != 0) continue;
        char v[16];
        const size_t left = plen - (i + kl);
        snprintf(v, sizeof(v), "%.*s", (int)(left < sizeof(v) - 1 ? left : sizeof(v) - 1),
                 (const char*)params + i + kl);
        return atof(v);
    }
    return def;
}

// Sensor (API 38/47): amostra = [ts u32][f32 LE] (8 B, formato da API 38);
// EVENTO de threshold = [0xE0][ts u32][f32 LE][dir u8] (10 B). O cliente so
// interpreta evento nas sessoes abertas com {"gt"/"lt"} — o marcador nao
// colide com amostra (tamanho diferente) nem com canal de app.
constexpr uint8_t SENSOR_EV = 0xE0;
constexpr uint8_t SENSOR_EV_GT = 1;  // valor subiu acima do "gt"
constexpr uint8_t SENSOR_EV_LT = 2;  // valor desceu abaixo do "lt"
constexpr size_t SENSOR_SAMPLE_LEN = 8;
constexpr size_t SENSOR_EVENT_LEN = 10;

inline size_t encodeSensorSample(uint32_t ts, float v, uint8_t out[SENSOR_SAMPLE_LEN]) {
    memcpy(out, &ts, 4);
    memcpy(out + 4, &v, 4);
    return SENSOR_SAMPLE_LEN;
}

inline size_t encodeSensorEvent(uint32_t ts, float v, uint8_t dir,
                                uint8_t out[SENSOR_EVENT_LEN]) {
    out[0] = SENSOR_EV;
    memcpy(out + 1, &ts, 4);
    memcpy(out + 5, &v, 4);
    out[9] = dir;
    return SENSOR_EVENT_LEN;
}

struct SensorMsg {
    bool event = false;
    uint32_t ts = 0;
    float v = 0.0f;
    uint8_t dir = 0;
};

// Amostra ou evento de um DATA de sensor; false = outro formato (canal de
// app, lixo)
inline bool decodeSensorMsg(const uint8_t* d, size_t n, SensorMsg* out) {
    if (d == nullptr) return false;
    if (n == SENSOR_EVENT_LEN && d[0] == SENSOR_EV) {
        out->event = true;
        memcpy(&out->ts, d + 1, 4);
        memcpy(&out->v, d + 5, 4);
        out->dir = d[9];
        return true;
    }
    if (n == SENSOR_SAMPLE_LEN) {
        out->event = false;
        memcpy(&out->ts, d, 4);
        memcpy(&out->v, d + 4, 4);
        out->dir = 0;
        return true;
    }
    return false;
}

// corpo depois do op
inline bool decodeAccept(const uint8_t* body, size_t len, Accept* out) {
    Reader r(body, len);
    const uint8_t* mac;
    uint16_t th, tl;
    if (!r.u8(&out->req) || !r.u16(&out->sid) || !r.u16(&out->leaseDs) || !r.u8(&out->transport) ||
        !r.u8(&out->chan) || !r.bytes(&mac, 6) || !r.u16(&th) || !r.u16(&tl)) {
        return false;
    }
    memcpy(out->mac, mac, 6);
    out->token = ((uint32_t)th << 16) | tl;
    return true;
}

inline size_t encodeRefuse(uint8_t req, uint8_t reason, uint8_t* out, size_t cap) {
    Writer w(out, cap);
    w.u8(OP_REFUSE);
    w.u8(req);
    w.u8(reason);
    return w.size();
}

// KEEP / CLOSE: [op][sid]; REVOKE: [op][sid][motivo]
inline size_t encodeSid(uint8_t op, uint16_t sid, uint8_t* out, size_t cap) {
    Writer w(out, cap);
    w.u8(op);
    w.u16(sid);
    return w.size();
}

inline size_t encodeRevoke(uint16_t sid, uint8_t reason, uint8_t* out, size_t cap) {
    Writer w(out, cap);
    w.u8(OP_REVOKE);
    w.u16(sid);
    w.u8(reason);
    return w.size();
}

inline size_t encodeData(uint16_t sid, uint16_t seq, const void* data, size_t len, uint8_t* out,
                         size_t cap) {
    if (len > MAX_DATA) return 0;
    Writer w(out, cap);
    w.u8(OP_DATA);
    w.u16(sid);
    w.u16(seq);
    w.bytes(data, len);
    return w.size();
}

// ------------------------------------------- DATA por tipo (API 47)
// Comandos do DATA de um TYPE_GPIO ([op][...]): WRITE/READ sao os da API 38;
// PULSE/PWM completam a onda A (antes respondiam RES_ERR). O servidor responde
// [2][0|1] ao READ e RES_ERR para op invalida/valor fora de faixa.
constexpr uint8_t GPIO_WRITE = 1;  // [1][0|1]
constexpr uint8_t GPIO_READ = 2;   // [2] -> [2][0|1]
constexpr uint8_t GPIO_PULSE = 3;  // [3][ms u16 LE]: liga e desliga sozinho
constexpr uint8_t GPIO_PWM = 4;    // [4][duty 0..100] (so pino generico)
constexpr uint8_t RES_ERR = 0xFF;  // op invalida ou valor fora de faixa

inline size_t encodeGpioWrite(bool on, uint8_t out[2]) {
    out[0] = GPIO_WRITE;
    out[1] = on ? 1 : 0;
    return 2;
}

inline size_t encodeGpioRead(uint8_t out[1]) {
    out[0] = GPIO_READ;
    return 1;
}

inline size_t encodeGpioPulse(uint16_t ms, uint8_t out[3]) {
    out[0] = GPIO_PULSE;
    out[1] = (uint8_t)(ms & 0xFF);
    out[2] = (uint8_t)(ms >> 8);
    return 3;
}

inline size_t encodeGpioPwm(uint8_t dutyPct, uint8_t out[2]) {
    out[0] = GPIO_PWM;
    out[1] = dutyPct > 100 ? 100 : dutyPct;
    return 2;
}

// ms de um [3][ms u16 LE]; false se o comando nao for PULSE/completo
inline bool decodeGpioPulse(const uint8_t* d, size_t n, uint16_t* ms) {
    if (d == nullptr || n < 3 || d[0] != GPIO_PULSE) return false;
    *ms = (uint16_t)(d[1] | ((uint16_t)d[2] << 8));
    return true;
}

// --------------------------------------------------------------- leases

// Tabela de sessoes do lado SERVIDOR: (cliente, rid) -> sid com prazo
// (rid = indice LOCAL do recurso no registro do servidor; nao viaja).
// Relogio do chamador (millis no firmware, contagem no teste).
template <int N>
class LeaseTable {
public:
    struct Lease {
        bool used = false;
        uint16_t sid = 0;
        uint16_t client = 0;
        uint8_t rid = 0;
        uint32_t expiresMs = 0;
        uint32_t leaseMs = 0;
        // plano de dados (o servidor preenche apos o open)
        uint8_t transport = TRANSPORT_MESH;
        uint8_t mac[6] = {0};   // MAC ESP-NOW do cliente
        uint32_t token = 0;
    };

    // Abre (ou reaproveita a do mesmo cliente+rid: OPEN repetido pela perda
    // do ACCEPT nao pode gastar 2 slots). nullptr = cheia.
    Lease* open(uint16_t client, uint8_t rid, uint32_t nowMs, uint32_t leaseMs) {
        for (int i = 0; i < N; i++) {
            if (m_l[i].used && m_l[i].client == client && m_l[i].rid == rid) {
                m_l[i].expiresMs = nowMs + leaseMs;
                return &m_l[i];
            }
        }
        for (int i = 0; i < N; i++) {
            if (!m_l[i].used) {
                m_l[i] = Lease{};  // plano de dados da sessao anterior nao vaza
                m_l[i].used = true;
                m_l[i].client = client;
                m_l[i].rid = rid;
                m_l[i].leaseMs = leaseMs;
                m_l[i].expiresMs = nowMs + leaseMs;
                if (++m_nextSid == 0) m_nextSid = 1;
                m_l[i].sid = m_nextSid;
                return &m_l[i];
            }
        }
        return nullptr;
    }

    // KEEP do dono da sessao (outro cliente com o mesmo sid nao renova)
    bool keep(uint16_t client, uint16_t sid, uint32_t nowMs) {
        Lease* l = find(sid);
        if (l == nullptr || l->client != client) return false;
        l->expiresMs = nowMs + l->leaseMs;
        return true;
    }

    bool close(uint16_t client, uint16_t sid) {
        Lease* l = find(sid);
        if (l == nullptr || l->client != client) return false;
        l->used = false;
        return true;
    }

    Lease* find(uint16_t sid) {
        for (int i = 0; i < N; i++) {
            if (m_l[i].used && m_l[i].sid == sid) return &m_l[i];
        }
        return nullptr;
    }

    int countRid(uint8_t rid) const {
        int n = 0;
        for (int i = 0; i < N; i++) {
            if (m_l[i].used && m_l[i].rid == rid) n++;
        }
        return n;
    }

    // Vencidas saem; devolve a proxima vencida (uma por chamada) para o
    // chamador logar/avisar. nullptr = nenhuma.
    bool expireOne(uint32_t nowMs, Lease* out) {
        for (int i = 0; i < N; i++) {
            if (m_l[i].used && (int32_t)(nowMs - m_l[i].expiresMs) > 0) {
                *out = m_l[i];
                m_l[i].used = false;
                return true;
            }
        }
        return false;
    }

    Lease* at(int i) { return (i >= 0 && i < N && m_l[i].used) ? &m_l[i] : nullptr; }
    int count() const {
        int n = 0;
        for (int i = 0; i < N; i++) n += m_l[i].used ? 1 : 0;
        return n;
    }
    static constexpr int size() { return N; }

    void clear() {
        for (int i = 0; i < N; i++) m_l[i].used = false;
    }

    // sid inicial aleatorio (reboot do servidor nao reaproveita sids que um
    // cliente antigo ainda renovaria)
    void seed(uint16_t s) { m_nextSid = s; }

private:
    Lease m_l[N];
    uint16_t m_nextSid = 0;
};

}  // namespace resproto

#endif  // CELEROS_PACK_RES_PROTO_H

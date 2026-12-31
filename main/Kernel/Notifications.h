#ifndef CELER_KERNEL_NOTIFICATIONS_H
#define CELER_KERNEL_NOTIFICATIONS_H

// Central de notificacoes do sistema (API 15). Antes o historico vivia
// espalhado no binding System.notify; agora o kernel e o dono e o
// consomem: System.notify/notifications (JS), a NotificationCenter nativa,
// o AOD (ponto de nao lidas) e o PhoneLink (notificacoes do celular).
//
// Arquivo /local/notifications.txt, uma por linha (mais antiga primeiro):
//   epoch|titulo|msg|origem|id|lida     (formato da API 12: epoch|titulo|msg)
// Ate MAX entradas. Thread-safe (o PhoneLink chama da task do BLE).

#include <stdint.h>
#include <string>

namespace Notifications {

constexpr int MAX = 20;

/// Copia independente do historico. Um bloco para cabecalhos e textos.
/// Valida ate a proxima load ou a destruicao. Indice zero = mais recente.
class Snapshot {
public:
    enum class Mode { All, OpenCenter, LatestUnread };
    struct View {
        int64_t epoch;
        const char *title, *msg, *src;
        uint32_t id;
        bool read;
    };
    Snapshot() = default;
    ~Snapshot();
    Snapshot(const Snapshot&) = delete;
    Snapshot& operator=(const Snapshot&) = delete;
    /// Falha sem marcar nada como lido. OpenCenter marca so as entradas copiadas.
    bool load(Mode mode = Mode::All);
    int size() const { return count; }
    int unreadCount() const { return unread; }
    const View& operator[](int i) const { return entries[i]; }
private:
    View* entries = nullptr;
    int count = 0, unread = 0;
};

// Nova notificacao: grava; no watch acorda a tela com o alerta em tela cheia
// (NotificationAlert) e bipa; nas demais placas, toast + bipe. Em Nao
// Perturbe (e na chamada do celular, que tem tela propria) so o historico.
// extId != 0 substitui a entrada com o mesmo id.
void push(const std::string& title, const std::string& msg, const std::string& src = "",
          uint32_t extId = 0);

// Consolida a gravacao adiada (service ALWAYS). push/remove so marcam dirty:
// rajadas do celular nao regravam o arquivo inteiro por mensagem na task do
// BLE (ate 1 escrita/s).
void tick();

/// Busca e dispensa sob o mesmo lock, mesmo se chegou outro aviso.
bool removeMatching(uint32_t id, int64_t epoch, const std::string& title);
bool removeAt(int index);
bool removeById(uint32_t extId);
void clear();
int unread();

// Usuario dispensou no relogio (removeAt/clear) uma notificacao que veio
// de fora com id (celular): o Phone Link avisa o Gadgetbridge para sumir
// com ela no Android tambem. all = "limpar tudo". Chamado fora do lock.
void setOnDismiss(void (*cb)(uint32_t id, bool all));

// Nao Perturbe (NVS "dnd"): sem som nem glance; o historico segue.
bool dnd();
void setDnd(bool on);

}  // namespace Notifications

#endif  // CELER_KERNEL_NOTIFICATIONS_H

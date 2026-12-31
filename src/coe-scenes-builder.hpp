#pragma once

#include <QString>

namespace coe {

/**
 * Automação 1-Clique de Cenas Profissionais no OBS Studio (sem duplicar os Docks nativos de Cenas e Fontes).
 * Cria ou atualiza na ordem exata da transmissão:
 *   1. "Pré Live"      (com overlay ?mode=prelive)
 *   2. "Live"          (com overlay principal)
 *   3. "Encerramento"  (com overlay ?mode=ending)
 */
class CoeScenesBuilder {
public:
  struct BuildResult {
    bool ok = false;
    bool overlaysAttached = false;
    QString activeSceneName;
  };

  static BuildResult BuildStandardBroadcastScenes(const QString &baseUrl,
                                                  const QString &alertToken);
  static QString CurrentSceneName();
};

} // namespace coe

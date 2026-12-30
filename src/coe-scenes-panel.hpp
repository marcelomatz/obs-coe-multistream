#pragma once

#include <QString>
#include <QVBoxLayout>
#include <QWidget>

class QLabel;

namespace coe {

/**
 * Painel nativo "Cenas & Fontes":
 * - Cria as 3 cenas padrão na ordem correta (Pré Live -> Live -> Encerramento) em 1 clique
 * - Permite trocar de cena com destaque na cena NO AR
 * - Mostra todas as fontes da cena atual indicando claramente ABERTA (visível) vs FECHADA (oculta)
 *   com toggle instantâneo de visibilidade e cadeado.
 */
class CoeScenesPanel : public QWidget {
  Q_OBJECT

public:
  explicit CoeScenesPanel(QWidget *parent = nullptr);
  ~CoeScenesPanel() override = default;

  void SetCoeOverlayConfig(const QString &baseUrl, const QString &alertToken);

public slots:
  void RefreshScenesAndSources();

private slots:
  void OnSetupStandardScenesClicked();

private:
  QString overlayBaseUrl_;
  QString alertToken_;

  QLabel *activeSceneLabel_ = nullptr;
  QWidget *scenesContainer_ = nullptr;
  QVBoxLayout *scenesLayout_ = nullptr;
  QWidget *sourcesContainer_ = nullptr;
  QVBoxLayout *sourcesLayout_ = nullptr;
};

} // namespace coe

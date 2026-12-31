#pragma once

#include "coe-studio-client.hpp"
#include "multistream-manager.hpp"

#include <QDialog>
#include <QPointer>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <string>
#include <unordered_map>
#include <vector>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTextBrowser;

namespace coe {

class CoeMixerEnhancer;
class PluginUpdater;

class TargetEditorDialog : public QDialog {
  Q_OBJECT

public:
  explicit TargetEditorDialog(const MultistreamTarget *existing, QWidget *parent = nullptr);
  MultistreamTarget BuildTarget() const;

private slots:
  void OnPlatformChanged(int index);
  void OnToggleKeyVisibility();
  void OnVideoModeChanged(int index);

private:
  std::string targetId_;
  QComboBox *platformCombo_ = nullptr;
  QLineEdit *nameEdit_ = nullptr;
  QLineEdit *rtmpEdit_ = nullptr;
  QLineEdit *keyEdit_ = nullptr;
  QCheckBox *enabledCheck_ = nullptr;
  QCheckBox *syncCheck_ = nullptr;

  // Seletor humano ("Mesma imagem do OBS (Zero peso extra)" vs "Vertical Celular 9:16" vs "Personalizado")
  QComboBox *videoModeCombo_ = nullptr;
  QFrame *advancedFrame_ = nullptr;
  QComboBox *resolutionCombo_ = nullptr;
  QComboBox *fpsCombo_ = nullptr;
  QSpinBox *bitrateSpin_ = nullptr;
  QComboBox *encoderCombo_ = nullptr;
  QComboBox *audioTrackCombo_ = nullptr;
};

class MultistreamDock : public QWidget {
  Q_OBJECT

public:
  explicit MultistreamDock(const QString &pluginVersion, CoeMixerEnhancer *mixerEnhancer,
                           QWidget *parent = nullptr);
  ~MultistreamDock() override = default;

  void SetMixerEnhancer(CoeMixerEnhancer *enhancer);

public slots:
  void RefreshFromManager();
  void RefreshScenesFromObs();

private slots:
  void OnSwitchTab(int index);
  void OnAddTargetClicked();
  void OnStartAllClicked();
  void OnStopAllClicked();
  void OnPollLiveStats();
  void OnCheckUpdatesClicked();
  void OnInstallUpdateClicked();
  void OnApplyMetaClicked();
  void OnConnectCoeClicked();
  void OnSelectChatFilter(const QString &filterKey);
  void OnBuildStandardScenesClicked();
  void OnOpenNativeObsMixerClicked();

private:
  struct TargetCardWidgets {
    QFrame *card = nullptr;
    QLabel *statusBadge = nullptr;
    QLabel *metaLabel = nullptr;
    QPushButton *toggleBtn = nullptr;
    bool lastLiveState = false;
    bool lastEnabledState = true;
  };

  QWidget *BuildStreamTab();
  QWidget *BuildMultichatTab();
  QWidget *BuildStudioTab();

  void SyncCardsStructure();
  void UpdateCardsLiveMetricsInPlace();
  void RenderChatMessages();
  void UpdateStatsView();

  PluginUpdater *updater_ = nullptr;
  CoeStudioClient *studioClient_ = nullptr;
  QPointer<CoeMixerEnhancer> mixerEnhancer_;

  QString pendingUpdateVersion_;
  QString pendingUpdateUrl_;

  // Cabeçalho Broadcast OS + Banner de Auto-Update
  QLabel *headerLiveDot_ = nullptr;
  QLabel *headerStatusPill_ = nullptr;

  QFrame *updateBanner_ = nullptr;
  QLabel *updateBannerLabel_ = nullptr;
  QPushButton *updateNowBtn_ = nullptr;
  QProgressBar *updateProgress_ = nullptr;

  // Navegação em Cápsula (3 Abas: Transmissão | Multichat | Estúdio)
  std::vector<QPushButton *> tabButtons_;
  QStackedWidget *pages_ = nullptr;

  // Aba 0: Transmissão + Título/Jogo
  QLabel *summaryLabel_ = nullptr;
  QComboBox *metaPlatformCombo_ = nullptr;
  QLineEdit *metaTitleEdit_ = nullptr;
  QLineEdit *metaCategoryEdit_ = nullptr;
  QLabel *metaStatusLabel_ = nullptr;
  QWidget *cardsContainer_ = nullptr;
  QVBoxLayout *cardsLayout_ = nullptr;
  std::vector<std::string> renderedTargetFingerprint_;
  std::unordered_map<std::string, TargetCardWidgets> cardWidgetsById_;

  // Aba 1: Multichat (Pílulas de filtro iguais ao website)
  QFrame *connCard_ = nullptr;
  QLineEdit *coeUrlEdit_ = nullptr;
  QLineEdit *coeTokenEdit_ = nullptr;
  QLabel *coeConnLabel_ = nullptr;
  QPushButton *toggleConnSetupBtn_ = nullptr;
  QString activeChatFilter_ = QStringLiteral("all");
  std::vector<std::pair<QString, QPushButton *>> chatFilterPills_;
  QTextBrowser *chatView_ = nullptr;
  std::vector<ChatMessage> chatMessages_;

  // Aba 2: Estúdio (Audiência Somada + Automação Cenas 1-Clique + Ponte Mixer Nativo)
  QLabel *viewersTotalLabel_ = nullptr;
  QLabel *viewersBreakdownLabel_ = nullptr;
  QLabel *obsFpsLabel_ = nullptr;
  QLabel *obsSkippedLabel_ = nullptr;
  QLabel *obsLiveTimeLabel_ = nullptr;
  QLabel *activeScenePillLabel_ = nullptr;
  QLabel *outputsStatsLabel_ = nullptr;
  ViewerCounts lastViewers_;

  // Rodapé
  QLabel *versionStatusLabel_ = nullptr;
  QPushButton *checkUpdateBtn_ = nullptr;
  QTimer *statsTimer_ = nullptr;
};

} // namespace coe

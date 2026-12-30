#pragma once

#include "coe-studio-client.hpp"
#include "multistream-manager.hpp"

#include <QDialog>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <vector>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTextBrowser;

namespace coe {

class CoeAudioPanel;
class CoeScenesPanel;
class PluginUpdater;

class TargetEditorDialog : public QDialog {
  Q_OBJECT

public:
  explicit TargetEditorDialog(const MultistreamTarget *existing, QWidget *parent = nullptr);
  MultistreamTarget BuildTarget() const;

private slots:
  void OnPlatformChanged(int index);
  void OnToggleKeyVisibility();

private:
  std::string targetId_;
  QComboBox *platformCombo_ = nullptr;
  QLineEdit *nameEdit_ = nullptr;
  QLineEdit *rtmpEdit_ = nullptr;
  QLineEdit *keyEdit_ = nullptr;
  QCheckBox *enabledCheck_ = nullptr;
  QCheckBox *syncCheck_ = nullptr;
  QCheckBox *customVideoCheck_ = nullptr;
  QComboBox *resolutionCombo_ = nullptr;
  QComboBox *fpsCombo_ = nullptr;
  QSpinBox *bitrateSpin_ = nullptr;
  QComboBox *encoderCombo_ = nullptr;
  QComboBox *audioTrackCombo_ = nullptr;
};

class MultistreamDock : public QWidget {
  Q_OBJECT

public:
  explicit MultistreamDock(const QString &pluginVersion, QWidget *parent = nullptr);
  ~MultistreamDock() override = default;

public slots:
  void RefreshFromManager();
  void RefreshScenesFromObs();

private slots:
  void OnAddTargetClicked();
  void OnStartAllClicked();
  void OnStopAllClicked();
  void OnPollLiveStats();
  void OnCheckUpdatesClicked();
  void OnInstallUpdateClicked();
  void OnApplyMetaClicked();
  void OnConnectCoeClicked();
  void OnChatFilterChanged(int index);

private:
  QWidget *BuildStreamTab();
  QWidget *BuildMultichatTab();
  QWidget *BuildStatsTab();
  void RebuildCards();
  void RenderChatMessages();
  void UpdateStatsView();

  PluginUpdater *updater_ = nullptr;
  CoeStudioClient *studioClient_ = nullptr;
  CoeAudioPanel *audioPanel_ = nullptr;
  CoeScenesPanel *scenesPanel_ = nullptr;

  QString pendingUpdateVersion_;
  QString pendingUpdateUrl_;

  QFrame *updateBanner_ = nullptr;
  QLabel *updateBannerLabel_ = nullptr;
  QPushButton *updateNowBtn_ = nullptr;
  QProgressBar *updateProgress_ = nullptr;

  QTabWidget *tabs_ = nullptr;

  // Aba 1: Transmissão + Título/Categoria por plataforma
  QLabel *summaryLabel_ = nullptr;
  QComboBox *metaPlatformCombo_ = nullptr;
  QLineEdit *metaTitleEdit_ = nullptr;
  QLineEdit *metaCategoryEdit_ = nullptr;
  QLabel *metaStatusLabel_ = nullptr;
  QWidget *cardsContainer_ = nullptr;
  QVBoxLayout *cardsLayout_ = nullptr;

  // Aba 2: Multichat
  QLineEdit *coeUrlEdit_ = nullptr;
  QLineEdit *coeTokenEdit_ = nullptr;
  QLabel *coeConnLabel_ = nullptr;
  QComboBox *chatFilterCombo_ = nullptr;
  QTextBrowser *chatView_ = nullptr;
  std::vector<ChatMessage> chatMessages_;

  // Aba 3: Audiência & Stats
  QLabel *viewersTotalLabel_ = nullptr;
  QLabel *viewersBreakdownLabel_ = nullptr;
  QLabel *obsFpsLabel_ = nullptr;
  QLabel *obsSkippedLabel_ = nullptr;
  QLabel *obsLiveTimeLabel_ = nullptr;
  QLabel *outputsStatsLabel_ = nullptr;
  ViewerCounts lastViewers_;

  // Rodapé
  QLabel *versionStatusLabel_ = nullptr;
  QPushButton *checkUpdateBtn_ = nullptr;
  QTimer *statsTimer_ = nullptr;
};

} // namespace coe

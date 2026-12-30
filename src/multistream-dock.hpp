#pragma once

#include "multistream-manager.hpp"

#include <QDialog>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;

namespace coe {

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

private slots:
  void OnAddTargetClicked();
  void OnStartAllClicked();
  void OnStopAllClicked();
  void OnPollLiveStats();
  void OnCheckUpdatesClicked();
  void OnInstallUpdateClicked();

private:
  void RebuildCards();

  PluginUpdater *updater_ = nullptr;
  QString pendingUpdateVersion_;
  QString pendingUpdateUrl_;

  QFrame *updateBanner_ = nullptr;
  QLabel *updateBannerLabel_ = nullptr;
  QPushButton *updateNowBtn_ = nullptr;
  QProgressBar *updateProgress_ = nullptr;

  QLabel *summaryLabel_ = nullptr;
  QLabel *versionStatusLabel_ = nullptr;
  QPushButton *checkUpdateBtn_ = nullptr;
  QWidget *cardsContainer_ = nullptr;
  QVBoxLayout *cardsLayout_ = nullptr;
  QTimer *statsTimer_ = nullptr;
};

} // namespace coe

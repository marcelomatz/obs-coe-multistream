#pragma once

#include "multistream-manager.hpp"

#include <QDialog>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace coe {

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
  explicit MultistreamDock(QWidget *parent = nullptr);
  ~MultistreamDock() override = default;

public slots:
  void RefreshFromManager();

private slots:
  void OnAddTargetClicked();
  void OnStartAllClicked();
  void OnStopAllClicked();
  void OnPollLiveStats();

private:
  void RebuildCards();

  QLabel *summaryLabel_ = nullptr;
  QWidget *cardsContainer_ = nullptr;
  QVBoxLayout *cardsLayout_ = nullptr;
  QTimer *statsTimer_ = nullptr;
};

} // namespace coe

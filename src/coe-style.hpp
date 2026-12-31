#pragma once

#include <QString>

namespace coe::style {

// Tokens visuais "Broadcast OS" espelhados do website COE Streamers (index.css + LandingPage.tsx)
// surface-0: #070918 | surface-1: #0b0e20 | surface-2: #11152b | surface-3: #181d38 | field: #0a0d1f
// brand-500: #6c6df5 | brand-600: #5855e4 | cyan: #22d3ee | emerald: #10b981 | border: #212747

inline QString MainDockStyleSheet() {
  return QStringLiteral(R"QSS(
    QWidget#coeMultistreamDockWidget {
      background-color: #070918;
      color: #e9ebf8;
      font-family: "Inter", "Segoe UI", system-ui, sans-serif;
    }

    QScrollArea {
      background: transparent;
      border: none;
    }

    QScrollArea > QWidget > QWidget {
      background: transparent;
    }

    QFrame#coeSurfaceCard {
      background-color: #11152b;
      border: 1px solid #212747;
      border-radius: 12px;
    }

    QFrame#coeGlowCard {
      background-color: #0e1328;
      border: 1px solid #3c389a;
      border-radius: 12px;
    }

    QFrame#coeLiveCard {
      background-color: rgba(16, 185, 129, 0.10);
      border: 1px solid rgba(16, 185, 129, 0.55);
      border-radius: 12px;
    }

    QFrame#coeIdleCard {
      background-color: #11152b;
      border: 1px solid #212747;
      border-radius: 12px;
    }

    QFrame#coeIdleCard:hover {
      border-color: #2e355a;
    }

    QFrame#coeCapsuleBar {
      background-color: #0b0e20;
      border: 1px solid #1c2240;
      border-radius: 11px;
    }

    QPushButton#coeCapsuleTab {
      background: transparent;
      color: #9198bf;
      border: none;
      border-radius: 8px;
      padding: 6px 8px;
      font-size: 11px;
      font-weight: 700;
    }

    QPushButton#coeCapsuleTab:hover {
      background-color: #141933;
      color: #e9ebf8;
    }

    QPushButton#coeCapsuleTab[active="true"] {
      background-color: #6c6df5;
      color: #ffffff;
    }

    QPushButton#coeFilterPill {
      background-color: #11152b;
      color: #b7bddc;
      border: 1px solid #212747;
      border-radius: 7px;
      padding: 3px 9px;
      font-size: 10px;
      font-weight: 700;
    }

    QPushButton#coeFilterPill:hover {
      border-color: #3c389a;
      color: #ffffff;
    }

    QPushButton#coeFilterPill[active="true"] {
      background-color: #22d3ee;
      color: #050713;
      border-color: #22d3ee;
    }

    QPushButton#coePrimaryBtn {
      background-color: #6c6df5;
      color: #ffffff;
      border: none;
      border-radius: 8px;
      padding: 6px 12px;
      font-size: 11px;
      font-weight: 700;
    }

    QPushButton#coePrimaryBtn:hover {
      background-color: #5855e4;
    }

    QPushButton#coePrimaryBtn:disabled {
      background-color: #212747;
      color: #6d749c;
    }

    QPushButton#coeEmeraldBtn {
      background-color: #10b981;
      color: #051b14;
      border: none;
      border-radius: 8px;
      padding: 6px 11px;
      font-size: 11px;
      font-weight: 800;
    }

    QPushButton#coeEmeraldBtn:hover {
      background-color: #34d399;
    }

    QPushButton#coeDangerBtn {
      background-color: rgba(239, 68, 68, 0.16);
      color: #fca5a5;
      border: 1px solid rgba(239, 68, 68, 0.50);
      border-radius: 8px;
      padding: 6px 10px;
      font-size: 11px;
      font-weight: 700;
    }

    QPushButton#coeDangerBtn:hover {
      background-color: #ef4444;
      color: #ffffff;
    }

    QPushButton#coeSecondaryBtn {
      background-color: #181d38;
      color: #d6daef;
      border: 1px solid #2e355a;
      border-radius: 8px;
      padding: 5px 10px;
      font-size: 11px;
      font-weight: 600;
    }

    QPushButton#coeSecondaryBtn:hover {
      border-color: #6c6df5;
      color: #ffffff;
    }

    QPushButton#coeGhostIconBtn {
      background: transparent;
      color: #9198bf;
      border: 1px solid #212747;
      border-radius: 7px;
      padding: 4px 7px;
      font-size: 11px;
    }

    QPushButton#coeGhostIconBtn:hover {
      color: #fda4af;
      border-color: #f43f5e;
      background-color: rgba(244, 63, 94, 0.10);
    }

    QLineEdit, QComboBox, QSpinBox {
      background-color: #0a0d1f;
      color: #f6f7fd;
      border: 1px solid #212747;
      border-radius: 8px;
      padding: 5px 9px;
      font-size: 11px;
      selection-background-color: #6c6df5;
    }

    QLineEdit:focus, QComboBox:focus, QSpinBox:focus {
      border-color: #6c6df5;
    }

    QComboBox::drop-down {
      border: none;
      width: 20px;
    }

    QComboBox QAbstractItemView {
      background-color: #0b0e20;
      color: #e9ebf8;
      border: 1px solid #2e355a;
      selection-background-color: #6c6df5;
    }

    QTextBrowser#coeChatBrowser {
      background-color: #0b0e20;
      border: 1px solid #212747;
      border-radius: 12px;
      padding: 6px;
      color: #e9ebf8;
      font-size: 11px;
    }

    QScrollBar:vertical {
      background: transparent;
      width: 6px;
      margin: 2px 0;
    }

    QScrollBar::handle:vertical {
      background: #2e355a;
      border-radius: 3px;
      min-height: 24px;
    }

    QScrollBar::handle:vertical:hover {
      background: #4b527a;
    }

    QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
      height: 0px;
    }
  )QSS");
}

inline QString DialogStyleSheet() {
  return QStringLiteral(R"QSS(
    QDialog {
      background-color: #070918;
      color: #e9ebf8;
      font-family: "Inter", "Segoe UI", system-ui, sans-serif;
    }
    QLabel {
      color: #d6daef;
      font-size: 11px;
    }
    QCheckBox {
      color: #e9ebf8;
      font-size: 11px;
      spacing: 7px;
    }
    QLineEdit, QComboBox, QSpinBox {
      background-color: #0a0d1f;
      color: #f6f7fd;
      border: 1px solid #212747;
      border-radius: 8px;
      padding: 6px 10px;
      font-size: 11px;
    }
    QLineEdit:focus, QComboBox:focus, QSpinBox:focus {
      border-color: #6c6df5;
    }
    QFrame#coeDialogCard {
      background-color: #11152b;
      border: 1px solid #212747;
      border-radius: 11px;
    }
  )QSS");
}

inline QString NativeMixerBarStyleSheet() {
  return QStringLiteral(R"QSS(
    QFrame#coeNativeMixerBar {
      background-color: #0b0e20;
      border: 1px solid #262d54;
      border-radius: 10px;
      margin: 2px 3px 4px 3px;
    }

    QPushButton#coeMixerBoostBtn {
      background-color: #10b981;
      color: #051b14;
      border: none;
      border-radius: 6px;
      padding: 4px 9px;
      font-size: 10px;
      font-weight: 800;
    }

    QPushButton#coeMixerBoostBtn:hover {
      background-color: #34d399;
    }

    QPushButton#coeMixerDrawerBtn {
      background-color: #181d38;
      color: #c6cbff;
      border: 1px solid #2e355a;
      border-radius: 6px;
      padding: 4px 8px;
      font-size: 10px;
      font-weight: 700;
    }

    QPushButton#coeMixerDrawerBtn:hover {
      border-color: #6c6df5;
      color: #ffffff;
    }

    QFrame#coeMixerChannelRow {
      background-color: #11152b;
      border: 1px solid #212747;
      border-radius: 7px;
    }
  )QSS");
}

} // namespace coe::style

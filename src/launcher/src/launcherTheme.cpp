#include "launcherTheme.h"

#include <QApplication>
#include <QEvent>
#include <QFile>
#include <QObject>
#include <QPalette>
#include <QTimer>

namespace {

class PaletteChangeFilter final: public QObject {
public:
	explicit PaletteChangeFilter(QApplication& application)
	    : QObject(&application), m_application(application) {}

protected:
	bool eventFilter(QObject* watched, QEvent* event) override {
		if (event->type() == QEvent::ApplicationPaletteChange && !m_refresh_pending) {
			m_refresh_pending = true;
			QTimer::singleShot(0, &m_application, [this] {
				m_application.setStyleSheet(m_application.styleSheet());
				m_refresh_pending = false;
			});
		}

		return QObject::eventFilter(watched, event);
	}

private:
	QApplication& m_application;
	bool          m_refresh_pending = false;
};

QString ReadStyleSheet(const QString& path) {
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		return {};
	}
	return QString::fromUtf8(file.readAll());
}

QPalette MakePs5Palette() {
	QPalette palette;
	const auto window      = QColor(0x07, 0x0a, 0x12);
	const auto base        = QColor(0x0b, 0x0f, 0x18);
	const auto alternate   = QColor(0x11, 0x15, 0x1f);
	const auto button      = QColor(0x16, 0x1b, 0x26);
	const auto text        = QColor(0xf2, 0xf6, 0xfc);
	const auto mid         = QColor(0x26, 0x2e, 0x40);
	const auto highlight   = QColor(0x2e, 0x6b, 0xff);
	const auto disabled_txt = QColor(0x5c, 0x66, 0x78);

	for (auto group: {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
		palette.setColor(group, QPalette::Window, window);
		palette.setColor(group, QPalette::WindowText, text);
		palette.setColor(group, QPalette::Base, base);
		palette.setColor(group, QPalette::AlternateBase, alternate);
		palette.setColor(group, QPalette::Text, text);
		palette.setColor(group, QPalette::Button, button);
		palette.setColor(group, QPalette::ButtonText, text);
		palette.setColor(group, QPalette::Highlight, highlight);
		palette.setColor(group, QPalette::HighlightedText, Qt::white);
		palette.setColor(group, QPalette::Link, QColor(0x6e, 0xa8, 0xff));
		palette.setColor(group, QPalette::Mid, mid);
		palette.setColor(group, QPalette::Dark, QColor(0x03, 0x05, 0x0a));
		palette.setColor(group, QPalette::Shadow, Qt::black);
		palette.setColor(group, QPalette::ToolTipBase, button);
		palette.setColor(group, QPalette::ToolTipText, text);
		palette.setColor(group, QPalette::PlaceholderText, disabled_txt);
	}
	palette.setColor(QPalette::Disabled, QPalette::Text, disabled_txt);
	palette.setColor(QPalette::Disabled, QPalette::WindowText, disabled_txt);
	palette.setColor(QPalette::Disabled, QPalette::ButtonText, disabled_txt);
	palette.setColor(QPalette::Disabled, QPalette::Highlight, mid);
	palette.setColor(QPalette::Disabled, QPalette::HighlightedText, disabled_txt);
	return palette;
}

QString g_base_style;
QString g_ps5_style;
QPalette g_saved_palette;
bool    g_ps5_enabled   = false;
bool    g_palette_saved = false;

} // namespace

namespace LauncherTheme {

void Initialize(QApplication& application) {
	g_base_style = ReadStyleSheet(QStringLiteral(":/styles/launcher.qss"));
	g_ps5_style  = ReadStyleSheet(QStringLiteral(":/styles/ps5.qss"));
	if (!g_base_style.isEmpty()) {
		application.setStyleSheet(g_base_style);
		application.installEventFilter(new PaletteChangeFilter(application));
	}
}

void SetPs5Style(bool enabled) {
	if (enabled == g_ps5_enabled) {
		return;
	}
	g_ps5_enabled = enabled;

	QString sheet = g_base_style;
	if (enabled && !g_ps5_style.isEmpty()) {
		sheet += QLatin1Char('\n') + g_ps5_style;
	}
	if (!sheet.isEmpty()) {
		qApp->setStyleSheet(sheet);
	}
	if (enabled) {
		if (!g_palette_saved) {
			g_saved_palette  = QApplication::palette();
			g_palette_saved  = true;
		}
		QApplication::setPalette(MakePs5Palette());
	} else if (g_palette_saved) {
		QApplication::setPalette(g_saved_palette);
		g_palette_saved = false;
	}
}

} // namespace LauncherTheme

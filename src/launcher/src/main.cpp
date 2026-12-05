#include "mainDialog.h"
#include "launcherTheme.h"
#include "settingsElevation.h"

#include <QApplication>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QSplashScreen>
#include <QTimer>

namespace {

// PS5-style boot screen: black field, centered logo and wordmark.
QPixmap MakeSplashImage() {
	QPixmap pm(640, 360);
	pm.fill(Qt::black);

	QPainter painter(&pm);
	painter.setRenderHint(QPainter::Antialiasing);

	const QPixmap logo = QIcon(QStringLiteral(":/icons/kyty.svg")).pixmap(120, 120);
	painter.drawPixmap((pm.width() - logo.width()) / 2, 70, logo);

	QFont font = painter.font();
	font.setPixelSize(34);
	font.setBold(true);
	painter.setFont(font);
	painter.setPen(QColor(0xf2, 0xf6, 0xfc));
	painter.drawText(QRect(0, 220, pm.width(), 50), Qt::AlignCenter,
	                 QStringLiteral("KytyPS5"));

	font.setPixelSize(13);
	font.setBold(false);
	painter.setFont(font);
	painter.setPen(QColor(0x8b, 0x98, 0xad));
	painter.drawText(QRect(0, 275, pm.width(), 30), Qt::AlignCenter,
	                 QStringLiteral("PlayStation 5 emulator"));
	return pm;
}

} // namespace

int main(int argc, char* argv[]) {
	QApplication a(argc, argv);

	// Elevated copy of the configuration file, started by the launcher itself when it cannot save.
	const QStringList args = QCoreApplication::arguments();
	if ((args.size() == 4 || args.size() == 5) &&
	    args.at(1) == QLatin1String(SettingsElevation::COPY_SETTINGS_ARG)) {
		return SettingsElevation::CopySettings(args.at(2), args.at(3),
		                                       args.size() == 5 ? args.at(4) : QString());
	}

	// Title bars and taskbars get the bolder small-size artwork.
	const QIcon small_art(QStringLiteral(":/icons/kyty-small.svg"));
	const QIcon large_art(QStringLiteral(":/icons/kyty.svg"));
	QIcon       icon;
	for (int size: {16, 24, 32, 48, 64}) {
		icon.addPixmap(small_art.pixmap(QSize(size, size), 1.0));
	}
	for (int size: {128, 256}) {
		icon.addPixmap(large_art.pixmap(QSize(size, size), 1.0));
	}
	QApplication::setWindowIcon(icon);
	LauncherTheme::Initialize(a);

	QSplashScreen splash(MakeSplashImage());
	splash.show();
	QApplication::processEvents();

	MainDialog w;

	w.emit Start();

	w.show();
	// Keep the boot image up briefly, like the console's startup logo.
	QTimer::singleShot(1200, &splash, [&splash, &w] { splash.finish(&w); });

	return QApplication::exec();
}

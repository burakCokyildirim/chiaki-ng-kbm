#include "kbmsettings.h"
#include "mouselook_curve.h"

#include <QKeySequence>
#include <QPair>
#include <QStringList>
#include <QVector>

#include <algorithm>

// The profile's buttons and the actions shared by all profiles are backed up separately, each
// next to the key map it came from, so restoring one profile never brings back another's keys.
static const QString PROFILE_BACKUP = QStringLiteral("keymap_backup");
static const QString GLOBAL_BACKUP = QStringLiteral("keymap_backup_global");
static const QString KEYBOARD_ENABLED = QStringLiteral("settings/keyboard_enabled");

// Keys StreamSession reads from the default domain, whatever the profile
static bool IsGlobalAction(const QString &name)
{
	return name == QStringLiteral("mouselook_toggle") || name == QStringLiteral("drive_mode_toggle")
		|| name == QStringLiteral("focus_mode") || name == QStringLiteral("mouselook_calibrate");
}

// Same as the Windows launcher's defaults (kbm-launcher/Launcher.cs), except on macOS for keys
// Apple keyboards don't have or that need fn, and Caps Lock, which is a toggle there.
static const QVector<QPair<QString, QString>> &GtaLayout()
{
	static const QVector<QPair<QString, QString>> layout = {
		{ "left_stick_up", "W" }, { "left_stick_down", "S" },
		{ "left_stick_left", "A" }, { "left_stick_right", "D" },
		{ "right_stick_up", "I" }, { "right_stick_down", "K" },
		{ "right_stick_left", "J" }, { "right_stick_right", "L" },
		{ "l3", "Shift" }, { "r3", "B" }, { "l2", "Z" }, { "r2", "" },
		{ "l1", "Tab" }, { "r1", "Q" },
		{ "cross", "Space" }, { "cross_alt", "Return" },
		{ "moon", "C" }, { "moon_alt", "X" },
		{ "box", "R" }, { "pyramid", "E" },
		{ "touchpad", "M" }, { "options", "Esc" },
		{ "d-pad_up", "Up" }, { "d-pad_down", "Down" },
		{ "d-pad_left", "Left" }, { "d-pad_right", "Right" },
		{ "drive_mode_toggle", "V" },
#ifdef Q_OS_MACOS
		{ "focus_mode", "F" }, { "ps", "P" }, { "share", "O" }, { "mouselook_toggle", "G" },
#else
		{ "focus_mode", "CapsLock" }, { "ps", "Home" }, { "share", "F1" },
#endif
	};
	return layout;
}

KbmSettings::KbmSettings(QObject *parent)
	: KbmSettings(QStringLiteral("Chiaki"), QStringLiteral("Chiaki"), parent)
{
}

KbmSettings::KbmSettings(const QString &organization, const QString &application, QObject *parent)
	: QObject(parent), organization(organization), application(application), settings(organization, application)
{
	settings.setFallbacksEnabled(false);
}

QString KbmSettings::profileApplication(const QString &profile) const
{
	return profile.isEmpty() ? application : QStringLiteral("%1-%2").arg(application, profile);
}

double KbmSettings::number(const QString &key, double fallback) const
{
	bool ok = false;
	double value = settings.value(key, fallback).toDouble(&ok);
	return ok ? value : fallback;
}

void KbmSettings::write(const QString &key, const QVariant &value)
{
	settings.setValue(key, value);
	emit changed();
}

// Ranges are the ones StreamSession clamps to
bool KbmSettings::mouseLookEnabled() const { return settings.value("settings/mouselook_enabled", true).toBool(); }
void KbmSettings::setMouseLookEnabled(bool enabled) { write("settings/mouselook_enabled", enabled); }
double KbmSettings::sensitivity() const { return std::clamp(number("settings/mouselook_sensitivity", KBM_DEFAULT_SENSITIVITY), 0.05, 20.0); }
void KbmSettings::setSensitivity(double value) { write("settings/mouselook_sensitivity", std::clamp(value, 0.05, 20.0)); }
double KbmSettings::deadzone() const { return std::clamp(number("settings/mouselook_deadzone", 0.20), 0.0, 0.9); }
void KbmSettings::setDeadzone(double value) { write("settings/mouselook_deadzone", std::clamp(value, 0.0, 0.9)); }
double KbmSettings::curve() const { return std::clamp(number("settings/mouselook_curve", 0.8), 0.2, 3.0); }
void KbmSettings::setCurve(double value) { write("settings/mouselook_curve", std::clamp(value, 0.2, 3.0)); }
double KbmSettings::smoothing() const { return std::clamp(number("settings/mouselook_smoothing", 0.4), 0.0, 0.95); }
void KbmSettings::setSmoothing(double value) { write("settings/mouselook_smoothing", std::clamp(value, 0.0, 0.95)); }
bool KbmSettings::invertY() const { return settings.value("settings/mouselook_invert_y", false).toBool(); }
void KbmSettings::setInvertY(bool invert) { write("settings/mouselook_invert_y", invert); }
bool KbmSettings::rawInput() const { return settings.value("settings/mouselook_raw_input", true).toBool(); }
void KbmSettings::setRawInput(bool raw) { write("settings/mouselook_raw_input", raw); }
bool KbmSettings::vehicleDetect() const { return settings.value("settings/vehicle_detect", true).toBool(); }
void KbmSettings::setVehicleDetect(bool detect) { write("settings/vehicle_detect", detect); }
QString KbmSettings::toggleKey() const { return settings.value("keymap/mouselook_toggle", "F8").toString(); }
QString KbmSettings::vehicleKey() const { return settings.value("keymap/drive_mode_toggle", "V").toString(); }
QString KbmSettings::focusKey() const { return settings.value("keymap/focus_mode", "CapsLock").toString(); }
QString KbmSettings::calibrateKey() const { return settings.value("keymap/mouselook_calibrate", KBM_DEFAULT_CALIBRATE_KEY).toString(); }
// Ranges are the ones StreamSession clamps to
double KbmSettings::cmPerTurn() const { return std::clamp(number("settings/mouselook_cm360", 30.0), 2.0, 300.0); }
void KbmSettings::setCmPerTurn(double cm) { write("settings/mouselook_cm360", std::clamp(cm, 2.0, 300.0)); }
int KbmSettings::dpi() const { return (int)std::clamp(number("settings/mouselook_dpi", 1000.0), 100.0, 50000.0); }
void KbmSettings::setDpi(int dpi) { write("settings/mouselook_dpi", std::clamp(dpi, 100, 50000)); }
double KbmSettings::verticalRatio() const { return std::clamp(number("settings/mouselook_vratio", 0.55), 0.1, 3.0); }
void KbmSettings::setVerticalRatio(double ratio) { write("settings/mouselook_vratio", std::clamp(ratio, 0.1, 3.0)); }
bool KbmSettings::catchUp() const { return settings.value("settings/mouselook_catchup", true).toBool(); }
void KbmSettings::setCatchUp(bool on) { write("settings/mouselook_catchup", on); }

static QString Summary(const QVariant &stored)
{
	MouseLookCurve curve = MouseLookCurve::Parse(stored.toString().toStdString());
	if(!curve.Valid())
		return QString();
	QString text = QStringLiteral("up to %1°/s").arg(curve.MaxRate(), 0, 'f', 0);
	if(curve.lag > 0.0)
		text += QStringLiteral(", speeds up gradually (%1 s)").arg(curve.lag, 0, 'f', 2);
	else if(curve.ramp > 0.0)
		text += QStringLiteral(", full speed after %1 s").arg(curve.ramp, 0, 'f', 2);
	return text;
}

QString KbmSettings::lookMeasurement() const { return Summary(settings.value("settings/mouselook_cal_look")); }
QString KbmSettings::aimMeasurement() const { return Summary(settings.value("settings/mouselook_cal_aim")); }
bool KbmSettings::measured() const { return !lookMeasurement().isEmpty(); }

void KbmSettings::forgetMeasurements()
{
	settings.remove("settings/mouselook_cal_look");
	settings.remove("settings/mouselook_cal_aim");
	emit changed();
}

bool KbmSettings::setActionKey(const QString &action, int key)
{
	if(!IsGlobalAction(action) || key == 0 || key == Qt::Key_unknown)
		return false;
	QString name;
	switch(key)
	{
		// Names KeyFromName() in streamsession.cpp knows; QKeySequence can't parse them back
		case Qt::Key_Shift: name = QStringLiteral("Shift"); break;
		case Qt::Key_Control: name = QStringLiteral("Ctrl"); break;
		case Qt::Key_Alt: name = QStringLiteral("Alt"); break;
		default:
			name = QKeySequence(key).toString();
			if(name.isEmpty() || QKeySequence(name)[0].key() != key)
				return false;
	}
	write("keymap/" + action, name);
	return true;
}

// Setting paths the layout writes in one of the two domains, with their values
static QVector<QPair<QString, QVariant>> LayoutEntries(bool global)
{
	QVector<QPair<QString, QVariant>> entries;
	for(const auto &entry : GtaLayout())
	{
		if(IsGlobalAction(entry.first) == global)
			entries.append({ "keymap/" + entry.first, entry.second });
	}
	if(!global)
		entries.append({ KEYBOARD_ENABLED, true });
	return entries;
}

static bool Saved(const QSettings &s, const QString &group)
{
	return s.value(group + "/saved", false).toBool();
}

static bool Sync(QSettings &s)
{
	s.sync();
	return s.status() == QSettings::NoError;
}

// Keeps the first backup: applying twice must not replace the user's own keys with ours
static bool Backup(QSettings &s, const QString &group, bool global)
{
	if(Saved(s, group))
		return true;
	s.remove(group);
	for(const auto &entry : LayoutEntries(global))
	{
		if(s.contains(entry.first))
			s.setValue(group + "/" + entry.first, s.value(entry.first));
	}
	s.setValue(group + "/saved", true);
	return Sync(s);
}

static bool Apply(QSettings &s, bool global)
{
	for(const auto &entry : LayoutEntries(global))
		s.setValue(entry.first, entry.second);
	return Sync(s);
}

// The backup goes away only once the keys are safely back
static bool Restore(QSettings &s, const QString &group, bool global)
{
	if(!Saved(s, group))
		return true;
	for(const auto &entry : LayoutEntries(global))
	{
		if(s.contains(group + "/" + entry.first))
			s.setValue(entry.first, s.value(group + "/" + entry.first));
		else
			s.remove(entry.first);
	}
	if(!Sync(s))
		return false;
	s.remove(group);
	return Sync(s);
}

bool KbmSettings::applyGtaLayout(const QString &profile)
{
	QSettings profile_settings(organization, profileApplication(profile));
	profile_settings.setFallbacksEnabled(false);
	bool ok = Backup(settings, GLOBAL_BACKUP, true) && Backup(profile_settings, PROFILE_BACKUP, false)
		&& Apply(settings, true) && Apply(profile_settings, false);
	emit changed();
	emit layoutChanged();
	return ok;
}

bool KbmSettings::restoreLayout(const QString &profile)
{
	QSettings profile_settings(organization, profileApplication(profile));
	profile_settings.setFallbacksEnabled(false);
	if(!Saved(profile_settings, PROFILE_BACKUP))
		return false;
	bool ok = Restore(settings, GLOBAL_BACKUP, true) && Restore(profile_settings, PROFILE_BACKUP, false);
	emit changed();
	emit layoutChanged();
	return ok;
}

bool KbmSettings::hasLayoutBackup(const QString &profile) const
{
	QSettings profile_settings(organization, profileApplication(profile));
	profile_settings.setFallbacksEnabled(false);
	return Saved(profile_settings, PROFILE_BACKUP);
}

QString KbmSettings::layoutKey(const QString &name) const
{
	for(const auto &entry : GtaLayout())
	{
		if(entry.first == name)
			return entry.second;
	}
	return QString();
}

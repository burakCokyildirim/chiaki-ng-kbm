// Uses its own settings domain, never the app's
#include "kbmsettings.h"

#include <QCoreApplication>
#include <cstdio>

static int failed = 0;
#define CHECK(c) do { if(!(c)) { failed++; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while(0)

static const QString ORG = QStringLiteral("KbmTestOrg");
static const QString APP = QStringLiteral("KbmTest");
static const QString PROFILE_APP = QStringLiteral("KbmTest-p1");

static void Clear()
{
	QSettings(ORG, APP).clear();
	QSettings(ORG, PROFILE_APP).clear();
}

static QVariant Get(const QString &app, const QString &key) { return QSettings(ORG, app).value(key); }
static bool Has(const QString &app, const QString &key) { return QSettings(ORG, app).contains(key); }
static void Set(const QString &app, const QString &key, const QVariant &v) { QSettings(ORG, app).setValue(key, v); }

static void TestValues()
{
	Clear();
	KbmSettings k(ORG, APP);
	CHECK(k.sensitivity() == KBM_DEFAULT_SENSITIVITY);
	CHECK(k.toggleKey() == "F8" && k.mouseLookEnabled() && k.vehicleDetect());
	k.setSensitivity(99);
	CHECK(k.sensitivity() == 20.0);
	k.setSensitivity(-1);
	CHECK(k.sensitivity() == 0.05);
	Set(APP, "settings/mouselook_curve", "abc");
	CHECK(k.curve() == 0.8);
	Set(APP, "settings/mouselook_sensitivity", "12.5");
	CHECK(k.sensitivity() == 12.5);
	CHECK(k.setActionKey("mouselook_toggle", Qt::Key_G) && k.toggleKey() == "G");
	CHECK(k.setActionKey("focus_mode", Qt::Key_Shift) && k.focusKey() == "Shift");
	CHECK(k.setActionKey("focus_mode", Qt::Key_Return) && k.focusKey() == "Return");
	CHECK(!k.setActionKey("cross", Qt::Key_G));
	CHECK(!k.setActionKey("focus_mode", 0));
	CHECK(!k.setActionKey("focus_mode", Qt::Key_unknown));
}

static void TestApplyAndRestore()
{
	Clear();
	KbmSettings k(ORG, APP);
	CHECK(!k.hasLayoutBackup("") && !k.restoreLayout(""));
	Set(APP, "keymap/cross", "P");
	Set(APP, "keymap/mouselook_toggle", "H");
	Set(APP, "settings/keyboard_enabled", false);
	CHECK(k.applyGtaLayout("") && k.applyGtaLayout(""));
	CHECK(k.hasLayoutBackup(""));
	CHECK(Get(APP, "keymap/cross") == "Space" && Get(APP, "keymap/options") == "Esc");
	CHECK(Get(APP, "keymap/r2").toString().isEmpty());
	CHECK(Get(APP, "settings/keyboard_enabled").toBool());
	CHECK(k.restoreLayout("") && !k.hasLayoutBackup(""));
	CHECK(Get(APP, "keymap/cross") == "P" && k.toggleKey() == "H");
	CHECK(!Has(APP, "keymap/options") && !Has(APP, "keymap/focus_mode"));
	CHECK(!Get(APP, "settings/keyboard_enabled").toBool());
}

static void TestTwoProfiles()
{
	Clear();
	KbmSettings k(ORG, APP);
	Set(APP, "keymap/drive_mode_toggle", "H");
	Set(PROFILE_APP, "keymap/cross", "U");
	CHECK(k.applyGtaLayout("") && k.applyGtaLayout("p1"));
	CHECK(Get(PROFILE_APP, "keymap/cross") == "Space" && !Has(PROFILE_APP, "keymap/focus_mode"));
	CHECK(k.restoreLayout("") && k.vehicleKey() == "H");
	CHECK(k.restoreLayout("p1") && k.vehicleKey() == "H");
	CHECK(Get(PROFILE_APP, "keymap/cross") == "U");
	CHECK(!Has(APP, "keymap/focus_mode"));
}

static void TestInterruptedApply()
{
	// A backup without its marker is incomplete and is taken again before anything is replaced
	Clear();
	KbmSettings k(ORG, APP);
	Set(APP, "keymap/cross", "P");
	Set(APP, "keymap_backup/keymap/cross", "stale");
	CHECK(k.applyGtaLayout("") && k.restoreLayout(""));
	CHECK(Get(APP, "keymap/cross") == "P");
}

int main(int argc, char *argv[])
{
	QCoreApplication app(argc, argv);
	TestValues();
	TestApplyAndRestore();
	TestTwoProfiles();
	TestInterruptedApply();
	Clear();
	std::printf("%s\n", failed ? "FAILED" : "all ok");
	return failed ? 1 : 0;
}

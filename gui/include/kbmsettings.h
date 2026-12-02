// Keyboard and mouse look settings for the settings dialog. They live in the default
// QSettings domain ("Chiaki", "Chiaki"), where StreamSession reads them when a stream starts.
#ifndef CHIAKI_GUI_KBMSETTINGS_H
#define CHIAKI_GUI_KBMSETTINGS_H

#include <QObject>
#include <QSettings>
#include <QString>

// Used when a setting was never written. The Windows launcher always writes its own values
// (sensitivity 10); macOS has no launcher, so 10 is the default there.
#ifdef Q_OS_MACOS
constexpr double KBM_DEFAULT_SENSITIVITY = 10.0;
#define KBM_DEFAULT_CALIBRATE_KEY "N"
#else
constexpr double KBM_DEFAULT_SENSITIVITY = 1.0;
#define KBM_DEFAULT_CALIBRATE_KEY ""
#endif

class KbmSettings : public QObject
{
	Q_OBJECT
	Q_PROPERTY(bool mouseLookEnabled READ mouseLookEnabled WRITE setMouseLookEnabled NOTIFY changed)
	Q_PROPERTY(double sensitivity READ sensitivity WRITE setSensitivity NOTIFY changed)
	Q_PROPERTY(double deadzone READ deadzone WRITE setDeadzone NOTIFY changed)
	Q_PROPERTY(double curve READ curve WRITE setCurve NOTIFY changed)
	Q_PROPERTY(double smoothing READ smoothing WRITE setSmoothing NOTIFY changed)
	Q_PROPERTY(bool invertY READ invertY WRITE setInvertY NOTIFY changed)
	Q_PROPERTY(bool rawInput READ rawInput WRITE setRawInput NOTIFY changed)
	Q_PROPERTY(bool vehicleDetect READ vehicleDetect WRITE setVehicleDetect NOTIFY changed)
	Q_PROPERTY(QString toggleKey READ toggleKey NOTIFY changed)
	Q_PROPERTY(QString vehicleKey READ vehicleKey NOTIFY changed)
	Q_PROPERTY(QString focusKey READ focusKey NOTIFY changed)
	Q_PROPERTY(QString calibrateKey READ calibrateKey NOTIFY changed)
	Q_PROPERTY(double cmPerTurn READ cmPerTurn WRITE setCmPerTurn NOTIFY changed)
	Q_PROPERTY(int dpi READ dpi WRITE setDpi NOTIFY changed)
	Q_PROPERTY(double verticalRatio READ verticalRatio WRITE setVerticalRatio NOTIFY changed)
	Q_PROPERTY(bool catchUp READ catchUp WRITE setCatchUp NOTIFY changed)
	Q_PROPERTY(QString lookMeasurement READ lookMeasurement NOTIFY changed)
	Q_PROPERTY(QString aimMeasurement READ aimMeasurement NOTIFY changed)
	Q_PROPERTY(bool measured READ measured NOTIFY changed)

	public:
		explicit KbmSettings(QObject *parent = nullptr);
		// For tests: another organization / application pair
		KbmSettings(const QString &organization, const QString &application, QObject *parent = nullptr);

		bool mouseLookEnabled() const;
		void setMouseLookEnabled(bool enabled);
		double sensitivity() const;
		void setSensitivity(double value);
		double deadzone() const;
		void setDeadzone(double value);
		double curve() const;
		void setCurve(double value);
		double smoothing() const;
		void setSmoothing(double value);
		bool invertY() const;
		void setInvertY(bool invert);
		bool rawInput() const;
		void setRawInput(bool raw);
		bool vehicleDetect() const;
		void setVehicleDetect(bool detect);
		QString toggleKey() const;
		QString vehicleKey() const;
		QString focusKey() const;
		QString calibrateKey() const;
		double cmPerTurn() const;
		void setCmPerTurn(double cm);
		int dpi() const;
		void setDpi(int dpi);
		double verticalRatio() const;
		void setVerticalRatio(double ratio);
		bool catchUp() const;
		void setCatchUp(bool on);
		// Summary of a stored camera measurement, empty if none
		QString lookMeasurement() const;
		QString aimMeasurement() const;
		bool measured() const;
		Q_INVOKABLE void forgetMeasurements();
		// Re-read values another part of the app (the stream) may have written
		Q_INVOKABLE void refresh() { emit changed(); }

		// action: "mouselook_toggle", "drive_mode_toggle", "focus_mode" or "mouselook_calibrate".
		// False if unusable.
		Q_INVOKABLE bool setActionKey(const QString &action, int key);
		// Write the GTA VI layout to the profile's key map, keeping a backup of what it replaces.
		// Both return false if the settings could not be written.
		Q_INVOKABLE bool applyGtaLayout(const QString &profile);
		Q_INVOKABLE bool restoreLayout(const QString &profile);
		// Key the GTA VI layout gives an entry ("cross", "focus_mode"...), empty if none
		Q_INVOKABLE QString layoutKey(const QString &name) const;
		Q_INVOKABLE bool hasLayoutBackup(const QString &profile) const;

	signals:
		void changed();
		void layoutChanged();

	private:
		QString organization;
		QString application;
		QSettings settings;

		QString profileApplication(const QString &profile) const;
		double number(const QString &key, double fallback) const;
		void write(const QString &key, const QVariant &value);
};

#endif

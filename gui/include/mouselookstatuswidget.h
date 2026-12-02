// Instructions while measuring the camera for mouse look. A separate translucent top-level
// window like the stats overlay, so it shows above the video with every renderer.
#ifndef CHIAKI_GUI_MOUSELOOKSTATUSWIDGET_H
#define CHIAKI_GUI_MOUSELOOKSTATUSWIDGET_H

#include <QPointer>
#include <QWidget>

class QLabel;
class QmlBackend;
class QmlMainWindow;
class StreamSession;

class MouseLookStatusWidget : public QWidget
{
	public:
		MouseLookStatusWidget(QmlMainWindow *owner, QmlBackend *backend);
		void syncGeometry();

	private:
		QPointer<QmlMainWindow> owner;
		QPointer<StreamSession> session;
		QLabel *label = nullptr;
		void setSession(StreamSession *s);
		void refresh();
};

#endif

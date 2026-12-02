#include "mouselookstatuswidget.h"
#include "qmlbackend.h"
#include "qmlmainwindow.h"
#include "streamsession.h"

#include <QFrame>
#include <QLabel>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>

MouseLookStatusWidget::MouseLookStatusWidget(QmlMainWindow *owner, QmlBackend *backend)
	: QWidget(nullptr), owner(owner)
{
	setObjectName(QStringLiteral("mouseLookStatusWidget"));
	setWindowFlags(Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput);
	setAttribute(Qt::WA_TranslucentBackground);
	setAttribute(Qt::WA_ShowWithoutActivating);
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setFocusPolicy(Qt::NoFocus);

	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(40, 40, 40, 0);
	auto *panel = new QFrame(this);
	panel->setObjectName(QStringLiteral("mouseLookPanel"));
	panel->setStyleSheet(QStringLiteral("#mouseLookPanel { background: rgba(0, 0, 0, 170); border-radius: 12px; } QLabel { color: white; }"));
	auto *panel_layout = new QVBoxLayout(panel);
	panel_layout->setContentsMargins(20, 14, 20, 14);
	label = new QLabel(panel);
	QFont font;
	font.setPixelSize(20);
	label->setFont(font);
	label->setWordWrap(true);
	label->setAlignment(Qt::AlignCenter);
	panel_layout->addWidget(label);
	outer->addWidget(panel, 0, Qt::AlignHCenter | Qt::AlignTop);
	outer->addStretch(1);

	if(backend)
	{
		connect(backend, &QmlBackend::sessionChanged, this, [this](StreamSession *s) { setSession(s); });
		setSession(backend->qmlSession());
	}
}

void MouseLookStatusWidget::setSession(StreamSession *s)
{
	if(session == s)
		return;
	if(session)
		QObject::disconnect(session, nullptr, this, nullptr);
	session = s;
	if(session)
		connect(session, &StreamSession::MouseLookStatusChanged, this, [this]() { refresh(); });
	refresh();
}

void MouseLookStatusWidget::syncGeometry()
{
	if(owner && geometry() != owner->geometry())
		setGeometry(owner->geometry());
}

void MouseLookStatusWidget::refresh()
{
	QString text = session ? session->GetMouseLookStatus() : QString();
	label->setText(text);
	if(!text.isEmpty() && owner)
	{
		// A wrapped label doesn't grow by itself inside this layout: size it for its text
		int width = std::max(280, std::min(owner->width() - 120, 860));
		label->setFixedWidth(width);
		label->setFixedHeight(label->heightForWidth(width));
	}
	if(text.isEmpty())
	{
		if(QWindow *w = windowHandle())
			w->setTransientParent(nullptr);
		hide();
		return;
	}
	syncGeometry();
	if(!isVisible())
	{
		// The native window must exist for the transient parent to apply before it shows
		winId();
		if(QWindow *w = windowHandle())
			if(owner)
				w->setTransientParent(owner);
		show();
		if(QWindow *w = windowHandle())
			if(owner)
				w->setTransientParent(owner);
		// Keyboard focus stays with the stream window
		if(owner)
			owner->requestActivate();
	}
}

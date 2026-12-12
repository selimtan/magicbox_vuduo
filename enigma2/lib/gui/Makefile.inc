noinst_LIBRARIES += gui/libenigma_gui.a
EXTRA_DIST += magicbox/model.h magicbox/tkgs.h magicbox/tkgsstore.h magicbox/curltransfer.h magicbox/config.h magicbox/nativeconfig.h magicbox/playback.h magicbox/application.h magicbox/control.h magicbox/command.h magicbox/recordings.h magicbox/images.h \
	magicbox/backup.h magicbox/frontpanel.h magicbox/gamecatalog.h magicbox/gameprotocol.h magicbox/gamepad.h magicbox/gamepaddetect.h magicbox/gamepadmapping.h magicbox/resume.h magicbox/utf8.h magicbox/keyboard.h magicbox/schedule.h

gui_libenigma_gui_a_SOURCES = \
	gui/emagicbox.cpp \
	gui/emagicboxgame.cpp \
	gui/emagicboxgamepad.cpp \
	gui/emagicboxframe.cpp \
	gui/emagicboxpanel.cpp \
	gui/emagicboximages.cpp \
	magicbox/model.cpp \
	magicbox/config.cpp \
	magicbox/frontpanel.cpp \
	magicbox/playback.cpp \
	magicbox/application.cpp \
	magicbox/control.cpp \
	magicbox/command.cpp \
	magicbox/recordings.cpp \
	magicbox/images.cpp \
	magicbox/backup.cpp \
	magicbox/resume.cpp \
	magicbox/tkgs.cpp \
	magicbox/tkgsstore.cpp \
	gui/ebutton.cpp \
	gui/ecanvas.cpp \
	gui/egauge.cpp \
	gui/einput.cpp \
	gui/einputnumber.cpp \
	gui/einputstring.cpp \
	gui/elabel.cpp \
	gui/elistbox.cpp \
	gui/elistboxcontent.cpp \
	gui/epixmap.cpp \
	gui/epositiongauge.cpp \
	gui/eslider.cpp \
	gui/esubtitle.cpp \
	gui/evideo.cpp \
	gui/ewidget.cpp \
	gui/ewidgetanimation.cpp \
	gui/ewidgetdesktop.cpp \
	gui/ewindow.cpp \
	gui/ewindowstyle.cpp \
	gui/ewindowstyleskinned.cpp

guiincludedir = $(pkgincludedir)/lib/gui
guiinclude_HEADERS = \
	gui/emagicbox.h \
	gui/emagicboxgame.h \
	gui/emagicboxgamepad.h \
	gui/emagicboxdrawing.h \
	gui/emagicboxkeys.h \
	gui/emagicboxframe.h \
	gui/emagicboxpanel.h \
	gui/emagicboximages.h \
	gui/ebutton.h \
	gui/ecanvas.h \
	gui/egauge.h \
	gui/einput.h \
	gui/einputnumber.h \
	gui/einputstring.h \
	gui/elabel.h \
	gui/elistbox.h \
	gui/elistboxcontent.h \
	gui/epixmap.h \
	gui/epositiongauge.h \
	gui/eslider.h \
	gui/esubtitle.h \
	gui/evideo.h \
	gui/ewidget.h \
	gui/ewidgetanimation.h \
	gui/ewidgetdesktop.h \
	gui/ewindow.h \
	gui/ewindowstyle.h \
	gui/ewindowstyleskinned.h

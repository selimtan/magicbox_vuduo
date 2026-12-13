AUTOMAKE_OPTIONS = subdir-objects

AM_CPPFLAGS = \
	-I$(top_builddir) \
	-I$(top_srcdir) \
	-I$(top_srcdir)/include \
	-include Python.h \
	-include $(top_builddir)/enigma2_config.h

# initialize these, to be filled with targets in the included files
noinst_LIBRARIES=
BUILT_SOURCES=
CLEANFILES=
EXTRA_DIST=
noinst_PYTHON=
nobase_install_PYTHON=
installdir = $(pkglibdir)

include actions/Makefile.inc
include base/Makefile.inc
include components/Makefile.inc
include dvb/Makefile.inc
include dvb/lowlevel/Makefile.inc
include dvb_ci/Makefile.inc
include gdi/Makefile.inc
include service/Makefile.inc
include driver/Makefile.inc
include nav/Makefile.inc
include gui/Makefile.inc
include mmi/Makefile.inc
include network/Makefile.inc
include python/Makefile.inc

# Keep exception handling local to the native Magic Box implementation and its
# database recovery boundary. Enigma2's other objects retain their build flags.
magicbox/model.$(OBJEXT) magicbox/tkgs.$(OBJEXT) magicbox/tkgsstore.$(OBJEXT) \
magicbox/config.$(OBJEXT) magicbox/application.$(OBJEXT) magicbox/control.$(OBJEXT) magicbox/recordings.$(OBJEXT) magicbox/images.$(OBJEXT) magicbox/backup.$(OBJEXT) magicbox/resume.$(OBJEXT) magicbox/command.$(OBJEXT) \
gui/emagicbox.$(OBJEXT) gui/emagicboxgame.$(OBJEXT) gui/emagicboxgamepad.$(OBJEXT) gui/emagicboxpanel.$(OBJEXT) gui/emagicboxframe.$(OBJEXT) gui/emagicboximages.$(OBJEXT) \
dvb/magicboxtkgs.$(OBJEXT) dvb/db.$(OBJEXT): CXXFLAGS += -fexceptions

# Build the subdirs without parallellism
SUBDIRS = python

noinst_LIBRARIES += python/libenigma_python.a

python_libenigma_python_a_SOURCES = \
	python/connections.cpp \
	python/python.cpp \
	python/pythonconfig.cpp \
	python/python_helpers.cpp

pythonincludedir = $(pkgincludedir)/lib/python
pythoninclude_HEADERS = \
	python/connections.h \
	python/python.h \
	python/pythonconfig.h \
	python/python_helpers.h \
	python/swig.h

# Native Magic Box does not generate, compile or install the SWIG module.
# Core ABI helpers remain for C++ service libraries linked against libPython.

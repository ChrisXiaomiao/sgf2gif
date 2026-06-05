#                                               -*- Autoconf -*-
# Process this file with autoconf to produce a configure script.

AC_PREREQ([2.69])
AC_INIT([sgf2gif], [1.0], [])
AC_CONFIG_SRCDIR([main.cc])
AC_CONFIG_HEADERS([config.h])
AC_CONFIG_AUX_DIR([build-aux])
AM_INIT_AUTOMAKE([foreign subdir-objects])

# Checks for programs.
AC_PROG_CXX
AC_PROG_INSTALL

# Checks for libraries.
AC_CHECK_LIB([gif], [EGifOpenFileName], [],
            [AC_MSG_ERROR([libgif-dev is required])])
AC_CHECK_LIB([freetype], [FT_Init_FreeType], [],
            [AC_MSG_ERROR([libfreetype-dev is required])])
AC_CHECK_LIB([m], [sin], [],
            [AC_MSG_ERROR([libm is required])])

# Check for freetype2 include path
CPPFLAGS_save="$CPPFLAGS"
CPPFLAGS="$CPPFLAGS -I/usr/include/freetype2"
AC_CHECK_HEADER([ft2build.h],
                [AC_CHECK_HEADER([freetype/freetype.h],,
                                [AC_MSG_ERROR([freetype/freetype.h not found])])],
                [AC_MSG_ERROR([ft2build.h not found])])
CPPFLAGS="$CPPFLAGS_save"

# Save freetype include path for use in Makefile
freetype_cflags="-I/usr/include/freetype2"
AC_SUBST([freetype_cflags])

# Output files
AC_CONFIG_FILES([Makefile])
AC_OUTPUT

# Automake input for sgf2gif.

# C++ standard
CXXSTD = c++11

# Compiler flags
AM_CXXFLAGS = -Wall -O2 -std=c++11 $(freetype_cflags)
AM_CPPFLAGS = -I$(top_srcdir)

# Binary and sources
bin_PROGRAMS = sgf2gif
sgf2gif_SOURCES = \
    main.cc \
    sgf_parser.cc \
    game_engine.cc \
    board_renderer.cc \
    image_buffer.cc \
    gif_writer.cc \
    color_quantizer.cc \
    simplexnoise1234.cc \
    text_renderer.cc

# Headers (not installed - internal use only)
EXTRA_HEADERS =

# Linker flags
sgf2gif_LDFLAGS = $(freetype_libs)
sgf2gif_LDADD = -lgif -lfreetype -lm

# Additional clean files
CLEANFILES = *~

# Distribute these files in the tarball
EXTRA_DIST = \
    configure.ac \
    Makefile.am \
    autogen.sh \
    README_en.md \
    CLAUDE.md

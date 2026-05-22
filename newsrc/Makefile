# Makefile for sgf2gif — SGF to animated GIF converter (Linux CLI version)
# Requires: giflib, libfreetype, libiconv
#   Debian/Ubuntu: apt install libgif-dev libfreetype-dev libc6-dev

CXX      := g++
CXXFLAGS := -std=c++11 -Wall -O2
LDFLAGS  := -lgif -lfreetype -lm
INC      := -I/usr/include/freetype2

TARGET   := sgf2gif

SRCS := main.cc \
        sgf_parser.cc \
        game_engine.cc \
        image_buffer.cc \
        board_renderer.cc \
        gif_writer.cc \
        color_quantizer.cc \
        simplexnoise1234.cc \
        text_renderer.cc

HDRS := sgf_parser.h \
        game_engine.h \
        image_buffer.h \
        board_renderer.h \
        gif_writer.h \
        color_quantizer.h \
        simplexnoise1234.h \
        text_renderer.h

OBJS := $(SRCS:.cc=.o)

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.cc $(HDRS)
	$(CXX) $(CXXFLAGS) $(INC) -c -o $@ $<

clean:
	rm -f $(OBJS) $(TARGET)

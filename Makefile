CXX ?= g++
CXXFLAGS ?= -Os -Wall -s -fno-exceptions -fno-rtti
# Windows (MinGW): make CXX=x86_64-w64-mingw32-g++ LDLIBS=-lws2_32 OUT=agbot.exe
OUT ?= agbot
$(OUT): agbot.cpp agnet.h
	$(CXX) $(CXXFLAGS) -o $@ agbot.cpp $(LDLIBS)
clean:
	rm -f agbot agbot.exe

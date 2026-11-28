# BikeTrail - Makefile (macOS, Homebrew: glfw glew glm)
#   make        compila
#   make run    compila e corre (a partir desta pasta, por causa dos caminhos relativos)
#   make clean  apaga build/ e o executavel

CXX      := clang++
BREW     := $(shell brew --prefix)
TARGET   := biketrail

# -isystem src/stb: os headers stb sao de terceiros; nao queremos os warnings deles.
# GL_SILENCE_DEPRECATION: a Apple marca o OpenGL como "deprecated"; sem isto ha
# um warning por cada chamada GL.
CXXFLAGS := -std=c++17 -Wall -O2 -MMD -MP \
            -I$(BREW)/include -isystem src/stb -DGL_SILENCE_DEPRECATION
LDFLAGS  := -L$(BREW)/lib -lglfw -lGLEW -framework OpenGL

SRC := $(wildcard src/*.cpp)
OBJ := $(SRC:src/%.cpp=build/%.o)
DEP := $(OBJ:.o=.d)

.PHONY: all run clean heightmap

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CXX) $(OBJ) -o $@ $(LDFLAGS)

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build:
	mkdir -p build

run: $(TARGET)
	./$(TARGET)

# Regenera o heightmap provisorio (precisa do venv: ver NOTAS.md)
heightmap:
	tools/.venv/bin/python tools/gen_heightmap.py assets/heightmaps/provisorio_1025.png

clean:
	rm -rf build $(TARGET)

-include $(DEP)

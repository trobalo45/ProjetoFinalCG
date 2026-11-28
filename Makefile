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

.PHONY: all run clean heightmap trail screenshots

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

# Escolhe os pontos de controlo do trilho a partir do heightmap (ver tools/gen_trail.py)
trail:
	tools/.venv/bin/python tools/gen_trail.py assets/heightmaps/provisorio_1025.png -o assets/trails/default.txt

# Screenshots para o relatorio (docs/). Trilho desenhado com a mascara (modo por omissao).
#   fase3_*: camara do trilho; 3572 m = meio, 3670 m = antes da curva mais apertada (89 graus em 60 m)
screenshots: $(TARGET)
	./$(TARGET) --screenshot docs/fase1_terreno.png
	./$(TARGET) --screenshot-top docs/fase2_aereo.png --debug
	./$(TARGET) --screenshot-ground docs/fase2_chao.png
	./$(TARGET) --screenshot-ground docs/fase2_chao_fita.png --mode ribbon
	./$(TARGET) --screenshot-ground docs/fase2_chao_ambas.png --mode both
	./$(TARGET) --follow 0 --screenshot docs/fase3_inicio.png
	./$(TARGET) --follow 3572 --screenshot docs/fase3_meio.png
	./$(TARGET) --follow 3670 --screenshot docs/fase3_curva.png

clean:
	rm -rf build $(TARGET)

-include $(DEP)

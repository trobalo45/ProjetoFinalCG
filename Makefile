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

# Screenshots para o relatorio (docs/), em JPG (qualidade 90). Trilho desenhado com a mascara.
#   fase3_*: camara do trilho; 3572 m = meio, 3670 m = antes da curva mais apertada (89 graus em 60 m)
#   fase4_*: com/sem skybox (trilho e camara livre); debug com as bordas do trilho (ciclista a +0.6 m)
#   Nota: regenerar as fases 1-3 agora inclui a skybox (os JPG em docs/ sao os originais de cada fase).
screenshots: $(TARGET)
	./$(TARGET) --screenshot docs/fase1_terreno.jpg
	./$(TARGET) --screenshot-top docs/fase2_aereo.jpg --debug
	./$(TARGET) --screenshot-ground docs/fase2_chao.jpg
	./$(TARGET) --screenshot-ground docs/fase2_chao_fita.jpg --mode ribbon
	./$(TARGET) --screenshot-ground docs/fase2_chao_ambas.jpg --mode both
	./$(TARGET) --follow 0 --screenshot docs/fase3_inicio.jpg
	./$(TARGET) --follow 3572 --screenshot docs/fase3_meio.jpg
	./$(TARGET) --follow 3670 --screenshot docs/fase3_curva.jpg
	./$(TARGET) --follow 3572 --screenshot docs/fase4_skybox.jpg
	./$(TARGET) --follow 3572 --no-sky --screenshot docs/fase4_sem_skybox.jpg
	./$(TARGET) --screenshot docs/fase4_skybox_livre.jpg
	./$(TARGET) --screenshot docs/fase4_sem_skybox_livre.jpg --no-sky
	./$(TARGET) --follow 3640 --lateral 0.6 --debug --screenshot docs/fase4_debug_bordas.jpg

clean:
	rm -rf build $(TARGET)

-include $(DEP)

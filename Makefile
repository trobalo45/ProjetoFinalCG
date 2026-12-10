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

.PHONY: all run clean heightmap trail bike real-terrain real-trail landmarks trees tree-models compare-splines screenshots readme-keys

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

# Trilho provisorio (ver tools/gen_trail.py). O de sempre (Fases 2-8, Catmull-Rom) e
# default_catmull.txt; desde a Fase 9 default.txt = esse + pontos medios onde a
# spline natural passava de 20% ou se afastava > 50 m do troco reto (--refine).
# Procura nova de raiz: gen_trail.py assets/heightmaps/provisorio_1025.png -o f.txt
trail:
	tools/.venv/bin/python tools/gen_trail.py assets/heightmaps/provisorio_1025.png --refine assets/trails/default_catmull.txt -o assets/trails/default.txt

# Pontos de referencia reais (Fase 9): OpenStreetMap (Overpass) -> assets/real/landmarks.json
landmarks:
	tools/.venv/bin/python tools/osm_landmarks.py --out assets/real/landmarks.json

# Modelos das arvores (Fase 10): OBJ do Kenney (CC0) -> assets/trees/*.mesh
tree-models:
	tools/.venv/bin/python tools/prepare_trees.py

# Arvores reais (Fase 10): CHM = MDS - MDT (assets/real/mds e mdt, fora do git),
# sem edificios do OSM, topos das arvores -> assets/real/trees.bin + canopy.png.
trees:
	tools/.venv/bin/python tools/canopy.py --debug-image docs/fase10_chm_arvores.jpg --zoom 208 -348

# Tabela de teclas do README a partir de src/Input.cpp (so Python da biblioteca padrao)
readme-keys:
	python3 tools/keys_table.py README.md

# Catmull-Rom vs spline natural no trilho real (numeros do NOTAS.md, Fase 9)
compare-splines:
	tools/.venv/bin/python tools/compare_splines.py

# Terreno real (Fase 8): MDT da DGT (assets/real/mdt) -> PNG 16 bits + JSON, a 4 m/px.
real-terrain:
	tools/.venv/bin/python tools/dem_to_heightmap.py --res 4 --gpx assets/real/covilha-agua-alta.gpx --out assets/heightmaps/real

# Trilho real (Fase 8): GPX -> pontos de controlo (assets/trails/real.txt) + tracado limpo (debug).
# Desde a Fase 9 os pontos sao escolhidos para a spline natural; os da Catmull-Rom
# (Fase 8) ficam em real_catmull.txt (--spline catmull no gpx_to_trail.py).
real-trail:
	tools/.venv/bin/python tools/gpx_to_trail.py assets/real/covilha-agua-alta.gpx --terrain assets/heightmaps/real --out assets/trails/real --debug-image docs/fase9_gpx_limpeza.jpg

# Separa o modelo da bicicleta em pecas (.obj + bike_rig.txt + texturas) e faz o
# render de verificacao (docs/fase5_pecas_*.jpg). Precisa do Blender (brew install --cask blender).
bike:
	tools/.venv/bin/python tools/prepare_bike.py assets/bike/mtb-mongoose-tyax.zip assets/bike docs

# Screenshots para o relatorio (docs/), em JPG (qualidade 90). Trilho desenhado com a mascara.
#   fase3_*: camara do trilho; 3572 m = meio, 3670 m = antes da curva mais apertada (89 graus em 60 m)
#   fase4_*: com/sem skybox (trilho e camara livre); debug com as bordas do trilho (ciclista a +0.6 m)
#   fase5_*: bicicleta em 1a pessoa (meio do trilho) e em 3a pessoa na curva mais apertada (21 m), a 30 km/h
#   As fases 1-4 levam --no-bike (eram sem bicicleta) e as 1-5 --no-hud (o HUD e da fase 7). Nota: regenerar as fases 1-3 inclui a skybox
#   (os JPG em docs/ sao os originais de cada fase).
screenshots: $(TARGET)
	./$(TARGET) --screenshot docs/fase1_terreno.jpg --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot-top docs/fase2_aereo.jpg --debug --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot-ground docs/fase2_chao.jpg --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot-ground docs/fase2_chao_fita.jpg --mode ribbon --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot-ground docs/fase2_chao_ambas.jpg --mode both --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --follow 0 --screenshot docs/fase3_inicio.jpg --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --follow 3572 --screenshot docs/fase3_meio.jpg --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --follow 3670 --screenshot docs/fase3_curva.jpg --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --follow 3572 --screenshot docs/fase4_skybox.jpg --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --follow 3572 --no-sky --screenshot docs/fase4_sem_skybox.jpg --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot docs/fase4_skybox_livre.jpg --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot docs/fase4_sem_skybox_livre.jpg --no-sky --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --follow 3640 --lateral 0.6 --debug --screenshot docs/fase4_debug_bordas.jpg --no-bike --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --follow 3572 --speed 20 --screenshot docs/fase5_primeira_pessoa.jpg --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --follow 3720 --speed 30 --view third --screenshot docs/fase5_terceira_pessoa_curva.jpg --no-hud --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot-menu docs/fase6_menu.jpg --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot-transition docs/fase6_transicao.jpg --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot-pause docs/fase6_pausa.jpg --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot-hud docs/fase7_hud_primeira_pessoa.jpg --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot-hud docs/fase7_hud_terceira_pessoa.jpg --follow 3720 --speed 30 --view third --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot-end docs/fase7_fim_do_trilho.jpg --terrain provisorio --spline catmull --trail assets/trails/default_catmull.txt
	./$(TARGET) --screenshot-menu docs/fase8_menu.jpg --spline catmull --trail assets/trails/real_catmull.txt --no-forest
	./$(TARGET) --follow 2000 --speed 20 --screenshot docs/fase8_primeira_pessoa.jpg --no-hud --spline catmull --trail assets/trails/real_catmull.txt --no-forest
	./$(TARGET) --follow 7300 --speed 30 --view third --screenshot docs/fase8_terceira_pessoa.jpg --no-hud --spline catmull --trail assets/trails/real_catmull.txt --no-forest
	./$(TARGET) --screenshot-top docs/fase8_aereo_debug.jpg --debug --no-bike --no-hud --spline catmull --trail assets/trails/real_catmull.txt --no-forest
	./$(TARGET) --screenshot-top docs/fase8_debug_spline_gpx.jpg --follow 5223 --top-size 80 --debug --no-bike --no-hud --spline catmull --trail assets/trails/real_catmull.txt --no-forest
	./$(TARGET) --screenshot-hud docs/fase8_hud.jpg --follow 2000 --speed 20 --spline catmull --trail assets/trails/real_catmull.txt --no-forest
	./$(TARGET) --screenshot-hud docs/fase8_hud_terceira_pessoa.jpg --follow 7300 --speed 30 --view third --spline catmull --trail assets/trails/real_catmull.txt --no-forest
	./$(TARGET) --screenshot-pause docs/fase8_pausa.jpg --spline catmull --trail assets/trails/real_catmull.txt --no-forest
	./$(TARGET) --screenshot-end docs/fase8_fim_do_trilho.jpg --spline catmull --trail assets/trails/real_catmull.txt --no-forest
	./$(TARGET) --screenshot-top docs/fase9_debug_natural_catmull_gpx.jpg --follow 8384 --top-size 50 --debug --no-bike --no-hud --no-forest
	./$(TARGET) --screenshot-menu docs/fase9_menu.jpg --no-forest
	./$(TARGET) --screenshot-pause docs/fase9_pausa_pontos.jpg --no-forest
	./$(TARGET) --follow 4615 --speed 20 --screenshot docs/fase10_primeira_pessoa_pinhal.jpg --no-hud
	./$(TARGET) --follow 2298 --speed 20 --view third --screenshot docs/fase10_terceira_pessoa_pinhal.jpg --no-hud
	./$(TARGET) --follow 600 --screenshot-aerial docs/fase10_aereo_floresta.jpg --no-hud
	./$(TARGET) --screenshot-hud docs/fase10_minimapa_floresta.jpg --follow 600 --speed 20
	./$(TARGET) --screenshot-pause docs/fase10_pausa_floresta.jpg
	./$(TARGET) --screenshot-menu docs/fase10_menu.jpg

clean:
	rm -rf build $(TARGET)

-include $(DEP)

# BikeTrail

Projeto final de **Computação Gráfica (14350)**, Universidade da Beira Interior.

O BikeTrail é uma aplicação em **OpenGL 4.1** (C++17, GLFW, GLEW, GLM) que simula um passeio de bicicleta de montanha. O terreno e o trilho são **reais**: o relevo da Covilhã e da Serra da Estrela vem do MDT LiDAR de 2 m da DGT, e o trilho "Covilhã – Água Alta" (9,4 km) vem de um GPX do Wikiloc. A câmara segue o trilho numa spline cúbica natural, o código do professor. Pode ir em 1.ª ou 3.ª pessoa, com uma bicicleta 3D animada, em modo automático ou manual. A app também tem um pinhal de 282 mil árvores gerado a partir dos dados LiDAR, um HUD com minimapa e bússola, e menus.

**Autores:** Tomé Pedro (53702) e 54584, turno PL2. Computação Gráfica (14350), UBI.

| 1.ª pessoa no pinhal | Vista aérea | Menu inicial |
|---|---|---|
| ![1.ª pessoa no pinhal](docs/fase10_primeira_pessoa_pinhal.jpg) | ![Vista aérea do trilho e da floresta](docs/fase10_aereo_floresta.jpg) | ![Menu inicial](docs/fase10_menu.jpg) |

O que é obrigatório e o que é extra, com a tecla para demonstrar cada coisa, está em [`FUNCIONALIDADES.txt`](FUNCIONALIDADES.txt).

---

## Requisitos e compilação (macOS)

- macOS com as Command Line Tools do Xcode (`xcode-select --install`), para ter o `clang++` e o `make`.
- [Homebrew](https://brew.sh) e as bibliotecas:
  ```sh
  brew install glfw glew glm
  ```
- Compilar e correr (a partir da pasta `BikeTrail/`, por causa dos caminhos relativos):
  ```sh
  make        # compila (-Wall, sem warnings)
  make run    # compila e abre o menu inicial ("Iniciar trilho" ou Enter)
  make clean  # apaga build/ e o executável
  ```

A app usa um contexto **OpenGL 4.1 core**, o máximo que o macOS suporta, e cumpre o "OpenGL 3.3+" do enunciado. Todos os dados necessários para correr estão no repositório: heightmaps, trilhos, árvores, texturas e modelos.

## Regenerar os dados (opcional)

Os ficheiros em `assets/` já estão gerados. Para os voltar a gerar, são precisas as ferramentas Python de `tools/`:

```sh
python3 -m venv tools/.venv
tools/.venv/bin/pip install -r tools/requirements.txt   # numpy, pillow, scipy, rasterio, gpxpy, pyproj
```

| Comando | O que faz | Precisa de |
|---|---|---|
| `make heightmap` | heightmap provisório (gerado, fBm) | — |
| `make trail` | trilho provisório (pontos de controlo) | — |
| `make real-terrain` | MDT da DGT → `assets/heightmaps/real.png` (16 bits) + `real.json` | folhas `MDT-2m-*.tif` em `assets/real/mdt/` e o GPX |
| `make real-trail` | GPX → `assets/trails/real.txt` (pontos de controlo) + `real_gpx.txt` | `assets/real/covilha-agua-alta.gpx` |
| `make trees` | MDS − MDT → `assets/real/trees.bin` + `canopy.png` | folhas `MDS-2m-*.tif` em `assets/real/mds/` e as do MDT (precisa de internet para os edifícios do OSM) |
| `make tree-models` | OBJ do Kenney → `assets/trees/*.mesh` | — |
| `make landmarks` | pontos de referência do OpenStreetMap → `assets/real/landmarks.json` | internet |
| `make bike` | separa o modelo da bicicleta em peças | Blender e o zip original do Sketchfab |
| `make screenshots` | regenera as imagens de `docs/` | — |

As folhas GeoTIFF da DGT e o GPX **não estão no repositório**:
- As folhas do MDT e do MDS 2 m (LiDAR 2024, EPSG:3763) descarregam-se, gratuitamente e com registo, do Centro de Dados da DGT (https://cdd.dgterritorio.gov.pt/dgt-fe).
- O GPX está na página do trilho no Wikiloc (ver os créditos) e guarda-se como `assets/real/covilha-agua-alta.gpx`.

## Controlos

Tabela gerada a partir da tabela única do módulo Input (`src/Input.cpp`) por `make readme-keys` (`tools/keys_table.py`). A mesma tabela alimenta a ajuda da tecla **H** e o painel do menu inicial.

<!-- teclas:inicio -->
| Tecla | Ação | Grupo |
|---|---|---|
| `Tab` | câmara: trilho / livre | Câmara |
| `V` | trilho: 1.ª pessoa / 3.ª pessoa | Câmara |
| `P` | piloto automático: auto / manual | Trilho |
| `+` | auto: mais 2 km/h | Trilho |
| `-` | auto: menos 2 km/h | Trilho |
| `W / ↑` | manual: acelerar · livre: frente | Trilho |
| `S / ↓` | manual: travar e marcha-atrás · livre: trás | Trilho |
| `A / ←` | manual: desviar para a esquerda · livre: esquerda | Trilho |
| `D / →` | manual: desviar para a direita · livre: direita | Trilho |
| `Espaço` | parar / continuar a simulação | Trilho |
| `Backspace` | voltar ao início do trilho | Trilho |
| `L` | loop: no fim volta ao início (senão para) | Trilho |
| `I` | mostrar / esconder o HUD | HUD |
| `O` | minimapa: rumo para cima / norte para cima | HUD |
| `E` | livre: subir | Câmara livre |
| `Q` | livre: descer | Câmara livre |
| `Shift` | livre: mais rápido | Câmara livre |
| `F` | wireframe on/off | Geral |
| `R` | recarregar shaders | Geral |
| `T` | debug do trilho (pontos de controlo, curvas, bordas) | Geral |
| `H` | mostrar esta ajuda na consola | Geral |
| `Esc` | menu de pausa / voltar ao jogo | Geral |
| `Enter` | menu: confirmar (Iniciar trilho) | Geral |
| `M` | trilho: máscara / fita / ambas | Extras |
| `G` | escavar o trilho no terreno | Extras |
| `K` | skybox on/off (off = fundo liso) | Extras |
| `B` | camera bobbing on/off (câmara do trilho) | Extras |
| `N` | mostrar / esconder a bicicleta | Extras |
| `J` | mostrar / esconder as árvores | Extras |
| `U` | bicicleta: livery UBI / cores originais | Extras |
| Rato | olhar à volta (na câmara do trilho volta ao centro sozinho; na 3.ª pessoa roda à volta da bicicleta) | Câmara |
<!-- teclas:fim -->

As teclas de jogo só funcionam durante o passeio; as de visualização funcionam sempre. No menu e na pausa o rato fica livre para clicar nos botões.

## Opções da linha de comandos

`./biketrail [heightmap.png] [opções]`. Sem opções abre o menu inicial; as opções de screenshot e `--follow` vão diretamente para o jogo.

| Opção | Efeito |
|---|---|
| `--terrain real\|provisorio` | terreno + trilho reais da Covilhã (por omissão) ou os gerados |
| `--spline natural\|catmull` | curva do trilho: spline natural do professor (por omissão) ou Catmull-Rom |
| `--trail f.txt` | outro ficheiro de pontos de controlo |
| `--follow m` | câmara do trilho parada a *m* metros do início |
| `--speed kmh` | velocidade do ciclista |
| `--view first\|third` | 1.ª ou 3.ª pessoa (como V) |
| `--mode mask\|ribbon\|both` | técnica de desenho do trilho (como M) |
| `--debug` | pontos de controlo e curvas (como T) |
| `--carve` | trilho escavado no terreno (como G) |
| `--lateral m` | desvio lateral do ciclista (+ = direita) |
| `--no-sky` / `--no-bike` / `--no-livery` / `--no-hud` / `--no-trees` | como K / N / U / I / J |
| `--no-forest` | sem árvores nem chão do pinhal |
| `--north-up` | minimapa com o norte para cima (como O) |
| `--minimap-hz x` | atualizações do minimapa por segundo (0 = todos os frames) |
| `--tree-lod m` / `--tree-dist m` | distância modelo → impostor / distância máxima das árvores |
| `--size LxA` | tamanho da janela em pontos (por omissão 1280x800) |
| `--bench` | mede os FPS em várias configurações (sem vsync) e sai |
| `--screenshot f` | grava a imagem (vista inicial ou do `--follow`) e sai |
| `--screenshot-top f` / `--top-size m` | vista de cima do trilho (com `--follow`: zoom de *m* metros) |
| `--screenshot-ground f` | vista ao nível do chão junto ao trilho |
| `--screenshot-aerial f` | vista aérea oblíqua atrás do ponto `--follow` |
| `--screenshot-menu f` / `--screenshot-pause f` / `--screenshot-hud f` / `--screenshot-end f` | menu inicial / pausa / jogo com HUD / fim do trilho |
| `--screenshot-transition f` / `--transition-at x` | transição menu → jogo, na fração *x* (por omissão 0,5) |
| `heightmap.png` | outro heightmap (PNG de 8 ou 16 bits; lê a escala de `heightmap.json`, se existir) |

## Estrutura do código

O enunciado pede quatro subsistemas; os módulos dividem-se assim:

- **Camera System**: `Camera` (câmara do trilho com `glm::lookAt`, 3.ª pessoa, livre, vista de cima e de apresentação) e `CameraTransition` (voo do menu para o jogo, com uma Bézier cúbica e slerp de quaterniões).
- **Terrain Engine**: `Terrain` (heightmap → malha, normais, altura em qualquer ponto, desenho de uma região para o minimapa) e os shaders `terrain.vert/frag` (texturas, Phong, nevoeiro, máscara do trilho, chão do pinhal).
- **Trail Renderer**:
  - `Spline` (interface comum, com a tabela de comprimento de arco);
  - `NaturalCubicSpline` (a spline do professor) e `CatmullRomSpline` (as duas curvas);
  - `Trail` (pontos de controlo, trilho assente no terreno, fita, escavar);
  - `TrailMask` (marca os triângulos do trilho no terreno).
- **Input Handling**: `Input` (tabela única tecla → ação, rato, ajuda) e `Ride` (o ciclista: distância percorrida, velocidade, modos automático e manual, desvio lateral e colisões).
- **Cena e extras**:
  - `Bike` e `ObjMesh` (bicicleta 3D com hierarquia de transformações);
  - `Skybox` (cubemap);
  - `Forest` (árvores com instancing, LOD e impostores);
  - `Landmarks`, `Geo` e `Json` (pontos de referência do OSM e coordenadas geográficas).
- **Interface**:
  - `GameState` (máquina de estados MENU → TRANSIÇÃO → JOGO ⇄ PAUSA, FIM);
  - `Menus`, `Hud`, `Minimap` (render-to-texture) e `TrailMap`;
  - `UI` e `Font` (texto com stb_truetype e painéis 2D).
- **Base (Cookbook)**: `Shader`, `Texture`, `TriangleMesh`, `Drawable`, `GLCommon` e as bibliotecas stb.
- **Programa**: `main.cpp` (janela, ciclo principal, opções). Os shaders estão em `shaders/`, os dados em `assets/` e as ferramentas de preparação dos dados (Python) em `tools/`.

**Obrigatório vs extra (resumo):**
- **Obrigatório** (secções 2 e 3 do enunciado): os 4 subsistemas, a câmara P(t) + up·h com `lookAt`, o terreno a partir de um heightmap com texturas, e o trilho numa curva de interpolação com tangente, desenhado nos triângulos do terreno.
- **Extras sugeridos** (secção 4): skybox, camera bobbing e colisões, os três feitos.
- **Extras nossos**: os dados reais (terreno, trilho, floresta LiDAR, OSM), a bicicleta 3D, a 3.ª pessoa, o HUD, os menus e o resto. A lista completa, ordenada e com a forma de demonstrar cada um, está em [`FUNCIONALIDADES.txt`](FUNCIONALIDADES.txt).

## Créditos e licenças

Cada pasta de `assets/` com material de terceiros tem um `CREDITOS.txt` com os pormenores e as alterações feitas.

| Material | Autor / fonte | Licença | Onde |
|---|---|---|---|
| MDT e MDS LiDAR 2 m (terreno e altura da vegetação) | **Direção-Geral do Território (DGT)**, Centro de Dados, https://cdd.dgterritorio.gov.pt | **CC BY 4.0** (dados abertos LiDAR de Portugal continental) | `assets/heightmaps/real.*`, `assets/real/trees.bin`, `canopy.png` (derivados) |
| Trilho "Covilhã – Água Alta" (GPX) | **Francisco Bizarro**, Wikiloc, https://pt.wikiloc.com/trilhas-mountain-bike/covilha-agua-alta-69653331 | traçado público do autor; o GPX original não é redistribuído, só os pontos derivados | `assets/trails/real*.txt` (derivados) |
| Pontos de referência e pegadas dos edifícios | **© OpenStreetMap contributors** | **ODbL 1.0** | `assets/real/landmarks.json`, `trees.bin` |
| Bicicleta "MTB Mongoose Tyax" | **Saushkin**, Sketchfab, https://sketchfab.com/3d-models/mtb-mongoose-tyax-d5c7ab157aa84eb08e2deaee6165e764 | **CC BY 4.0** | `assets/bike/` |
| Skybox (HDRI "Drakensberg Solitary Mountain") | **Poly Haven** (Dimitrios Savva, Jarod Guest) | CC0 | `assets/skybox/` |
| Texturas Grass004, Ground054, Ground037, Rock051, Ground077 | **ambientCG** | CC0 | `assets/textures/` |
| Modelos das árvores (Nature Kit) | **Kenney**, https://www.kenney.nl | CC0 | `assets/trees/` |
| Código base (Shader, Texture, TriangleMesh, ObjMesh, Skybox, instancing) | **OpenGL 4 Shading Language Cookbook**, 3.ª ed., David Wolff (Packt) | **MIT** (`src/LICENSE_COOKBOOK.txt`) | `src/` (indicado no topo de cada ficheiro) |
| Spline cúbica natural (`interpolationspline3D`) | **Prof. Abel Gomes**, Computação Gráfica, UBI | material da cadeira | `src/NaturalCubicSpline.*` |
| stb_image, stb_image_write, stb_truetype | Sean Barrett | domínio público / MIT | `src/stb/` |
| Fonte Inter | The Inter Project Authors, https://github.com/rsms/inter | **SIL OFL 1.1** | `assets/fonts/`, `tools/livery_bike/` |
| Logótipo da UBI (pintura da bicicleta) | **Universidade da Beira Interior** | sem licença aberta: usado só neste trabalho académico da UBI | `tools/livery_bike/ubi_logo.png`, `assets/bike/bike_base_color_ubi.png` |

Atribuições exigidas pelas licenças CC BY e ODbL (as da DGT e do OSM aparecem também no mapa da pausa):
- "Modelo Digital do Terreno / de Superfície LiDAR 2 m — Direção-Geral do Território (2024)";
- "MTB Mongoose Tyax" by Saushkin, CC BY 4.0;
- © OpenStreetMap contributors (ODbL).

Quem reutilizar o projeto deve trocar a pintura UBI da bicicleta pela original (`bike_base_color_original.jpg`, tecla U).

O código próprio do projeto foi escrito para a cadeira de Computação Gráfica da UBI.

# BikeTrail — Notas técnicas

Projeto final de Computação Gráfica (14350, UBI): visualização/simulação de um trilho de BTT sobre um terreno realista.

## Fase 1: setup + terreno

### Ambiente
- macOS, C++17, GLFW + GLEW + GLM (Homebrew), `Makefile` (`make`, `make run`, `make clean`, `make heightmap`).
- **OpenGL 4.1 core profile** (o máximo no macOS): `GLFW_CONTEXT_VERSION 4.1`, `GLFW_OPENGL_CORE_PROFILE` e `GLFW_OPENGL_FORWARD_COMPAT = GL_TRUE` (obrigatório no Mac para obter um contexto core). Shaders com `#version 410 core`.
- Consequências do 4.1:
  - não há compute shaders, `glTexStorage2D` (4.2) nem `glGetProgramResource*` (4.3);
  - `glewExperimental = GL_TRUE` antes de `glewInit()` (sem isto o GLEW não carrega as funções num contexto core). O `glewInit` deixa um `GL_INVALID_ENUM` inofensivo, que é limpo com `glGetError()`.
- **Retina**: a janela tem 1280x800 "pontos", mas o framebuffer tem 2560x1600 píxeis. O viewport e o aspect ratio usam sempre `glfwGetFramebufferSize` (e o callback `glfwSetFramebufferSizeCallback`). Se usássemos o tamanho da janela, só se desenharia 1/4 do ecrã.
- `-DGL_SILENCE_DEPRECATION`: a Apple marca o OpenGL como obsoleto; sem esta flag aparece um warning por cada chamada GL. Compila sem warnings com `-Wall`.

### Estrutura
| Ficheiro | Responsabilidade |
|---|---|
| `src/main.cpp` | janela, contexto, ciclo principal, uniforms, FPS no título |
| `src/Camera.{h,cpp}` | câmara livre (yaw/pitch → `lookAt`), WASD + rato, Shift = ×6 |
| `src/Input.{h,cpp}` | callbacks GLFW: só registam o estado; a lógica vive no ciclo principal |
| `src/Terrain.{h,cpp}` | heightmap → malha indexada; `heightAt`, `normalAt` |
| `src/Trail.{h,cpp}` | só a interface (fase 2) |
| `src/Shader.*`, `Texture.*`, `TriangleMesh.*`, `Drawable.h`, `GLCommon.h` | adaptados do Cookbook |
| `shaders/terrain.{vert,frag}` | MVP + Phong com sol direcional + textura repetida |
| `tools/gen_heightmap.py` | gera o heightmap provisório |

### Ficheiros vindos do Cookbook
Base: `ingredients/` do repositório *OpenGL 4 Shading Language Cookbook, 3rd Ed.* (Packt, licença MIT), clonado em `third_party_ref/` (fora do build, no `.gitignore`). Cada ficheiro adaptado mantém o aviso de licença no topo; o texto completo está em `src/LICENSE_COOKBOOK.txt`.

| Original | Adaptado | Alterações |
|---|---|---|
| `cookbookogl.h` | `GLCommon.h` | GLEW em vez de glad |
| `glslprogram.{h,cpp}` | `Shader.{h,cpp}` (classe `GLSLProgram`) | GLEW; removidos os ramos GL ≥ 4.3 e o tipo COMPUTE; removidas funções de debug não usadas; mensagens em português |
| `texture.{h,cpp}` + `stbimpl.cpp` | `Texture.{h,cpp}` | `glTexImage2D` em vez de `glTexStorage2D` (4.2); mipmaps, `GL_REPEAT`, anisotropia; novo `loadGray` (8/16 bits); `saveScreenshot` |
| `trianglemesh.{h,cpp}`, `drawable.h` | `TriangleMesh.{h,cpp}`, `Drawable.h` | GLEW; membros inicializados; classe não copiável |
| `stb/stb_image.h`, `stb/stb_image_write.h` | `src/stb/` | sem alterações (domínio público) |

`skybox` e `objmesh` ainda não foram copiados: só entram quando forem precisos.

### Heightmap
- **Formato**: PNG em tons de cinzento, **16 bits** (65 536 níveis), 1025x1025 (= 2¹⁰+1 → 1024x1024 quadrados). Branco = pico, preto = vale.
- Porquê 16 bits: com 8 bits e 1000 m de desnível, cada nível corresponde a ~3,9 m, o que dá "degraus" visíveis na iluminação. Com 16 bits fica em ~1,5 cm.
- O loader (`Texture::loadGray`) usa `stbi_is_16_bit` e escolhe `stbi_load_16` ou `stbi_load`, por isso aceita PNG de 8 e de 16 bits. Os valores são normalizados para [0,1].
- **Versão provisória** (`tools/gen_heightmap.py`): ruído de Perlin em fBm (8 oitavas, lacunaridade 2, ganho 0,5) mais uma componente *ridged* (`(1-|n|)²`) para as cumeadas, que pesa mais onde o terreno já é alto. No fim aplica-se a curva `h^1.6`, que alarga o fundo dos vales e acentua os picos (relevo de tipo glaciar, como na Serra da Estrela). Só depende de `numpy`; o PNG de 16 bits é escrito à mão com `zlib`.
  - `python3 -m venv tools/.venv && tools/.venv/bin/pip install -r tools/requirements.txt`
  - `make heightmap` (ou `tools/.venv/bin/python tools/gen_heightmap.py saida.png --seed 42`)
- **Depois**: trocar pelo MDT da DGT (GeoTIFF → PNG de 16 bits). Basta mudar o caminho (é o 1.º argumento da linha de comandos) e ajustar `TerrainConfig`.

### Escala e coordenadas
- `TerrainConfig { metersPerPixel = 10, maxHeight = 1000 }` → terreno de 10,24 x 10,24 km com 0–1000 m de desnível.
- Coordenadas do mundo em **metros**, com Y para cima. O terreno fica centrado na origem em XZ. O píxel (col, lin) corresponde a `x = minX + col·mpp`, `z = minZ + lin·mpp`, e a linha 0 da imagem (norte) fica em z mínimo. A altura é `y = valor_normalizado · maxHeight`.
- Câmara: near = 1 m, far = 40 km (vê o mapa inteiro). Velocidade de 150 m/s (×6 com Shift).

### Malha
- Um vértice por píxel: 1 050 625 vértices e 2 097 152 triângulos.
- Atributos em VBOs separados (layout do Cookbook): 0 = posição, 1 = normal, 2 = UV.
- **Index buffer** (`GL_UNSIGNED_INT`): cada quadrado gera 2 triângulos `(i0,i2,i1)` e `(i1,i2,i3)`, em ordem anti-horária vista de +Y. Por isso o back-face culling está ativo. Com índices, cada vértice é partilhado por até 6 triângulos em vez de ser duplicado.
- **UVs** em [0,1] sobre o terreno inteiro. O *tiling* da relva faz-se no fragment shader (`vUV * uTiling`, com um azulejo a cobrir 25 m). Assim os mesmos UVs servem mais tarde para mapas globais (ortofoto, máscaras).

### Normais (`Terrain::computeNormals`, no CPU)
Para uma superfície `y = h(x,z)`, a normal é `n = normalize(-∂h/∂x, 1, -∂h/∂z)`. As derivadas calculam-se por **diferenças centrais** na grelha:

```
∂h/∂x ≈ (h[c+1][r] − h[c−1][r]) / (2·mpp)
∂h/∂z ≈ (h[c][r+1] − h[c][r−1]) / (2·mpp)
```

Nos bordos só há um vizinho, por isso usa-se a diferença para a frente/trás (a dividir por `1·mpp`). A função está isolada para poder passar para um compute shader numa máquina com GL ≥ 4.3. As normais ficam também guardadas no CPU, porque o `normalAt` precisa delas.

### Consultas ao terreno (para o trilho e a câmara)
- `heightAt(x,z)`: interpolação **bilinear** dos 4 píxeis vizinhos (fora do terreno faz clamp ao bordo). Já é usada para impedir que a câmara entre no chão.
- `normalAt(x,z)`: interpolação bilinear das normais dos vértices, renormalizada no fim.
- Nota: a GPU interpola linearmente dentro de cada triângulo e a bilinear é ligeiramente diferente, por isso pode haver diferenças de centímetros. Chega para pousar o trilho e a câmara.

### Shaders
- `terrain.vert`: `gl_Position = P·V·M·pos`. Passa a posição e a normal em espaço do **mundo** (a normal com `uNormalMatrix = transpose(inverse(M))`).
- `terrain.frag`: **Phong** por fragmento com uma luz direcional (sol a ~35° de elevação, vindo de sudoeste, para dar sombras de relevo longas):
  `cor = albedo·(ambiente + sol·max(N·L,0)) + sol·0,05·max(R·V,0)^16`
  O especular é fraco porque relva e terra são materiais baços. Há também um nevoeiro exponencial² com a cor do céu, que dá noção de distância e esconde o fim do terreno.
- Textura: **ambientCG "Grass004" (CC0)**, só o mapa de cor (1K). Usa mipmaps e filtro trilinear + anisotrópico, para evitar o moiré de uma textura repetida ~400 vezes.

### Teclas
WASD mover · rato olhar · Shift mais rápido · Espaço/C subir/descer · **F** wireframe · **R** recarregar shaders (se a compilação falhar, mantém-se o programa anterior e o erro aparece na consola) · **Esc** sair.

### Extras de desenvolvimento
- `./biketrail --screenshot out.png`: desenha 10 frames, grava a imagem (`glReadPixels` + `stb_image_write`) e sai. Serve para o relatório.
- MSAA 4x (`GLFW_SAMPLES`).

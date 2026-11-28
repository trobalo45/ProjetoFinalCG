# BikeTrail — Notas técnicas

Projeto final de Computação Gráfica (14350, UBI): visualização/simulação de um trilho de BTT sobre um terreno realista.

## Fase 1: setup + terreno

### Ambiente
- macOS, C++17, GLFW + GLEW + GLM (Homebrew), `Makefile` (`make`, `make run`, `make clean`, `make heightmap`, `make trail`, `make screenshots`).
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
| `src/Trail.{h,cpp}` | trilho: leitura, spline, reamostragem assente, fita, estatísticas, debug, escavar (Fase 2) |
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
- **Versão provisória** (`tools/gen_heightmap.py`): ruído de Perlin em fBm (lacunaridade 2) mais uma componente *ridged* (`(1-|n|)²`) para as cumeadas, que pesa mais onde o terreno já é alto. No fim aplica-se a curva `h^p`, que alarga o fundo dos vales e acentua os picos (relevo de tipo glaciar, como na Serra da Estrela). Só depende de `numpy`; o PNG de 16 bits é escrito à mão com `zlib`.
  - Parâmetros atuais (alterados na Fase 2, ver abaixo): seed 7, 6 oitavas, ganho 0,38, `p = 2,0`. Na Fase 1 eram seed 1350, 8 oitavas, ganho 0,5, `p = 1,6`.
  - `python3 -m venv tools/.venv && tools/.venv/bin/pip install -r tools/requirements.txt` (numpy + Pillow; o Pillow é usado pelo `gen_trail.py` para ler o PNG)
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

---

## Fase 2: o trilho

### Visão geral

```
assets/trails/default.txt  ──►  pontos de controlo (x, heightAt(x,z), z)
                                   │
                                   ▼
                     Spline P(t), t ∈ [0,1]  (interface; CatmullRomSpline)
                                   │  tabela t ↔ s (comprimento de arco)
                                   ▼
              amostras a cada ~1 m de arco: t = tFromDistance(s)
                                   │  y = heightAt(x, z)   ← "colar ao relevo"
                                   ▼
        ┌──────────────┬───────────────┬───────────────┬──────────────┐
        fita (ribbon)   máscara R8      estatísticas    debug (T)
        TriangleMesh    TrailMask       D+/D-/declive   GL_POINTS/LINES
```

| Ficheiro | Responsabilidade |
|---|---|
| `src/Spline.{h,cpp}` | interface `Spline` (P, T, length, tFromDistance), tabela de arco, fábrica `makeSpline` |
| `src/CatmullRomSpline.{h,cpp}` | Catmull-Rom centrípeta (implementação atual) |
| `src/Trail.{h,cpp}` | trilho completo (ver acima) + `pointAt(s)`/`tangentAt(s)` para a câmara da Fase 3 |
| `src/TrailMask.{h,cpp}` | rasteriza o trilho numa textura R8 (campo de distâncias) |
| `shaders/trail.frag` | Phong + textura de terra para a fita (usa o `terrain.vert`) |
| `shaders/debug.{vert,frag}` | cor sólida, pontos redondos |
| `tools/gen_trail.py` | escolhe os pontos de controlo a partir do heightmap |

### Curva: interface `Spline`
O enunciado define o trilho como uma curva `P(t)`, `t ∈ [0,1]`, com tangente `T(t) = P'(t)`. A interface (`src/Spline.h`) tem:

- `P(t)`: virtual pura. É a única coisa que uma implementação tem de fornecer.
- `T(t)`: por omissão, diferença central numérica normalizada, `T ≈ normalize(P(t+h) − P(t−h))` com `h = 10⁻⁴`. Funciona para qualquer `P`, e uma subclasse pode substituí-la pela derivada analítica.
- `length()` e `tFromDistance(s)`: implementadas **na classe base**, com a tabela de comprimento de arco. Qualquer curva nova ganha-as sem código extra.

**Para integrar o código do professor (`interpolationspline3D`)**: criar `class InterpolationSpline3D : public Spline`, que implementa `P(t)` (chamando o código dele) e chama `buildArcLengthTable(n)` no fim do construtor. Depois, acrescentar uma linha em `makeSpline()` (`Spline.cpp`). O `Trail` (e depois a câmara) só conhecem `Spline&`, por isso não mudam.

### Catmull-Rom centrípeta
É uma spline **interpoladora**: passa em todos os pontos de controlo, o que é desejável num trilho definido por pontos de passagem (como um GPX). Cada troço `P_i → P_{i+1}` usa 4 pontos `P_{i−1}, P_i, P_{i+1}, P_{i+2}` e nós não uniformes:

```
t_0 = 0,   t_{k+1} = t_k + |P_{k+1} − P_k|^α ,   α = 0,5 (centrípeta)
```

O ponto é calculado pelo algoritmo de **Barry-Goldman** (três níveis de interpolações lineares):

```
A1 = (t1−t)/(t1−t0)·P0 + (t−t0)/(t1−t0)·P1      (idem A2, A3)
B1 = (t2−t)/(t2−t0)·A1 + (t−t0)/(t2−t0)·A2      (idem B2)
C  = (t2−t)/(t2−t1)·B1 + (t−t1)/(t2−t1)·B2      com t ∈ [t1, t2]
```

- Porquê α = 0,5: os pontos do trilho estão a distâncias muito diferentes (de ~20 m a ~900 m). A versão uniforme (α = 0) faz laços e "cúspides" nesses casos; a centrípeta garante que não há laços dentro de um troço (Yuksel et al., 2011).
- Extremos: são criados pontos "fantasma" por reflexão (`P_{−1} = 2P_0 − P_1`), para a curva começar no primeiro ponto e acabar no último.
- `t` global: os `n−1` troços repartem `[0,1]` em partes iguais. O troço `i` cobre `[i/(n−1), (i+1)/(n−1)]`.

### Parametrização por comprimento de arco
**Problema:** `t` não é proporcional à distância percorrida, por duas razões:
1. Cada troço recebe a mesma fatia de `t` (1/(n−1)), mas os troços têm comprimentos diferentes (aqui, de ~20 m a ~900 m). Avançar `Δt` num troço curto anda poucos metros, e num troço longo anda dezenas.
2. Mesmo dentro de um troço, a "velocidade" `|P'(t)|` varia: é menor perto dos pontos de controlo e nas curvas.

Se a câmara da Fase 3 fizesse `t += v·dt`, aceleraria e travaria sem razão aparente.

**Solução:** `buildArcLengthTable(N)` amostra `P(t)` em `N` intervalos iguais de `t` (1000 por troço) e acumula o comprimento das cordas:

```
s_0 = 0,   s_i = s_{i−1} + |P(t_i) − P(t_{i−1})|
```

Assim obtém-se a função crescente `s(t)`. A inversa `t = tFromDistance(s)` faz pesquisa binária (`std::upper_bound`) seguida de interpolação linear entre as duas entradas vizinhas. Com cordas de < 1 m, o erro é desprezável. Na Fase 3 a câmara faz `s += v·dt` e `t = tFromDistance(s)`, o que dá velocidade constante.

O `Trail` usa a mesma tabela para reamostrar: amostras em `s = i·L/n` (≈ 1 m), e **não** em `t` igualmente espaçado. Por isso as amostras ficam equidistantes ao longo da curva.

### Trilho colado ao relevo ("drape")
A spline só conhece a altura nos pontos de controlo (`y = heightAt(x,z)` lido nesses pontos), e estes estão afastados até ~900 m. Entre eles, `P(t).y` é uma interpolação suave "no ar": atravessa morros e passa por cima de vales. Por isso, em cada amostra (a cada ~1 m) **substitui-se `y` por `heightAt(x, z)`**. A spline define o percurso em planta (XZ) e o terreno define a altura.

- Com a tecla **T** isto vê-se: a curva amarela é `P(t)` "no ar"; a vermelha é o trilho assente.
- `pointAt(s)` e `tangentAt(s)` (Fase 3) usam as amostras assentes, com `s` = distância 3D ao longo do trilho real. A tangente aqui é a direção do trilho assente (inclui o declive), que é o que a câmara de uma bicicleta deve seguir.

### Pontos de controlo: formato e `tools/gen_trail.py`
**Formato** (`assets/trails/*.txt`): uma linha por ponto, `x z` em metros, no sistema de coordenadas do terreno (centrado na origem, Y para cima, linha 0 do heightmap = z mínimo). `#` inicia comentário. A **altura não está no ficheiro**: vem de `Terrain::heightAt`. É este o formato que o futuro conversor de GPX vai escrever (lat/lon → x,z no sistema da DGT, descartando a altitude do GPS, que é pouco fiável).

**Escolha automática** (`make trail`):
1. **Grafo**: nós a cada 50 m e arestas *retas* em 32 direções (50–212 m). Uma aresta só existe se o terreno **ao longo do segmento** (amostrado a 5 m) tiver declive ≤ 18% numa janela de 10 m. O custo é `comprimento·(1 + (declive_médio/0,08)²)`, que favorece descidas suaves e por isso cria curvas.
2. **Dijkstra** a partir de 40 cumes candidatos (máximos locais). Para cada cume, testam-se os vales alcançáveis mais baixos a 2–4,5 km.
3. ***String pulling***: a partir de cada ponto, salta-se para o ponto mais distante do caminho cujo segmento reto ainda é válido. Assim ficam poucos pontos de controlo.
4. **Validação com a mesma curva da aplicação**: Catmull-Rom centrípeta 3D, reamostrada a 1 m e assente com a mesma bilinear. Onde passar de 20%, insere-se o ponto médio desse troço (que é válido) e repete-se.
5. Fica o par **válido** (15–25 pontos, ≤ 20%, 4–8 km, sem viragens > 110°) com maior desnível, mais um bónus para alguma subida pelo meio.

**Porquê esta abordagem (o que falhou antes)**:
- Dijkstra píxel a píxel + simplificação RDP: o caminho fazia ziguezagues de 20 m, e com só 15–25 pontos a spline cortava a encosta a direito (declives até 40%, mesmo medidos em janelas de 100 m).
- A partir do cume mais alto não existe nenhuma descida ≤ 20% representável com ≤ 25 pontos. Por isso testam-se muitos pares cume/vale.
- Viragens > 110° (inversões de marcha curtas) passavam a validação, mas a spline desenhava-as como laços. Foram proibidas.
- **O heightmap da Fase 1 era demasiado rugoso**: declive mediano de 39%, com "bossas" de ~40 m vindas das oitavas finas do fBm. Nenhum par cume/vale tinha um trilho válido. Passou-se para 6 oitavas, ganho 0,38 e `h^2,0` (declive mediano de ~22%, típico de uma serra). Comparou-se com 3 seeds e ficou a 7. Quando chegarem os dados da DGT, o script corre igual sobre eles.

**Resultado** (`assets/trails/default.txt`): 18 pontos, 7,44 km, D+ 49 m, D− 406 m, declive máximo de 18,5%, altitude 58–418 m. A aplicação calcula exatamente os mesmos valores, o que confirma que o Python e o C++ têm a mesma curva e o mesmo assentamento.

### Estatísticas (consola)
- Comprimento da curva `P(t)` e do trilho assente (3D; é um pouco maior porque segue as ondulações do chão).
- **D+ / D−**: soma das subidas / descidas entre amostras consecutivas (1 m).
- **Declive máximo**: `|Δh| / distância horizontal`, numa janela de 10 m. Amostra a amostra (1 m), o valor seria dominado por pequenas irregularidades da interpolação. A distância é a horizontal porque é assim que um declive em % se define.
- Altitude mínima e máxima.

### Técnica 1: fita (ribbon)
Uma malha de triângulos própria (`RibbonMesh : TriangleMesh`), com 2 vértices por amostra:

```
B = normalize(T × up)            (binormal horizontal, aponta para a direita)
esquerdo = P − B·w/2,  direito = P + B·w/2,    w = 1,5 m
y(vértice) = surfaceHeightAt(x, z) + 0,05 m
```

- **A altura é calculada em cada vértice**, não copiada do eixo. Assim a fita inclina com a encosta lateral e não fica a "flutuar" de um lado nem enterrada do outro.
- **`surfaceHeightAt` vs `heightAt`**: a GPU desenha cada célula de 10 m como 2 triângulos (interpolação linear por triângulo), e a bilinear é outra superfície. Numa célula "torcida" a diferença chega a ~1 m, o que enterraria uma fita a 5 cm. Por isso a fita usa a altura exata do triângulo (mesma diagonal do index buffer). O trilho, as estatísticas e a câmara continuam a usar a bilinear, que é mais suave.
- **z-fighting**: a 5 cm, ao longe a precisão do depth buffer (24 bits, near = 1 m) já é de dezenas de cm, e a fita "cintilaria" com a relva. `glPolygonOffset(−1, −2)` desloca a profundidade da fita para a câmara, numa quantidade proporcional à resolução do depth buffer naquele ponto.
- UV: `u` atravessa a fita (0..1) e `v = s / w` ao longo dela (a textura não estica). Usa a textura **ambientCG Ground054** (CC0, terra batida) e o mesmo Phong do terreno (`trail.frag` partilha o `terrain.vert`). As margens são ligeiramente escurecidas.

### Técnica 2: máscara no terreno
Os "triângulos do trilho" são os próprios triângulos do terreno: o `terrain.frag` lê uma textura R8 (`TrailMask`) com os UV globais [0,1] e mistura relva com terra.

- **O que a máscara guarda: a distância ao eixo, não uma cobertura 0/1**: `texel = 255·(1 − min(d, 8 m)/8 m)`. A distância varia linearmente no espaço, por isso a filtragem bilinear da GPU reconstrói-a bem entre texels. A largura e a suavidade da borda decidem-se no shader:
  ```
  d     = (1 − mask) · 8 m
  cover = 1 − smoothstep(hw − f, hw + f, d)      hw = 1,0 m, f = 0,4 m
  cor   = mix(relva, terra, cover)
  ```
  Com uma máscara 0/1, a borda teria "degraus" do tamanho de um texel. Além disso, a distância é perturbada pelo brilho da relva (±0,1 m), para a borda ser irregular como um trilho gasto.
- **Resolução**: 8192² (1,25 m/texel, 8× o heightmap; 64 MB + mipmaps). Uma distância sem sinal tem um "bico" no eixo, e a bilinear entre texels dos dois lados dá até meio texel de erro (0,6 m). Isso tem de caber dentro da meia largura (1 m). Com 4096² (2,5 m/texel) o trilho desaparecia no eixo.
- **Rasterização no CPU**: para cada segmento entre amostras, percorrem-se os texels da sua caixa envolvente alargada em 8 m e guarda-se a menor distância texel→segmento (ponto–segmento, não ponto–amostra, para não haver "recortes" entre amostras). Como o byte codificado diminui com a distância, basta um `max`.
- Mipmaps + trilinear: ao longe o trilho não cintila.

### Fita vs máscara (para o relatório)
| | Fita | Máscara |
|---|---|---|
| Geometria | ~15 k triângulos extra | nenhuma (usa os do terreno) |
| Memória | ~0,7 MB (15 k vértices + índices) | 64 MB (8192² R8) + mipmaps |
| Relevo | segue o terreno vértice a vértice (1 m) | perfeito por construção (é o próprio terreno) |
| Artefactos | z-fighting (→ polygon offset), pode enterrar-se (→ surfaceHeightAt) | resolução da textura limita a largura mínima; ao longe fica mais esbatida (mipmaps) |
| Bordas | recortadas (escurecidas no shader) | suaves e irregulares (smoothstep + ruído) |
| Mudar largura | reconstruir a malha | um uniform |

Combinadas (modo por omissão), a máscara faz de "terra gasta" à volta e a fita de piso do trilho. Ver `docs/fase2_chao.png`, `docs/fase2_chao_fita.png` e `docs/fase2_chao_mascara.png`.

### Escavar o trilho (tecla G)
`Trail::carvedHeights()` calcula, para cada vértice da grelha, a distância `d` ao segmento do trilho mais próximo (em XZ) e a altura do eixo nesse ponto (`h_eixo`). Depois:

```
w = 1                                  se d ≤ 1,5 m
w = 1 − smoothstep(1,5 m, 1,5 m + mpp, d)   até 1 píxel mais longe
h' = mix(h, h_eixo, w)
```

O corte transversal fica plano e a fita deixa de ficar torta na lateral. Depois chama-se `Terrain::setHeights()`, que recalcula as normais e reenvia posições e normais com `glBufferSubData` (o index buffer não muda), e por fim `Trail::drape()` volta a assentar o trilho e a fita. Carregar outra vez em G repõe o heightmap original.

**Limitação (10 m/px)**: a faixa de 3 m é mais estreita do que uma célula. Na prática, só os vértices das células atravessadas pelo trilho se mexem (até ~10 m para cada lado) e o efeito é subtil. Esses vértices recebem a altura do ponto do eixo mais próximo, o que cria pequenos degraus ao longo do trilho: D+ passa de 49 para 59 m e o declive máximo de 18,5% para 20,4%. Com o MDT da DGT a resolução mais fina (ex. 2 m/px), a faixa já abrange vários vértices e o efeito fica correto.

### Debug (tecla T)
Desenha-se por cima de tudo (depth test desligado), com um VBO `[pontos de controlo | P(t) | trilho assente]`:
- pontos de controlo: `GL_POINTS` de 14 px (×2 no Retina), redondos via `gl_PointCoord` + `discard`; precisa de `glEnable(GL_PROGRAM_POINT_SIZE)`;
- `P(t)` "no ar" a amarelo e o trilho assente a vermelho (`GL_LINE_STRIP`). No core profile do Mac `glLineWidth > 1` não é suportado, por isso as linhas têm 1 px.

### Teclas (acumulado)
WASD/rato/Shift/Espaço/C · F wireframe · R recarregar shaders · **M** fita → máscara → ambas · **T** debug do trilho · **G** escavar · Esc sair.

### Screenshots (`make screenshots`)
`--screenshot-top` (vista aérea centrada no trilho, sem nevoeiro; com `--debug` para o trilho se ver a esta escala, onde 1,5 m < 1 píxel) e `--screenshot-ground` (ao nível do chão, perto do trilho). Opções `--mode ribbon|mask|both`, `--debug`, `--carve`, `--trail f.txt`.

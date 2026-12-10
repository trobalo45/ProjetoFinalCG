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

`skybox` entrou na Fase 4 (ver "Extra 1: skybox") e `objmesh` na Fase 5 (ver "Fase 5: bicicleta 3D").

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
WASD mover · rato olhar · Shift mais rápido · Espaço/C subir/descer (na Fase 3 passou a E/Q; ver a lista atualizada na Fase 3) · **F** wireframe · **R** recarregar shaders (se a compilação falhar, mantém-se o programa anterior e o erro aparece na consola) · **Esc** sair.

### Extras de desenvolvimento
- `./biketrail --screenshot out.png`: desenha 10 frames, grava a imagem (`glReadPixels` + `stb_image_write`) e sai. Serve para o relatório.
- MSAA 4x (`GLFW_SAMPLES`) — extra.
- Nevoeiro exponencial² — extra.

---

## Fase 2: o trilho

### Visão geral

```
assets/trails/default.txt  ──►  pontos de controlo (x, surfaceHeightAt(x,z), z)
                                   │
                                   ▼
                     Spline P(t), t ∈ [0,1]  (interface; CatmullRomSpline)
                                   │  tabela t ↔ s (comprimento de arco)
                                   ▼
              amostras a cada ~1 m de arco: t = tFromDistance(s)
                                   │  y = surfaceHeightAt(x, z)   ← "colar ao relevo"
                                   ▼
        ┌──────────────┬───────────────┬───────────────┬──────────────┐
        máscara R8      estatísticas    debug (T)       fita (extra)
        TrailMask       D+/D-/declive   GL_POINTS/LINES TriangleMesh
```

| Ficheiro | Responsabilidade |
|---|---|
| `src/Spline.{h,cpp}` | interface `Spline` (P, T, length, tFromDistance), tabela de arco, fábrica `makeSpline` |
| `src/CatmullRomSpline.{h,cpp}` | Catmull-Rom centrípeta (Fases 2–8; `--spline catmull`) |
| `src/NaturalCubicSpline.{h,cpp}` | spline cúbica natural do professor (por omissão desde a Fase 9) |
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
A spline só conhece a altura nos pontos de controlo (`y` do terreno lido nesses pontos), e estes estão afastados até ~900 m. Entre eles, `P(t).y` é uma interpolação suave "no ar": atravessa morros e passa por cima de vales. Por isso, em cada amostra (a cada ~1 m) **substitui-se `y` pela altura do terreno em `(x, z)`**. A spline define o percurso em planta (XZ) e o terreno define a altura.

- **Função de altura (desde a Fase 3): `Terrain::surfaceHeightAt`**, a altura *exata* dos triângulos desenhados (ver "fita" abaixo), e não a bilinear `heightAt`. Assim o trilho, a câmara e a máscara estão sobre a superfície que se vê no ecrã. Na Fase 2 usava-se a bilinear, e a diferença chega a ~1 m em células "torcidas".
- Com a tecla **T** isto vê-se: a curva amarela é `P(t)` "no ar"; a vermelha é o trilho assente.
- `Trail::pointAt(s)` (câmara, Fase 3): `t = tFromDistance(s)`, `p = P(t)` e `y = surfaceHeightAt(p.x, p.z)`. `s` é o comprimento de arco da spline, e `Trail::length()` é o comprimento total da spline. `tangentAt(s)` é a direção do trilho assente (diferença central de ±0,5 m, inclui o declive).

### Pontos de controlo: formato e `tools/gen_trail.py`
**Formato** (`assets/trails/*.txt`): uma linha por ponto, `x z` em metros, no sistema de coordenadas do terreno (centrado na origem, Y para cima, linha 0 do heightmap = z mínimo). `#` inicia comentário. A **altura não está no ficheiro**: vem do terreno (`Terrain::surfaceHeightAt`). É este o formato que o futuro conversor de GPX vai escrever (lat/lon → x,z no sistema da DGT, descartando a altitude do GPS, que é pouco fiável).

**Escolha automática** (`make trail`):
1. **Grafo**: nós a cada 50 m e arestas *retas* em 32 direções (50–212 m). Uma aresta só existe se o terreno **ao longo do segmento** (amostrado a 5 m) tiver declive ≤ 18% numa janela de 10 m. O custo é `comprimento·(1 + (declive_médio/0,08)²)`, que favorece descidas suaves e por isso cria curvas.
2. **Dijkstra** a partir de 40 cumes candidatos (máximos locais). Para cada cume, testam-se os vales alcançáveis mais baixos a 2–4,5 km.
3. ***String pulling***: a partir de cada ponto, salta-se para o ponto mais distante do caminho cujo segmento reto ainda é válido. Assim ficam poucos pontos de controlo.
4. **Validação com a mesma curva da aplicação**: Catmull-Rom centrípeta 3D, reamostrada a 1 m e assente com a mesma função de altura (`surface_height_at`, igual a `surfaceHeightAt`). Onde passar de 20%, insere-se o ponto médio desse troço (que é válido) e repete-se.
5. Fica o par **válido** (15–25 pontos, ≤ 20%, 4–8 km, sem viragens > 110°) com maior desnível, mais um bónus para alguma subida pelo meio.

**Porquê esta abordagem (o que falhou antes)**:
- Dijkstra píxel a píxel + simplificação RDP: o caminho fazia ziguezagues de 20 m, e com só 15–25 pontos a spline cortava a encosta a direito (declives até 40%, mesmo medidos em janelas de 100 m).
- A partir do cume mais alto não existe nenhuma descida ≤ 20% representável com ≤ 25 pontos. Por isso testam-se muitos pares cume/vale.
- Viragens > 110° (inversões de marcha curtas) passavam a validação, mas a spline desenhava-as como laços. Foram proibidas.
- **O heightmap da Fase 1 era demasiado rugoso**: declive mediano de 39%, com "bossas" de ~40 m vindas das oitavas finas do fBm. Nenhum par cume/vale tinha um trilho válido. Passou-se para 6 oitavas, ganho 0,38 e `h^2,0` (declive mediano de ~22%, típico de uma serra). Comparou-se com 3 seeds e ficou a 7. Quando chegarem os dados da DGT, o script corre igual sobre eles.

**Resultado** (`assets/trails/default.txt`, regenerado na Fase 3 com a altura exata dos triângulos): 18 pontos, 7,15 km, D+ 49 m, D− 428 m, declive máximo de 19,1% (app: 19,0%; o Python amostra a spline um pouco menos finamente), altitude 39–418 m. Comprimento, D+/D− e altitudes coincidem com os da aplicação, o que confirma que o Python e o C++ têm a mesma curva e o mesmo assentamento. (Na Fase 2, com a bilinear, o trilho era outro: 7,44 km, D− 406 m, 18,5%.)

### Estatísticas (consola)
- Comprimento da curva `P(t)` e do trilho assente (3D; é um pouco maior porque segue as ondulações do chão).
- **D+ / D−**: soma das subidas / descidas entre amostras consecutivas (1 m).
- **Declive máximo**: `|Δh| / distância horizontal`, numa janela de 10 m. Amostra a amostra (1 m), o valor seria dominado por pequenas irregularidades da interpolação. A distância é a horizontal porque é assim que um declive em % se define.
- Altitude mínima e máxima.

### Extra: fita (ribbon)
> **Extra, não é requisito.** A técnica pedida pelo enunciado (3.3) é a máscara (abaixo). A fita ficou para comparação no relatório (tecla **M**).

Uma malha de triângulos própria (`RibbonMesh : TriangleMesh`), com 2 vértices por amostra:

```
B = normalize(T × up)            (binormal horizontal, aponta para a direita)
esquerdo = P − B·w/2,  direito = P + B·w/2,    w = 1,5 m
y(vértice) = surfaceHeightAt(x, z) + 0,05 m
```

- **A altura é calculada em cada vértice**, não copiada do eixo. Assim a fita inclina com a encosta lateral e não fica a "flutuar" de um lado nem enterrada do outro.
- **`surfaceHeightAt` vs `heightAt`**: a GPU desenha cada célula de 10 m como 2 triângulos (interpolação linear por triângulo), e a bilinear é outra superfície. Numa célula "torcida" a diferença chega a ~1 m, o que enterraria uma fita a 5 cm. Por isso a fita usa a altura exata do triângulo (mesma diagonal do index buffer). O trilho, as estatísticas e a câmara continuam a usar a bilinear, que é mais suave.
- **z-fighting**: a 5 cm, ao longe a precisão do depth buffer já é de dezenas de cm (ver "near/far" na Fase 3), e a fita "cintilaria" com a relva. `glPolygonOffset(−1, −2)` desloca a profundidade da fita para a câmara, numa quantidade proporcional à resolução do depth buffer naquele ponto.
- UV: `u` atravessa a fita (0..1) e `v = s / w` ao longo dela (a textura não estica). Usa a textura **ambientCG Ground054** (CC0, terra batida) e o mesmo Phong do terreno (`trail.frag` partilha o `terrain.vert`). As margens são ligeiramente escurecidas.

### Técnica principal: máscara no terreno (enunciado 3.3)
**Modo por omissão** no arranque e nos screenshots. Os "triângulos do trilho" são os próprios triângulos do terreno: o `terrain.frag` lê uma textura R8 (`TrailMask`) com os UV globais [0,1] e mistura relva com terra.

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

### Máscara vs fita (para o relatório)
| | Fita | Máscara |
|---|---|---|
| Geometria | ~15 k triângulos extra | nenhuma (usa os do terreno) |
| Memória | ~0,7 MB (15 k vértices + índices) | 64 MB (8192² R8) + mipmaps |
| Relevo | segue o terreno vértice a vértice (1 m) | perfeito por construção (é o próprio terreno) |
| Artefactos | z-fighting (→ polygon offset), pode enterrar-se (→ surfaceHeightAt) | resolução da textura limita a largura mínima; ao longe fica mais esbatida (mipmaps) |
| Bordas | recortadas (escurecidas no shader) | suaves e irregulares (smoothstep + ruído) |
| Mudar largura | reconstruir a malha | um uniform |

A tecla **M** (extra) alterna máscara → fita → ambas. Combinadas, a máscara faz de "terra gasta" à volta e a fita de piso do trilho. Ver `docs/fase2_chao.jpg` (máscara), `docs/fase2_chao_fita.jpg` e `docs/fase2_chao_ambas.jpg`.

### Extra: escavar o trilho (tecla G)
> **Extra, não é requisito.**

`Trail::carvedHeights()` calcula, para cada vértice da grelha, a distância `d` ao segmento do trilho mais próximo (em XZ) e a altura do eixo nesse ponto (`h_eixo`). Depois:

```
w = 1                                  se d ≤ 1,5 m
w = 1 − smoothstep(1,5 m, 1,5 m + mpp, d)   até 1 píxel mais longe
h' = mix(h, h_eixo, w)
```

O corte transversal fica plano e a fita deixa de ficar torta na lateral. Depois chama-se `Terrain::setHeights()`, que recalcula as normais e reenvia posições e normais com `glBufferSubData` (o index buffer não muda), e por fim `Trail::drape()` volta a assentar o trilho e a fita. Carregar outra vez em G repõe o heightmap original.

**Limitação (10 m/px)**: a faixa de 3 m é mais estreita do que uma célula. Na prática, só os vértices das células atravessadas pelo trilho se mexem (até ~10 m para cada lado) e o efeito é subtil. Esses vértices recebem a altura do ponto do eixo mais próximo, o que cria pequenos degraus ao longo do trilho: com o trilho atual, D+ passa de 49 para 55 m e o declive máximo de 19,0% para 21,2%. Com o MDT da DGT a resolução mais fina (ex. 2 m/px), a faixa já abrange vários vértices e o efeito fica correto.

### Debug (tecla T)
Desenha-se por cima de tudo (depth test desligado), com um VBO `[pontos de controlo | P(t) | trilho assente]`:
- pontos de controlo: `GL_POINTS` de 14 px (×2 no Retina), redondos via `gl_PointCoord` + `discard`; precisa de `glEnable(GL_PROGRAM_POINT_SIZE)`;
- `P(t)` "no ar" a amarelo e o trilho assente a vermelho (`GL_LINE_STRIP`). No core profile do Mac `glLineWidth > 1` não é suportado, por isso as linhas têm 1 px.

### Teclas
Ver a lista atualizada na Fase 3 (ou carregar em **H**).

### Screenshots (`make screenshots`)
`--screenshot-top` (vista aérea centrada no trilho, sem nevoeiro; com `--debug` para o trilho se ver a esta escala, onde 1,5 m < 1 píxel) e `--screenshot-ground` (ao nível do chão, perto do trilho). Opções `--mode mask|ribbon|both` (por omissão `mask`), `--debug`, `--carve`, `--trail f.txt`.

---

## Fase 3: câmara que segue o trilho + input

### Ficheiros
| Ficheiro | Responsabilidade |
|---|---|
| `src/Camera.{h,cpp}` | `enum class CameraMode { Free, FollowTrail, ThirdPerson, TopDown }`; `followTrail()` (3.1); a câmara livre da Fase 1 |
| `src/Ride.{h,cpp}` | o "ciclista": `s` (m), velocidade, auto/manual, pausa, loop, fim |
| `src/Input.{h,cpp}` | tabela única tecla → ação, callbacks GLFW, ajuda (H) |
| `src/Trail.{h,cpp}` | `pointAt(s)` / `tangentAt(s)` sobre o trilho assente |

A `Camera` decide **como** se vê (posição, orientação, projeção). O `Ride` decide **onde** se está e **como** se anda. Assim a futura câmara de 3.ª pessoa ou a vista de cima reutilizam o mesmo `Ride`: basta um novo `case` na `Camera`.

### Câmara do trilho (enunciado 3.1)
O enunciado define:

```
pos    = P(t) + up · height
target = P(t + Δt)
view   = lookAt(pos, target, up),     up = (0, 1, 0)
```

A implementação (`Camera::followTrail`) usa o comprimento de arco `s` em vez de `t`, e o trilho **assente** em vez da curva "no ar":

```
t      = tFromDistance(s)
P(s)   = ( P(t).x,  surfaceHeightAt(P(t).x, P(t).z),  P(t).z )      ← Trail::pointAt
pos    = P(s) + up · 1,7 m                                           (olhos de um ciclista)
target = P(s + Δs),   Δs = 8 m (Camera::lookAhead)
view   = lookAt(pos, pos + dir, up),   dir = direção suavizada de (target − pos)
```

- **Porquê `s` e não `t`**: com `t` a velocidade no ecrã dependeria do comprimento de cada troço (ver "Parametrização por comprimento de arco" na Fase 2). Com `s += v·dt` e `t = tFromDistance(s)`, 20 km/h são 20 km/h em todo o trilho.
- **Porquê o trilho assente e não `P(t).y`**: entre pontos de controlo, `P(t).y` passa metros acima ou abaixo do chão. A câmara voaria sobre os vales e entraria nos morros. Com `y = surfaceHeightAt` (a mesma função da fita e da máscara), os olhos ficam sempre a 1,7 m da superfície que se vê. **Relação com a fórmula do enunciado**: é `P(t) + up·height` com `P(t)` substituído pelo seu assentamento no terreno, `(P(t).x, h_terreno(P(t).x, P(t).z), P(t).z)`. O `height` do enunciado continua a ser a altura dos olhos acima do trilho.
- **Alvo no chão**: `target = P(s+Δs)` está no chão. Visto de 1,7 m, a 8 m, o olhar fica ~12° para baixo, como um ciclista a olhar para o trilho. `Camera::targetHeight` permite subir o alvo (`= 1,7` dá um olhar paralelo ao chão).
- **Fim do trilho**: depois de `L`, o alvo é prolongado em linha reta segundo a tangente final. Assim a câmara não "dobra" para baixo nos últimos 8 m. Sem loop, o `Ride` para em `s = L`. Com **L** (loop), volta a `s = 0` (mantendo o excesso, `fmod`).
- `Trail::length()` = comprimento da spline (7,14 km); o trilho assente mede 7,15 km.

### Suavização do olhar (porquê exponencial)
O trilho assente é linear por triângulos (células de 10 m). Cada vez que a câmara (ou o alvo) atravessa uma aresta, a inclinação muda de repente e a velocidade angular do olhar dá um salto, que se sente como "tremer".

Mediu-se ao longo do trilho todo (`pitch` a cada frame, 20 km/h, 60 FPS; aceleração angular = 2.ª diferença do `pitch`):

| Método | aceleração angular p99 | máximo |
|---|---|---|
| sem suavizar, `P(s+8)` | 26 °/s² | 497 °/s² |
| média espacial de 9 pontos em [s+4, s+12] | 19 °/s² | 497 °/s² |
| média espacial de 17 pontos em [s+2, s+16] | 15 °/s² | 447 °/s² |
| **exponencial, τ = 0,25 s** | **8 °/s²** | **35 °/s²** |

A média espacial do alvo quase não ajuda nos picos, porque os saltos vêm sobretudo da **posição** da câmara a passar as arestas, e não do alvo. Escolheu-se a média exponencial da direção:

```
dir ← normalize( mix(dir, normalize(target − pos), 1 − e^(−dt/τ)) ),     τ = 0,25 s
```

- `1 − e^(−dt/τ)` é o peso exato de um filtro de 1.ª ordem com constante de tempo τ. O resultado **não depende dos FPS**: o pico mede 32 / 35 / 36 °/s² a 30 / 60 / 144 FPS. Um peso fixo por frame (ex. 0,1) suavizaria o dobro a 120 FPS do que a 60.
- **Custo**: um atraso no olhar ≤ 3,5° a 20 km/h (p99 1,4°) e ≤ 8,7° a 50 km/h. É desprezável com Δs = 8 m.
- **Snap**: quando `s` salta (arranque, Backspace, loop, `--follow`, entrar no modo com Tab), a direção é posta diretamente no valor exato. Os screenshots `--follow` são por isso deterministas.
- A posição **não** é suavizada (é a fórmula do enunciado). O "balanço" vertical ao passar arestas é um movimento real do ciclista sobre o terreno.

### Cabeça (rato em modo trilho)
O rato soma desvios `headYaw` / `headPitch` à direção do trilho, limitados a ±90° / ±45°. Depois de 1,5 s sem mexer o rato, voltam a 0 com `offset *= e^(−dt/0,35 s)`. É o mesmo raciocínio de independência dos FPS: ao fim de 1 s resta ~6% do desvio.

### Modos de movimento (`Ride`)
- **Automático** (por omissão): `v = 20 km/h` constante; `+`/`-` ajustam ±2 km/h (0–60). `s += v·dt`.
- **Manual** (tecla **P**, "piloto automático"): W acelera `1,5 m/s²`; S trava a `4 m/s²` e, parado, faz marcha-atrás a `0,8 m/s²` até `−5,4 km/h`. Há atrito de rolamento (`0,15 m/s²`) mais resistência do ar (`0,004·v²`), sempre contra o movimento e sem nunca inverter o sentido. Velocidade máxima de 54 km/h. Sem física de declive (fica para um extra).
- Tudo é multiplicado por `dt`. Testado: 6 s a acelerar + 4 s em roda livre dá 22,47 km/h a 30 FPS e 22,49 km/h a 144 FPS.
- **Espaço** pausa; **Backspace** volta ao início; **L** liga o loop. Ao passar para manual, mantém-se a velocidade atual.

### Modos de câmara
- **Tab** alterna trilho ↔ livre. Todos os modos escrevem no mesmo estado (`pos_`, `yaw_`, `pitch_`), por isso a câmara livre começa exatamente onde estava a do trilho, sem saltos. Ao voltar ao trilho, a câmara regressa ao `s` do `Ride`. Na câmara livre, W/S movem a câmara e não a bicicleta (que continua no modo em que estava).
- `ThirdPerson` e `TopDown` já existem no `enum` e em `modeName()`. Falta só o `case` com a posição e o alvo.

### near / far e precisão do depth buffer
A profundidade guardada (perspetiva, `far ≫ near`) é `z_w ≈ 1 − near/z`. Derivando, um passo do depth buffer (`2^−b`) corresponde a

```
Δz ≈ z² / (near · 2^b)
```

O erro cresce com o **quadrado** da distância e é inversamente proporcional ao **near**; o far quase não conta. O driver reporta um depth buffer de 32 bits. Como o Metal pode guardá-lo como float32 (24 bits de mantissa perto de 1), usa-se a estimativa conservadora `b = 24`:

| distância | near = 1 m (câmara livre) | near = 0,1 m (câmara do trilho) |
|---|---|---|
| 100 m | 0,6 mm | 6 mm |
| 1 km | 6 cm | 0,6 m |
| 5 km | 1,5 m | 15 m |

- **Câmara do trilho: near = 0,1 m.** Os olhos estão a 1,7 m do chão: com near = 1 m, o chão perto dos pés e o trilho no fundo de uma curva apertada seriam cortados.
- **Câmara livre: near = 1 m** (anda a centenas de metros de altura). Ganha 10× de precisão ao longe. O near muda em `Camera::setMode`.
- **far = 20 km** em ambas. O terreno tem 14,5 km de diagonal e, com o nevoeiro, a 20 km o terreno já tem a cor do céu. Baixar o far quase não melhora a precisão; aumentar o near é que melhora.
- **Porque é que 15 m de erro a 5 km não se vê**: o terreno é uma única superfície (heightfield). Só há "competição" de profundidade nas silhuetas, onde uma cumeada tapa o que está atrás, e aí as superfícies estão normalmente a centenas de metros. A máscara do trilho é desenhada no shader do terreno, sem geometria sobreposta, por isso não pode ter z-fighting. A única geometria quase coplanar é a fita (extra), protegida pelo `glPolygonOffset`, que escala com a resolução do depth naquele ponto. Nos screenshots não há artefactos nas cumeadas distantes.
- **Alternativas que o GL 4.1 não permite**: *reverse-Z* com depth float (a melhor solução) precisa de `glClipControl` (GL 4.5). Um depth logarítmico (`gl_FragDepth`) desligaria o early-z. Dividir o frustum em duas passagens (perto/longe) duplicaria o custo. Nenhuma se justifica com estes resultados.

### Input centralizado (`src/Input.cpp`)
- **Uma tabela** `kBindings[]`: ação → até 2 teclas e/ou um carácter, mais o texto da ajuda e o grupo. O `main.cpp` só usa `Input::isDown(Action::…)` (contínuas) e `Input::wasPressed(Action::…)` (toggles); não conhece teclas. A ajuda (**H**, e no arranque) é gerada da mesma tabela.
- **`+` / `-` são lidos como caracteres** (`glfwSetCharCallback`), não como teclas. Os códigos de tecla do GLFW correspondem à posição no teclado **americano**, e num teclado português o `+` está noutro sítio. O carácter respeita o layout do sistema e o teclado numérico, e com a tecla mantida as repetições vão aumentando a velocidade.
- Na Fase 3, subir/descer da câmara livre passou de Espaço/C para **E/Q**, porque o Espaço passou a ser a pausa.

### Teclas
| Tecla | Ação |
|---|---|
| Tab | câmara: trilho (1.ª pessoa) / livre |
| P | piloto automático: auto / manual |
| + / - | auto: ±2 km/h |
| W / S (ou ↑ / ↓) | manual: acelerar / travar e marcha-atrás · livre: frente / trás |
| Espaço | pausa |
| Backspace | voltar ao início |
| L | loop |
| A / D, E / Q, Shift | câmara livre: lados, subir/descer, mais rápido |
| Rato | olhar (no trilho: relativo à direção, volta ao centro sozinho) |
| F / R / T / H / Esc | wireframe / recarregar shaders / debug do trilho / ajuda / sair |
| M / G | extras: máscara → fita → ambas / escavar |
| K / B (Fase 4) | skybox on/off / camera bobbing on/off |
| V / N (Fase 5) | trilho: 1.ª / 3.ª pessoa / bicicleta visível ou escondida |
| U (Fase 6) | bicicleta: livery UBI / cores originais |
| I / O (Fase 7) | HUD on/off / minimapa: rumo para cima ou norte para cima |
| Esc / Enter (Fase 6) | pausa (menu) / voltar ao jogo · confirmar no menu inicial (o Esc já não sai da app) |
| A / D (Fase 4) | manual, câmara do trilho: desviar para a esquerda / direita (na câmara livre continuam a mover a câmara) |

**Título da janela** (2×/s): `camara trilho (1a pessoa) | auto | 20.0 km/h | 1.23 / 7.14 km | alt 312 m | 60 FPS`, ou seja, modo de câmara, auto/manual (+ pausa/fim/loop), velocidade, distância percorrida / total, altitude do trilho (ou da câmara, no modo livre) e FPS.

### Screenshots (`make screenshots`)
`--follow <m>` põe a câmara do trilho em `s = m`, parada. Com `--screenshot f.png`, grava e sai.
- `docs/fase3_inicio.jpg` (0 m), `docs/fase3_meio.jpg` (3572 m = L/2), `docs/fase3_curva.jpg` (3670 m, antes da curva mais apertada do trilho: 89° em 60 m, encontrada medindo a variação de rumo ao longo da spline).

---

## Fase 4: extras do enunciado (secção 4)

### Extra 1: skybox (cubemap), tecla K

**Ficheiros**: `src/Skybox.{h,cpp}`, `shaders/skybox.{vert,frag}`, `tools/hdri_to_cubemap.py`, `assets/skybox/drakensberg_{posx,negx,posy,negy,posz,negz}.jpg`; nevoeiro em `shaders/terrain.frag` e `shaders/trail.frag`.

**Receita do Cookbook** (3.ª ed.): `ingredients/skybox.{h,cpp}` (cubo de 24 vértices como `TriangleMesh`), `Texture::loadCubeMap` de `ingredients/texture.cpp` (6 faces `_posx … _negz`) e os shaders do capítulo 5, `scenereflectcube` (`skybox.vert.glsl`/`skybox.frag.glsl` e o ramo `DrawSkyBox` de `cubemap_reflect_41.vs/.fs`). Os ficheiros adaptados mantêm a licença MIT no topo. Alterações:

| Original | Adaptado | Alterações |
|---|---|---|
| `skybox.{h,cpp}` | `Skybox.{h,cpp}` | GLEW; cubo de lado 2; o `loadCubeMap` passou para `Skybox::load` |
| `texture.cpp` (`loadCubeMap`) | `Skybox::load` | `glTexImage2D` por face (o `glTexStorage2D` é do GL 4.2); mipmaps + `GL_LINEAR_MIPMAP_LINEAR` (o nevoeiro lê um mip pequeno) |
| `skybox.vert.glsl` (`#version 430`) | `shaders/skybox.vert` (`410 core`) | view sem translação, `gl_Position = pos.xyww` |
| `skybox.frag.glsl` | `shaders/skybox.frag` | sem `layout(binding)` (é do 4.2); sem `pow(1/2.2)` porque as faces já estão em sRGB; faixa do horizonte com a cor do nevoeiro |

**Desenho** (`main.cpp`, depois do terreno e da fita):
```
uViewRot    = mat4(mat3(view))           → só a rotação: o cubo acompanha a câmara, nunca se chega "à parede"
gl_Position = (P · uViewRot · pos).xyww  → depois da divisão, z/w = w/w = 1: profundidade máxima
glDepthFunc(GL_LEQUAL)                   → passa onde o depth buffer ainda tem 1.0 (o clear), ou seja, onde não há terreno
glDisable(GL_CULL_FACE)                  → o cubo é visto por dentro
```
- Desenha-se **depois** do terreno: os píxeis tapados pelo terreno são rejeitados pelo *early-z* sem correr o fragment shader. Com `GL_LESS` (o habitual) o céu não passaria, porque 1.0 < 1.0 é falso.
- O vértice do cubo é a própria direção de amostragem (`vDir = aPos`); a GPU escolhe a face pelo maior componente de `vDir`.
- `glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS)` (GL 3.2): a filtragem atravessa as arestas entre faces. Sem isto, os mips pequenos usados pelo nevoeiro teriam costuras nas arestas do cubo.
- O far plane (20 km) não corta a skybox: com `z = w` ela está sempre exatamente no far plane.

**Cubemap**: HDRI **"Drakensberg Solitary Mountain"** do Poly Haven (fotografia de Dimitrios Savva, processamento de Jarod Guest), licença **CC0** (domínio público, sem atribuição obrigatória). Origem: https://polyhaven.com/a/drakensberg_solitary_mountain (ficheiro de 4K, `drakensberg_solitary_mountain_4k.hdr`). Tem uma muralha de montanhas (a escarpa do Drakensberg) em metade do horizonte e uma planície com neblina e nuvens na outra. Foi escolhido entre ~12 HDRIs CC0 com montanhas porque:
- não tem objetos próximos acima do horizonte (o "Pizzo Pernice", com melhor neblina, tem um mastro com bandeira a 20° de altura);
- tem **neblina no horizonte** (o "Kiara 5 Noon" tem montanhas mais próximas mas um azul escuro até ao horizonte, impossível de igualar com nevoeiro);
- o sol está a **33,5° de elevação**, quase igual ao sol da aplicação (`kSunDir`, 33°): a luz do terreno condiz com o céu.

**Conversão** (`tools/hdri_to_cubemap.py`, só numpy + Pillow):
1. Lê o `.hdr` (formato Radiance RGBE com RLE por canal): `cor = (R,G,B) · 2^(E−136)`.
2. Encontra o sol (centroide dos 0,005% de píxeis mais brilhantes) e roda o panorama em azimute para o pôr em **225° (sudoeste)**, a direção de `kSunDir`. Verificado na aplicação: com a câmara a yaw 135° (sudoeste) e pitch 25°, o sol aparece centrado a ~34° de elevação.
3. Sobe o horizonte **1,5°** (`el' = el − 1,5°·(1 − |el|/90°)`, zero no zénite), porque a foto foi tirada num cume e a base das montanhas está ligeiramente abaixo do horizonte geométrico.
4. **Abaixo do horizonte repete a linha do horizonte**: o chão da fotografia nunca se vê (fica atrás do terreno ou é substituído pelo nevoeiro) e, se lá ficasse, "sujaria" os mips usados como cor do nevoeiro.
5. Tone mapping (Reinhard estendido na luminância, branco = 6) + gama sRGB → 8 bits.
6. Para cada texel de cada face calcula a direção 3D segundo a tabela de cubemaps do OpenGL (ex.: `+X → (1, −t, −s)`, `+Z → (s, −t, 1)`, com `s, t ∈ [−1,1]` e a linha 0 da imagem em `t = −1`, porque as faces são enviadas sem flip) e amostra o panorama: `u = (azimute + offset)/360°`, `v = 0,5 − elevação/180°`, com interpolação bilinear.

Resultado: 6 JPG de 1024² (qualidade 90), ~400 KB no total. A 1024², uma face cobre 90°, ou seja, ~11 texels/grau, a mesma densidade do HDRI de 4K (4096/360). Comando:
```
tools/.venv/bin/python tools/hdri_to_cubemap.py drakensberg_solitary_mountain_4k.hdr assets/skybox/drakensberg \
    --size 1024 --sun-azimuth 225 --horizon-shift 1.5
```
O `.hdr` original (25 MB) não vai para o git (`*.hdr` está no `.gitignore`).

**Integração com o nevoeiro (sem linha no horizonte)**: o problema é que o terreno distante fica com a cor do nevoeiro, e o céu logo acima dele tem a cor da skybox. Se as duas forem diferentes, vê-se uma linha. Mediu-se a cor da skybox a 2–3° de elevação: varia entre **(0,74, 0,78, 0,82)** do lado da neblina e **(0,50, 0,52, 0,59)** à frente da escarpa. Por isso, **uma cor de nevoeiro única não pode condizer com o horizonte todo**. Solução em três partes:

1. **A cor do nevoeiro vem da própria skybox, na direção do fragmento** (`fogColor()` em `terrain.frag`/`trail.frag`, igual a `skyFogColor()` em `skybox.frag`):
   ```
   h        = normalize(dir.x, 0, dir.z)                         (azimute do fragmento visto da câmara)
   fogColor = textureLod(cubemap, normalize(h + (0, 0.02, 0)), 6)  (~1° acima do horizonte, mip 6)
   cor      = mix(cor_phong, fogColor, f),   f = 1 − e^(−(d·densidade)²)
   ```
   O mip 6 tem 16×16 texels por face (~6° por texel): é uma versão desfocada do horizonte, sem pormenores das montanhas. Cada fragmento de terreno distante fica com a cor do céu que está **atrás dele**.
2. **No `skybox.frag`, a faixa do horizonte passa gradualmente para essa mesma cor**:
   ```
   t   = smoothstep(0, 0.05, dir.y)          (dir.y = sin(elevação); 0.05 ≈ 2,9°)
   céu = mix(fogColor(dir), skybox(dir), t)
   ```
   Abaixo do horizonte (só se vê para lá do bordo do mapa) o céu é 100% nevoeiro; acima de ~2,9° é 100% skybox. Como a função é a mesma, onde o terreno está totalmente enevoado ele tem **exatamente** a cor do céu ao lado. A base das montanhas da foto também fica enevoada, o que imita a perspetiva aérea.
3. **Bordo do mapa**: a 10 km o nevoeiro exp² só vai em 40%, e da câmara livre o fim do heightmap via-se como uma linha verde contra o céu. Aumentar a densidade o suficiente enevoaria também as colinas a 2–4 km. Em vez disso, nos últimos 1,5 km antes do bordo o terreno desvanece para o nevoeiro:
   ```
   d_bordo = min(x − minX, maxX − x, z − minZ, maxZ − z)
   f       = max(f, 1 − smoothstep(0, 1500 m, d_bordo))
   ```
   Assim o fim do terreno funde-se com o céu (ver `docs/fase4_skybox_livre.jpg`). Também se aplica sem skybox. Está desligado na vista aérea (`--screenshot-top`, sem nevoeiro).

- **Sem skybox (K)**: o nevoeiro e o fundo voltam à cor lisa das Fases 1–3 (`kSkyColor`), para se poder comparar com o "antes".
- **Unidade de textura**: o cubemap fica sempre na unidade 3, e `uSkyTex = 3` é definido mesmo com a skybox desligada. No macOS, um `samplerCube` e um `sampler2D` na mesma unidade (a 0, por omissão) fazem o draw falhar com `GL_INVALID_OPERATION`.
- Opção `--no-sky` (como a tecla K) para os screenshots.

### Extra 2: camera bobbing, tecla B

**Ficheiros**: `Camera::followTrail` (`src/Camera.{h,cpp}`), parâmetros `bob*` da `Camera`; `main.cpp` passa a velocidade (0 em pausa ou no fim). **Receita do Cookbook**: nenhuma (é lógica de câmara no CPU; o Cookbook não tem câmaras de 1.ª pessoa). Só existe na câmara do trilho.

**Oscilação**:
```
y    += A  · g · sin(φ)        A  = 2,5 cm    (2× por pedalada: o impulso de cada perna)
lado += A_l · g · sin(φ/2)     A_l = 1,2 cm   (1× por pedalada: balanço do corpo, a metade da frequência)
φ    ← (φ + 2π · |Δs| / λ) mod 4π,   λ = 2,1 m
```
- **A fase avança com a distância, não com o tempo.** Assim a frequência acompanha a velocidade, como a cadência de pedalada. λ = 2,1 m corresponde a meia pedalada com uma relação que avança 4,2 m por volta dos pedais (a 20 km/h dá 79 rpm, uma cadência normal). Usa-se `|Δs|` para também oscilar em marcha-atrás. `mod 4π` (e não 2π) mantém `sin(φ/2)` contínuo.
- **Lado** = perpendicular horizontal à direção **suavizada** do trilho (`cross((d.x,0,d.z), up)`), e não à direção do olhar. Olhar para o lado com o rato não roda o eixo do balanço.
- **Amplitude**: `g` segue o alvo `clamp(|v| / 3 m/s, 0, 1)` (0 em pausa, no fim ou com B desligado) com o mesmo filtro exponencial do olhar, `g += (alvo − g)·(1 − e^(−dt/0,3 s))`. Parado, a fase congela e `g` decai: o offset vai a zero sem saltos, ao mesmo ritmo a 30 e a 144 FPS. Abaixo de 3 m/s (~11 km/h) a amplitude é proporcional à velocidade.
- Quando `s` salta (Backspace, loop, `--follow`, Tab), a fase não avança nesse frame, tal como a suavização faz "snap".

**Não reintroduz o tremor da Fase 3**: o olhar (`front`) é calculado a partir da posição **sem** bobbing e só depois se soma o offset à posição. A `view = lookAt(pos, pos + front, up)` sofre uma translação pura, e a direção suavizada é exatamente a mesma. Medido com um programa de teste ligado aos objetos da aplicação (trilho todo, 60 FPS, 20 km/h):

| | pitch: acel. angular p99 | máximo | `front` (bob on − off) |
|---|---|---|---|
| sem bobbing | 8,3 °/s² | 35,5 °/s² | — |
| com bobbing | 8,3 °/s² | 35,5 °/s² | diferença máxima = **0** |

Frequência vertical medida (cruzamentos de zero): **1,33 / 2,61 / 5,28 Hz** a 10 / 20 / 40 km/h (previsto `v/λ`: 1,32 / 2,65 / 5,29). Pausa a meio de uma oscilação: o offset vertical fica em 4,5 mm ao fim de 0,5 s e em 0,03 mm ao fim de 2 s, com a mesma curva a 30, 60 e 144 FPS. Deslocamento máximo da câmara: 2,65 cm.

- O bobbing muda a posição em ±2,5 cm, o que é pouco comparado com o "balanço" real ao passar as arestas do terreno (ver Fase 3). Sente-se sobretudo como ritmo, e não tanto como amplitude. Os screenshots (`--follow`) estão em pausa, por isso `g = 0` e são deterministas.

### Extra 3: deteção de colisões (limites do trilho), A/D no modo manual

**Ficheiros**: `src/Ride.{h,cpp}` (desvio lateral, inércia, colisão), `Trail::rightAt` / `Trail::pointAt(s, d)`, `Camera::followTrail` (recebe o `Ride`), bordas no debug (`Trail::buildDebugGeometry`, `renderDebug`), título e opção `--lateral` em `main.cpp`. **Receita do Cookbook**: nenhuma (é física/lógica no CPU). Reutiliza-se a técnica de distância ponto–segmento da `TrailMask` (Fase 2) só para **validar** a escolha (ver abaixo).

**Desvio lateral `d`** (metros para a direita do eixo, ao longo de `B = normalize(T × up) = normalize(−T.z, 0, T.x)`, horizontal):
```
v_alvo = steer · min(0,3·|v|, 1,5 m/s)          steer = D − A ∈ {−1, 0, 1}
v_d(dt) = v_alvo + (v_d − v_alvo)·e^(−dt/τ)                               τ = 0,25 s (inércia)
d(dt)   = d + v_alvo·dt + (v_d − v_alvo)·τ·(1 − e^(−dt/τ))                (integral exato)
```
- A velocidade lateral possível é proporcional à velocidade: parado não se anda de lado, e a 20 km/h desvia-se no máximo `atan(0,3)` ≈ 17°.
- **Inércia**: `v_d` segue o alvo com um filtro de 1.ª ordem. Ao largar a tecla, ainda desliza ~`v_d·τ` (vários cm) e depois mantém a linha (o `d` não volta sozinho ao eixo no modo manual).
- **Integral exato** do filtro, e não Euler (`d += v_d·dt`): com Euler, o desvio ao fim de 0,5 s com D variava 4% entre 30 e 144 FPS. Agora mede **0,4214 / 0,4215 / 0,4216 m** a 30 / 60 / 144 FPS.
- **Modo automático**: o ciclista segue o eixo, `d ← d·e^(−dt/0,5 s)` e `v_d = 0`. Volta ao eixo suavemente ao passar de manual para auto (0,31 m → 0,12 m → 0,02 m ao fim de 0,5 / 1 / 2 s, a partir de 0,85 m), em vez de saltar 1 m de lado.

**Colisão** (verificação de distância, como o enunciado sugere): o trilho tem meia largura `w/2` = **1,0 m** (a da máscara; **0,75 m** se só a fita estiver visível, tecla M). Em cada `update`:
```
se |d| > w/2:   d   = sinal(d)·w/2            (não sai do trilho)
                v_d = −sinal(d)·0,6 m/s       (ressalto para dentro)
                v  *= 0,7                     (perde 30% da velocidade)
                durante 0,35 s, A/D não contam (recuperar o equilíbrio)
```
O tempo de recuperação existe porque, sem ele, com D mantido o ressalto era anulado logo e batia-se a cada ~0,15 s: 7 colisões em 3 s, de 41 a 2,7 km/h. Com recuperação são 4 colisões em 3 s, separadas ~0,6 s (41 → 27 → 19 → 13 → 9 km/h). Continua a penalizar quem força a borda, mas sente-se como uma série de toques e não como uma vibração.

**Distância ao eixo: pela curva, não pela máscara.** Por construção, o ciclista está em `P(s) + B·d`, com `B` perpendicular à tangente em `s`. Logo, a distância ao eixo é `|d|`, desde que `|d|` seja menor do que o raio de curvatura (a curva mais apertada tem ~21 m de raio, em `s` ≈ 3726 m, contra 1 m de meia largura). É exata, tem sinal (diz de que lado se bateu, o que é preciso para o ressalto) e custa O(1). Comparou-se com a alternativa, ler o campo de distâncias da `TrailMask` no CPU (`glGetTexImage` da textura 8192² e a mesma bilinear da GPU), em 3000 pontos aleatórios com `d ∈ [−1,5; 1,5]` m. Referência: distância exata (força bruta) à polilinha do trilho assente.

| | mediana | p99 | máximo | dentro/fora errado (borda a 1 m) |
|---|---|---|---|---|
| `|d|` (curva) | 0,000 m | 0,002 m | 0,005 m | 0 |
| máscara (todos os pontos) | 0,012 m | 0,52 m | 0,59 m | 18 / 3000 |
| máscara (só perto da borda, `|d|` ≈ 1 m) | 0,006 m | 0,053 m | 0,068 m | — |

A máscara foi feita para **pintar** (1,25 m/texel, 3 cm por nível, e o "bico" da distância sem sinal no eixo dá até meio texel de erro). Chega para o shader, mas para uma colisão classificava mal 0,6% dos pontos e não tem sinal. Ficou a curva.

**Altura da câmara no ponto desviado**: `Trail::pointAt(s, d)` = `P(s) + B·d`, com `y = surfaceHeightAt(x, z)` **desse** ponto, e não a altura do eixo. Verificado em `s` = 3572 m, `d` = +1 m: câmara a 287,156 m = terreno desviado 285,456 + 1,7 (o eixo está a 285,594). No trilho todo, a diferença de altura entre o eixo e `d` = 1 m chega a 0,51 m (encostas laterais).

**O olhar acompanha o desvio**: o alvo é desviado pelo `d` **previsto** daqui a Δs, `d + Δs·clamp(v_d/|v|, ±0,3)`. Ao desviar, a vista vira um pouco para onde se vai; com `v_d = 0`, a direção é paralela ao trilho. Continua a passar pela suavização exponencial da Fase 3. No modo automático (`d = 0`, `v_d = 0`) a câmara é exatamente a da Fase 3.

**A/D sem conflito com a câmara livre**: `steer` só é lido com a câmara do trilho (`onTrail ? D − A : 0`), tal como o W/S. Na câmara livre, A/D movem a câmara e o `Ride` não recebe nada. No modo automático, A/D são ignorados (a física lateral só existe em manual). Na ajuda (H), A/D aparecem no grupo "Trilho" com os dois significados.

**Debug (T)**: as duas bordas a ciano (`pointAt(s, ±w/2)` a cada 1 m, 5 cm acima do chão; a 20 cm ficavam desalinhadas da pintura por paralaxe, vistas de 1,7 m) e o ciclista como ponto branco. As bordas usam a mesma meia largura da colisão (mudam com M). Ver `docs/fase4_debug_bordas.jpg`.

**Título**: em manual mostra `d +0.42 m`. Ao bater aparece `COLISÃO!` durante 0,5 s: o título é atualizado logo no frame da colisão e no frame em que expira, e não só nas atualizações de 0,5 s. Também é impresso na consola (`COLISAO com a borda direita (27.5 km/h)`).

- Opção `--lateral m` (screenshots): põe o ciclista desviado `m` metros.
- Testado com um programa de teste ligado aos objetos da aplicação (fora do repositório): os números desta secção vêm daí.

### Screenshots da Fase 4 e formato JPG
`make screenshots` gera agora **JPG de qualidade 90** (`Texture::saveScreenshot` escolhe o formato pela extensão: `.jpg`/`.jpeg` → `stbi_write_jpg`, outra → PNG). Um screenshot de 2560×1600 passa de 4–7 MB (PNG) para 0,3–0,9 MB. Os PNG das Fases 1–3 foram convertidos para JPG (Pillow, qualidade 90) sem os regenerar, para continuarem a mostrar o aspeto de cada fase. `docs/` passou de ~44 MB para ~7 MB (os PNG antigos continuam no histórico do git).
- `docs/fase4_skybox.jpg` / `docs/fase4_sem_skybox.jpg`: câmara do trilho a meio (3572 m), com e sem skybox.
- `docs/fase4_skybox_livre.jpg` / `docs/fase4_sem_skybox_livre.jpg`: câmara livre inicial; o bordo do mapa desvanece para o céu.
- `docs/fase4_debug_bordas.jpg`: câmara do trilho em 3640 m com o ciclista desviado +0,6 m (`--lateral 0.6`) e debug: bordas a ciano, eixo assente a vermelho, P(t) a amarelo.

---

## Fase 5: bicicleta 3D (extra)

> **Extra, não é requisito.** O enunciado só refere "first-person or third-person" na introdução. A câmara do enunciado (3.1) continua disponível: **N** esconde a bicicleta e a câmara volta a ser exatamente a da Fase 3/4 (verificado: o screenshot com `--no-bike` é igual, píxel a píxel, ao `docs/fase4_skybox.jpg`).

### Modelo e crédito
**"MTB Mongoose Tyax"** de **Saushkin** (Sketchfab), licença **CC BY 4.0** (é obrigatório dar o crédito; o uso comercial é permitido): https://sketchfab.com/3d-models/mtb-mongoose-tyax-d5c7ab157aa84eb08e2deaee6165e764. O crédito e as alterações estão também em `assets/bike/CREDITOS.txt` (e vão para o README).

O zip original (`source/MTB_mongoose_tyax.fbx`, 75 969 triângulos, **um só objeto** com 379 partes soltas, 1 material, texturas PBR de 2048²) fica fora do git (`*.zip`, `*.fbx` no `.gitignore`). Vão para o git: os 7 `.obj`, o `bike_rig.txt`, as texturas e o `CREDITOS.txt`.

### Separar as peças (`tools/prepare_bike.py`, Blender 5.3 em modo headless)
O script corre em duas fases: em Python normal (Pillow), descomprime o zip, converte as texturas (Base_Color, Roughness, Metallic → JPG q90; o **Normal_OpenGL fica PNG**, porque a compressão JPG estraga as normais) e chama `blender -b --factory-startup -P tools/prepare_bike.py -- …`. Dentro do Blender (`bpy`): importa o `.fbx`, aplica a escala (o objeto vem com 0,01: cm → m) e faz `mesh.separate(type='LOOSE')`. Cada peça é classificada pela sua **caixa envolvente**:

| Grupo | Regra | Peças | Triângulos |
|---|---|---|---|
| roda da frente | centrada no eixo da frente (< 2 cm) + raios (6 vértices, diagonal > 25 cm, dentro do raio da roda) | 36 (pneu, aro, cubo, disco + 32 raios) | 4 188 |
| roda de trás | idem, eixo de trás | 42 (+ cassete de 6 carretos) | 11 866 |
| pedaleiro | centrado no eixo do pedaleiro + braços (à altura do eixo, > 10 cm) | 25 | 9 156 |
| pedal esq./dir. | **cortados dos braços**: as faces com `|y|` maior do que a do braço junto ao eixo | 1 + 1 | 422 + 422 |
| direção | tudo à frente de x = 0,40 m (forqueta, coroa, avanço, guiador, manetes, pinça da frente) | 12 | 7 695 |
| quadro | o resto (inclui corrente, desviador, pinça de trás, cabos) | 264 | 42 220 |

A soma dá exatamente os 75 969 triângulos do original. As referências **não estão escritas à mão**, são detetadas na geometria:
- **Eixos das rodas**: o centro das duas peças redondas (largura = altura) com maior diâmetro, os pneus. Sem a condição "redondas" apanhavam-se os cabos, que são mais compridos do que uma roda.
- **Pedaleiro**: o centro do prato (a maior peça redonda entre as rodas, abaixo dos eixos).
- **Eixo da direção**: PCA (SVD) dos vértices da forqueta, cujas pernas são paralelas ao eixo, com a componente lateral anulada por simetria. Dá **68,9° com a horizontal**, um ângulo de direção típico de BTT (67–70°). O pivô é o ponto do eixo mais próximo do eixo da roda da frente.
- Erros encontrados com o render de verificação e corrigidos: os raios na diagonal tinham só ~0,24 m em x e em z e ficavam no quadro. Passou a medir-se a diagonal da caixa.

**Mudança de eixos e escala**: o `.fbx` tem Z para cima, Y lateral e a frente para −X. O espaço da bicicleta é **+X frente, +Y cima, +Z direita**, com origem no chão por baixo do eixo de trás:
```
local = s · R · (p − G),   R: (X, Y, Z) → (−X, Z, Y)   (det R = +1: é uma rotação, não um espelho)
G = eixo_trás − raio · Z   (contacto da roda de trás),   s = 1,20 m / 1,413 m = 0,849
```
O modelo tinha 1,41 m entre eixos, ~1,2× uma BTT real. Cada `.obj` é exportado com a origem **no seu eixo de rotação** (centro da roda, eixo do pedaleiro, pivô da direção, eixo do pedal), e o `bike_rig.txt` diz onde fica cada eixo no espaço da bicicleta, mais o vetor do eixo da direção, (−0,360, 0,933, 0).

**Render de verificação** (`docs/fase5_pecas_lado.jpg`, `docs/fase5_pecas_34.jpg`): os `.obj` exportados são reimportados e montados com as posições do `bike_rig.txt`, com uma cor por grupo. Confirma ao mesmo tempo a separação e o rig. Ver `make bike`.

### Carregar: `ObjMesh` (Cookbook)
`src/ObjMesh.{h,cpp}`, adaptado de `ingredients/objmesh` (licença MIT no topo). Lê `v`/`vt`/`vn`/`f`, triangula as faces em leque e cria um vértice de VBO por combinação distinta "posição/UV/normal". Alterações: sem a versão com adjacência nem o centrar; devolve `nullptr` em vez de `exit(1)`; `unordered_map` em vez de `std::map` (procura O(1) em vez de O(log n) por vértice); tangentes protegidas contra UVs degenerados (o original dividia por zero).

**Tangentes**: já são geradas (atributo 3, `vec4` com a orientação da bitangente em `w`) e passadas pelo `bike.vert`, para o futuro extra de normal mapping:
```
[q1 q2] = [T B] · [[s1 s2], [t1 t2]]   →   T = (t2·q1 − t1·q2) / (s1·t2 − s2·t1),   depois Gram-Schmidt com N
```

### Hierarquia de transformações (transformações compostas)
Cada peça é desenhada com `uModel = M · L_peça`, onde **M** coloca a bicicleta no mundo e **L** é a transformação local da peça. As transformações locais são **compostas** (lidas da direita para a esquerda: primeiro roda-se a peça à volta da sua origem, que é o seu eixo, e depois leva-se esse eixo para o sítio):
```
quadro       M
roda_trás    M · T(eixo_trás) · Rz(−θ_rodas)
pedaleiro    M · T(pedaleiro) · Rz(−θ_ped)
pedal        M · T(pedaleiro) · Rz(−θ_ped) · T(pedal − pedaleiro) · Rz(+θ_ped)
direção      M · T(pivô) · R(eixo_dir, δ)
roda_frente  M · T(pivô) · R(eixo_dir, δ) · T(eixo_frente − pivô) · Rz(−θ_rodas)
```
- É uma **árvore**: a roda da frente é filha da direção (vira com o guiador e roda à volta do seu eixo), e os pedais são filhos do pedaleiro (vão na ponta do braço). Em código, `partMatrix(FrontWheel)` começa por `partMatrix(Steering)`.
- **Pedais sempre na horizontal**: herdam `Rz(−θ)` do pai e aplicam `Rz(+θ)`, logo a rotação total é a identidade e só a translação (a ponta do braço) é herdada. Medido: desvio máximo de 0,03° em relação ao quadro (arredondamento do `float`).
- **Sentidos**: com +X à frente e +Y para cima, rolar para a frente é rodar no sentido horário visto da direita (+Z), ou seja, `Rz(−θ)`. A direção roda em torno do eixo inclinado (`glm::rotate` com eixo arbitrário), que passa pelo pivô.
- **Normais**: `uNormalMatrix = (M·L)⁻ᵀ`. Como só há rotações e translações (a escala foi aplicada no `.obj`), é igual a `mat3(M·L)`, mas fica a fórmula geral.

**Matriz da bicicleta M** (assente nas duas rodas):
```
P_trás  = C(s, d)                         (contacto da roda: ver "Contacto das rodas" na Fase 6)
P_frente = C(s + L, d + L·v_d/|v|)        (L = 1,2 m; d previsto: a bicicleta aponta para onde se desvia)
f  = normalize(P_frente − P_trás)         (frente, com o pitch do terreno)
r0 = normalize(f × up),   u0 = r0 × f     (direita horizontal e "cima" perpendicular a f)
u  = u0·cos φ − r0·sin φ,   r = r0·cos φ + u0·sin φ      (inclinação φ em torno de f; + = esquerda)
M  = [ f | u | r | P_trás ]               (colunas: X, Y, Z da bicicleta e origem)
```
- Inclina-se em torno da **linha de contacto** com o chão (a origem do espaço da bicicleta está no chão), como uma bicicleta real. `u` e `r` continuam ortonormados: `u·r = −cos φ sin φ + sin φ cos φ = 0` (medido: erro < 10⁻⁶).
- Perto do fim do trilho, `P_frente` usa `Trail::pointAtExtended`, que prolonga o trilho em reta segundo a tangente final (também usado agora pelo alvo da câmara).
- **Contacto das rodas e pitch**: na Fase 5 o contacto era `P(s, d)` num só ponto, e a velocidade de pitch saltava em cada aresta do terreno. Na Fase 6 passou a ser a média do terreno numa janela; ver "Ajuste: contacto das rodas" na Fase 6.

### Animação
| Peça | Fórmula | Verificação (programa de teste) |
|---|---|---|
| Rodas | `θ += (v / r)·dt`, r = 0,378 m (rolar sem escorregar; em marcha-atrás roda ao contrário) | 1 s a 20 km/h: −14,683 rad (v/r = 14,682) |
| Pedaleiro | `θ_ped = φ / 2`, com φ = `Ride::cadencePhase` | 79 rpm a 20 km/h |
| Guiador | `δ = atan(L·κ)`, limitado a ±30°, filtro de 1.ª ordem (τ = 0,2 s) | curva de 21,8 m: 3,1° (teoria 3,1–3,2°) |
| Inclinação | `φ = atan(v²·κ / g)`, limitada a ±35°, filtro (τ = 0,3 s) | 10/20/30/40 km/h: 2,1/8,1/17,6/29,1° (teoria 2,1/8,2/18,0/29,9°) |

- **Cadência partilhada**: a fase da pedalada passou da `Camera` para o `Ride` (`cadencePhase`, 2π a cada 2,1 m de distância, em [0, 4π)). O bobbing usa `sin(φ)` (2× por volta, um impulso de cada perna) e o pedaleiro `φ/2` (1 volta), por isso o "sobe e desce" da vista condiz com as pedaladas. As medições do bobbing da Fase 4 repetiram-se iguais depois da mudança.
- **Curvatura κ** (`Trail::curvatureAt`): curvatura horizontal com sinal do trilho, a meio da bicicleta. É a variação do rumo entre `s − 3 m` e `s + 3 m`, `atan2(cross.y, dot)/6 m`, positiva para a esquerda (com +X à frente e +Z à direita, `cross(X, −Z).y = +1`). Com o desvio lateral soma-se a curvatura do desvio: o rumo relativo ao trilho é `ψ = atan(v_d/v)` e `dψ/ds = (dψ/dt)/v`.
- **Guiador**: o modelo cinemático da bicicleta (rodas sem escorregar, centro de rotação no prolongamento do eixo de trás) dá `tan δ = L·κ`. Com L = 1,2 m, mesmo a curva mais apertada (21 m) só pede 3°, e é por isso que o guiador quase não mexe. Os ±30° só contam com desvios bruscos (A/D).
- **Inclinação**: em equilíbrio numa curva, a resultante do peso `m·g` e da força centrípeta `m·v²·κ` tem de passar pelo contacto das rodas, logo `tan φ = v²κ/g`. Os pequenos desvios em relação à teoria na tabela são o filtro ainda a convergir (o raio muda ao longo da curva).
- Os filtros usam `1 − e^(−dt/τ)` como os da Fase 3: inclinação após 3 s de curva a 30 km/h = 17,555 / 17,547 / 17,538° a 30 / 60 / 144 FPS. Quando `s` salta (Backspace, loop, `--follow`) fazem *snap* para o valor alvo. Em pausa, a bicicleta fica como está (não se endireita).
- **Desvio lateral (Fase 4)**: a bicicleta usa o mesmo `d` (roda de trás em `P(s, d)`); a da frente usa o `d` previsto, por isso, ao carregar em A/D, a bicicleta vira e o guiador acompanha.

### Câmaras
- **1.ª pessoa com bicicleta** (`Camera::followTrail(…, &bike)`): os olhos ficam presos à bicicleta, em `(0,30; 1,50; 0)` no espaço dela (por cima do tubo superior, 0,75 m atrás do pivô da direção). A direção do olhar é a da Fase 3 (alvo `P(s + 8 m)`, suavizado), mais **5° para baixo** e **FOV de 70°** (60° na câmara do enunciado), para se ver o guiador, a suspensão e o topo do pneu da frente (ver `docs/fase5_primeira_pessoa.jpg`). Com 60° e o olhar a −12° o pneu ficava fora da imagem.
- **Inclinação da vista**: a vista inclina **50%** da bicicleta (`leanFollow`). Inclinar 100% (até 35°) enjoa; 50% ainda dá a sensação de curva. É feito no `view()` rodando o "cima" do `lookAt` em torno de `front` (Rodrigues; `up' = up·cos ρ − right·sin ρ`).
- **Não reintroduz tremor**: medido no trilho todo a 20 km/h, sem bobbing. A posição do olho na bicicleta é até mais suave do que `P(s) + 1,7 m` (aceleração vertical máxima de 38 contra 61 m/s²), porque o olho está entre os dois contactos e não por cima de um só. O pitch do olhar fica igual (p99 de 8,9 contra 8,3 °/s²) e o roll da vista é suave (máximo de 5,9 °/s²).
- **near**: 0,1 m chega. As peças mais próximas do olho (avanço e guiador) estão a mais de 0,6 m.
- **3.ª pessoa** (`Camera::followBike`, **nova**): o alvo é o centro da bicicleta, `M·(0,6; 0,8; 0)`, 1 m à frente. A posição desejada fica a 4 m do centro, para trás (rumo horizontal) e 18° acima. A câmara segue-a com um filtro de 1.ª ordem (τ = 0,3 s), e por isso não treme com o pitch do quadro e acompanha as curvas "por fora", de forma suave. Faz *snap* quando a bicicleta salta (> 20 m). Nunca entra no terreno (`y ≥ heightAt + 0,5 m`). O rato orbita a câmara (yaw ±180°, pitch −15° a +60°) e, como a cabeça na 1.ª pessoa, volta ao sítio ao fim de 1,5 s sem mexer.
- **Teclas**: **V** alterna 1.ª ↔ 3.ª pessoa (só com a câmara do trilho; na livre não faz nada). **Tab** continua a alternar trilho ↔ livre e volta à vista do trilho escolhida com V. **N** mostra/esconde a bicicleta; escondida, a 1.ª pessoa volta à câmara do enunciado. W/S/A/D conduzem nas duas vistas do trilho. V e N não estavam atribuídas (confirmado na tabela `kBindings`).

### Desenho (`shaders/bike.{vert,frag}`)
Phong com a mesma luz, o mesmo sol e o mesmo nevoeiro (`fogColor()` da skybox) do terreno. A cor vem da **Base_Color**. Os mapas Roughness e Metallic do modelo (feitos para PBR) só ajustam o especular:
```
expoente  = mix(96, 6, rugosidade)                     (rugoso → brilho largo e fraco)
cor_spec  = mix(0,04, albedo, metálico) · (1 − 0,8·rugosidade)
difusa    = albedo · (1 − 0,6·metálico)                (o metal quase não difunde)
```
- **Sem back-face culling** na bicicleta: o modelo tem peças finas (raios, cabos) cujas faces se veem dos dois lados. No fragment shader, `if (!gl_FrontFacing) N = −N`.
- Texturas nas unidades 0–2; o cubemap continua na 3 (ver Fase 4).
- Custo: 76 k triângulos, 7 draw calls (o terreno tem 2,1 M). Os FPS com a bicicleta ainda não foram medidos numa sessão interativa (ver o título da janela).
- **Limitação**: não há sombras, por isso a bicicleta não tem sombra no chão (fica para o extra de shadow mapping, cap. 8 do Cookbook).

### Opções novas (screenshots)
`--speed kmh` (velocidade do ciclista; em pausa só serve para a inclinação), `--view first|third`, `--no-bike`. `docs/fase5_primeira_pessoa.jpg` (meio do trilho, 20 km/h), `docs/fase5_terceira_pessoa_curva.jpg` (curva mais apertada, 21 m de raio, a 30 km/h: 17,6° de inclinação), `docs/fase5_pecas_lado.jpg` e `docs/fase5_pecas_34.jpg` (render das peças).

---

## Fase 6: menu, transição, pausa e livery

### Ajuste: contacto das rodas (pitch sem solavancos)
**Problema** (Fase 5): o terreno desenhado é linear por triângulos (células de 10 m). Não tem degraus, mas a **inclinação** muda de repente em cada aresta. Com a altura de contacto de cada roda lida num único ponto, a **velocidade** de pitch da bicicleta saltava quando uma roda passava uma aresta. Isso via-se como solavancos na 3.ª pessoa.

**Comparação** (programa de teste, trilho todo, 20 km/h, 60 FPS). "Pneu" = distância mínima ao terreno do arco inferior do pneu (25 pontos em ±27°), com sinal:

| Altura de contacto | pitch do quadro, acel. angular p99 / máx. | 3.ª pessoa, p99 / máx. | pneu acima do chão p99 / máx. | pneu dentro do chão p99 / máx. |
|---|---|---|---|---|
| 1 ponto (Fase 5) | 190 / 2889 °/s² | 18,7 / 258 °/s² | 0 / 0 mm | 0 / 9 mm |
| máximo em ±0,18 m, 5 amostras | 197 / 2534 | 18,8 / **366** | **32 / 45 mm** | 0 / 3 mm |
| "disco a rolar" em ±0,30 m (`max(h + √(r²−u²)) − r`) | 201 / 2233 | 19,4 / 192 | 5 / 12 mm | 0 / 6 mm |
| **média em ±0,5 m, 11 amostras** (escolhida) | **115 / 418** | **13,7 / 67** | **1 / 21 mm** | **2 / 33 mm** |
| média em ±1,0 m, 21 amostras | 76 / 220 | 13,6 / 56 | 4 / 44 mm | 6 / 62 mm |

- **O máximo numa janela pequena (a primeira ideia) não resolve**: não há degraus para "saltar", e o máximo de várias retas continua a ter vincos. Pior, numa encosta escolhe sempre o ponto mais acima: com 20% de declive, 0,18 m × 0,2 ≈ 3,6 cm, e a roda ficava a flutuar até 4,5 cm.
- O **disco a rolar** é a geometria exata de uma roda rígida, mas uma roda de 0,38 m só arredonda um vinco ao longo de poucos cm (r·Δθ). Quase não suaviza.
- **A média (filtro "caixa") resolve**: a média numa janela de largura w de uma função linear por troços tem **derivada contínua**, porque cada vinco passa a ser uma parábola com largura w. A velocidade de pitch deixa de saltar. Com ±0,5 m, o pico de aceleração angular do quadro cai 7× e o da 3.ª pessoa 4×. O pneu fica a ±2 mm do chão em 99% do tempo, e no máximo 2 cm acima ou 3 cm dentro do chão, nos vincos mais vincados. Isto é da ordem do que um pneu de BTT real se deforma, e a relva esconde-o. Janelas maiores suavizam mais, mas enterram mais o pneu (±1 m: até 6 cm).
- Custo: 11 amostras × 2 rodas por frame (`pointAtExtended` + `surfaceHeightAt`), desprezável.
- A inclinação, o guiador e os pedais deram as mesmas medições da Fase 5 (inclinação a 30 km/h: 17,6°; FPS 30/60/144: 17,555/17,547/17,538°). No fim do trilho, a bicicleta faz 0,45° com a tangente final (era 0,00°), porque a janela da roda da frente passa o fim e usa a reta prolongada.

### Livery da bicicleta (tecla U)
A Base_Color da bicicleta foi repintada com as cores da UBI. O quadro fica azul UBI (#0C2950), mantendo o micro-sombreado da textura, e o verde-lima do resto (selim, avanço, espigão) passa a branco. Há autocolantes no tubo inferior (símbolo da UBI + "UBI" e o nome por extenso), no tubo superior ("53702 · 54584") e na forqueta (símbolo azul). O ficheiro é `assets/bike/bike_base_color_ubi.png`; a original ficou em `bike_base_color_original.jpg`, e a tecla **U** (ou `--no-livery`) alterna entre as duas.

**Como foi feita** (`tools/livery_bike/`, 3 passos; os comandos estão no topo de cada script). É a mesma técnica da livery do avião do Trabalho 2:
1. **`1_exportar_triangulos.py`** (Blender/bpy): exporta, de cada triângulo do `.fbx`, a posição 3D dos vértices, as UVs e as normais. Agora corre com `blender -b -P … -- <fbx> tris.npz` (argumentos depois de `--`) e também com o `bpy` como módulo Python. Testado com o Blender 5.3: 75 969 triângulos.
2. **`2_bake_posicoes.py`** ("bake" em espaço UV): rasteriza cada triângulo **na textura** (2048², nas suas coordenadas UV) e, em cada texel coberto, guarda por coordenadas baricêntricas a **posição 3D**, a normal e a peça (componente ligada da malha) desse ponto da superfície:
   ```
   texel (x, y) dentro do triângulo UV  →  (w0, w1, w2) baricêntricas
   P(texel) = w0·P0 + w1·P1 + w2·P2,     N(texel) = w0·N0 + w1·N1 + w2·N2
   ```
   O resultado é um "mapa de posições": para cada píxel da textura, onde é que ele fica na bicicleta.
3. **`3_pintura.py`**: pinta **em 3D** usando esse mapa. Um autocolante é uma imagem projetada **ao longo de um tubo**: para cada texel da peça certa, com a normal virada para o lado certo, calcula-se `t = (P − c)·d` (ao longo do eixo do tubo) e `s = (P − c)·perp` (na perpendicular), e lê-se a imagem em `(t/w + ½, −s/h + ½)`. Faz-se nos dois lados, com o texto espelhado do lado +Y para se ler sempre da frente para trás.
   - **Porque é que é preciso**: o atlas de UVs do modelo está partido em ilhas rodadas e com escalas diferentes. Pintar diretamente na textura 2D deixaria o texto torto, cortado ou esticado. Projetado em 3D, o texto fica direito na bicicleta, seja qual for a disposição das UVs.
   - No fim, uma margem de 8 texels à volta das ilhas UV (cópia do texel mais próximo): os mipmaps leem os vizinhos, e sem a margem apareceriam riscos escuros nas costuras.
- A textura foi integrada **sem alterações** (o mesmo SHA-1 que o ficheiro original), e continua em PNG para não perder a nitidez das letras. Usa as mesmas UVs dos `.obj` exportados na Fase 5 (90% dos texels são iguais aos da original; só mudam as zonas pintadas).
- **Licenças**: a fonte é a Inter (Black Italic), com a SIL Open Font License 1.1 (`tools/livery_bike/OFL.txt`). O **logótipo da UBI** pertence à Universidade da Beira Interior e **não tem licença aberta**: é usado só neste trabalho académico de uma UC da própria UBI. Quem reutilizar o projeto deve voltar à textura original. Está registado em `assets/bike/CREDITOS.txt`.
- Os passos 2 e 3 precisam do `scipy` (acrescentado a `tools/requirements.txt`). Os ficheiros intermédios (`*.npz`) estão no `.gitignore`.

### Texto e UI (`src/Font.{h,cpp}`, `src/UI.{h,cpp}`, `shaders/ui.*`)
Serve os menus desta fase e vai servir o HUD da fase seguinte.

**Texto com stb_truetype** (`src/stb/stb_truetype.h` v1.28, da mesma família do stb_image, domínio público/MIT):
- O ficheiro TTF/OTF é lido para memória. Para cada **tamanho em píxeis** pedido, `stbtt_PackFontRanges` rasteriza os glifos e empacota-os num **atlas** (uma textura `GL_R8` em que o canal R é a cobertura). O atlas cresce de 256² até caber. Glifos incluídos: ASCII, Latin-1 (acentos portugueses, "·"), pontuação geral (travessões, aspas curvas, "•", "…") e setas.
- **Um atlas por tamanho** (com cache): um glifo rasterizado a 20 px e esticado para 40 px fica desfocado, e encolhido fica serrilhado. Como a UI escala com a janela e o Retina tem 2× píxeis, cada tamanho é feito uma vez e guardado; ao redimensionar criam-se os novos (a cache é limpa a partir de 24 tamanhos).
- **Oversampling 2×2** abaixo de 40 px: o glifo é rasterizado com o dobro da resolução e a filtragem bilinear posiciona-o com precisão de sub-píxel. O texto pequeno fica mais nítido e não "salta" 1 píxel. A linha de base é arredondada ao píxel.
- Cada carácter é um quad (`stbtt_GetPackedQuad`) com as UVs do atlas. O texto é UTF-8 (descodificado em `Font::decodeUtf8`).
- **Limitação**: o stb_truetype só lê o kerning da tabela antiga `kern`, e a Inter 4 tem o kerning na tabela `GPOS` (OpenType), por isso não há kerning. Nota-se pouco, exceto em pares como "eT" no título em itálico.
- **Fontes**: Inter Regular e Bold (`assets/fonts/`, da release oficial v4.1, `github.com/rsms/inter`) e a Black Italic dos autocolantes, para o título. Licença **SIL Open Font License 1.1** (`assets/fonts/OFL.txt`; permite redistribuir com o programa).

**Projeção e coordenadas**: tudo em **píxeis do framebuffer** (no Retina, 2× os pontos da janela), com a origem no canto superior esquerdo e o y para baixo:
```
P_ui = ortho(0, largura_fb, altura_fb, 0)          → 1 unidade = 1 píxel
escala = altura_fb / 900   (tamanhos em "pontos de desenho" × escala)
```
Os tamanhos escalam com a altura da janela, por isso a UI mantém as proporções ao redimensionar. O rato (`Input::cursorPos`) vem em pontos da janela e é convertido para píxeis do framebuffer (`× fb/janela`), as mesmas coordenadas da UI.

**Retângulos de cantos arredondados** (painéis, botões, sombras): cada um é um quad, e o fragment shader calcula a **distância com sinal** (SDF) à caixa arredondada, com meia-dimensão `b` e raio `r`, no ponto `p` relativo ao centro:
```
q = |p| − b + r
d = length(max(q, 0)) + min(max(q.x, q.y), 0) − r          (d < 0 dentro, em píxeis)
alpha = 1 − smoothstep(−f/2, f/2, d)
```
Com `f` = 1 px é uma borda com antialiasing, sem MSAA. Com `f` grande (30–40 px) é uma **sombra suave** (o quad cresce `f` para fora). Os painéis são semitransparentes com **alpha blending** (`cor = α·src + (1−α)·dst`), desenhados depois da cena, sem depth test nem culling.

**Um só shader e lotes** (*batching*): texto e retângulos usam o mesmo programa e o mesmo VBO. Cada vértice traz `(pos, uv, cor, forma)`, e `forma.w = 0` indica texto. A UI é feita em modo imediato: `begin()`, depois `rect`/`text`/`button` (só acrescentam vértices) e `end()`. Só se faz um draw call quando muda o atlas (cada tamanho de letra é uma textura), por isso um menu inteiro custa 2–4 draw calls. O VBO é `GL_STREAM_DRAW` porque é refeito a cada frame. Uma textura branca 1×1 fica ligada nos lotes só de retângulos (o driver do macOS avisa se a unidade estiver vazia).

**Botões** (normal / hover / pressionado): hover quando o rato está por cima; pressionado enquanto o botão do rato está em baixo e o clique **começou** nesse botão. O "clique" conta quando o botão do rato é **largado** dentro do botão onde começou, como nos sistemas operativos: carregar e arrastar para fora cancela. Cliques rápidos (carregar e largar dentro do mesmo frame) não se perdem, porque `Input::mouseClicked` guarda o evento até ser lido.

**Cursor**: no jogo continua preso e invisível (`GLFW_CURSOR_DISABLED`, movimento ilimitado para a câmara). Nos menus fica livre e visível (`GLFW_CURSOR_NORMAL`, `Input::setCursorCaptured`). Ao prender de novo, o primeiro delta do rato é ignorado, senão a câmara dava um salto do tamanho do movimento feito no menu.

Testado num programa à parte (FBO 1600×900): acentos, travessão, setas, cantos arredondados, sombra, os 3 estados dos botões, texto a 14 pt e alinhamento à direita; `glGetError` = 0.

### Máquina de estados (`src/GameState.{h,cpp}`)
```
             Iniciar trilho              fim (2,5 s)
   MENU  ------------------>  TRANSIÇÃO  ----------->  JOGO  <--- Esc / Continuar ---+
    ^    (clique ou Enter)       ^                       |                           |
    |                            |                       +---- Esc -----------> PAUSA
    |                            +------------------ Recomeçar trilho ---------------+
    +---------------------------------------------- Menu inicial -------------------+
                                                     (Sair: fecha a app)
```
| de \ para | menu | transição | jogo | pausa | fim (Fase 7) |
|---|---|---|---|---|---|
| menu | – | sim | – | – | – |
| transição | – | – | sim | – | – |
| jogo | – | – | – | sim | sim |
| pausa | sim | sim | sim | – | – |
| fim | sim | sim | – | – | – |

- `GameState::go(to)` só aceita as transições da tabela e devolve `false` nas outras. Assim, por exemplo, um Esc durante a transição ou um Enter durante o jogo não fazem nada, sem `if`s espalhados pelo `main`. Testado à parte: a tabela acima saiu do próprio código, e a sequência menu → transição → jogo → pausa → recomeçar → jogo → pausa → menu é aceite, enquanto menu → jogo e transição → pausa são recusadas.
- Cada estado decide quatro coisas. Se a **simulação** anda: só no JOGO (no menu a bicicleta está parada no início, e a pausa congela-a). **Quem controla a câmara**: apresentação no MENU, interpolação na TRANSIÇÃO, câmara de jogo no JOGO, vista de cima na PAUSA. Se o **cursor** está preso (JOGO, TRANSIÇÃO) ou livre (MENU, PAUSA). E **que UI** se desenha por cima.
- **Teclas por estado**: as de jogo (Tab, V, P, +/−, W/S/A/D, Espaço, Backspace, L) só contam no JOGO. O `Input::wasPressed` vem sempre primeiro no `&&`, para **consumir** o evento mesmo fora do jogo; senão um P carregado no menu ficava guardado e disparava ao entrar no jogo. As de visualização (K, U, F, R, H, M, T, G, B, N) contam sempre.
- `make run` abre o MENU. Os screenshots de jogo (`--screenshot`, `--follow`, …) vão diretos para o JOGO, como até à Fase 5. Em modo screenshot, o teclado e o rato são ignorados (`Input::setEnabled(false)`): a janela ganha o foco ao abrir e uma tecla carregada nesse momento mudava a imagem (aconteceu uma vez, um F pôs o screenshot em wireframe).

### Menu inicial (`src/Menus.{h,cpp}`, `Camera::showcase`)
- **Painel à esquerda** (semitransparente, cantos arredondados, sombra): o título "BikeTrail" (Inter Black Italic, a fonte dos autocolantes), "Computação Gráfica — UBI", os **controlos** e o botão **"Iniciar trilho"** (clique ou Enter). Os controlos são **lidos do módulo Input** (`Input::keysInGroup("Câmara")`, `"Trilho"`, `keyHelp(Action::Menu)`), a mesma tabela da ajuda (H), por isso nunca ficam desatualizados. As descrições encolhem (até 12 pt) se não couberem na largura. Os textos da tabela passaram a UTF-8 com acentos e setas (← ↑ → ↓). Na consola, o alinhamento conta caracteres e não bytes.
- **À direita**: a cena real (terreno, skybox, livery), com a bicicleta **parada no início do trilho** (s = 0). O `Ride` não anda no menu.
- **Câmara de apresentação** (`CameraMode::Showcase`): do **lado direito** da bicicleta, 28° para a frente, a 4,2 m do centro do quadro, quase à altura dele (2° acima) e com FOV de 32° (tele, como uma fotografia de produto). O ângulo **balança devagar**, ±14° com um período de 40 s, como nos menus dos jogos de corridas. Foram comparadas 6 variantes (lado, ângulo, altura). O lado direito é o que o sol ilumina (vem de sudoeste) e o da transmissão; com a câmara baixa, o fundo são as colinas e o céu, e não o chão. Os autocolantes "UBI" e "53702 · 54584" leem-se bem.
- **Enquadramento desviado (lens shift)**: para a bicicleta ficar centrada na parte do ecrã à direita do painel, a projeção é **transladada no clip space**:
  ```
  P' = T(Δ, 0, 0) · P        →  x_ndc' = x_ndc + Δ
  Δ = 2·c/largura − 1,       c = centro (px) da zona livre = (fim do painel + largura)/2
  ```
  Ao contrário de rodar a câmara, isto não muda a perspetiva: a bicicleta é vista de frente, só aparece deslocada na imagem. É o mesmo que o "shift" das objetivas de arquitetura. Como Δ vem do retângulo do painel, acompanha o redimensionamento da janela (testado com janelas de 900×600 e 1600×700, opção `--size`).
- `docs/fase6_menu.jpg`.

### Transição menu → jogo (`src/CameraTransition.{h,cpp}`)
Ao carregar em "Iniciar trilho", o menu desvanece em 0,4 s (alpha de 1 → 0, sem rato) e a câmara desliza em **2,5 s** da vista de apresentação para a câmara de jogo (a vista escolhida com V; por omissão, 1.ª pessoa). Só no fim é que o ciclista arranca.

**Pose** = posição + orientação (quaternião câmara → mundo) + FOV + lens shift (`CameraPose`). `Camera::pose()` lê-a, a partir da mesma base que o `glm::lookAt` constrói (`f`, `s = f × up`, `u = s × f`; a rotação tem as colunas `(s, u, −f)` e `glm::quat_cast` converte-a). `Camera::setPose()` impõe-a: a view passa a usar o "cima" do próprio quaternião, por isso um eventual roll a meio do slerp é desenhado tal como é.

**Pose final sem salto**: é calculada correndo a **própria câmara de jogo** numa cópia (`Camera target = camera; target.followTrail(…)` ou `followBike`), com o ciclista já no início e parado. No fim, `B(1) = P3` e `slerp(q0, q3, 1) = q3`, e a câmara de jogo, que faz *snap* ao entrar no modo, começa exatamente nessa pose.

**Tempo com ease-in-out**:
```
u(t) = smoothstep(0, 1, t/T) = 3x² − 2x³,   x = t/T,  T = 2,5 s
```
A derivada é nula em `x = 0` e `x = 1`: a câmara arranca e pára devagar, sem esticões.

**Posição — Bézier cúbica**:
```
B(u) = (1−u)³ P0 + 3(1−u)² u P1 + 3(1−u) u² P2 + u³ P3
P0 = pose do menu,   P3 = pose de jogo
P1 = P0 − f·0,6·b + up·h,   P2 = P3 − f·b + up·h        (f = direção horizontal do olhar no fim)
h = max(0,25·L, 1,5 m),   b = max(L/3, 3 m),   L = |P3 − P0|
```
`B(0) = P0` e `B(1) = P3`, e a tangente no fim vem de P2, ou seja, de trás e de cima. A câmara "encaixa" atrás do ciclista a andar para a frente. Os mínimos absolutos existem porque do menu para a 1.ª pessoa a distância é curta (4,4 m): com P1 e P2 a 1/3 do caminho, a câmara passava rente ao guiador a olhar para a relva (foi a primeira versão).

**Sem atravessar o terreno**: no início, a curva é amostrada em 64 pontos com `Terrain::heightAt`. Se algum ficar a menos de 1 m do chão, P1 e P2 sobem `2 × (1 m − folga)` (a meio, a curva só sobe 3/4 do que sobem os pontos de controlo) e repete-se, até 8 vezes. Na transição do início do trilho: **folga mínima de 1,55 m, 0 ajustes** (é impressa na consola). Em cada frame há ainda um *clamp* de segurança a 0,3 m do chão, para o que fica entre amostras.

**Orientação — quaterniões com `glm::slerp`**:
```
q(u) = slerp(q0, q3, u) = q0 (q0⁻¹ q3)^u = [sin((1−u)θ) q0 + sin(uθ) q3] / sin θ,    cos θ = q0·q3
```
**Porque slerp e não interpolar ângulos de Euler** (yaw, pitch, roll):
- **Caminho mais curto**: interpolar cada ângulo à parte não segue o arco mais curto entre as duas orientações. Por exemplo, de yaw 170° para −170° a interpolação passa por 0° e roda **340°** em vez de 20°. O slerp roda sempre pelo arco mais curto à volta de **um eixo fixo**; o glm troca o sinal de um dos quaterniões se `q0·q3 < 0`, porque q e −q são a mesma rotação.
- **Velocidade angular constante**: o slerp percorre o arco do grande círculo na esfera dos quaterniões unitários a velocidade constante. Interpolar os três ângulos dá uma rotação composta cuja velocidade e eixo mudam ao longo do caminho.
- **Gimbal lock**: perto de pitch ±90°, yaw e roll passam a rodar em torno do mesmo eixo. A interpolação de Euler dá então rotações bruscas e a direção da câmara fica mal definida. Os quaterniões não têm esta singularidade.
- O FOV (32° → 70°) e o lens shift (Δ → 0) interpolam-se linearmente com o mesmo `u`. A bicicleta desliza da metade direita para o centro ao mesmo tempo que a câmara se aproxima.

**Arranque**: no fim da transição, `Ride::startRamp(3 s)`. No modo automático, a velocidade é `v_auto · smoothstep(t/3 s)`, ou seja, sobe de 0 até 20 km/h em 3 s com aceleração nula no início e no fim. O bobbing acompanha, porque a amplitude depende da velocidade.

Sequência (0 %, 25 %, 50 %, 75 %, 100 %): `docs/fase6_transicao_sequencia.jpg`; meio: `docs/fase6_transicao.jpg` (`--screenshot-transition f.jpg [--transition-at x]`).

### Menu de pausa (Esc) e vista de cima (`CameraMode::TopDown`, `src/TrailMap.{h,cpp}`)
- **O Esc deixa de sair da app**: no JOGO abre a PAUSA e congela a simulação (o `Ride` só anda no estado JOGO); na PAUSA, o Esc volta ao jogo. Sai-se com o botão "Sair". O Espaço continua a ser o "parar" rápido dentro do jogo, sem menu.
- **Painel** (à esquerda, centrado na vertical): o **resumo** e os botões **Continuar** (principal; também Esc), **Recomeçar trilho**, **Menu inicial** e **Sair**.
  - O resumo mostra a distância (posição no trilho / comprimento, em km, com vírgula decimal), a percentagem e uma barra de progresso no mesmo azul do trilho percorrido no mapa, o tempo a andar (mm:ss), a velocidade média e a altitude.
  - **Tempo** e **odómetro** só contam no JOGO, com o ciclista a andar (sem Espaço nem fim do trilho). A velocidade média é odómetro / tempo; o odómetro conta as voltas (L) e a marcha-atrás. Zeram com Backspace, "Recomeçar" e "Menu inicial".
- **Continuar**: ao abrir a pausa guarda-se uma **cópia da câmara de jogo** (`savedCamera = camera`), e ao continuar ela é reposta. A câmara volta exatamente ao que era, com a suavização, a 3.ª pessoa e mesmo a câmara livre, sem saltos.
- **Recomeçar trilho**: o ciclista volta ao início e faz-se de novo a **transição** (Bézier + slerp), agora a partir da vista de cima. Testado, forçando o caminho num build temporário: um voo de 11,0 km, com uma folga mínima ao terreno de 179 m e 0 ajustes, até à 1.ª pessoa no início. O painel desvanece em 0,4 s com os valores que tinha. O nevoeiro (desligado na vista de cima) volta aos poucos com o mesmo `u` da câmara: sem isso, a 12 km de altura a imagem ficava de repente branca.
- **Menu inicial**: volta ao MENU, com a bicicleta parada no início e a câmara de apresentação.

**Fundo da pausa: a mesma cena com outra view/projection.** A câmara `TopDown` (já prevista no `enum` desde a Fase 3) olha **na vertical** para o ciclista, com projeção **ortográfica**:
```
view = lookAt(c + (0, H, 0), c, up = (0, 0, −1))      norte (−Z) para cima, este (+X) à direita
proj = ortho(−h·aspect, h·aspect, −h, h, 1, H + 3000)  (h = meia altura da janela, em metros)
proj' = T(Δ, 0, 0) · proj                              (lens shift: centrado na zona livre do ecrã)
```
- Não há nada "de mapa" no terreno: é o mesmo `terrain.render()`, com os mesmos shaders, a skybox e a bicicleta. Só mudam as duas matrizes (e o nevoeiro, que fica desligado para se ver tudo). No `lookAt` o "cima" não pode ser o Y do mundo, porque é paralelo ao olhar e o produto externo daria zero; por isso usa-se o norte.
- **Ortográfica e não perspetiva**: x e y no ecrã são proporcionais a x e z no mundo, sem encolher com a distância, por isso as distâncias leem-se à mesma escala em todo o mapa. Os declives aparecem só pelo sombreado de Phong (o sol de sudoeste realça o relevo).
- **Centrada no ciclista, com o trilho todo visível**: a meia altura `h` é a menor que cumpre `|dz| ≤ 0,9·h` e `|dx| ≤ 0,9·w·h·aspect` para todas as amostras do trilho, onde `w` é a meia largura (em NDC) da zona à direita do painel e `(dx, dz)` o afastamento ao ciclista. O lens shift põe o ciclista no centro dessa zona (o mesmo cálculo do menu inicial).
- **Altura H** = `h / tan(15°)`: a altura a que uma **perspetiva** de 30° veria a mesma área ao nível do chão. A projeção é ortográfica, mas a `pose()` da câmara é a dessa perspetiva equivalente. Assim, a transição "Recomeçar" (que interpola perspetivas) começa praticamente na mesma imagem.
- **Esta é a base do minimapa do HUD**: o minimapa vai ser esta mesma câmara num segundo viewport pequeno.

**`TrailMap` — o trilho "como num mapa"**, desenhado no mundo por cima do terreno (sem depth test, com blending):
- O trilho é uma linha grossa (faixa de triângulos no plano XZ, com a perpendicular média nos cantos para não abrir buracos nas curvas). A parte **percorrida** é azul e a que **falta** é branca, com um **contorno** escuro para contrastar com a relva. Há um disco verde no início, um vermelho no fim e uma **seta** amarela na posição e direção do ciclista (a direção é a da bicicleta).
- **Larguras em píxeis**: a espessura é dada em píxeis (linha de 7 px, contorno de 3 px, seta de 34 px) e convertida para metros com a escala da ortográfica, `m/px = 2h / altura do framebuffer`. A linha tem sempre a mesma espessura no ecrã, seja qual for o zoom, e por isso a malha é refeita sempre que se desenha (cerca de 2 mil triângulos, com 1 ponto por píxel do trilho). As linhas `GL_LINES` do core profile do Mac só têm 1 px; por isso usam-se triângulos.
- A fronteira entre percorrido e por percorrer usa a **fração** do comprimento. O trilho assente mede-se em s 3D e o ciclista em s da spline, e as duas diferem cerca de 0,2%.

- `docs/fase6_pausa.jpg` (`--screenshot-pause f.jpg`): o ciclista a 40% do trilho. O resumo deste screenshot supõe que andou desde o início em piloto automático (20 km/h), porque num screenshot não há tempo real a contar.

---

## Fase 7: HUD

### Regras gerais
- O HUD só aparece no estado **JOGO**. Entra com um fade de 0,5 s sempre que se entra no jogo (fim da transição, voltar da pausa) e esconde-se no menu, na transição e na pausa. Usa a UI da Fase 6 (Inter, painéis semitransparentes de cantos arredondados, azul UBI), em píxeis do framebuffer e com a escala `altura/900`, por isso adapta-se à janela e ao Retina.
- Com as duas teclas novas, a lista do menu inicial deixou de caber: o Esc e o "Rato" ficavam por baixo do botão. Agora a altura das linhas (e o tamanho da letra, entre 11 e 16 pt) é calculada a partir do espaço entre o título e o botão e do número de teclas. Acrescentar teclas à tabela já não faz a lista transbordar (testado com janelas de 1280×800 e 1000×620).
- Teclas novas (grupo "HUD", aparecem na lista do menu inicial e no H): **I** mostra/esconde o HUD todo; **O** alterna o minimapa entre rumo para cima e norte para cima. Confirmado na tabela `kBindings`: I e O não estavam atribuídas. A Fase 1 usava C, que estava livre, mas I ("interface") e O ("orientação") são mais fáceis de lembrar.
- Opções: `--no-hud`, `--north-up`, `--minimap-hz x`, `--screenshot-hud f.jpg` (jogo com HUD, ciclista a 40% do trilho ou no `--follow`) e `--bench`.

### 1. Minimapa circular por FBO, com bússola (`src/Minimap.{h,cpp}`, `Hud::drawMinimap`)
**Render-to-texture.** A vista de cima (a mesma câmara da pausa: `lookAt` na vertical com o norte para cima e projeção **ortográfica**, aqui com 760 m de lado, centrada no ciclista) é desenhada para um **Framebuffer Object** com:
- uma **textura de cor** `GL_RGBA8` de 512², com mipmaps (é o que se vai ler depois);
- um **renderbuffer de profundidade** de 24 bits (só se usa durante o desenho; nunca se lê, por isso não precisa de ser textura).

`glBindFramebuffer` desvia o desenho para o FBO (viewport 512²). No fim volta-se ao framebuffer 0 (o ecrã), repõe-se o viewport e a cor de fundo, e geram-se os mipmaps (`glGenerateMipmap`). Depois a UI desenha essa textura **num círculo**.

**Porque é melhor do que um segundo viewport direto no ecrã:**
- **Recorte circular com borda suave**: um viewport (e o scissor) é sempre retangular. Com a textura, o fragment shader da UI faz `alpha = 1 − smoothstep(−1, 1, |p| − r)`, um círculo com antialiasing.
- **Resolução própria**: 512², independente da janela, e com mipmaps, porque o círculo no ecrã é mais pequeno do que a textura e assim não cintila.
- **Atualizar menos vezes**: entre atualizações, a textura guardada continua a ser mostrada. Com um viewport direto, o terreno teria de ser redesenhado em todos os frames.
- **Rotação e deslocamento ao mostrar**: o mapa é renderizado sempre com o **norte para cima**. O heading-up (rodar o mapa) e o pequeno deslocamento do ciclista desde a última atualização fazem-se nas **UV**, a cada frame (`UI::imageCircle`). A rotação de UV é afim, por isso basta rodar as UV dos 4 cantos do quad e a GPU interpola:
  ```
  uv(canto) = uvCentro + R(−ângulo) · (dx, −dy) · (raio_uv / raio_px)
  uvCentro  = (0,5; 0,5) + (x_atual − x_FBO, −(z_atual − z_FBO)) / lado
  ```
  O mapa roda e anda suave mesmo atualizado a 20 Hz: a 20 km/h, o ciclista anda 0,28 m entre atualizações, e com o deslocamento compensado isso não se vê.

**No minimapa**: o terreno (com a máscara do trilho), o trilho completo (`TrailMap` da pausa: o percorrido a azul e o que falta a branco), e no centro uma **seta** com a direção do ciclista. A seta é desenhada pela UI a cada frame e não no FBO, para rodar suave.

**Bússola** (anel à volta do mapa): N/E/S/O (o N a vermelho), marcas a cada 30°, e por cima o **rumo** no formato "NE 47°" (rosa dos ventos de 8 pontos: N, NE, E, SE, S, SO, O, NO).
```
rumo = atan2(f.x, −f.z)            (graus, 0 = norte, sentido horário; f = direção da bicicleta)
heading-up: o mapa e o anel rodam de −rumo  → a direção do ciclista fica sempre para cima
north-up:   mapa e anel fixos (N em cima)   → roda a seta, de +rumo
o rumo b aparece no ecrã no ângulo (b − rotação) a partir de cima: posição = c + r·(sin, −cos)
```
Verificado nos screenshots: em heading-up com rumo NE 27°, o N aparece 27° à esquerda do topo. Em north-up com rumo 347°, o eixo da seta mede ~346° (14° à esquerda da vertical).

**Desempenho** (o terreno tem 2,1 M triângulos). Medido com `--bench`: janela de 1280×800 (framebuffer de 2560×1600, Retina), sem vsync, 400 frames por configuração, com o ciclista a 1000 m do início e a andar. Duas corridas deram as mesmas médias com ±0,05 ms:

| configuração | ms por frame | FPS | triângulos no minimapa |
|---|---|---|---|
| sem HUD | 2,95 | 339 | — |
| minimapa em todos os frames, terreno inteiro | 3,88 | 258 | 2 097 152 |
| minimapa em todos os frames, só a região | 3,55 | 281 | 13 448 |
| **minimapa a 20 Hz, só a região** (escolhido) | **3,06** | **327** | 13 448 |
| minimapa a 20 Hz, terreno inteiro | 3,14 | 319 | 2 097 152 |

- **Só a região** (`Terrain::renderRegion`): em vez de uma versão simplificada do terreno, desenham-se só as **células por baixo do minimapa**, com a resolução toda. No index buffer, as células de cada linha da grelha são contíguas (6 índices por célula, pela ordem do `load`), por isso basta um intervalo de índices por linha: `glMultiDrawElements` com cerca de 80 intervalos. São 13 448 triângulos em vez de 2,1 M, sem malha nova e sem perder detalhe.
- O minimapa em todos os frames custa +0,6 ms mesmo com 13 mil triângulos. Isso são custos fixos: mudar de framebuffer, gerar os mipmaps de 512² e refazer a malha do `TrailMap` no CPU. A **20 Hz**, esses custos dividem-se por ~16 (a 327 FPS): o minimapa fica a custar **+0,1 ms (4%)**. A combinação 20 Hz + região é a escolhida (`--minimap-hz` muda a frequência).
- **Tempo de GPU** (queries `GL_TIME_ELAPSED`, num anel de 4 lidas com atraso para não parar o CPU): a cena dá 1,8–2,1 ms, credível. Mas a passagem do minimapa dá ~0,13 ms **mesmo com 2,1 M triângulos**, o que não é credível. No macOS, o OpenGL corre por cima do Metal, e as GPUs Apple (*tile-based deferred*) adiam o trabalho para o fim do *render pass*, por isso o timer não o apanha bem. Por isso a medida principal é o tempo de frame (relógio do CPU, sem vsync); as colunas de GPU ficam no `--bench` só como indicação.

### 2. Painel de dados (canto inferior esquerdo, `Hud::drawDataPanel`, `Hud::Stats`)
A velocidade aparece em grande (km/h, inteiro, atualizada a cada frame) e o **declive** à direita, com sinal, cor e seta: ↗ laranja a subir, ↘ azul a descer, → neutro abaixo de 1%. Por baixo, numa grelha 2×2: **altitude** (m), **distância** percorrida/total (km, com vírgula decimal), **tempo** (mm:ss) e **D+ / D−** (m). O painel está no canto inferior esquerdo, longe do trilho à frente (1.ª pessoa) e da bicicleta (3.ª pessoa).

**Estatísticas num só sítio** (`Hud::Stats`): tempo, odómetro, D+, D−, velocidade máxima e declive suavizado. São usadas pelo painel, pela pausa e pelo fim do trilho, e substituem as variáveis soltas do `main` da Fase 6. Só se acumulam no JOGO e com o ciclista a andar.
- **D+ / D−**: somam-se as diferenças da altitude do **eixo** do trilho entre frames (as positivas para D+ e as negativas para D−). Usa-se o eixo e não o ponto desviado (A/D), para baterem com as estatísticas do trilho. Saltos de `s` com mais de 5 m (Backspace, loop) não contam: senão, o loop do fim (39 m) para o início (418 m) somava +379 m.
- **Declive** = derivada da altura em ordem ao comprimento de arco, no sentido do movimento:
  ```
  declive_bruto(s) = (h(s+5) − h(s−5)) / distância_horizontal(s−5, s+5)      (diferença central, janela de 10 m)
  alvo = sinal(v) · declive_bruto(s)                                          (em marcha-atrás, uma subida é descida)
  declive ← declive + (alvo − declive)·(1 − e^(−dt/0,6 s))                     (filtro de 1.ª ordem, independente dos FPS)
  ```
  A janela de 10 m tira os vincos dos triângulos de 10 m, e o filtro tira o que resta. Divide-se pela distância **horizontal** porque é assim que um declive em % se define (100% = 45°).
- **Valores sem tremer**: altitude, declive e velocidade mostram-se com **histerese**: o número mostrado só muda quando o valor verdadeiro se afasta **mais de 0,6** dele. Assim, um valor a oscilar à volta de 301,5 não alterna 301/302/301. A velocidade pode mudar a cada frame (é a única que varia depressa).

**Verificado** com um programa de teste, a percorrer o trilho todo a 20 km/h:

| | 30 FPS | 60 FPS | 144 FPS | estatísticas do trilho |
|---|---|---|---|---|
| D+ / D− (m) | 49,0 / 427,8 | 49,0 / 427,8 | 49,1 / 427,9 | 48,8 / 427,6 |
| declive máx. suavizado (janela 10 m crua) | 18,1% (20,0%) | 18,1% | 18,1% | 19,0% |
| tempo (s), esperado L/v = 1285,8 | 1285,7 | 1285,6 | 1288,0 | — |

"Tremores" (o número mostrado volta ao valor anterior em menos de 0,5 s), no trilho todo:

| valor | declive a 1 m, sem filtro | arredondar | arredondar + histerese 0,6 |
|---|---|---|---|
| declive (%) | 568 | 10 | **3** |
| altitude (m) | — | 2 | **0** |

- A 144 FPS o tempo dá 1288 s em vez de 1285,8 s (0,17%). Isto é a **precisão do `float`** em `Ride::s`: a 7 km, cada passo de 3,9 cm é arredondado a ~0,5 mm (ulp do float a 7000). É conhecido e pequeno. Passar `s` para `double` mexeria em todas as interfaces (`Trail::pointAt`, a câmara, a bicicleta), e fica anotado.
- Opção `--screenshot-hud`: o ciclista vai a andar (os 10 frames até gravar são ~0,5 m), e as estatísticas são as de ter andado desde o início em piloto automático. Também funciona com `--follow`.

### 3. Perfil de elevação (em baixo, ao centro, `Hud::Profile`, `Hud::drawProfile`)
- **Pré-calculado uma vez** ao carregar o trilho (e refeito se o terreno mudar com G): 301 pontos `(s, altitude)` em `s = L·i/300`, com `Trail::pointAt`. Usa a **mesma `s`** do ciclista (comprimento de arco da spline), por isso o ponto de corte e o marcador são exatos, sem a diferença de ~0,2% entre o s da spline e o do trilho assente.
- **Desenho** com os polígonos sólidos da UI, em píxeis:
  ```
  x = gx + gw · s / L,        y = gy + gh · (1 − (alt − alt_min) / (alt_max − alt_min))
  ```
  A **área** de cada troço é um trapézio convexo até à base. A **linha** é um quad fino ao longo do troço, com meia espessura de 1,1 px × escala, deslocado pela normal do segmento. A parte **percorrida** é azul (o mesmo azul do trilho no minimapa e na pausa) e a que falta é cinzento-claro. O troço que contém o ciclista é **cortado** no ponto exato, por interpolação linear.
- **Marcador**: uma linha vertical e um ponto amarelo (a cor da seta do minimapa) na altitude atual.
- **Rótulos mínimos**: altitude máxima (em cima) e mínima (em baixo) à esquerda, "0" e a distância total por baixo do gráfico.
- **Sem tapar**: 540 pontos de largura no centro, ou, se a janela for estreita, começa à direita do painel de dados e encolhe (testado com 900×700). Na 1.ª pessoa fica sobre a parte de baixo da forqueta, com o trilho à frente e o guiador livres. Na 3.ª pessoa fica por baixo da bicicleta.
- `docs/fase7_hud_primeira_pessoa.jpg`, `docs/fase7_hud_terceira_pessoa.jpg`.

### 4. Fim do trilho (estado FIM, `Menus::drawResults`)
- **Estado novo na máquina de estados**: `JOGO → FIM` quando o ciclista chega ao fim **sem loop**, 0,8 s depois de chegar (vê-se a bicicleta parar). `FIM → TRANSIÇÃO` com "Recomeçar" (ou Enter) e `FIM → MENU` com "Menu inicial". No FIM a simulação está parada, o cursor fica livre, o HUD esconde-se e a câmara de jogo fica parada no fim do trilho, por trás do painel.
- **Painel de resultados** (centrado): tempo total, distância, velocidade média (odómetro / tempo), velocidade **máxima** (nova em `Hud::Stats`), D+ e D−. Reutiliza os componentes da pausa: o painel com sombra e título (`panelWithTitle`), as linhas rótulo/valor (`summaryRows`), os botões e a formatação mm:ss com vírgula decimal. A altura vem do conteúdo.
- **Recomeçar** faz de novo a transição (Bézier + slerp). A transição guarda agora **de onde veio** (menu, pausa ou fim): isso decide o painel que desvanece e se o nevoeiro volta aos poucos (só a partir da pausa, onde estava desligado; a partir do fim, o nevoeiro já está ligado).
- **Testado** à parte: com o ciclista a 4 m do fim, sozinho (num build temporário, com "Recomeçar" forçado), a consola mostrou `jogo → fim`, `fim → transição` (um voo de 4,5 km, com uma folga mínima ao terreno de 52 m) e `transição → jogo`. O screenshot final mostrou o ciclista no início, a meio do arranque suave (10 km/h), com as estatísticas a zero e o HUD de volta.
- `docs/fase7_fim_do_trilho.jpg` (`--screenshot-end f.jpg`): como se tivesse feito o trilho todo em piloto automático, dá 21:25, 7,14 km, 20,0 km/h, D+ 49 m e D− 428 m. D+ e D− coincidem com as estatísticas do trilho.

---

## Fase 8: terreno e trilho reais (DGT + GPX)

### 0. Preparação: precisão dos acumuladores e screenshots deterministas
- **Acumuladores em `double`**: `Ride::sExact` (distância ao longo do trilho) e `Hud::Stats::time`/`odometer`. A spline, o terreno e o resto continuam a receber `float` (`Ride::s = float(sExact)`); só a **soma** é feita em double. Em float, a 7 km cada passo é arredondado a ~0,5 mm, e somar `dt = 1/144 s` a ~1300 s perde ~1,2·10⁻⁴ por soma. O erro somava 0,17% a 144 FPS (Fase 7). Quem escreve `s` diretamente (Backspace, `--follow`, screenshots) é detetado no `update` (`s ≠ float(sExact)`) e o acumulador sincroniza-se. Por isso não foi preciso mudar as interfaces.
- Medido no trilho todo a 20 km/h. Tempo vs L/v: **−0,003% / −0,002% / −0,001%** a 30 / 60 / 144 FPS (era −0,01% / −0,02% / **+0,17%**). O resto é o último frame, que acaba no fim do trilho.
- **Screenshots deterministas**: em modo screenshot, `dt` passa a ser fixo (1/60 s) e o minimapa é atualizado em todos os frames. Antes, o screenshot do HUD (o único em que o ciclista anda) dependia da velocidade da máquina: duas execuções davam ~1 M píxeis diferentes, e agora dão 0. Os outros screenshots não mudaram: as fases 4, 6 e 7 (fim) saem iguais píxel a píxel, e a 1.ª pessoa da Fase 5 é igual antes e depois desta mudança. O `docs/fase5_primeira_pessoa.jpg` é de antes do novo contacto das rodas da Fase 6.

### 1. Pipeline DGT → PNG (`tools/dem_to_heightmap.py`, `make real-terrain`)
**Dados**: MDT LiDAR de 2 m da **DGT** (Centro de Dados), em 80 folhas GeoTIFF de 1×1 km (500×500, float32, nodata = −999), em **EPSG:3763** (ETRS89/PT-TM06, metros). O nome da folha dá o canto inferior esquerdo, `MDT-2m-XXXYYY → ((XXX−200)·1000, (YYY−301)·1000)`. **Verificado com os metadados das 80 folhas** (CRS e `bounds`): 0 diferenças. Cobrem x 44–56 km e y 65–72 km; na coluna x = 44 faltam as folhas de y 66–69. O script usa **todas as folhas que existirem**, por isso, se se acrescentarem as 8 folhas a sul (de 247365 a 254365), o recorte passa a ter a margem completa.

**CRS**: o GPX vem em WGS84 (lat/lon, graus). O `pyproj` projeta-o para EPSG:3763 (`Transformer.from_crs("EPSG:4326", "EPSG:3763", always_xy=True)`), o mesmo sistema do MDT, em metros e com eixos x = este, y = norte. A app trabalha num sistema **local** centrado no recorte: `x = X − centro_x`, `z = −(Y − centro_y)`, porque na app o norte é −Z.

**Passos**:
1. **Recorte**: a caixa do trilho (GPX projetado) tem 2,76 × 3,25 km. Pede-se um quadrado com 1,5 km de margem, portanto 6,25 km de lado. Procura-se numa grelha de 50 m o quadrado que só usa folhas existentes, contém o trilho, maximiza a **menor margem** (até 1,5 km) e, em caso de empate, fica o mais **centrado** possível.
   Resultado: x 48 100–54 352, y 65 000–71 252. Margens: oeste 1742 m, este 1747 m, **sul 586 m**, norte 2414 m. A sul não há folhas abaixo de y = 65 km, e o script **avisa**. O quadrado encostou a sul, por isso o trilho ficou 914 m a sul do centro.
2. **Mosaico + reamostragem**: `rasterio.merge` só com as 49 folhas que tocam o recorte, com `res = 4 m` e `Resampling.average` (cada píxel de 4 m é a média dos 4 de 2 m). O nodata (297 píxeis, 0,012%, nas costuras entre folhas) é preenchido com o vizinho válido mais próximo (`scipy.ndimage.distance_transform_edt`).
3. **PNG de 16 bits + JSON**: `v = round((h − h_min)/(h_max − h_min) · 65535)`, com h entre 436,9 e 1593,2 m. Cada nível vale 1,76 cm. O JSON (`assets/heightmaps/real.json`) guarda os m/px, as altitudes mín./máx., a origem e o centro em EPSG:3763, o recorte, as margens, a fonte e a licença.
   **Convenção**: cada píxel é um **vértice** da malha (o centro do píxel de 4 m), e a linha 0 é o **norte**. O vértice (0,0) fica em `(origin_x, origin_y) = (48 102, 71 250)`, e o terreno tem `(1563 − 1) · 4 = 6248 m` de lado.

**Na app** (`TerrainConfig::loadJson`): se existir um `.json` com o mesmo nome do PNG, lê `meters_per_pixel`, `min_altitude`, `max_altitude` e o centro. A altitude passa a ser `h = min + v·(max − min)`; antes era `v · 1000 m`, fixo. Sem JSON (o provisório) fica como antes: 10 m/px e 0–1000 m. O leitor é mínimo e só lê pares `"chave": número`; o ficheiro é gerado pelo nosso script.

**Validação**:
- A app imprime o início do trilho real em EPSG:3763, `(51 216,9; 68 837,6)`, com **1038,61 m**. O MDT lido **diretamente** do GeoTIFF nesse ponto (folha MDT-2m-251369, bilinear pelos centros dos píxeis de 2 m) dá **1038,84 m**: 23 cm de diferença, que vêm da média para 4 m. Num raio de 4 m, o próprio MDT varia de 1035,1 a 1039,1 m.
- A imagem de relevo (sombreado) do PNG mostra a orientação certa: a Serra da Estrela a oeste, a malha urbana da Covilhã a este, e o GPX sobre caminhos visíveis no LiDAR.

**Resolução: 4 ou 5 m/px** (`--bench`: Retina 2560×1600, sem vsync, com bicicleta, no trilho real a 1 km do início):

| | triângulos | sem HUD | minimapa 20 Hz (região) |
|---|---|---|---|
| provisório 10 m/px | 2,1 M | 337 FPS (2,97 ms) | 311 FPS (3,22 ms) |
| **real 4 m/px** (escolhido) | **4,9 M** | **302 FPS (3,31 ms)** | **287 FPS (3,48 ms)** |
| real 5 m/px | 3,1 M | 352 FPS (2,84 ms) | 324 FPS (3,09 ms) |

As duas resoluções ficam muito acima dos 60 FPS. Escolheu-se 4 m porque custa só +0,4 ms por frame e dá o dobro dos vértices por baixo de um trilho de 2 m, o que melhora os declives, o assentamento e o "escavar". Como não há frustum culling, os 4,9 M triângulos passam pelo vertex shader em todos os frames, e o bench já é o pior caso. **Não foi preciso culling por blocos nem LOD**; o minimapa continua a desenhar só a região por baixo dele (81 608 triângulos).

### 2. Pipeline GPX → pontos de controlo (`tools/gpx_to_trail.py`, `make real-trail`)
**Trilho**: "Covilhã – Água Alta", de **Francisco Bizarro**, no Wikiloc (https://pt.wikiloc.com/trilhas-mountain-bike/covilha-agua-alta-69653331). O GPX tem 1455 pontos e 9,86 km em 2D. Não vai para o git, porque é de outro autor; vão só os resultados convertidos.

**Conversão**: WGS84 → EPSG:3763 (`pyproj`) → coordenadas locais do terreno, com o centro lido do JSON do heightmap (`x = X − 51 226`, `z = −(Y − 68 126)`).

**Limpeza** (`docs/fase8_gpx_limpeza.jpg`: o GPX a cinzento e o limpo a azul):
- **a) Pontos a menos de 2 m do anterior**: 0. O Wikiloc já tinha reamostrado o GPX (espaçamento mínimo de 4,96 m; mediana de 6,3 m).
- **b) Idas e voltas**: se o traçado volta a passar a menos de 6 m de um ponto depois de andar 15–150 m, o que fica entre os dois é um desvio e sai. Encontrou **2 idas e voltas reais**: nos pontos 953–971 (147 m: o ciclista foi a um beco e voltou, com paragens de até 141 s) e 1257–1263 (36 m: outro beco). Encontrou também 2 dentro do emaranhado final. A regra não apanhou nenhuma curva de verdade: em todo o percurso só estes 3 sítios voltam a passar perto de si próprios.
- **c) Emaranhado final**: a parte final em que **pelo menos metade das viragens passa de 60°**, a partir da primeira viragem forte. Cortado a partir do ponto **1440** (15 pontos). Até ao 1439 nenhuma viragem passa de 32°. Depois de uma paragem de 98 s, 9 das 14 viragens restantes têm entre 79° e 179°: é o GPS a vaguear com o ciclista parado.
- **d) Suavização ligeira**: gaussiana ao longo do comprimento de arco (σ = 3 m, amostras de 1 m, pontas fixas). Desloca o traçado em média **8 cm** e no máximo 2,2 m, numa curva apertada. Com σ = 3 m, uma curva de raio R é encurtada ~σ²/(2R): 0,45 m numa curva de 10 m. Não corta curvas reais.
- O traçado limpo tem 9,37 km (2D) e é reamostrado a 2 m (`assets/trails/real_gpx.txt`, 4685 pontos, para o debug).

**A altura vem do terreno, não do GPX**: a altitude do GPS é a coordenada menos precisa (a geometria dos satélites é pior na vertical), e este GPX mostra porquê. Comparada com o MDT (lido do GeoTIFF nos pontos do GPX):
- até ao ponto 1008, a diferença GPS − MDT tem mediana de **−2,2 m** (p5 −6,7, p95 +1,2);
- no ponto 1009 o GPS dá um **degrau de +104 m** que nunca é corrigido: daí até ao fim, a diferença tem mediana de **+106,8 m**.

Por isso, o fim do trilho está a **630 m** (MDT) e não nos 738 m do GPX (os "1090 → 737 m" do Wikiloc trazem o erro). A concordância de ~2 m antes do degrau valida também a projeção e o MDT, porque são duas fontes independentes. No BikeTrail, a altura do trilho é sempre a da superfície do terreno (`Terrain::surfaceHeightAt`), por isso o trilho real assenta no MDT como o provisório.

**Pontos de controlo**: primeiro **Douglas-Peucker** (ε = 2 m) sobre o traçado limpo. Depois, enquanto a spline se afastar mais de **3 m** do traçado, acrescenta-se, em cada troço com erro, o ponto do traçado mais afastado. A spline é a **mesma da app**: Catmull-Rom centrípeta 3D, com a altura do terreno nos pontos de controlo (`gen_trail.catmull_rom_centripetal`), porque a altura entra nos nós (α = 0,5) e muda ligeiramente a forma em planta. O erro mede-se **nos dois sentidos**: traçado→spline, mas também spline→traçado. Na primeira versão só se media o primeiro sentido, e a spline chegava a passar 3,03 m ao lado do traçado numa curva.

| resultado | valor |
|---|---|
| pontos de controlo | **241** (DP + 2 iterações) |
| desvio traçado → spline | médio **0,57 m**, p99 2,53 m, **máximo 2,82 m** (em s ≈ 5,2 km) |
| desvio spline → traçado | médio 0,72 m, máximo 2,95 m |
| comprimento (assente) | **9,41 km** (spline 9,39 km) |
| D+ / D− | **160 m / 568 m** |
| altitude | 631 … 1092 m |
| declive (janela de 10 m) | mediana 5,0%, p95 19,1%, p99 25,3%; acima de 25% em 1,1% do trilho; **máximo 36,7%** (aos 7,2 km) |

A app (`Trail::printStats`) dá exatamente os mesmos números (9,41 km, D+ 160, D− 568, 36,7% aos 7,22 km), o que confirma que o Python e o C++ usam a mesma curva e o mesmo assentamento. O máximo de 36,7% (numa janela de 10 m) fica a meio de um troço íngreme e contínuo: entre os 7165 e os 7223 m o trilho desce 15,9 m em 58 m (27% em média). Nesse sítio, o declive **lateral** do terreno também é ~29%, por isso parte do valor pode vir de 2–3 m de erro lateral do GPS (o traçado a cortar a encosta na diagonal). Não há forma de o confirmar só com o MDT. Ao todo, só 1,1% do trilho passa de 25%, em 11 troços de 10–30 m.

**Debug (T)**: a app carrega `<trilho>_gpx.txt`, se existir (`Trail::loadReference`), e desenha-o a **magenta** sobre o trilho assente (vermelho), para se ver a spline contra o GPX. Com ~240 pontos de controlo, os discos de 14 px tapavam as curvas, por isso o tamanho desce com a raiz do número de pontos (até 6 px). `--screenshot-top f.jpg --follow s --top-size m` faz zoom num troço, e o script indica onde está o desvio máximo: `docs/fase8_debug_spline_gpx.jpg` (80 m de lado, no ponto de 2,8 m).

### 3. Na app: terreno real por omissão e ajustes
**Escolha do conjunto.** `--terrain real|provisorio` (por omissão **real**) escolhe o par heightmap + trilho (`real.png` + `real.txt`, ou `provisorio_1025.png` + `default.txt`). Um heightmap dado como argumento ou `--trail` sobrepõem-se. A escala vem do `<heightmap>.json` quando existe (4 m/px, 436,9…1593,2 m); sem JSON ficam os valores da Fase 1 (10 m/px, 0…1000 m). As linhas da Fase 1–7 do `make screenshots` passaram a ter `--terrain provisorio`, para as imagens antigas continuarem reprodutíveis.

**O que depende do tamanho e do relevo** (verificado com o terreno real, 6,25 km de lado e 1156 m de desnível):
| Sistema | Como se adapta | Verificação |
|---|---|---|
| Máscara do trilho | 8192² sobre 6,25 km = **0,76 m/texel** (era 1,25 m no provisório de 10,2 km) | trilho nítido em `fase8_primeira_pessoa.jpg` |
| Minimapa | lado fixo de 760 m à volta do ciclista; `renderRegion` desenha só as linhas da malha dessa zona (81 608 triângulos de 4,9 M) | `fase8_hud.jpg` (ziguezagues visíveis) |
| Perfil / painel / fim | calculados do trilho assente (631–1092 m, 9,39 km, D+ 160 / D− 568) | `fase8_hud.jpg`, `fase8_fim_do_trilho.jpg` |
| Vista da pausa | enquadra a caixa do trilho (já era assim) | `fase8_pausa.jpg` |
| Menu e transição | partem da pose da câmara no início do trilho real | `fase8_menu.jpg`, `make run` |
| Desvanecimento no bordo | **até 1,5 km, mas no máximo 80% da distância do trilho ao bordo**. O trilho real passa a 584 m do bordo sul e 1,5 km apagava o próprio trilho; fica 467 m. No provisório o trilho está a 1890 m e continua 1,5 km | consola: `Desvanecimento no bordo: …` |
| Colisões, câmara, bicicleta | já dependiam só da spline e de `surfaceHeightAt` | trilho percorrido sem saltos |

**Aspeto do terreno real** (`terrain.frag`, ligado quando o JSON é georreferenciado: `uRealLook`). A Serra da Estrela entre 600 e 1100 m (vertente da Covilhã) é sobretudo prado/pasto, com manchas de relva seca e afloramentos de xisto/granito nas encostas íngremes:
- **Relva seca** (ambientCG **Ground037**, CC0, 1K) misturada com a verde por manchas de **ruído fBm** (ruído de valor, 3 oitavas, ~150 m) com um pequeno viés para a altitude e para as encostas viradas ao sol. A textura é amostrada a 2 escalas (8 m e ~35 m, com desvio): com uma só, ao longe via-se a repetição como riscas.
- **Rocha** (ambientCG **Rock051**, CC0, 1K) acima de ~35–45° (`smoothstep(0.82, 0.70, N.y)`), com projeção **triplanar** (pesos |N|⁴): numa encosta íngreme a projeção de cima esticava a textura.
- A rocha só é amostrada onde o peso > 0,001. As 3 leituras do triplanar em todo o ecrã custavam ~1 ms (287 → 190 FPS com HUD). Com o `if`, 234 FPS.
- No provisório `uRealLook` fica desligado: as fases anteriores ficam iguais.

**Escavar (G) no terreno real.** Com píxeis de 4 m (em vez de 10 m), o perfil escavado aproxima-se mais do traçado:
| Terreno | D+ / D− antes → depois de G | Declive máx. |
|---|---|---|
| Real (4 m/px) | 160 / 568 → 167 / 575 m | 36,7% → **36,4%** |
| Provisório (10 m/px) | 49 / 49 → 55 / 55 m | 19,0% → 21,2% |

No real o escavar suaviza os picos de declive (o máximo desce). No provisório, com células de 10 m, o escavar cria degraus e o máximo sobe.

**FPS** (`./biketrail --bench`, 2560×1600 Retina, MSAA 4×, Apple M5, bicicleta ligada, terreno real 1563² = 4,88 M triângulos):
| Configuração | Frame | FPS |
|---|---|---|
| sem HUD | 3,75 ms | **266** |
| HUD, minimapa a 20 Hz, só a região (o normal) | 4,28 ms | **234** |
| HUD, minimapa todos os frames, só a região | 4,78 ms | 209 |
| HUD, minimapa todos os frames, terreno inteiro | 5,63 ms | 178 |

Antes das texturas novas: 302 / 287 FPS. Com 5 m/px: 352 / 324 FPS. Muito acima dos 60 FPS pedidos, por isso **não foi preciso LOD nem culling**, e ficaram os 4 m/px.

**Imagens antigas.** Com `--terrain provisorio`, as imagens da Fase 4 e da Fase 5 e o fim da Fase 7 saem **iguais píxel a píxel**. O menu e o HUD diferem das que estão em `docs/` porque antes não eram deterministas (o mesmo binário dava imagens diferentes; ver a parte 0); agora repetem-se. A transição e a pausa diferem em menos de 1 píxel em arestas (a soma em `double` da parte 0). As das fases 1–3 são anteriores à skybox e ao novo contacto das rodas.

**Screenshots** (`make screenshots`): `docs/fase8_menu.jpg`, `fase8_primeira_pessoa.jpg` (s = 2 km, ziguezague acima), `fase8_terceira_pessoa.jpg` (7,3 km), `fase8_aereo_debug.jpg` (vista de cima com T), `fase8_debug_spline_gpx.jpg` (zoom de 80 m no desvio máximo: spline a vermelho/amarelo, GPX a magenta), `fase8_hud.jpg`, `fase8_hud_terceira_pessoa.jpg`, `fase8_pausa.jpg`, `fase8_fim_do_trilho.jpg`.

### Créditos dos dados reais
- **MDT e MDS** (2 m, LiDAR 2024): **Direção-Geral do Território (DGT)**, Centro de Dados. Licença **CC BY 4.0**, **confirmada na Fase 11** numa fonte da própria DGT: no webinar "Exploração de informação LiDAR" (jul. 2025), o diapositivo 23 ("Metadados LiDAR - SNIG") diz que a cobertura LiDAR de Portugal continental está no SNIG como "Dados LiDAR de Portugal continental" e que são "Dados abertos de acesso publico sem restrições, com licença de uso CC-BY-4.0". A ficha do SNIG não foi aberta diretamente (o catálogo é uma aplicação de pesquisa). Atribuição: "Direção-Geral do Território".
- **Trilho**: traçado GPX publicado no Wikiloc por **Francisco Bizarro**. O GPX não vai para o git; só os pontos derivados (`real.txt`, `real_gpx.txt`).
- **Pontos de referência** (Fase 9): **© OpenStreetMap contributors**, licença **ODbL 1.0**. Extrato em `assets/real/landmarks.json`; a atribuição aparece no mapa da pausa.
- Pormenores em `assets/real/CREDITOS.txt` (vai para o git).
- **Fase 11:** todos os créditos do projeto (dados, modelos, texturas, código, fontes, logótipo) estão juntos na secção "Créditos e licenças" do `README.md`. Cada pasta de `assets/` com material de terceiros tem um `CREDITOS.txt` coerente com essa secção (`bike/`, `real/`, `textures/`, `skybox/`, `fonts/`, `trees/`).

### Preparação da Fase 9: vegetação a partir do MDS − MDT
O MDS (superfície: copas, edifícios) menos o MDT (terreno nu) dá a altura do que está acima do chão. Contas a 2 m/px com os tiles que existem:
- **Cobertura do recorte**: o MDS cobre **26,75 de 39,09 km² (68,4%)** do recorte, a zona x 49 000–54 352, y 65 000–70 000 (EPSG:3763). Falta a faixa oeste (x < 49 km) e a faixa norte (y > 70 km). O trilho fica **100% dentro** da zona coberta.
- **No recorte coberto**: MDS − MDT mediana 0,47 m, p95 10,6 m, máximo 60,7 m (provavelmente um edifício ou uma torre). Não há valores < −1 m. 26,2% dos píxeis estão acima de 2 m.
- **Ao longo do trilho** (spline assente, 9,36 km): em **85,9%** do trilho há vegetação > 2 m a menos de 20 m. No corredor de ±20 m, as copas (> 2 m) ocupam **20,6%** da área, com altura **média 5,6 m**, p95 13,0 m e **máxima 30,6 m**.
- Conclusão para a Fase 9: há árvores/arbustos perto de quase todo o trilho, mas esparsos (1/5 do corredor). Instanciar árvores nos píxeis com MDS − MDT > 2 m, com a escala pela altura, parece viável. Fora da zona do MDS não há dados, e é preciso decidir o que fazer lá (nada, ou uma densidade estatística).


## Fase 9: spline do professor e pontos de referência

### 1. Spline cúbica natural do professor (`src/NaturalCubicSpline.{h,cpp}`)
**Origem.** Adaptada do código disponibilizado pelo Prof. Abel Gomes na cadeira (`interpolationspline3D/main.cpp`, "Abel J. P. Gomes + IA (Google)", 31/10/2026; classes `Parametric1DSpline` e `NaturalCubicSpline3D`). O código original fica em `third_party_ref/` (fora do git), e o crédito está no topo dos dois ficheiros.

**A matemática (a dele, sem alterações):**
- Nós por **comprimento de corda**: `u_0 = 0`, `u_i = u_{i−1} + |P_i − P_{i−1}|` (em 3D, com a altura do terreno), `u ∈ [0, maxT]`.
- Para cada coordenada, um cúbico por troço: `S_i(u) = a_i + b_i·du + c_i·du² + d_i·du³`, com `du = u − u_i` e `a_i = P_i`.
- Posição, 1.ª e 2.ª derivadas contínuas nos pontos interiores. Com `h_i = u_{i+1} − u_i`, isto dá um sistema **tridiagonal** nos `c_i`:
  `h_{i−1} c_{i−1} + 2(h_{i−1} + h_i) c_i + h_i c_{i+1} = 3/h_i (a_{i+1} − a_i) − 3/h_{i−1} (a_i − a_{i−1})`.
  Resolve-se pelo algoritmo de Thomas (eliminação `l, μ, z` e substituição para trás), em O(n).
- Condição **natural**: segunda derivada nula nas pontas (`c_0 = c_{n−1} = 0`). Depois, `b_i = (a_{i+1} − a_i)/h_i − h_i (c_{i+1} + 2c_i)/3` e `d_i = (c_{i+1} − c_i)/(3h_i)`.

**Adaptações para a interface `Spline`:**
- `t` normalizado: `P(t)` avalia em `u = t·maxT`, para `t ∈ [0,1]` como as outras curvas.
- Tangente **analítica**, `S'(u) = b_i + 2c_i·du + 3d_i·du²` (normalizada), em vez da diferença central da classe base.
- Coeficientes e somas em **double**. O trilho real tem 9,4 km e troços de 2 m a centenas de metros; em float, `u` perto do fim só tem ~1 mm de resolução. A saída volta a `float`.
- Pontos repetidos (corda 0) são ignorados: davam `h = 0`, uma divisão por zero.
- A mesma tabela de comprimento de arco (1000 amostras por troço), por isso `tFromDistance`, a câmara e o resto não mudam.

É a spline **por omissão**. `--spline catmull` volta à Catmull-Rom. No debug (T), a **outra** spline é desenhada a **verde** pelos mesmos pontos de controlo: amarelo = a ativa, verde = a outra, magenta = GPX, vermelho = trilho assente.

O Python tem a mesma curva (`gen_trail.natural_cubic`, mesma eliminação, em float64), e `gen_trail.SPLINE` escolhe a curva em `drape()`. Os dois lados dão os mesmos números: trilho real 9,42 km, D+ 165 / D− 573 (Python 572), declive máx. 38,8% aos 7,22 km; provisório 7,17 km, D+ 52 / D− 431, 20,0%.

**C1 vs C2, em linguagem simples (pergunta de defesa).**
- **C0**: a curva não tem buracos.
- **C1**: a **direção** também não salta. Nos pontos de controlo a curva não faz "bico".
- **C2**: a **curvatura** também não salta: o raio da curva varia de forma contínua. Uma reta que entra numa curva com um raio de 20 m de repente é C1 mas não C2. Ao volante, seria rodar o guiador de golpe.

A Catmull-Rom é C1: cada troço só conhece 4 pontos, e nos nós a curvatura muda de golpe. A natural é C2 porque resolve um sistema **global**: todos os troços "combinam" a curvatura entre si. O preço é que é **global**: mexer um ponto mexe (cada vez menos) a curva toda, e entre pontos muito espaçados a curva pode "embarrigar" (overshoot). A Catmull-Rom é **local** e não faz isso. No BikeTrail a curvatura entra diretamente na inclinação e no guiador da bicicleta (`tan φ = v²κ/g`, `tan δ = Lκ`), por isso o C2 nota-se na suavidade.

**Trilho real: Catmull-Rom vs natural** (`make compare-splines`). Cada curva usa os seus próprios pontos, escolhidos por `gpx_to_trail.py` para essa curva com a mesma tolerância de 3 m. A bicicleta vai a 20 km/h, com a curvatura em ±3 m, `atan(v²κ/g)` limitado a 35° e o filtro τ = 0,3 s a 60 FPS, como em `Bike::update`.
| | Catmull-Rom (Fase 8) | Natural (Fase 9) |
|---|---|---|
| pontos de controlo | 241 | **272** |
| desvio GPX → curva, médio / máx. | 0,57 / 2,81 m | 0,55 / 2,83 m |
| desvio curva → GPX, médio / máx. (overshoot) | 0,72 / 2,95 m | 0,74 / **2,98 m** |
| comprimento (assente) | 9407 m | 9417 m |
| D+ / D− | 160 / 568 m | 165 / 572 m |
| declive máx. (10 m) | 36,7% | 38,8% |
| curvatura máx. (±3 m) | 0,233 1/m (R 4,3 m) | 0,229 1/m (R 4,4 m) |
| **salto da curvatura nos nós**, mediana / p95 / máx. | 0,0098 / 0,054 / **0,140** 1/m | 0,00002 / 0,00008 / **0,0019** 1/m |
| roll alvo: variação máx. / p99 | 43,0 / 9,0 °/s | **38,1 / 7,9 °/s** |
| roll filtrado: variação máx. | 30,0 °/s | 28,7 °/s |

Leitura:
- **C2 confirmado numericamente.** Nos nós, a curvatura da natural salta ~0 (o que sobra é das diferenças finitas). A Catmull-Rom salta, a meio, 0,01 1/m (como passar de reta para um raio de 100 m), e chega a 0,14 1/m (raio de 7 m).
- **Inclinação da bicicleta mais suave**: −11% no pico da variação do roll e −12% no p99. A diferença é pequena porque a app já mede a curvatura numa janela de ±3 m e filtra a inclinação (τ = 0,3 s), o que esconde a maior parte dos saltos da Catmull-Rom. Sem esses filtros, a diferença seria maior.
- **Mais 31 pontos** para a mesma tolerância. A natural é global e, em curvas apertadas seguidas de retas, precisa de mais pontos para não "embarrigar". O refinamento do `gpx_to_trail.py` mede o erro nos dois sentidos, por isso o overshoot fica limitado: **≤ 2,98 m do GPX em todo o trilho**, sem oscilações entre pontos.
- O declive máximo sobe de 36,7% para 38,8% no mesmo sítio (7,2 km), o troço íngreme com 29% de inclinação lateral (ver a Fase 8): 1 m de diferença em planta muda muito o declive. Fora dele, a distribuição é quase igual (p50 5,0% nas duas, p95 19,1% → 19,3%).
- **Sem laços**: 0 auto-interseções, raio mínimo de 3,5 m nos ziguezagues (o GPX limpo tem 1,5 m).

**Trilho provisório.** Com os 18 pontos de sempre, a natural ficava 90 m mais longa (7,24 km), com declive máximo de **25,9%** (a Catmull-Rom tinha 19,0%), e afastava-se até **130 m** da poligonal dos pontos de controlo (a Catmull-Rom: 47 m). Isto é overshoot entre pontos a 300–900 m uns dos outros. Não fazia laços. Correção (`gen_trail.py --refine`, `make trail`): onde o declive passa de 20% ou a curva se afasta mais de **50 m** do troço reto validado, insere-se o ponto médio desse troço, até ao fim. Resultado: **25 pontos** (+7 pontos médios, o traçado é o mesmo), 7,17 km, D+ 52 / D− 431 m, declive máximo **20,0%**, afastamento máximo de 46 m, 0 auto-interseções, raio mínimo de 27 m.

**Imagens antigas.** Os pontos de sempre ficam em `assets/trails/default_catmull.txt` e `real_catmull.txt`. As linhas das Fases 1–8 do `make screenshots` usam `--spline catmull --trail …_catmull.txt` e saem iguais (verificado: Fase 4, fim da Fase 7, e o menu e o HUD da Fase 8, iguais píxel a píxel). No debug da Fase 8 só muda a curva verde nova.

**O que depende da curva** (verificado com a natural no trilho real): câmara (1.ª e 3.ª pessoa), bordas e colisões (`pointAt(s, d)`), máscara (construída das amostras), minimapa, perfil (9,40 km), estatísticas (fim do trilho: D+ 165 / D− 572) e pausa. Tudo passa pela interface `Spline` e pelas amostras assentes, e nada teve de mudar.

`docs/fase9_debug_natural_catmull_gpx.jpg`: 50 m em s ≈ 8,4 km, onde as duas curvas se afastam mais com os mesmos pontos (1,9 m). `docs/fase9_gpx_limpeza.jpg`: a limpeza do GPX com os controlos da natural.

### 2. Pontos de referência da Covilhã (`tools/osm_landmarks.py`, `make landmarks`)
**Fonte.** OpenStreetMap pela **Overpass API** (`overpass-api.de`, com o espelho `maps.mail.ru` quando o principal dá 502). © OpenStreetMap contributors, **ODbL**. Cada sítio tem um seletor **preciso**: tags e **nome exato**, procurados no recorte mais 3 km. As tags e os nomes foram escolhidos a ver os dados do OSM à volta da Covilhã.
- **1 resultado**: o centro do objeto (um nó: a posição; um way ou relation: o `center` do Overpass, o centro da caixa envolvente).
- **0 ou mais de 1**: o sítio fica **de fora**, com os candidatos registados no JSON (`skipped`). Nenhuma coordenada é escrita à mão.

**Conversão.** WGS84 → EPSG:3763 (pyproj, `always_xy`) → local (`x = X − center_x`, `z = −(Y − center_y)`, como o GPX). Só ficam os que caem **dentro do recorte**. Em `assets/real/landmarks.json` ficam o nome, o tipo, o id OSM, lat/lon, EPSG:3763 e as coordenadas locais.

| Sítio | OSM | Local (x, z) m | Nota |
|---|---|---|---|
| UBI (Pólo I) | way 1292154046 "1ª Fase" | (1908, 235) | O OSM não marca um "edifício principal". O Pólo I é a relação 19448357, com 18 edifícios; ficou o **1.º edifício** (1ª Fase, `office=university`, junto ao Museu). |
| Câmara Municipal | way 152055397 | (2221, −41) | O **Pelourinho** (node 3995961377) fica a **26 m**: é um só ponto. |
| Igreja de Santa Maria Maior | way 358205103 | (2128, −25) | |
| Ponte da Carpinteira | way 152382957 (`bridge`, `footway`) | (2363, −606) | |
| Jardim Público | way 152731765 | (2252, −364) | |
| Estação da Covilhã | node 8714488387 | (2953, 281) | |
| Penhas da Saúde | node 1106235544 (`place=village`) | (−1552, −3078) | A 48 m do bordo norte (dentro da zona de desvanecimento). |
| **Torre** (só bússola) | node 5584336748 (`natural=peak`, `ele=1993`) | (−7015, −4579) | Fora do recorte. É o pico, não o edifício "Torre" (way 319371468). |

**Deixados de fora:**
- **Museu de Lanifícios**: **ambíguo** na Fase 9. O OSM tem dois "Museu dos Lanifícios", os dois núcleos do museu: way 451867826 (Real Fábrica Veiga) e way 1421512934 (Real Fábrica dos Panos), a ~100 m um do outro. Na Fase 10 escolheu-se o **núcleo da Real Fábrica Veiga** (seletor com `alt_name="Real Fábrica Veiga"`).
- **Hospital Pêro da Covilhã** (way 358193659): encontrado, mas **fora do recorte**, 148 m a leste do bordo (X = 54 500, o recorte acaba em 54 352). Fica em `outside_crop`.

### 3. Pontos de referência na app (`src/Landmarks.{h,cpp}`, `src/Json.{h,cpp}`, `src/Geo.{h,cpp}`)
> **Fase 10: por opção estética, saíram** os marcadores do minimapa (discos, setas, nomes, e também a Partida e a Chegada), os postes 3D na paisagem e a tecla X. O código foi apagado, não só desligado. **Ficam** os nomes no mapa da pausa (com a atribuição), a Torre na bússola e o subtítulo do menu. O texto abaixo descreve a versão da Fase 9; ver "Fase 10, parte 0".

**Leitura.** `Landmarks::load` lê `assets/real/landmarks.json` com um leitor de JSON mínimo (`Json.{h,cpp}`: objetos, listas, texto com `\uXXXX` → UTF-8, números). O leitor da Fase 8 só sabia ler pares planos `"chave": número`. A altura de cada ponto vem do terreno, como a do trilho. O JSON guarda o centro do recorte, e a app só o usa se for igual ao do terreno carregado: as coordenadas locais não servem para outro recorte. A "Partida" e a "Chegada" vêm do próprio trilho (primeira e última amostra), por isso também existem no terreno provisório.

**Minimapa e bússola** (`Hud::drawMinimap`).
- Os pontos **não** vão para o FBO. São desenhados pela UI 2D por cima, com a regra das marcas da bússola: rumo `b = atan2(Δx, −Δz)` visto do ciclista, posição `c + (d/raio)·R·(sin(b − rot), −cos(b − rot))`. Assim os **nomes ficam sempre direitos**, também em heading-up, e a posição é a do frame (o FBO só é refeito a 20 Hz).
- Dentro do círculo: disco e nome. Fora: uma **seta no bordo**, na direção do ponto, com "nome distância" junto a ela se houver lugar.
- A **Torre** (fora do recorte) é um losango laranja no **anel da bússola**, na direção real, com "Torre 8,0 km".
- Primeiro desenham-se as formas e o lugar delas fica reservado. Depois cada nome procura o primeiro lugar livre: junto ao bordo, ou um pouco mais para dentro, e sempre dentro do círculo. Se não houver lugar, fica só a seta. Sem isto, a cidade inteira (5 pontos na mesma direção, a 2–3 km) dava nomes uns por cima dos outros.
- Como todos os pontos ficam a **≥ 1,7 km do trilho** e o minimapa mostra ~350 m de raio, no percurso real só a Partida e a Chegada aparecem dentro do círculo. Os outros aparecem como setas.

**Mapa da pausa.** Os pontos são projetados com a mesma `projection · view` da vista de cima (incluindo o lens shift), e desenham-se discos e nomes. Com a tecla X ligada, o enquadramento também inclui os pontos de referência (a cidade fica ~2 km a leste do trilho e as Penhas a norte). No canto inferior direito: "Terreno: DGT, LiDAR 2 m (CC BY 4.0) · Pontos: © OpenStreetMap contributors (ODbL)".

**Mundo 3D** (`Landmarks::renderPoles`, `drawLabels3D`).
- Cada ponto tem um **poste fino de 60 m** com uma "cabeça" em losango (alfinete). É um **billboard** que roda só à volta do eixo vertical: o lado do quad é horizontal e perpendicular à direção da câmara.
- A largura é constante no ecrã: 1 px à distância `d` mede `2d / (H · P[1][1])` m, com `P[1][1] = 1/tan(fov/2)`.
- Desenha-se com o shader do mapa, que **não tem nevoeiro**, por isso vê-se **por cima da neblina**. Usa alpha, depth test (um monte à frente tapa-o) e não escreve profundidade.
- Desvanece entre 6,75 e 9 km.
- O nome (com a distância) é texto da UI no topo projetado. Fica escondido se o terreno tapar o segmento câmara → topo do poste. Esse segmento é amostrado em `u = (k/96)²`, mais denso perto da câmara: com passos iguais de 47 m, uma encosta a 20 m deixava passar nomes de postes tapados (corrigido e verificado em s = 7087 m).
- O trilho vê a UBI (Pólo I) a 2,3 km por volta de s = 1,1 km, e a Câmara e a Estação na descida final.

**Tecla X** (livre: estavam ocupadas Tab V N U P W S + − Espaço Backspace L A D E Q M K B T G F R H I O Esc Enter): mostra ou esconde tudo (mapas, bússola, 3D). Aparece no menu e no H, gerada da tabela do `Input`. `--no-landmarks` faz o mesmo nas imagens.

**Menu inicial.** O subtítulo diz onde é o trilho: "Covilhã — Água Alta · 9,4 km · terreno LiDAR DGT 2 m". Por baixo: "Partida: 40,28666° N, 7,53081° O · 1039 m".
- O comprimento é o do trilho **assente** (9,42 km). O Wikiloc indica ~9,8 km porque mede o GPX bruto (9,86 km em 2D), com as idas e voltas e o emaranhado final que a limpeza tirou (Fase 8).
- As coordenadas vêm de `Geo::pttm06ToLatLon`, a **inversa da Mercator Transversa** (GRS80, séries de Snyder 1987) com os parâmetros do PT-TM06. A app não depende do pyproj. Conferida com o pyproj em 6 pontos, até 250 km da origem: erro **< 0,1 mm**.

**Custo** (`--bench`, terreno real, mesmo ponto): sem HUD 253–256 FPS; HUD com o minimapa a 20 Hz 237–238 FPS, com ou sem pontos de referência (`--no-landmarks`: 237 FPS). Os 7 postes e ~15 etiquetas não se medem. É o mesmo nível da Fase 8 (234 FPS com HUD).

**Imagens antigas.** As linhas da Fase 8 do `make screenshots` levam `--no-landmarks` e continuam iguais píxel a píxel (HUD, 3.ª pessoa). Mudam, como esperado, o menu (subtítulo e a linha da tecla X) e a pausa (atribuição). As das fases 1–7 (provisório) também ficam iguais (Fase 4, fim da Fase 7).

**Screenshots:**
- `docs/fase9_menu.jpg`;
- `docs/fase9_minimapa_pontos.jpg` (início do trilho: Partida dentro do círculo, setas para a cidade e as Penhas, a Torre no anel);
- `docs/fase9_hud_terceira_pessoa.jpg`;
- `docs/fase9_pausa_pontos.jpg`;
- `docs/fase9_marcador_3d_ubi.jpg` (s = 1,1 km: os postes da UBI, da Câmara e de Santa Maria, a 2,3–2,6 km, por cima da neblina).

## Fase 10: árvores e floresta reais (LiDAR)

### 0. Ajuste aos pontos de referência
Por **opção estética** (o minimapa ficava cheio e os postes na paisagem não convenciam), saíram:
- os marcadores, setas e nomes dos pontos de referência no **minimapa**. A Partida e a Chegada também saíram: `TrailMap::drawEnds = false` no minimapa, e continuam como discos no mapa da pausa;
- os **postes 3D** com nome na paisagem (`Landmarks::renderPoles` e `drawLabels3D`, o VBO e o teste de oclusão);
- a **tecla X** e `--no-landmarks`. O X fica livre e sai do menu e do H, que são gerados da tabela do `Input`.

O código foi **apagado**, não desligado. O `Landmarks` ficou só com a leitura, o mapa da pausa e as etiquetas, e o `Hud` só com `drawCompassMarkers` (a Torre).

**Ficam:**
- os nomes no **mapa da pausa**, com a atribuição OSM. O enquadramento passa a incluir sempre os pontos;
- a **Torre** com a distância na bússola;
- o subtítulo do menu inicial;
- `tools/osm_landmarks.py` e `landmarks.json`.

O mapa da pausa ganhou o **Museu de Lanifícios**: o núcleo da Real Fábrica Veiga, way 451867826, a 130 m da UBI. O `Placer` do mapa põe os dois nomes sem se sobreporem: verificado em `docs/fase9_pausa_pontos.jpg`, regenerada. O Hospital continua de fora (fora do recorte).

As imagens `docs/fase9_minimapa_pontos.jpg`, `fase9_marcador_3d_ubi.jpg` e `fase9_hud_terceira_pessoa.jpg` ficam como registo da versão da Fase 9. Saíram do `make screenshots`, porque já não se reproduzem.

### 1. Altura da vegetação e árvores (`tools/canopy.py`, `make trees`)
**CHM** (Canopy Height Model, modelo de altura das copas) = **MDS − MDT**, a 2 m, no recorte do terreno (3126 × 3126 píxeis).
- Só há MDS em **68,4%** do recorte (26,75 km², x ≥ 49 000 e y ≤ 70 000 em EPSG:3763). Fora, o nodata (−999) fica `NaN`.
- **Ruído:** valores < 0 passam a 0 (houve 0 casos). **Picos isolados** passam à mediana 3×3: um píxel > 5 m acima da mediana, sem nenhum vizinho também alto (aves, cabos), e houve 4242. Ficaram 224 píxeis > 40 m (torres e similares), que a deteção ignora.

**Edifícios.** O MDS − MDT também "vê" as casas, e a Covilhã está no recorte: sem os tirar, apareciam pinheiros em cima dos telhados.
- Fonte: pegadas `building=*` do **OpenStreetMap** (Overpass, © OSM contributors, ODbL), pedidas em 4 × 4 blocos com cache em `assets/real/cache/`. Um pedido único dava 502/504 nos servidores públicos; com espera exponencial e três servidores, conseguiu-se.
- Rasterização na grelha de 2 m (`all_touched`), alargada **2 m** (beirais, erro de registo), e CHM = 0 nessas células.
- Resultado: **2503 pegadas, 94,7 ha** (122,8 ha com a margem). Tiraram-se **88,3 ha** de "copa" > 2 m: quase tudo telhados.

**Deteção de árvores (variable window filter, Popescu & Wynne 2004).** Uma árvore é um **máximo local** do CHM suavizado (gaussiana σ = 0,5 px), numa janela (disco) que **cresce com a altura**: raio ≈ CW(h)/2, com `CW(h) = 3,75 − 0,179h + 0,0124h²` m (largura da copa de pinheiros).
- Com σ = 1 px as copas vizinhas fundiam-se: 53 árvores/ha no pinhal. Com 0,5 px, 82/ha.
- O disco inclui as diagonais do 3×3. Sem isso, dois píxeis vizinhos na diagonal eram ambos máximos e davam árvores aos pares. Os planaltos dão um só topo por componente.
- Altura = máximo do CHM original no 3×3. Fora de [2, 40] m: mato ou erro, e a árvore é ignorada.
- Resultado: **93 615 topos detetados.**

**Copas e árvores inferidas.**
- Cada píxel com copa (≥ 2 m) vai para o topo mais próximo, até 8 m (Voronoi restrito à copa, pela transformada de distância). O **raio** de cada árvore é o do círculo com a área do seu segmento. Assim a área coberta pelas copas desenhadas é a área de copa **real**. Com o raio do modelo CW, 93 mil copas de 1,7 m cobriam ~7% do pinhal, que tem ≥ 50%.
- A 2 m o LiDAR **não separa copas a menos de ~4 m**: um segmento com ≥ **2×** a área da copa de um pinheiro dessa altura é um grupo. Divide-se em n árvores: posições por k-means nos píxeis do segmento, altura do CHM nesse sítio.
- Estas são **árvores inferidas**, não topos detetados, e ficam marcadas (bit 7). O limiar foi testado:

| limiar | árvores/ha no pinhal | inferidas |
|---|---|---|
| 1,5× | 425 | 77% |
| **2×** | **297** | **66%** |
| 3× | 190 | 49% |

Ficou 2×: um pinhal adulto de pinheiro-bravo tem ~250–400 árvores/ha.

**Fora do MDS (faixas oeste e norte): árvores procedimentais esparsas, NÃO reais.**
- A faixa de 300 m junto à fronteira **norte** tem **28%** de copa (a média é 22,8%). Sem nada do outro lado, o pinhal acabava numa **linha reta** a ~1,2 km da partida, visível do início do trilho. A oeste há 8,6%.
- Decisão: uma faixa de **400 m** em que cada célula de 10 m copia as árvores da célula **refletida** para dentro do MDS (espelho q + (q − p), com q o píxel com MDS mais próximo), com probabilidade **0,25 × (1 − d/400)**.
- Resultado: **+4010 árvores procedimentais**, marcadas (bit 6). Mais longe, nenhuma. O chão do pinhal (`canopy.png`) só existe onde há CHM.

**Trilho.** Tiram-se as árvores com o **tronco a < 1,5 m do bordo**: eixo a < 1 + 1,5 m, na mesma spline e assentamento da app. Saíram **250**. A copa pode cobrir o trilho, como na realidade.

**Espécie.** O LiDAR não a dá. O pinhal da zona é sobretudo **pinheiro-bravo**; ~**11%** passam a **folhosa** (carvalho/castanheiro) por sorteio fixo, mais provável em copas largas e baixas (`p = 0,05 + 0,15 · clip((r/h − 0,25)/0,25)`). É uma aproximação.

**Saídas:**
- **`assets/real/trees.bin`: 282 446 árvores, 2,26 MB**, no git. Formato: cabeçalho `BTRE`, versão e n; depois 8 bytes por árvore: x, z (i16, dm), altura (u8, 0,2 m), raio (u8, 0,05 m), espécie e marcas (u8), semente (u8, variação fixa de cor, rotação e fase do vento).
- **`assets/real/canopy.png`**: cobertura das copas (fração de píxeis de 2 m com ≥ 2 m) na grelha do heightmap (1563², 4 m, linha 0 = norte), suavizada 1 px. Serve o chão do pinhal e os mapas.
- O script corre em 13 s com a cache dos edifícios (sem ela, ~9 min à espera do Overpass).

**Números:**
- Cobertura de copa na zona com MDS: **22,9%**.
- **Pinhal** (hectares com ≥ 50% de copa): **342 ha**, com **297 árvores/ha** em média (p10 219, p90 386).
- Altura média 8,0 m (p95 15,7 m); raio médio da copa 2,48 m.
- **8369** árvores a menos de 50 m do trilho. O pinhal denso fica junto à partida (os primeiros ~1,5 km); o resto do trilho é sobretudo mato e pasto.

`docs/fase10_chm_arvores.jpg`:
- à esquerda, o recorte inteiro: CHM em verdes, edifícios OSM a cinzento, sem MDS a branco, trilho a vermelho;
- à direita, um zoom de 300 m no pinhal junto ao início, com cada árvore e o raio da copa (amarelo = topo detetado, laranja = inferida).

### 2. Modelos, instancing, LOD e impostores (`src/Forest.{h,cpp}`, `shaders/tree.*`, `shaders/impostor.*`)
**Modelos.** Vêm do Kenney "Nature Kit" 2.1, **CC0** (`assets/trees/kenney/`, com a licença):
- `tree_pineTallA_detailed`: pinheiro de **134 triângulos**, tronco alto e copa em cone;
- `tree_oak`: folhosa (carvalho/castanheiro) de **194 triângulos**.

O pinheiro do kit é um cone em camadas (tipo abeto). O pinheiro-bravo tem a copa mais irregular no terço de cima, mas em low-poly a silhueta alta, o tronco nu e o verde-escuro chegam para ler "pinhal". `tools/prepare_trees.py` (`make tree-models`):
- normaliza a malha (base em y = 0, **altura 1**, **raio da copa 1**), para a matriz de cada árvore ser só escala (raio, altura, raio) com os valores **reais** do LiDAR;
- recalcula as normais de face (aspeto facetado) e tira 2 triângulos degenerados da folhosa;
- guarda só o **material** de cada vértice (casca / folhas), porque as cores do Kenney são estilizadas (verde-azulado). As cores reais vêm do shader: pinheiro verde-escuro (0,16, 0,27, 0,11), casca castanho-avermelhada, folhosa mais clara.

**Instancing** (receita `sceneparticlesinstanced` do Cookbook, 3.ª ed., cap. 10, MIT, adaptada a GL 4.1):
- A malha é enviada uma vez e cada árvore é uma **instância**, com atributos por instância (`glVertexAttribDivisor(loc, 1)`):
  - uma **mat4** (localizações 3–6): `translate(x, y_terreno − 0,3, z) · rotateY(yaw) · scale(r, h, r)`. O yaw é aleatório mas fixo (hash do índice e da semente);
  - um **vec4** (localização 7): variação de cor, fase do vento, yaw e altura.
- São 80 bytes por árvore, 22,6 MB de VBO para as 282 mil.
- A normal usa a transposta da inversa (`R · S⁻¹`) por causa da escala não uniforme.
- **Cor por árvore:** brilho 0,8–1,18 e um pequeno desvio de matiz, só nas folhas.

**Blocos de 128 × 128 m** (1767 blocos não vazios).
- As instâncias estão **ordenadas por bloco** no VBO, cada espécie no seu, e cada bloco guarda o início, o número e a caixa (AABB) das suas árvores.
- Por frame, no CPU: **frustum culling** dos blocos (planos de Gribb–Hartmann, teste do vértice positivo) e distância horizontal mínima/máxima à câmara.
- Um draw call `glDrawArraysInstanced` por bloco, espécie e passagem. O GL 4.1 não tem *base instance* (só no 4.2), por isso o início dos atributos por instância muda com `glVertexAttribPointer` antes de cada bloco.

**LOD por árvore**, com cross-fade sem piscar:
- Perto (até **160 m**, banda de 30 m): o **modelo 3D**.
- Longe: um **impostor**, um quad virado para a câmara à volta do eixo vertical.
- A escolha é feita **por árvore** no vertex shader (distância horizontal): fora do seu intervalo, os vértices vão para fora do ecrã e o triângulo é cortado.
- Na banda, as duas versões desenham-se com **dithering complementar**: limiar de Bayer 4×4 no ecrã, com o modelo onde `bayer < fade` e o impostor onde `bayer ≥ fade`. Em cada píxel aparece exatamente um dos dois, nunca os dois e nunca nenhum, e a passagem não pisca.

**Impostores**, gerados no arranque a partir do **próprio modelo**:
- FBO com 2 texturas (MRT): **albedo** e **normal no espaço do modelo**, com o material no alfa.
- **8 vistas** ortográficas à volta do eixo vertical (atlas 8 × 160 × 256 px por espécie), com uma margem de 5% para as folhas não tocarem na célula vizinha nos mipmaps.
- O fundo é transparente e **preto**, por isso nos mipmaps a cor fica pré-multiplicada pela cobertura, e o shader divide pelo alfa.
- No impostor:
  - a vista escolhida é a do azimute **local** da câmara, ou seja o azimute no mundo menos o yaw da árvore; mistura-se a vista com a seguinte;
  - a normal do atlas é rodada pelo yaw e iluminada com a **mesma** função `treeShade()` do modelo (Lambert "embrulhado" nas folhas e oclusão barata pela altura). Assim o modelo e o impostor têm a mesma cor.
- Bordas com **alpha-to-coverage** (MSAA 4×), sem ordenar quads nem misturar.
- A mistura das duas vistas dava alfa ~0,5 onde as silhuetas diferem, e o alpha-to-coverage mostrava metade das amostras (árvore translúcida). Corrigido "afiando" o alfa pelo seu gradiente: `a' = (a − 0,35)/fwidth(a) + 0,5`, com ~1 píxel de transição na borda e interior opaco.
- **Limitação:** visto de cima na vertical, um impostor fica de lado (quase invisível). Na vista da pausa não há árvores, e o pinhal aparece como manchas no chão (parte 3).
- **Ao longe:** as árvores desvanecem entre 2,4 e 3 km (alpha-to-coverage). O nevoeiro (1/14 000 m) quase não esconde nada a 3 km, por isso o fim é este desvanecimento. Para lá, o chão do pinhal mantém as manchas da floresta (parte 3).
- **Bordo do mapa:** as árvores desvanecem como o terreno (o mesmo `uEdgeFade`).

**Vento** (vertex shader, igual no modelo e no impostor): `offset = dir · amp · h · w(y) · (sin(1,3t + φ) + 0,35 sin(3,1t + 1,7φ))`, com `w = clamp((y − 0,3)/0,7)²`.
- O tronco não mexe (até 30% da altura) e a copa mexe cada vez mais.
- A amplitude é de 1,2% da altura no topo: ~18 cm num pinheiro de 15 m.
- Há duas frequências para não parecer um pêndulo, e uma **fase por árvore** para a floresta não balançar em sincronia.

**Desempenho, antes do chão do pinhal** (parte 3; a tabela final está lá) (`--bench`, 2560×1600, MSAA 4×, Apple M5, bicicleta, terreno real, s = 1 km junto ao pinhal, 400 frames por linha):
| configuração | frame | FPS | modelos | impostores (enviados) | draw calls |
|---|---|---|---|---|---|
| sem HUD, sem árvores | 3,99 ms | 250 | — | — | — |
| sem HUD, árvores (LOD 160 m, máx. 3 km) | 3,73 ms | 268 | 1388 | 57 314 | 855 |
| HUD, sem árvores | 4,35 ms | 230 | — | — | — |
| **HUD, árvores (LOD 160 m, máx. 3 km)** | **3,97 ms** | **252** | 1160 | 33 135 | 690 |
| HUD, árvores, LOD 80 m | 4,20 ms | 238 | 986 | 30 520 | 657 |
| HUD, árvores, LOD 300 m | 3,86 ms | 259 | 1877 | 31 507 | 685 |
| HUD, árvores, máx. 1,5 km | 3,78 ms | 264 | 1154 | 10 156 | 206 |
| HUD, árvores, máx. 5 km | 3,78 ms | 265 | 1154 | 84 469 | 1167 |
| **HUD, só modelos 3D até 3 km (sem impostores)** | **13,84 ms** | **72** | 95 391 | — | 1061 |

Leitura (pergunta de defesa: "como se desenham centenas de milhares de árvores?"):
- ~~As árvores praticamente não custam nada; tapam terreno~~ — **explicação errada, corrigida na Fase 11** (ver "Fase 11: FPS com e sem árvores"). A diferença de ~20 FPS entre "com" e "sem árvores" é um artefacto da medição.
- "Enviados" são as instâncias dos blocos visíveis. O vertex shader corta as que estão fora do seu intervalo.
- **Sem impostores**, as mesmas árvores como modelos 3D até 3 km custam **3,5×**: 13,8 ms, 72 FPS e ~95 mil × 134 ≈ 13 M triângulos. Os impostores são o que permite a distância de 3 km.
- O LOD entre 80 e 300 m e a distância máxima entre 1,5 e 5 km quase não mudam o tempo (±0,3 ms, dentro do ruído das medições): o custo está no terreno. Ficaram **160 m** (o pinheiro low-poly é convincente até aí) e **3 km**.
- O GPU timer do Apple M5 dá valores pouco fiáveis (ver a Fase 7); conta o tempo de frame.

**Carregamento:** as árvores (ler 282 mil registos, alturas no terreno, ordenar por bloco, VBOs e atlas dos impostores) levam **22 ms**, ou 187 ms na primeira execução (ficheiro fora da cache do disco). O arranque inteiro até ao primeiro frame leva **~575 ms**, igual sem árvores (`Arranque: … ms` na consola).

**Tecla J** (estava livre; está no menu e no H): mostra ou esconde as árvores. `--no-trees`, `--tree-lod m` e `--tree-dist m` servem para screenshots e testes. `--screenshot-aerial f.jpg --follow s` dá uma vista de "drone" oblíqua sobre um ponto do trilho.

### 3. Chão do pinhal, mapas e menu
**Chão do pinhal** (`terrain.frag`). `canopy.png` (cobertura das copas do CHM, 4 m/px, na grelha do heightmap) diz, em cada ponto do terreno, quanta copa tem por cima. Com `forest = smoothstep(0,12, 0,55, cobertura)`:
- **Textura de caruma**: ambientCG **Ground077** (CC0), com caruma e pinhas, a 5 m, mais uma 2.ª escala contra a repetição. A fotografia é laranja, por isso fica menos saturada e mais escura, misturada a 75% (deixa passar algum verde).
- **Sombra aproximada das copas**: o sol direto é multiplicado por `1 − 0,45·forest` e o céu (ambiente) por `1 − 0,25·forest`. **Não é shadow mapping**: não há sombras projetadas pelas árvores nem dependência da posição do sol. É só "aqui há copas por cima, logo chega menos luz", com a transição suave do próprio CHM. Ao longe (onde as árvores já desvaneceram, depois dos 3 km) é isto que continua a mostrar a floresta.
- A textura é lida virada na vertical pelo `loadTexture`, e o shader compensa. O texel do vértice i é `(i + 0,5)/n`.

**Minimapa e mapa da pausa:** com `uMapView` (FBO do minimapa e vista de cima da pausa), o terreno fica **verde-escuro** onde há copa (`smoothstep(0,10, 0,45, cobertura)`), em vez da caruma e da sombra. As árvores não são desenhadas nessas vistas: vistas de cima, os impostores ficam de lado, e o minimapa a 20 Hz não precisa delas.

**Menu e transição:** o início do trilho está mesmo ao lado do pinhal denso, e a copa de um pinheiro logo atrás da bicicleta tapava o fundo todo do menu. No menu escondem-se as árvores a **menos de 30 m da câmara**, com a mesma passagem por dithering. O pinhal mais atrás fica no enquadramento. Na transição, esse raio desce de 30 m a 0 com o mesmo *ease* da câmara, e a câmara passa por cima do pinhal.

**`--no-forest`:** sem árvores **nem** chão do pinhal, ou seja, a Fase 10 desligada. As linhas das Fases 8 e 9 do `make screenshots` levam-no e continuam a reproduzir-se: 3.ª pessoa e debug da Fase 9 iguais píxel a píxel. O HUD da Fase 8 só difere no disco da Partida, que saiu do minimapa na parte 0. A tecla **J** esconde só as árvores.

**Desempenho final** (`--bench`, mesmas condições da parte 2, com o chão do pinhal):
| configuração | frame | FPS | modelos | impostores (enviados) | draw calls |
|---|---|---|---|---|---|
| sem HUD, sem árvores | 4,54 ms | 220 | — | — | — |
| sem HUD, árvores (LOD 160 m, máx. 3 km) | 4,07 ms | 246 | 1090 | 35 454 | 709 |
| HUD, sem árvores | 4,79 ms | 209 | — | — | — |
| **HUD, árvores (LOD 160 m, máx. 3 km)** | **4,23 ms** | **236** | 1056 | 30 120 | 655 |
| HUD, árvores, LOD 80 m | 4,27 ms | 234 | 986 | 30 821 | 667 |
| HUD, árvores, LOD 300 m | 4,21 ms | 237 | 1882 | 33 891 | 695 |
| HUD, árvores, máx. 1,5 km | 4,07 ms | 246 | 1154 | 12 581 | 225 |
| HUD, árvores, máx. 5 km | 4,50 ms | 222 | 960 | 109 399 | 1339 |
| **HUD, só modelos 3D até 3 km (sem impostores)** | **18,32 ms** | **55** | 102 541 | — | 1099 |

- O chão do pinhal custa ~0,5 ms: duas leituras de textura a mais por fragmento do terreno (4,35 → 4,79 ms sem árvores).
- Com HUD, bicicleta e árvores: **236 FPS** (o alvo era ≥ 60). Atenção: "sem árvores" a 209 FPS **não** quer dizer que as árvores tornam a app mais rápida; ver a Fase 11.
- **Sem impostores: 55 FPS**, abaixo do alvo: é aqui que se vê para que servem.
- Com 5 km de distância máxima já se nota o custo dos ~110 mil quads (+0,3 ms).

**Screenshots:**
- `docs/fase10_primeira_pessoa_pinhal.jpg` (s = 4,6 km, o troço com mais árvores dos dois lados);
- `fase10_terceira_pessoa_pinhal.jpg` (s = 2,3 km);
- `fase10_aereo_floresta.jpg` (`--screenshot-aerial`, s = 600 m: pinhal real ao lado do trilho, chão escurecido);
- `fase10_minimapa_floresta.jpg` (manchas verde-escuras);
- `fase10_pausa_floresta.jpg`;
- `fase10_menu.jpg`;
- `fase10_chm_arvores.jpg` (debug da parte 1).

## Fase 11: verificação final

### FPS com e sem árvores (porque é que "com árvores" dava mais FPS)
A tabela da Fase 10 dava **236 FPS com árvores e 209 sem**. Parecia que desenhar 30 mil árvores tornava a app mais rápida. A explicação dada na altura ("as árvores tapam terreno e o early-z poupa o shader do terreno") **foi testada e está errada**.

**O que se verificou no código:**
- A ordem de desenho é terreno → fita → bicicleta → **árvores** → céu. As árvores vêm **depois** do terreno, por isso o early-z clássico não pode poupar nada ao terreno (quando as árvores chegam, o terreno já foi sombreado).
- No `--bench` cada linha mede **um ponto de vista diferente**: o ciclista continua a andar a 20 km/h entre linhas (~10 m por linha, ~90 m ao todo), e o número de árvores enviadas muda de linha para linha. As linhas também correm sempre pela mesma ordem ("sem" antes de "com").
- A resolução do framebuffer depende do ecrã onde a janela abre: 2560×1600 no ecrã Retina do portátil, 1280×800 num monitor externo. Duas execuções seguidas podem dar resoluções diferentes.

**Medições** (ponto de vista fixo, s = 1 km, ciclista parado; fases "sem"/"com" intercaladas 4 + 4 vezes, nas duas ordens; 2560×1600; média de várias execuções):
| experiência | sem árvores | "com árvores" |
|---|---|---|
| normal | 4,7–5,0 ms | 4,4–4,6 ms |
| árvores desenhadas **antes** do terreno | 5,0 ms | 4,7 ms |
| árvores **sem escrever profundidade** (não tapam nada) | 5,0 ms | 4,6 ms |
| árvores com **rasterizer discard** (nenhum píxel desenhado) | 4,9 ms | 4,6 ms |
| **sem árvores**, só uma espera ativa de 0,3 ms ou de 1 ms no CPU | 5,0 ms | 4,6 ms |

- As árvores cobrem ~38% das amostras do ecrã neste ponto de vista.
- O "ganho" aparece mesmo quando as árvores não desenham **nenhum** píxel, e até quando **nem há árvores**, só 1 ms de CPU desperdiçado em cada frame. Não vem do que se vê no ecrã: vem do **ritmo** a que o CPU e o GPU trocam frames.
- Sem vsync, o tempo de frame não é a soma do custo do CPU e do GPU: os dois trabalham em paralelo e o driver/compositor do macOS sincroniza-os. Um pouco de trabalho extra por frame muda esse ritmo (menos esperas, ou o GPU numa frequência mais alta) e dá, neste caso, ~0,4 ms a menos. Os timers de GPU (`GL_TIME_ELAPSED`) mudam da mesma maneira, por isso também não servem para isto no M5.
- Medindo de forma serializada (`glFinish()` antes de trocar os buffers, para o CPU esperar que o GPU acabe; 1280×800), as árvores **custam** ~0,5 ms: 2,2 → 2,7 ms. A espera de 0,3 ms também passa a somar-se, como devia.

**Conclusão (em linguagem simples, para a defesa):**
- A diferença 209 ↔ 236 FPS **é um artefacto da medição**, não um efeito real das árvores.
- O que as medições mostram com segurança:
  1. com tudo ligado (HUD, bicicleta, 282 mil árvores) a app fica muito acima dos 60 FPS (~230 FPS a 2560×1600);
  2. as árvores custam pouco (~0,5 ms por frame medido de forma serializada), **graças aos impostores**. Sem eles, só com modelos 3D até 3 km, o frame passa para ~18 ms (55 FPS); essa diferença é grande demais para ser ruído.
- Diferenças de ±0,4 ms entre linhas do `--bench` (~±20 FPS a 230 FPS) não devem ser lidas como custos reais.

**Tabela corrigida** (valores da Fase 10, 2560×1600):
| configuração | FPS medidos | leitura correta |
|---|---|---|
| HUD, sem árvores | 209 | ~210–235 FPS; diferença dentro do artefacto |
| HUD, árvores (LOD 160 m, máx. 3 km) | 236 | ~210–235 FPS; custo real ≈ 0,5 ms/frame |
| HUD, só modelos 3D até 3 km | 55 | custo real: ~4× o frame normal |

---

## Checklist do enunciado

Conferida com o enunciado (`docs/enunciado.pdf`, "Computer Graphics' Final Project", 14350, 02/Nov/2026, 3 páginas; o PDF não vai para o git). Revista de novo na Fase 11, depois das Fases 8–10. A versão para o professor está em `FUNCIONALIDADES.txt`. Entre aspas estão as frases do enunciado. A coluna "Estado" separa o que é **pedido** do que é **nosso** (além do pedido).

### Objetivo e secção 1 (introdução)
| Enunciado | Estado | Onde / notas |
|---|---|---|
| "provide the students with suited tools to master the GLSL **compute shaders**" | **em aberto** | Só aparece nesta frase; nenhum passo pede compute shaders. O macOS fica no GL 4.1 e os compute shaders são do 4.3. Perguntar ao professor. `Terrain::computeNormals` está isolada para poder passar para um compute shader. |
| aplicação OpenGL de visualização/simulação: "rendering terrain, drawing paths (the trail), and implementing a camera system (first-person or third-person)" | feito | terreno (Fase 1), trilho (Fase 2), câmara em 1.ª pessoa (Fase 3) e em 3.ª pessoa com a bicicleta (Fase 5, tecla V) |

### Secção 2: arquitetura ("OpenGL 3.3+", pasta `BikeTrail` com 4 subsistemas)
| Subsistema (enunciado) | Onde | Como se demonstra |
|---|---|---|
| OpenGL 3.3+ | contexto 4.1 core, shaders `#version 410 core` | consola no arranque (`OpenGL 4.1 ...`) |
| "Camera System (First-Person / Camera Follows Trail)" | `src/Camera.{h,cpp}` (`CameraMode`, `followTrail`, `followBike`, `move`/`rotate`, `view`, `projection`), `src/CameraTransition.{h,cpp}` | Tab alterna trilho/livre, V 1.ª/3.ª pessoa; título mostra o modo |
| "Terrain Engine (Realistic heightmap)" | `src/Terrain.{h,cpp}` (`load`, `computeNormals`, `heightAt`, `surfaceHeightAt`, `normalAt`, `renderRegion`); `TerrainConfig::loadJson` (escala do MDT real) | arranque imprime dimensões/alturas/triângulos; F mostra a malha; `--terrain real|provisorio` |
| "Trail Renderer (Mapping realistic trails onto heightmap beforehand)" | `src/Trail.{h,cpp}`, `src/Spline.{h,cpp}`, `src/NaturalCubicSpline.{h,cpp}` (por omissão), `src/CatmullRomSpline.{h,cpp}`, `src/TrailMask.{h,cpp}` | o trilho é calculado e pintado no terreno **antes** do ciclo de render (máscara construída no arranque); T mostra pontos e curvas |
| "Input Handling (Keyboard/Mouse or Automatic Simulation)" | `src/Input.{h,cpp}` (tabela `kBindings`), `src/Ride.{h,cpp}` (auto/manual) | teclado + rato **e** simulação automática (P alterna); H imprime as teclas |

### 3.1 "Camera & Bike Physics (The Navigation)"
| Enunciado | Estado | Onde / como se demonstra |
|---|---|---|
| "Position: ... `pos = P(t) + up · height`" | feito | `Camera::followTrail` + `Trail::pointAt` (P assente no terreno, height = 1,7 m); `make run`; **N** esconde a bicicleta e volta à câmara exata do enunciado; `docs/fase3_*.jpg` |
| "LookAt Target: ... `target = P(t + Δt)`" | feito | `Camera::followTrail` (Δ = 8 m de arco, prolongado no fim); `fase3_curva.jpg` |
| "Matrix Generation: Use `glm::lookAt(cameraPos, cameraTarget, cameraUp)`" | feito | `Camera::view` |
| (nosso) velocidade uniforme: `t` pelo comprimento de arco | além do pedido | `Spline::tFromDistance`, `Ride::update` (`s += v·dt`); título: +5,56 m/s a 20 km/h |
| (nosso) suavização do olhar independente dos FPS | além do pedido | `Camera::followTrail` (`1 − e^(−dt/τ)`); medições em "Suavização" |
| (nosso) "Bike Physics": modo manual com aceleração, travão e atrito | além do pedido | `Ride::update`; P + W/S |
| (nosso) bicicleta 3D: rodas `v/r`, inclinação `atan(v²κ/g)`, guiador `atan(Lκ)` | além do pedido | `src/Bike.{h,cpp}` (Fase 5); N, V |

### 3.2 "Create the Terrain"
| Enunciado | Estado | Onde / notas |
|---|---|---|
| "realistic heightmap terrain around Beira Interior", dados da DGT (GeoTIFF, "must first be preprocessed ... converted to a raw heightmap or a grayscale image") | **feito (Fase 8)** | MDT 2 m da DGT (Covilhã / Serra da Estrela) → `tools/dem_to_heightmap.py` (mosaico, recorte, nodata, 4 m/px) → `assets/heightmaps/real.png` (16 bits) + `real.json` (escala, origem EPSG:3763); é o terreno por omissão. Ver "Fase 8" |
| (nosso) trilho real: GPX do Wikiloc → pontos de controlo (`tools/gpx_to_trail.py`, limpeza + Douglas-Peucker, spline a ≤ 3 m do traçado) | além do pedido | `assets/trails/real.txt`; T mostra o GPX a magenta |
| alternativa aceite: "heightmap terrain generator (HTG)" | feito (provisório) | `tools/gen_heightmap.py` (fBm + ridged), `assets/heightmaps/provisorio_1025.png` |
| "Load a grayscale image (PNG) where white represents peaks and black represents valleys" | feito | `Texture::loadGray` (8 ou 16 bits), `Terrain::load` (`y = min + valor · (max − min)`, escala do JSON) |
| "Map pixels to a 3D grid vertex buffer (X, Height, Z)" | feito | `Terrain::load`: 1 vértice por píxel, `TerrainConfig` (4 m/px no real, 1563² vértices; 10 m/px no provisório, 1025²), index buffer com 2 triângulos por célula; F = wireframe |
| "a simple vertex shader to position them and a fragment shader with a grass or dirt texture" | feito | `shaders/terrain.vert` (MVP), `shaders/terrain.frag` (relva + terra no trilho, Phong; no real também relva seca, rocha e chão do pinhal); `docs/fase1_terreno.jpg`, `docs/fase8_primeira_pessoa.jpg` |
| (nosso) normais, Phong, consultas de altura | além do pedido | `Terrain::computeNormals`, `heightAt`, `surfaceHeightAt`, `normalAt` |

### 3.3 "Build and Render the Trail"
| Enunciado | Estado | Onde / notas |
|---|---|---|
| "use an *interpolation curve* to guide a smooth, winding bike trail" | feito | spline cúbica natural do professor (interpoladora, C2), `src/NaturalCubicSpline.{h,cpp}`; a Catmull-Rom centrípeta (C1) fica como alternativa (`--spline catmull`) |
| "Math: Calculate positions P(t) where t goes from 0.0 to 1.0 between control points" | feito | `Spline::P(t)`, `t ∈ [0,1]`; T: curva amarela |
| "Orientation: Calculate the tangent vector T(t) = P'(t) to know which direction the bike or camera is facing" | feito | `Spline::T` (e `Trail::tangentAt` no trilho assente): orienta a câmara, a fita e a direção lateral das colisões (e a bicicleta, Fase 5) |
| "tentative code ... `interpolationspline3D.zip`" | **feito (Fase 9)** | adaptado em `src/NaturalCubicSpline.{h,cpp}` (Fase 9, parte 1); o zip fica em `third_party_ref/` (fora do git) |
| técnica de desenho do trilho livre ("trail rendering approaches") | feito | máscara (principal) e fita (extra), comparadas em "Máscara vs fita" |
| "by using a pre-generated heightmap terrain ... you can easily identify the triangles of each trail" | feito | **`TrailMask::build` + `terrain.frag`**: os triângulos do trilho são os do próprio terreno, marcados pela máscara; `docs/fase2_chao.jpg` |
| (nosso) pontos de controlo num ficheiro, trilho assente no relevo, estatísticas | além do pedido | `Trail::load`, `Trail::drape`, `Trail::printStats` |

### Secção 4: "Features to Expand Your App" (os três cobertos na Fase 4)
| Enunciado | Onde | Como se demonstra |
|---|---|---|
| "**Skybox**: Add a 360-degree background environment (mountains, sky) using a cubemap texture" | `src/Skybox.{h,cpp}`, `shaders/skybox.{vert,frag}` (Cookbook: `ingredients/skybox`, cap. 5 `scenereflectcube`); cubemap CC0 com montanhas em `assets/skybox/` (`tools/hdri_to_cubemap.py`); nevoeiro com a cor do horizonte | **K**; `docs/fase4_skybox.jpg` vs `docs/fase4_sem_skybox.jpg`; `docs/fase4_skybox_livre.jpg` |
| "**First-Person Camera Bobbing**: Implement a low-frequency sine-wave offset on the camera height property (Y-axis)" | `Camera::followTrail` (`bob*`): `y += A·sin(φ)`, φ pela distância percorrida (2,6 Hz a 20 km/h); (nosso) balanço lateral a `φ/2` | **B**, na câmara do trilho a andar; medições em "Extra 2" |
| "**Collision Detection**: Use basic bounding box or distance-checking algorithms to prevent the user from straying off the trail boundaries" | verificação de distância: `Ride::update` (`|d| > w/2`), `Trail::pointAt(s, d)` | **P** (manual) + **W** + **A/D** até à borda: "COLISÃO!" no título; **T** mostra as bordas; `docs/fase4_debug_bordas.jpg` |

### Secção 5: código de referência
| Enunciado | Estado | Onde |
|---|---|---|
| "You should use the codes available from the OpenGL 4 Shading Language Cookbook (2nd and 3rd editions)" | feito (3.ª ed.) | adaptados de `ingredients/` da 3.ª edição (MIT): `Shader`, `Texture`, `TriangleMesh`, `Drawable`, `GLCommon`, `Skybox`, `ObjMesh`, stb (ver "Ficheiros vindos do Cookbook" e "Extra 1"); receita de instancing do cap. 10 nas árvores (`Forest`, Fase 10). A 2.ª edição (`daw42/glslcookbook`) não foi usada: a 3.ª tem as mesmas receitas em GL 4. |

### Documentos de entrega (Fase 11)
- `FUNCIONALIDADES.txt`: para o professor; obrigatório por secção do enunciado e extras ordenados, cada um com a tecla ou opção.
- `README.md`: apresentação, compilar e correr, regenerar os dados, teclas, opções, módulos e créditos.
- A tabela de teclas do README é gerada a partir de `kBindings` (`src/Input.cpp`) por `tools/keys_table.py` (`make readme-keys`), a mesma tabela da ajuda H e do menu. Assim não pode divergir da app.

### Verificação automática final (Fase 11)
- `make clean && make`: 0 warnings.
- 15 screenshots com o terreno real e os mesmos 15 com `--terrain provisorio`, todos sem erros e com as imagens corretas: câmara livre, vista de cima com debug, fita + máscara, 1.ª e 3.ª pessoa, sem céu + sem livery + escavado, `--spline catmull`, desvio lateral com debug, menu, transição, pausa, HUD (rumo para cima e norte para cima), fim do trilho e vista aérea.
- `--bench` nos dois terrenos: real ~230 FPS com HUD e árvores (55 sem impostores); provisório ~315 FPS (sem floresta, só existe no real).

### O que o enunciado **não** diz (para não assumir)
- Não tem prazo de entrega nem critérios de avaliação.
- Não pede bicicleta 3D, HUD/minimapa nem 3.ª pessoa como requisito (a introdução só refere "first-person or third-person"); são extras.
- Não fixa o formato da entrega (relatório, defesa); confirmar com o professor.

## Extras já feitos
| Extra | Onde | Tecla / opção |
|---|---|---|
| Fita (ribbon) com polygon offset e altura exata | `Trail::buildRibbon`, `shaders/trail.frag` | M, `--mode ribbon|both` |
| Alternar técnica do trilho | `main.cpp` (`TrailMode`) | M |
| Escavar o trilho no terreno | `Trail::carvedHeights`, `Terrain::setHeights` | G, `--carve` |
| Nevoeiro exponencial² (desde a Fase 4: cor do horizonte da skybox + desvanecimento no bordo do mapa) | `terrain.frag`, `trail.frag` (`uFogDensity`, `fogColor()`, `uEdgeFade`) | sempre ligado |
| Skybox / bobbing / colisões (secção 4 do enunciado) | ver a tabela "Secção 4" acima | K / B / A-D em manual |
| MSAA 4× | `main.cpp` (`GLFW_SAMPLES`) | sempre ligado |
| Bicicleta 3D (CC BY, Saushkin) com hierarquia de transformações, rodas, pedais, guiador e inclinação animados | `src/Bike.{h,cpp}`, `src/ObjMesh.{h,cpp}` (Cookbook), `shaders/bike.*`, `tools/prepare_bike.py` | N, `--no-bike` |
| Câmara em 3.ª pessoa | `Camera::followBike` | V, `--view third` |
| Máquina de estados MENU → TRANSIÇÃO → JOGO ⇄ PAUSA | `src/GameState.{h,cpp}` | `make run` |
| Fim do trilho: painel de resultados (tempo, velocidades média/máxima, D+/D−) com Recomeçar / Menu inicial | estado `AppState::Finished`, `Menus::drawResults` | `--screenshot-end` |
| HUD: perfil de elevação (pré-calculado; área, parte percorrida, marcador, rótulos) | `Hud::Profile`, `Hud::drawProfile` | `--screenshot-hud` |
| HUD: painel de dados (velocidade, declive suavizado com sinal/cor, altitude, distância, tempo, D+/D−, com histerese) | `Hud::drawDataPanel`, `Hud::Stats` | `--screenshot-hud` |
| HUD: minimapa circular por FBO (render-to-texture) com bússola heading-up/north-up | `src/Minimap.{h,cpp}`, `src/Hud.{h,cpp}`, `Terrain::renderRegion`, `UI::imageCircle` | I, O, `--screenshot-hud`, `--bench` |
| Menu de pausa (Esc) com resumo e vista de cima ortográfica (mesma cena, outra view/projection) + trilho como mapa | `CameraMode::TopDown`, `Camera::topDown`, `src/TrailMap.{h,cpp}`, `Menus::drawPause` | Esc, `--screenshot-pause` |
| Transição menu → jogo (Bézier cúbica + slerp de quaterniões, ease-in-out, sem atravessar o terreno) | `src/CameraTransition.{h,cpp}`, `Camera::pose/setPose` | "Iniciar trilho", `--screenshot-transition` |
| Menu inicial (UI com stb_truetype, câmara de apresentação com lens shift) | `src/Menus.{h,cpp}`, `src/UI.{h,cpp}`, `src/Font.{h,cpp}`, `Camera::showcase` | `make run`, `--screenshot-menu` |
| Pontos de referência reais (OpenStreetMap): mapa da pausa e Torre na bússola; coordenadas da partida no menu (os marcadores do minimapa e os postes 3D da Fase 9 saíram na Fase 10) | `src/Landmarks.{h,cpp}`, `src/Json.{h,cpp}`, `src/Geo.{h,cpp}`, `tools/osm_landmarks.py` | Esc (pausa), `make landmarks` |
| Árvores reais do LiDAR (CHM = MDS − MDT, sem edifícios OSM, deteção de topos): 282 mil, instancing por blocos, LOD modelo/impostor com dithering, alpha-to-coverage, vento; chão do pinhal e manchas nos mapas | `tools/canopy.py`, `tools/prepare_trees.py`, `src/Forest.{h,cpp}`, `shaders/tree.*`, `shaders/impostor.*`, `terrain.frag` | J, `--no-trees`, `--no-forest`, `--tree-lod`, `--tree-dist`, `make trees` |
| Spline cúbica natural do professor (C2) com comparação à Catmull-Rom | `src/NaturalCubicSpline.{h,cpp}`, `tools/compare_splines.py` | `--spline natural|catmull`, T (verde = a outra) |
| Terreno e trilho reais (MDT DGT + GPX Wikiloc), com pipelines Python reprodutíveis | `tools/dem_to_heightmap.py`, `tools/gpx_to_trail.py`, `Terrain` (JSON), `Trail::loadReference` | `--terrain real|provisorio`, `make real-terrain`, `make real-trail` |
| Aspeto do terreno real: relva seca por ruído fBm, rocha triplanar nas encostas | `terrain.frag` (`uRealLook`) | sempre, no terreno real |
| Livery UBI da bicicleta ("bake" de posições em espaço UV + autocolantes projetados em 3D) | `tools/livery_bike/`, `assets/bike/bike_base_color_ubi.png` | U, `--no-livery` |
| (ferramentas) gerador de heightmap e de trilho | `tools/gen_heightmap.py`, `tools/gen_trail.py` | `make heightmap`, `make trail` |
| (ferramentas) screenshots | `--screenshot*`, `--follow` | `make screenshots` |

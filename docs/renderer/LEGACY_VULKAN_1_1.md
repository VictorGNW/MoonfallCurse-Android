# Vulkan 1.1 e renderização híbrida

## Estado em 17/12/2026

O backend Android avalia a menor versão entre loader e dispositivo. A rota de compatibilidade 1.1 usa uma amostra por pixel e preserva a seleção moderna em 1.2+. A verificação da política cobre Vulkan 1.0, 1.1 e 1.2 e os requisitos de apresentação. O teste de composição gera e valida SPIR-V para os dois alvos. O encoder ASTC permanece restrito a 1.2 com os recursos necessários. Esses testes não comprovam a inicialização em hardware.

## Histórico por revisão

| Revisão | Caminho disponível |
|---|---|
| Principal `3654d34` | O backend moderno solicita Vulkan 1.2. O diagnóstico híbrido observa a submissão PICA. |
| Integração [`43bf8fe`](https://github.com/VictorGNW/MoonfallCurse-Android/commit/43bf8fe714ae502fc58c5da5f80a9919c8e89c6b) | Há código experimental para Vulkan 1.1 e validação de geometria. Os resultados abaixo pertencem a essa revisão. |

Antes de habilitar o caminho de compatibilidade, verifique a versão efetiva do loader e do dispositivo, as extensões, os formatos e a apresentação. Preserve o caminho moderno e valide a criação da superfície, o primeiro quadro, a retomada e a recriação da swapchain. O Adreno 619 com Vulkan 1.1.128 é um caso de teste pendente. Resultados em llvmpipe não comprovam funcionamento no Android.

## Escopo do protótipo em 43bf8fe

A migração começa pelos objetos opacos do cenário. A proposta é ler geometria, materiais e transformações antes de o jogo gerar comandos PICA200. O desenho nativo e o caminho PICA devem compartilhar dispositivo, alvos de cor e profundidade, ordem de execução e apresentação. O caminho PICA continua a tratar as operações ainda sem equivalente comprovado.

## Implementação inicial

- Os hooks verificados do MM3D registram as primitivas opacas do cenário com modelo CMB, grupo e índice de registro comprovados. Para o construtor indexado, a captura usa os argumentos nativos para obter quantidade, largura e deslocamento dos índices. O frontend adota o descritor quando os três campos coincidem com o trigger PICA da própria faixa de comandos. A renderização usa os dados PICA em caso de divergência. A troca de recursos invalida a atribuição antes da publicação, e a restauração de estado descarta descritores pendentes.
- Nos quatro chamadores CMB validados, a captura lê a configuração dos vértices diretamente do descritor empregado pelo jogo. O runtime usa essa configuração quando todos os 39 campos coincidem com a configuração PICA na mesma faixa de comandos. O diagnóstico registra a primeira entrada, captura, publicação e confirmação ou divergência em `TRIAEVUM_NATIVE_CMB_VERTEX_LAYOUT`.
- Os limites dos índices são calculados na primeira leitura de cada snapshot e reutilizados enquanto seu conteúdo e a largura dos índices permanecerem iguais. O diagnóstico registra correspondências em `native_index_input` e reaproveitamento em `pica_submission_index_bounds_cache_hits`.
- O Android seleciona o caminho de compatibilidade quando a versão efetiva do loader ou da GPU é 1.1. O caminho usa um render pass de cor e profundidade/stencil com uma amostra e apresenta pela swapchain Vulkan. Os desenhos continuam na GPU. DMA, preenchimentos de RAM e cópias cuja fonte é memória do jogo continuam na emulação existente. As operações que usam um alvo desenhado pela GPU respeitam a propriedade do recurso e a ordem dos comandos.
- Quando o driver não oferece o formato original de um atributo de vértice, a CPU converte o buffer para quatro componentes de ponto flutuante. O pipeline Vulkan consome o buffer convertido e o cache de geometria reaproveita a conversão quando a identidade e a versão do conteúdo são conhecidas.
- O perfil 1.1 usa a composição canônica e conserva as escolhas de resolução e texturas. Efeitos que dependem de guias adicionais, NRI e MSAA com resolve de profundidade ficam fora desse perfil. A preparação opcional do cache NRI do Forge exige loader e GPU 1.2 ou mais recentes. A seleção automática prefere um adaptador capaz de executar o caminho moderno.

## Validação local

Os arquivos alterados do runtime e do Forge compilaram para ARM64 Android. Os testes de seleção de adaptador e de composição do MM3D passaram. No Edge 60, com Mali-G615 MC2, passaram as suítes de frontend, envio PICA e captura CMB, além de um desenho indexado isolado com instância Vulkan 1.1 sem extensões de dispositivo. O teste verificou conversão de vértices e leitura de cor após dois desenhos com profundidades diferentes. A GPU do Edge 60 oferece uma versão Vulkan mais recente. A qualificação em um driver que anuncie no máximo Vulkan 1.1 continua pendente.

## Pendências de qualificação

A primeira substituição completa de um objeto ainda precisa obter os dados dos vértices e as transformações do jogo e associá-los ao material. O descritor CMB verificado já fornece o layout em quatro chamadores. Compare cor e profundidade no mesmo quadro pelos dois caminhos antes de suprimir o envio PICA correspondente, preservando transferências e interrupções. Depois, qualifique primeiro quadro, retomada e tempo de GPU no APK Android.

O inspetor de materiais aceita `--profile mm3d --romfs <diretório>` em `tools/oot3d/native_pica_frontend/inspect_cmb_shader_surface.py`. Ele conta os meshes ligados a materiais sem blend no CMB v10. Use esse recorte para selecionar candidatos e confira alpha test, profundidade, texturas e overrides no estado ativo antes do A/B.

No executável EUR já usado pelos hooks CMB, a rotina em `0x005EA250` aplica valores do material e overrides antes de chamar o escritor em `0x001565E4`. Com `TRIAEVUM_AB_SWITCH=cmb_opaque_raster` e `TRIAEVUM_AB_FRAME=<quadro>`, o rastreador associa a máscara nativa de cor e profundidade à primitiva pelo renderer, contexto, cursor e ciclo de vida do modelo. O frontend exige paridade com o registrador PICA `0x107` do mesmo desenho. O comparador Vulkan executa as duas variantes a partir dos mesmos anexos, lê cor, profundidade e stencil e mantém a saída de controle. Esse recorte aceita somente desenhos opacos, com teste e escrita de profundidade e sem blend, alpha test ou stencil. Texturas, combinadores e a substituição completa do material seguem pendentes.

Um preenchimento completo PICA pode abrir o passe com uma operação de clear para os anexos cobertos. O caminho dinâmico especifica a operação na abertura. O Vulkan 1.1 usa variantes compatíveis do render pass canônico, com o mesmo framebuffer e pipeline. Um preenchimento no meio do passe continua usando o clear explícito.

Os dois preenchimentos do mesmo comando GSP podem abrir o passe juntos quando cobrem cor e profundidade completas do mesmo alvo e as faixas são disjuntas. A ordem de submissão e a interrupção do GSP continuam associadas ao comando original. O agrupamento é opcional nos backends. Preenchimentos restaurados de saves são executados individualmente. O diagnóstico registra `pica_paired_clear_count` para os pares aplicados e `pica_paired_load_clear_count` para os que evitaram carregar os anexos na abertura.

A leitura de volta em llvmpipe confirmou a equivalência de cor, profundidade e stencil nos cinco modos do Vulkan 1.1. Um teste separado reutilizou o mesmo pipeline e framebuffer em duas variantes com teste de profundidade ativo. O impacto no tempo de GPU precisa de medição em hardware Android. Com `TRIAEVUM_GPU_TIMELINE=1`, as linhas `[pica-scope-end]` indicam o local que fechou cada passe canônico ou com guias e quantas vezes ele ocorreu por quadro.

O A/B de material opaco só registra `result=matched` quando a variante de controle alterou ao menos um pixel de profundidade e os anexos coincidem. Um desenho sem alteração de profundidade produz `result=inconclusive`.

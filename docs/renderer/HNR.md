# Renderizador híbrido experimental do MM3D

A ponte encaminha desenhos opacos elegíveis a `SubmitOpaqueWorld`. O caminho de geometria também aceita camadas identificadas com operação de fragmento convencional. A composição mantém a animação, os alvos e a ordem dos desenhos. O primeiro envio de geometria pelo NRI registra `TRIAEVUM_HNR native_geometry=active`.

## Listas de cena, cópias em blocos e preparação paralela

As listas opacas e transparentes identificadas por NativeControlFlow podem especializar o fragmento quando o endereço de origem e o valor nativo estão presentes. No MM3D esse valor pode representar o endereço de retorno. A seleção mantém as verificações de compatibilidade das entradas de malha e do programa. Iluminação isolada e sombras projetadas permanecem fora dessa ampliação. O caminho de geometria não muda.

Na derivação de textura, uma expansão integral alinhada de 2×2 ou 3×4 permite ler e quantizar um texel para o bloco inteiro. A validação inclui origem, extensão e translação. Outras regiões usam uma invocação por pixel. Várias regiões podem compartilhar uma fase de escrita com a faixa de preenchimento quando a partição é completa e disjunta, com até 32 retângulos contando a faixa. A fonte imutável permanece em leitura. A primeira e a última operação fazem as transições do destino.

No Android ARM64, texturas de cor em blocos de 8×8 completos são decodificadas diretamente no vetor de mipmaps. A partir de 65.536 pixels e 16 linhas, uma fila com capacidade disponível pode dividir a conversão em duas faixas independentes. A thread de renderização conclui a tarefa antes de reutilizar os dados ou publicar a textura.

Em TRIAEVUM_MOBILE_DRAW, os seguintes contadores são por janela de 240 quadros.

| Campo | Medição |
|---|---|
| scene_materials | Desenhos canônicos NRI do mundo com fluxo nativo e material direto |
| block_pixels | Pixels das regiões de produtores expandidas em blocos, sem o preenchimento de fundo |
| color_mips | Níveis de cor escritos diretamente no vetor final |
| split_mips | Níveis divididos em duas tarefas, inclusive quando a thread chamadora termina ambas |

## Cópias de cor e decodificação ARM64

No Android, uma captura 1:1 pode usar transferência direta do alvo de cor resolvido em RGBA8. O dispositivo precisa aceitar transferência de origem e destino no formato ótimo. A imagem capturada continua imutável. Imagens externas e resultados de composição sem uso de transferência comprovado mantêm a captura por compute.

A derivação mantém a imagem em escrita entre regiões quando duas a 32 regiões cobrem exatamente o destino, sem sobreposição. O teste verifica área, limites e interseção em coordenadas nativas antes de aplicar a densidade. Lacunas ou sobreposição conservam o tratamento anterior. Para comparar com o caminho anterior de transferência e barreiras, inicie o processo com `TRIAEVUM_MOBILE_COPY=0`. O shader usa coordenadas inteiras simplificadas para expansões de 1×1, 2×2 e 3×4. A transformação racional continua disponível para outras densidades.

Em `TRIAEVUM_COPY_REUSE`, os contadores são cumulativos. `transfer_captures` e `compute_captures` distinguem as capturas executadas. `batched_boundaries` conta transições intermediárias de ida e volta dispensadas. `mapping_hits` é um subconjunto de `derived` e conta acertos sem reconstrução do plano. Esse atalho revalida o produtor, o intervalo, o formato, as dimensões e a chave de amostragem. Ele conserva o hash dos bytes de CPU em layouts parciais.

Em ARM64 little-endian, a conversão de blocos completos de 8×8 combina a leitura em ordem Morton com a expansão dos canais por NEON. Aceita RGBA8, RGB8, RGBA5551, RGB565 e RGBA4444. Dimensões incompletas e outros formatos usam o decodificador de referência. O teste `scripts/hnr/check-uma.sh --android` compara as duas implementações no mesmo dispositivo, inclusive para entradas desalinhadas e truncadas.

## Reuso de dados por quadro

Em GPUs integradas com memória de upload compatível, o backend guarda os quatro envios recentes por categoria no quadro. Compara tamanho, intervalo e conteúdo integral, além da máscara de filtragem do fragmento. A amostra de três palavras serve apenas para rejeitar candidatos. A troca de buffer ou a reciclagem do quadro invalida as entradas. O limite para geometria transitória é 1.024 bytes. A opção de processo `TRIAEVUM_MOBILE_UMA=0` desativa essas otimizações de envio junto das demais otimizações UMA.

Para um shader canônico especializado identificado pelo gerador, o bloco de fragmento enviado termina em 2.112 bytes. Os programas paramétricos e alternativos preservam o bloco completo de 6.112 bytes. A análise na CPU conserva todos os dados. No NRI, cada posição de uniforme pode reutilizar quatro descritores de mesmo buffer, deslocamento e tamanho durante o quadro.

O registro de geometria mantém até oito descrições recentes de layout para conversão. Os consumidores compartilham a descrição imutável. Cada nova geometria fornece seus próprios vértices e índices. O gerador mantém oito programas de combinador por thread e compara as 24 palavras de controle das seis etapas e a máscara de escrita no buffer. As cores constantes e a procedência continuam específicas de cada desenho.

Em `TRIAEVUM_MOBILE_DRAW`, `geometry_hits`, `vertex_hits` e `fragment_hits` contam envios reutilizados na janela. `trimmed_bytes` conta a redução dos blocos elegíveis antes da consulta ao histórico. Estimar o tráfego físico exige medir o barramento. `layout_hits_total` e `layout_misses_total` são cumulativos. Os recortes de `general_world` por programa paramétrico, procedência CMB e entrada divergente podem se sobrepor.

## Materiais e preparação antecipada

O gerador especializado conserva os quatro materiais opacos simples e o caminho RGBA de até seis camadas. Para os materiais complexos, a CPU identifica separadamente as dependências de RGB e alfa. Ela resolve leituras do resultado anterior e do buffer com atraso de duas etapas, inclusive quando só um canal foi atualizado. O shader recebe apenas as operações que afetam a saída e uma amostra por textura de cor usada pelo material. Iluminação, névoa, recorte por alfa e profundidade mantêm os pontos de integração existentes.

Quando RGB e alfa usam os mesmos operandos sem modificadores, escala ou leitura do buffer, a rota RGBA também aceita soma com sinal, interpolação, subtração, multiplicação seguida de soma e soma seguida de multiplicação. Camadas anteriores totalmente sobrescritas podem ser eliminadas. A rota complexa compartilha expressões repetidas do mesmo canal com entradas idênticas, preservando versões do buffer, constantes de cada etapa e a dependência entre canais em DOT3_RGBA.

A rota complexa aceita iluminação primária e secundária, seleção e inversão de canais, escalas independentes, interpolação, soma com sinal, subtração, produto escalar, multiplicação seguida de soma e soma seguida de multiplicação. Cada etapa arredonda antes de aplicar a escala. Em DOT3_RGBA, o alfa usa o vermelho arredondado antes da escala de RGB.

As rotas em camadas aceitam malhas CMB, interface marcada pelo ciclo de vida nativo e atmosfera identificada pelo fluxo de controle. Sem dados de geometria nativa, a malha precisa da origem e da passagem coerentes com a camada. Nesse caso a especialização afeta apenas o fragmento. Unidades de textura desativadas produzem zero sem amostragem. O combinador complexo aceita projeção homogênea e leitura de Shadow2D na unidade zero. Ele reutiliza o resultado da função original de amostragem para todos os canais vivos. A entrada procedural habilitada usa as mesmas tabelas e validações e não ocupa um amostrador físico. A entrada procedural desativada e a textura zero do tipo 5 produzem zero sem leitura de imagem. Escritas de sombra, sombras projetadas marcadas pelo jogo, amostradores incompatíveis e desenhos sem procedência validada ficam fora da rota complexa. A chave de cache distingue a rota complexa da simples e da geral. O programa paramétrico continua disponível.

Em `TRIAEVUM_HNR`, `complex_materials` é o subconjunto de `direct_materials` que passou pela rota complexa em desenhos NRI canônicos. As contagens de geometria podem se sobrepor a ambas. `tev_gpu_tests --complex-materials` compara 4.096 vetores em 64 padrões com a referência escalar, o programa paramétrico e o gerador especializado original. `tev_gpu_tests --direct-materials` cobre as camadas RGBA simples. As entradas são cores sintéticas. Uma sessão de jogo ainda é necessária para avaliar composição, recorte, HUD e custo nos quadros reais.

No Android, o modo `Complete` pode antecipar a preparação dos fragmentos NRI depois de validar a sequência e filtrar a interface oculta. Há no máximo oito trabalhos retidos e 2.048 identidades por sessão. O desenho só aproveita uma preparação quando o código-fonte coincide byte a byte e o vértice já tem um artefato. Ao encerrar, `TRIAEVUM_FRAGMENT_LOOKAHEAD` registra os trabalhos iniciados, aproveitados e prontos na hora do desenho. Para comparar, reinicie o processo com `TRIAEVUM_FRAGMENT_LOOKAHEAD=0`.

No Forge para Android, a identidade de um pacote portátil verificado mantém a receita, o esquema e os hashes dos artefatos. Uma troca isolada do compilador de passagens deixa de gerar outra cópia do pacote. A primeira preparação com essa chave pode gravar uma cópia. Diretórios anteriores permanecem intactos. As etapas de compilação do renderizador e de preparação do dispositivo continuam com suas próprias verificações.

O backend agrupa até 16 entradas de vértices em sequências de posições consecutivas. Lacunas permanecem intactas. Posições duplicadas ou fora desse intervalo usam a vinculação convencional. O cache de comandos vale dentro da mesma passagem, para desenhos consecutivos com o mesmo pipeline. Reutilizar o conjunto de descritores exige igualdade dos 31 recursos. Os descritores de buffers uniformes são locais ao quadro e à posição na fila. Em UMA, o backend guarda uma cópia dos últimos blocos reutilizáveis na CPU, até 7.728 bytes por posição na fila, para evitar ler a memória mapeada da GPU. Compara todos os bytes e a máscara de filtragem e reserva blocos privados para os vértices de interface que recebem ajustes posteriores. Para comparar com a vinculação anterior, defina `TRIAEVUM_HNR_WORLD=0` antes do primeiro desenho e reinicie o processo.

## Validação e manutenção da base para forks

Para comparar sessões, execute `python3 scripts/hnr/frame_report.py native-stderr.log` para cada partida separadamente. Cada percentil é a mediana dos valores por janela de 240 quadros. Os passes têm amostragens distintas. Compare o mesmo percurso e as mesmas configurações, separando a primeira visita da repetição com cache aquecido. A contagem de pipelines lentos inclui somente os eventos registrados.

- A ponte NRI preserva a ordem e a quantidade de desenhos. Em sequências nativas com o mesmo pipeline, compara buffer, posição, stride e índice antes de repetir os comandos de associação. Uma mudança de escopo ou de pipeline invalida a reutilização. `geometry_binds_saved` e `pool_binds_saved` contam comandos dispensados.
- O SGSR puro e o SGSR combinado com FXAA usam pipelines independentes. O shader puro dispensa a biblioteca FXAA. Quando o vetor de busca do FXAA é exatamente zero, a cor central substitui quatro leituras na mesma coordenada. Os limiares e as resoluções permanecem iguais.
- O histórico local preserva a ordem de prioridade ao gravar e ao reabrir. Manifestos convencionais continuam ordenadas por identidade. Várias receitas com a mesma identidade validada de fragmento compartilham o binário. Receitas sem módulo são puladas antes de reservar trabalho especulativo.
- Antes de distribuir um fork, execute os testes em `scripts/hnr`, confira a assinatura da sua própria distribuição e mantenha arquivos de jogo, chaves e ambientes locais fora do repositório. Teste interface, transparências, sombras e mudanças de resolução na GPU escolhida.

## Otimizações após a sessão bade30d

- No modo `Complete`, o histórico de até 24 pipelines lentos é salvo por um trabalhador, no máximo uma vez a cada 240 quadros e no encerramento. `TRIAEVUM_PIPELINE_CHECKPOINT` informa a gravação. A próxima sessão procura os fragmentos ausentes no cache SPIR-V local. A busca examina até 2.048 entradas e limita a 8 MiB o volume de entradas candidatas. Verifica o compilador, a etapa, o conteúdo e a identidade dupla da origem. A ponte ainda compara os módulos e todo o estado ao usar um pipeline. `TRIAEVUM_PIPELINE_REPLAY` informa receitas e fragmentos encontrados. A primeira ocorrência de uma combinação nova pode continuar bloqueando.
- Capturas nativas imutáveis podem compartilhar a imagem no mesmo quadro, com a mesma origem, versão de escrita, formato, dimensões e limite de submissão. A vida útil das referências de memória do jogo é independente. Cópias integrais sem deslocamento podem reaproveitar também a conversão. `TRIAEVUM_COPY_REUSE` informa contagens acumuladas. `shared_derived` é parte de `derived`.
- Uma barreira global de escritas de fragmento continua válida entre passagens na fila gráfica até outra escrita de sombra ou o próximo quadro. Uma nova passagem dinâmica sem guias pode limpar os anexos na abertura. A rota clássica mantém a limpeza explícita.
- Após abrir o escopo de renderização e confirmar quem envia o desenho, somente o caminho Vulkan de compatibilidade aloca e atualiza seu conjunto de descritores. O NRI mantém seus próprios conjuntos. Em `TRIAEVUM_MOBILE_DRAW`, `vk_fallback_sets` conta as alocações de compatibilidade. `general_world` e `general_ui` detalham a camada dos materiais gerais e `general_projected_shadows` pode se sobrepor a elas.
- Em `TRIAEVUM_HNR`, `dynamic_commands_saved` conta comandos de cor de mistura, referência de stencil e taxa de sombreamento evitados entre desenhos nativos consecutivos no mesmo pipeline e escopo. `image_lookups_saved` conta consultas de imagem dispensadas dentro do mesmo conjunto. Cada ligação mantém seu próprio filtro e nível de detalhe. Esses contadores medem trabalho de CPU evitado. A avaliação de tempo de GPU requer comparar a mesma cena.
- `TRIAEVUM_MOBILE_DRAW` mede a cada 240 quadros os materiais diretos com efeitos, os desenhos sem camada, os demais materiais gerais e os programas alternativos. Os contadores de anisotropia representam vínculos de textura em desenhos NRI, não acessos físicos ao barramento. O filtro configurado é preservado.
- A variante SGSR recebe a cena já composta. Ela mantém EdgeDir e FXAA quando solicitado e dispensa as leituras de guias de efeitos. Em áreas lineares planas, cinco amostras RGB idênticas permitem retornar a cor central do FXAA antes da conversão de luminância. O shader convencional continua tratando os efeitos pendentes.

As medições anteriores não permitem estimar o ganho dessas mudanças. Comparar o mesmo percurso, primeiro com cache frio e depois aquecido. Observar os percentis de quadro, a criação de pipelines e possíveis diferenças em sombras, céu, cenas transparentes e interface.

## Medições no Android

Com o tempo de GPU no HUD, `TRIAEVUM_GPU_PASS` registra o intervalo do quadro a cada apresentação medida. Os detalhes usam um quadro a cada sete, ou todos com o diagnóstico completo. A janela de 240 quadros informa quantas chamadas de cada etapa foram acumuladas. `texture_capture` mede a captura e `texture_derive` inclui o preenchimento da textura para amostragem.

Em `TRIAEVUM_GPU_COVERAGE`, `complete` conta as amostras detalhadas que couberam em 256 intervalos. Os tempos de cobertura usam apenas essas amostras. `mean_covered_ms` conta uma vez cada intervalo coberto. `mean_overlap_ms` soma o excedente das etapas sobrepostas. O tempo sem marcação pode incluir trabalho, sincronização e lacunas entre envios. A espera da CPU entre envio e sinalização da cerca de leitura é uma medida separada, calculada sobre a janela inteira.

`TRIAEVUM_HNR` conta comandos e descritores evitados. Ao encerrar, `TRIAEVUM_GPU_COPY_SAMPLER` informa em `split_fills` quantos preenchimentos cobriram apenas uma faixa complementar. `skipped_fill_pixels` soma os pixels que deixaram de ser escritos duas vezes. O corte exige uma única região de largura ou altura completa junto à borda. As duas escritas disjuntas mantêm a imagem em modo de escrita até terminar a segunda.

Execute `scripts/hnr/check-gpu.sh` para validar agregação, sobreposição, volta do contador, limite de consultas e cobertura das faixas. O teste Vulkan isolado em `tools/renderer/tev_program/texture_copy_derive_gpu_tests.cpp` compara cinco formatos nas duas orientações de linha. Para avaliar o resultado no jogo, compare cenas equivalentes com os mesmos ajustes e verifique também P95, P99, HUD e transparências.

Para verificar shaders de composição, decodificação DDS e o módulo ASTC, configure `ANDROID_NDK_HOME` e execute `scripts/hnr/check-mobile.sh`. No aparelho, procure `TRIAEVUM_SGSR_EDGEDIR` com resultado e motivo, e `TRIAEVUM_BCN_ASTC result=recorded` para a primeira textura enviada ao encoder.

## Reprodução

Na raiz do projeto em Linux com Bash, Python 3 e GCC 14 com C++20, execute o [teste local](../../scripts/hnr/check-host.sh).

```sh
scripts/hnr/check-host.sh
```

Ele usa o pacote SPIR-V existente e o backend de gravação dos testes da ponte. Compila o agendador e a ponte com o diagnóstico ligado e desligado, reutilizando as demais unidades. Verifica a ausência de log no padrão, uma indicação sintética de opaco, ordenação, transferência, replay e materialização. O teste negativo injeta duas discrepâncias em uma sequência isolada.

Para um build de diagnóstico, acrescente `-DTRIAEVUM_HNR_SHADOW=ON` ao configurar o CMake de `ports/android/runtime`. A definição é privada de `oot3d_native_pica_vulkan_bridge`. O padrão OFF exclui o observador na compilação. A ponte é compartilhada com outros títulos. Confirme o título e a revisão antes de interpretar qualquer captura.

```sh
python3 scripts/hnr/summarize.py native-stderr.log
```

O [resumo](../../scripts/hnr/summarize.py) retorna 0 com amostras válidas, 1 com erros e 2 sem registros. Use um arquivo por sessão. Não publique logs brutos com dados pessoais.

## Como interpretar

- `TRIAEVUM_HNR_SHADOW` registra as primeiras três sequências e múltiplos de 127, além de falhas após publicação. A comparação ocorre em todos os draws do agendador quando compilada. O observador mantém apenas contadores e uma referência temporária ao vetor publicado. Nenhum ponteiro guest é persistido.
- `seq`, `ns`, `host` e `resets` identificam a sequência de composição, namespace, apresentação do host e resets do agendador. Não identificam a geração de uma lista guest nem o refresh original. `kind` vale 0 para atual, 1 para interpolado, 2 para repetido, 3 para flush de dependência e 4 para frame nativo.
- `expected` exclui o HUD omitido. `draws` conta submissões aceitas. `mismatches` compara posição, ID, alvo, domínio e atribuição, incluindo identidade temporal. `identified` conta identidades temporais disponíveis. `complete=0` ou divergências exigem investigação. A publicação e a submissão usam o mesmo plano de origem, portanto essa checagem não prova equivalência com uma captura independente do jogo.
- `order` resume a ordem de eventos, IDs, origem da lista, pipeline e identidade temporal disponível. Não é hash de pixels nem identidade estável entre sessões. `materialize` conta solicitações de visibilidade guest da cópia, não confirma entrega de interrupção. O agendador original continua dono de PPF/GSP. Apresentações de snapshots já existentes fora de Execute não entram na amostra.
- `opaque` e `candidates` indicam cobertura observada. O filtro exclui atores, sombras projetadas, testes alpha/stencil, mistura com destino, cópias pendentes e outras incertezas. ONE/ZERO usa a regra de substituição do próprio backend. A primeira combinação de PC e pipeline por amostra serve para investigação. Não prova imobilidade, ausência de skinning, equivalência de material ou ausência de alias parcial. A frequência do primeiro candidato não é frequência de todos os materiais.

## Inventário e limites

Base e355202. O agendador comparado no TriAevum e em contatg/MoonfallCurse-Android tinha o mesmo blob db534b6. Não houve importação. [Adaptador](../../titles/mm3d/adapter/mm3d_title_session.cpp) e [rastreador](../../titles/mm3d/adapter/mm3d_pica_composition.cpp) já verificam blocos e palavras de guarda da imagem prevista. A revisão documentada é EUR v1.1. Não generalizar os endereços para USA ou outra revisão.

| Evidência no adaptador | Uso e restrição |
|---|---|
| Visita 0x005EF054, lista em r0 | Retorno 0x0011EF3C delimita opacos e 0x0011EF58 translúcidos. Há outras visitas à mesma função. |
| Skybox 0x005B51D0 | Domínio distinto dos opacos da cena. |
| Modelo com vtable verificada e recursos a partir de +0x90 | Identidade e vida útil. Ainda falta provar layout de geometria, material e transformações de um emissor específico. |
| Layout 0x00126294, finalização 0x001262E0 e quads 0x0012C6A8 | Um lote pode ser descarregado pelo proprietário seguinte. Não substituir por endereço ou ordem isolados. |

## Estado do plano

| Item | Entrega atual e próximo limite |
|---|---|
| HNR-001/002 | Inventário e [observação da ponte](../../tools/oot3d/native_game_runtime/hybrid/hnr_shadow.h). Falta ligar a captura independente ao emissor correto, inclusive saltos e gerações guest. |
| HNR-003/006 | [Contrato CPU](../../tools/oot3d/native_game_runtime/hybrid/hnr_route.h) com ordem explícita, geração, refresh, namespace, versão e intervalos físicos. Preflight sem escrita, revalidação, fallback antes do commit e parada em erro. A agenda é emprestada e deve permanecer imutável. O dono precisa recapturar versões após execução. Não há integração com o tracker persistente da GPU. |
| HNR-004/005 | Observação parcial e triângulo opaco sintético. [Testes](../../tools/oot3d/native_game_runtime/hybrid/hnr_tests.cpp) usam um contrato restrito a float3, cor sólida, alvo e depth de 4 bytes por pixel. Nenhum material real autorizado. |
| HNR-007 | Pendente de ABI comprovada, recursos e teste diferencial. Antes de substituir, integrar a preparação e o consumo da composição sem perder eventos ou escrever duas vezes. |
| HNR-008 | Resumo e protocolo abaixo. Custos reais desconhecidos. |
| HNR-009 | Contratos CPU independem de Vulkan. [Modern](../../runtime/three_ds_recomp/src/fast/backends/gfx_vulkan.cpp) pede Vulkan 1.2. O [device](../../runtime/three_ds_recomp/src/fast/backends/gfx_vulkan_device.cpp) condiciona synchronization2 e dynamic rendering a 1.2, extensões e features. [Legacy](LEGACY_VULKAN_1_1.md) ainda requer inicialização própria, passes clássicos, sincronização compatível, validação dos formatos e auditoria SPIR-V 1.3. |

## Próxima validação

1. Comparar OFF e ON na mesma revisão, cena, opções, resolução, driver e condição térmica. Separar cache frio e quente, interpolação e frame original. Registrar p50/p95/p99, RSS, tempo CPU/GPU e energia por frame. Comparar repetições para estimar o custo da instrumentação.
2. Exigir zero discrepâncias, conferir pausas, restauração, troca de alvo, cópias, aliasing e HUD. Uma captura representativa com proveniência de modelo e material é necessária para selecionar o primeiro caso real. Logs agregados sozinhos não demonstram a ABI.
3. Só então comparar cor, depth/stencil e efeitos observáveis do primeiro executor com a referência PICA. Repetir em Mali, Adreno e Xclipse antes de qualquer ativação por padrão.

### Filtro de geometria

O contador `simple` restringe os candidatos a triângulos sem índices ou texturas, com um atributo float3, passo de 12 bytes e espaço suficiente no buffer. `simple_pc` e `simple_pipeline` registram a primeira ocorrência na amostra. O resumo mantém compatibilidade com registros antigos e conta em `shape_samples` somente amostras com o filtro. Não há garantia de que o atributo represente posição ou de que a matriz e o material sejam conhecidos.

O roteador de CPU exige alinhamento de quatro bytes para o caso sintético, usa uma cópia do packet durante preparação e commit e revalida os recursos após a preparação. Os testes cobrem buffer curto, endereço desalinhado, mudança do packet original e ausência de prova. A indicação de geometria não autoriza o roteador a substituir draws do jogo.

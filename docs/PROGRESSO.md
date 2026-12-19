# Moonfall Curse Android · progresso do renderizador

## 19/12/2026 · Versão 0.5.2 e teste no Edge 60

Consulte o [estado da distribuição](DEVELOPMENT_STATUS.md) para identificar o APK. Os resultados abaixo separam os testes do aparelho das verificações em código.

- **Instalador.** No Moonfall FG, o Forge reconheceu USA v1.1 e concluiu a preparação de 3.015 pipelines após a correção do catálogo. Esse total depende da sessão e da configuração.
- **PanVK.** No Edge 60 com Mali-G615 MC2, o teste usou um driver importado. A [investigação da tela preta](renderer/MOBILE_VALIDATION.md#panvk-e-a-tela-de-preparação) identificou a conversão incorreta de um limite de framebuffer. A correção está na 0.5.2.
- **Frame Gen.** No teste de equivalência ARM64, 742 amostras coincidiram com a referência. A GPU ainda desenha os quadros intermediários. Use o [relatório por tipo de quadro](optimization/FRAME_GEN_PROFILE.md) para investigar cenas abaixo da meta de apresentação.
- **Tradução.** A análise de um pacote instalado identificou dois conflitos entre texturas de `Joker.Main.gar` e a interface HD. Os testes de camadas RomFS e 22 testes do carregador de texturas passaram. A comparação visual no APK oficial continua pendente.

## Histórico de 18/12/2026 · Preparação e memória

- O Forge encontrou todas as 72 entradas modernas no pacote embutido. O teste anterior encontrou 65 de 70 e precisou de quatro compilações e uma leitura de cache. O catálogo de compatibilidade contém mais 35 entradas.
- A fila atende primeiro os pedidos do quadro atual. O histórico pode recuperar módulos de vértice e fragmento na mesma busca. O upload Vulkan pode enviar vários níveis da textura de uma vez.
- Quando o Android sinaliza aquecimento severo, o renderizador suspende novas antecipações opcionais e o limitador adapta a espera ativa. Os avisos de pouca memória permitem liberar recursos ociosos depois da conclusão do trabalho da GPU.

O [guia de validação](renderer/MOBILE_VALIDATION.md) separa os testes sintéticos da medição no celular. **Os números de desempenho abaixo pertencem ao APK de 13/12, revisão [b6901a47](https://github.com/VictorGNW/MoonfallCurse-Android/commit/b6901a47af680636ddc514aeedca09de82e3633c).**

## O que mostrou o teste de 13/12 no Edge 60?

O jogo já usa o renderizador nativo para boa parte da cena. No Motorola Edge 60 com Mali-G615 MC2, **82,1% dos comandos de desenho registrados pela ponte gráfica usaram materiais diretos**. Isso inclui materiais com iluminação, transparência e combinações de cores mais complexas. A porcentagem descreve a cobertura do código. O custo de desenhar uma cena depende também do tamanho e da complexidade de cada objeto.

**Ainda podem ocorrer travamentos perceptíveis.** Na partida de 13/12, o tempo típico da GPU ficou em 21,78 ms por quadro. Em um momento específico, a criação de um pipeline gráfico levou 1,12 segundo. Para quem joga, essa espera pode parecer um congelamento mesmo quando os quadros vizinhos estão fluidos.

| Dúvida | Resposta curta |
|---|---|
| O PICA já foi substituído por completo? | A substituição é parcial. O jogo ainda usa o estado gráfico original e o caminho geral para desenhos que exigem tratamento específico. |
| Posso esperar 60 FPS constantes? | Ainda não. A 60 FPS há cerca de 16,67 ms disponíveis por quadro. A medição típica da GPU já ultrapassou esse valor nessa sessão. |
| A qualidade foi reduzida para ganhar velocidade? | As últimas alterações preservam a resolução configurada e os limiares dos filtros. A equivalência visual em todas as cenas ainda precisa ser conferida. |
| Funciona em outras GPUs? | A base usa verificações de recursos do dispositivo. Esta rodada de testes físicos cobriu o Edge 60. Adreno e Xclipse continuam sem validação nesta revisão. |
| Preciso compilar para testar? | Confira as [Releases](https://github.com/VictorGNW/MoonfallCurse-Android/releases) e o SHA de cada pacote. Uma versão publicada pode ter código diferente desta branch. |

Para instalar, comece pelo [README](../README.md). Para compilar, repetir medições ou criar um fork, use o [guia de validação](renderer/MOBILE_VALIDATION.md).

## Como o quadro chega à tela

1. **CPU e comandos do jogo.** O código ARM64 prepara a cena. O frontend interpreta o estado do PICA, o sistema gráfico do 3DS, e identifica a origem dos desenhos.
2. **Geometria e materiais.** A geometria define quais triângulos desenhar. O material determina a cor e a transparência de cada ponto. O renderizador pode especializar uma dessas partes mesmo quando a outra precisa do caminho geral.
3. **Texturas e memória.** A CPU converte dados de textura. O backend reaproveita dados idênticos ainda válidos no quadro. Cópias compatíveis podem expandir um texel, a unidade de uma textura, para um bloco inteiro.
4. **GPU e composição.** A ponte NRI envia comandos ao Vulkan. O jogo compõe a cena com os efeitos ativos. Quando a interface pode ser separada, o SGSR amplia a cena antes de desenhar o HUD, como corações, ícones e textos.

### O que as dez etapas entregaram

| Etapas | Implementação | Limite atual |
|---|---|---|
| 1–3 | Menos cópias, cache de dados de desenho e especialização de materiais. Em memória compartilhada, o envio de parâmetros de fragmento elegíveis cai de 6.112 para 2.112 bytes. | A economia nominal de 4.000 bytes por bloco ocorre antes do cache. Medir tráfego físico exige contadores de memória. |
| 4 | Reconhecimento das listas de cena opacas e transparentes do MM3D pelo fluxo de execução. | Dados incompatíveis, iluminação isolada e sombras projetadas mantêm as proteções do caminho geral. |
| 5 | Leitura por bloco de 2×2 ou 3×4 nas expansões integrais alinhadas. Agrupamento de regiões com cobertura comprovada. | Escalas fracionárias e regiões incompatíveis continuam com o tratamento por pixel. |
| 6 | Conversão ARM64 NEON direto na cadeia de níveis de textura. Divisão de texturas grandes quando há trabalhador disponível. | A sessão recente teve zero divisões registradas. O teste sintético exercitou o caminho paralelo. |
| 7 | Reuso de comandos que associam geometria e grupos de descritores à GPU. | A ordem e a quantidade de desenhos são preservadas. Desenhos consecutivos ainda podem exigir estados diferentes. |
| 8 | Variantes separadas de SGSR puro e SGSR com FXAA, o filtro de suavização de bordas. | A ampliação depende de uma fronteira conhecida entre cena e interface. A escala convencional continua disponível. |
| 9 | Histórico de até 24 pipelines lentos, ordenado pelo custo. Receitas compatíveis compartilham o mesmo shader compilado. | A primeira ocorrência de uma combinação nova ainda pode bloquear o quadro. |
| 10 | Testes de regressão, relatório por sessão e instruções para reproduzir a base em forks. | Ainda faltam comparação controlada, testes prolongados e validação física em outras GPUs. |

Detalhes de implementação em [renderização híbrida](renderer/HNR.md), [memória compartilhada](optimization/MOBILE_UMA.md), [SGSR EdgeDir](optimization/GSR_EDGEDIR.md) e [cache de pipelines](optimization/PIPELINE_CACHE.md).

## Como interpretar os testes no Edge 60

O APK de `b6901a47` foi identificado pelo SHA-256 do pacote instalado. O registro foi copiado durante a partida, sem controlar o jogo. Foram consideradas 31 janelas completas de 240 quadros para o tempo de GPU. Os contadores de desenhos têm seu próprio intervalo de publicação.

**Quanto menor o tempo, melhor.** Em uma janela, P50 é o ponto central. P95 é o tempo dentro do qual terminaram aproximadamente 95% dos quadros. P99 ajuda a observar os quadros mais lentos. A tabela mostra a mediana dos percentis de cada janela.

| Sessão | Quadros medidos | GPU P50 | GPU P95 | GPU P99 |
|---|---:|---:|---:|---:|
| [d9b4fff7](renderer/metrics/edge60-d9b4fff7.txt) | 9.360 | 25,628 ms | 30,601 ms | 33,833 ms |
| [b6901a47](renderer/metrics/edge60-b6901a47.txt) | 7.440 | 21,778 ms | 27,656 ms | 33,233 ms |

A segunda sessão apresentou tempos menores para o quadro completo. **A diferença não permite atribuir um ganho percentual à atualização.** O percurso, a temperatura e o estado do cache não foram controlados. A composição da amostra também mudou. O ampliador esteve presente em 18 de 39 janelas na primeira sessão e em 9 de 31 na segunda.

### Onde a GPU gastou tempo em b6901a47

| Etapa medida | Amostras | P50 | P95 |
|---|---:|---:|---:|
| Renderização nativa | 817 | 14,243 ms | 17,119 ms |
| Preparação de texturas a partir de cópias | 623 | 3,540 ms | 4,492 ms |
| Captura de texturas | 623 | 2,157 ms | 2,484 ms |
| Suavização de bordas | 205 | 2,390 ms | 3,680 ms |
| Ampliação | 133 | 1,048 ms | 1,233 ms |

Essas etapas têm amostragens diferentes. Somar as linhas produziria uma estimativa incorreta. A renderização nativa merece investigação adicional. Seu P50 passou de 11,719 para 14,243 ms entre as duas amostras, mesmo com o tempo do quadro completo menor na segunda.

### Por que uma pausa de 1,12 segundo pode escapar do P99?

Um pipeline reúne os shaders e as regras que a GPU usa para desenhar. No quadro 6.264, o registro de espera apontou **1.119,295 ms na criação do pipeline** e 11,919 ms na preparação do shader. Essa espera acontece durante a preparação do desenho e pode ficar fora do intervalo cronometrado na GPU. Além disso, um evento isolado pode ficar acima do P99 de uma janela e desaparecer na mediana das janelas.

O início da sessão encontrou oito receitas anteriores e recuperou os oito fragmentos no cache local. Uma combinação ainda exigiu criação lenta. O teste mais informativo agora é repetir o mesmo trecho após reiniciar o aplicativo e verificar se a pausa reaparece.

### Cobertura e uso de memória

Nos registros `TRIAEVUM_HNR` da captura, houve 1.294.749 desenhos. As categorias abaixo se sobrepõem.

| Contador | Total | Interpretação |
|---|---:|---|
| `native_geometry` | 1.096.621 | 84,7% dos desenhos usaram geometria nativa. |
| `direct_materials` | 1.062.606 | 82,1% usaram material direto. |
| `complex_materials` | 1.010.304 | Subconjunto dos materiais diretos, com cálculo especializado de cor e alfa. |
| `geometry_binds_saved` | 38.046 | Comandos repetidos de associação de geometria dispensados. |
| `pool_binds_saved` | 480.926 | Associações repetidas do grupo de descritores dispensadas. |

A memória compartilhada entre CPU e GPU, chamada UMA, estava ativa. O registro móvel contou 229.780.992 pixels expandidos em blocos. O dispositivo informou disponibilidade do conversor BCn para ASTC, dois formatos de compressão de texturas. A captura não contém confirmação de envio de textura ao conversor. O ganho em RAM, bateria e tráfego de memória permanece sem medição direta.

## O que foi verificado e o que ainda pode falhar

| Evidência | Resultado | O que falta conferir |
|---|---|---|
| Materiais sintéticos na GPU, durante as etapas 4–6 | 4.096 casos diretos e 4.096 complexos sem divergências nas comparações executadas. | Transparências sobrepostas, iluminação, sombras e recorte em cenas reais. |
| Cópias sintéticas na GPU, durante as etapas 4–6 | 614.400 pixels comparados em cinco configurações, sem divergências. | Transições de cenário e efeitos que leem partes da imagem anterior. |
| Decodificação ARM64 | Caminhos serial e dividido conferidos contra a referência escalar, incluindo entradas truncadas. | Frequência de uso e custo sob carga real. |
| Revisão b6901a47 | Compilação, assinatura, instalação, variantes SPIR-V, ponte Vulkan e histórico de pipelines verificados. O save conferido permaneceu íntegro após a atualização. | Estabilidade prolongada, suspensão, retomada e compatibilidade visual em mais dispositivos. |

## Próximos testes por prioridade

1. **Pausas de compilação.** Repetir a mesma rota duas vezes, preservar o cache entre execuções e comparar `PIPELINE_STALL`, `PIPELINE_REPLAY` e os tempos de apresentação.
2. **Custo da cena.** Repetir um trecho com muitos personagens e transparências, com o mesmo save, câmera, resolução e configuração gráfica. Medir separadamente renderização nativa e cópias.
3. **Qualidade da imagem.** Comparar SGSR, FXAA e escala convencional nos mesmos pontos. Procurar cintilação em vegetação, halos em diagonais, textos borrados e mudanças de cor.
4. **Desempenho sustentado.** Registrar temperatura, memória e tempos por janela desde o início até o aparelho estabilizar. Repetir em outros modelos antes de generalizar os resultados.

Para [relatar um problema](https://github.com/VictorGNW/MoonfallCurse-Android/issues), informe revisão, aparelho, Android, GPU, driver, preset e o trecho em que ocorreu. Diga se a falha voltou na segunda execução. Envie apenas o resumo revisado. Preserve em privado os arquivos do jogo, saves, chaves e identificadores pessoais.

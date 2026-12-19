# Interpolação visual e uso da CPU no Android

## Caminho ativo

O perfil Android do Forge solicita simulação nativa a 30 Hz e apresentação a 60 Hz, com admissão de entrada automática. As configurações gráficas podem alterar esse ritmo. O host já usa duas threads por padrão. A principal executa a simulação A32, acessa a memória do jogo e fecha a lista de desenhos. A thread de renderização combina os quadros, interpola o estado visual e envia os desenhos ao backend gráfico. A GPU continua renderizando os quadros intermediários. O modo 2× pode executar a lista nativa e duas amostras visuais por atualização do jogo.

A admissão de entrada pode esperar o quadro anterior para reduzir a latência. A fila de renderização também sincroniza leituras e cópias da memória do jogo. Uma espera na CPU pode ter origem nessas dependências ou na GPU. Ver [apresentação paralela](../TRIAEVUM_PARALLEL_PRESENTATION.md) e [diagnóstico de tempos](FRAME_TIME_TRIAGE.md).

## Trabalho distribuído

A principal, desde a integração de `594413b`, usa até duas threads auxiliares persistentes por sessão com apresentação paralela. O jogo e o renderizador compartilham essas threads. Se ambas as etapas pedirem ajuda ao mesmo tempo, a segunda continua localmente. Cada chamada termina antes de liberar os dados de entrada.

- No fechamento do quadro, cada lote calcula as identidades dos desenhos em posições independentes. Um quadro único pode assumir o vetor de comandos inteiro quando sua capacidade não excede o dobro do tamanho necessário.
- No renderizador, os lotes analisam mudanças entre desenhos correspondentes e interpolam vértices, uniformes, luzes e estado visual. Os contadores e o cache de luzes são locais a cada participante. A redução usa os mesmos percentis e critérios de continuidade.
- A simulação, a correspondência de desenhos, o cálculo de movimento compartilhado de esqueletos, as transferências e a submissão Vulkan mantêm a ordem existente. Uma lista rejeitada durante a validação libera os IDs que acabou de reservar.
- O limiar inicial é 128 desenhos. Cada participante reivindica 16 desenhos por vez, 32 em listas com pelo menos 1.536 e 64 a partir de 3.072. A thread que pediu o trabalho também processa lotes. A aplicação não fixa afinidade nem força frequências.

## Seleção de threads

Na inicialização o Android consulta os CPUs permitidos ao processo e as capacidades por CPU. Se as capacidades estiverem ausentes ou forem uniformes, tenta a frequência máxima. A primeira diferença de pelo menos 15% entre valores ordenados estima a separação entre os grupos. Se as frequências forem uniformes, o grupo inclui todos os CPUs permitidos. É uma heurística e pode errar em SoCs com vários grupos.

| Núcleos rápidos estimados | Auxiliares automáticas |
|---|---|
| Até 2 ou dados indisponíveis | 0 |
| 3 | 1 |
| 4 ou mais | 2 |

O Android decide em quais núcleos executar as threads. Quando o sistema impede a criação de alguma auxiliar, os participantes restantes concluem o trabalho. Fora do Android a execução padrão continua sem auxiliares visuais. Para comparação controlada, `TRIAEVUM_VISUAL_WORKERS=0`, `1` ou `2` substitui a estimativa, respeitando o limite de CPUs disponíveis quando conhecido. A seleção da apresentação serial desativa o grupo.

Quando o Android sinaliza limitação térmica severa, o modo automático com duas auxiliares admite apenas uma por lote. A segunda permanece disponível para o próximo lote após a recuperação. A mudança preserva o modo manual e os lotes já iniciados.

O resumo de encerramento conta lotes com limite reduzido em `thermal_batches`, chamadas que encontraram o grupo ocupado em `busy_batches` e lotes em que nenhuma auxiliar entrou em `caller_only_batches`. Esses últimos dois casos podem ocorrer mesmo com várias CPUs disponíveis. Compare tempos de CPU e GPU na mesma cena antes de ajustar o número de auxiliares.

## Evidência e validação

- `TRIAEVUM_VISUAL_CPU` informa a origem da estimativa automática quando disponível. `TRIAEVUM_VISUAL_POOL` mostra auxiliares pedidas e criadas. `TRIAEVUM_VISUAL_WORKERS` no encerramento registra lotes e itens processados pelas auxiliares e pelo solicitante. O mesmo desenho pode contar em várias etapas.
- O executável `oot3d_native_pica_visual_frame_equivalence_tests` aceita `--workers` para testar topologias sintéticas, disputa, recuperação e ordem. Use `0` com cada quantidade de auxiliares para comparar com a implementação de referência, `--threads` para sessões concorrentes e `--bench 24` para uma medição curta em CPU. O script `scripts/hnr/check-host.sh` cobre a ordenação e a recusa de duplicatas.
- No Linux, com duas auxiliares, o teste sintético de preparação e duas amostras caiu de 0,719 para 0,468 ms em cenas de aproximadamente 200 desenhos e de 1,382 para 0,948 ms com aproximadamente 400. São os melhores tempos médios de três passagens curtas na mesma máquina. O teste não inclui execução do jogo, chamadas Vulkan, apresentação ou limites térmicos de um celular.
- No aparelho, comparar o mesmo trecho com 0 e com o modo automático, usando o mesmo driver, preset e cache aquecido. Conferir `parallel_presentation`, `input_admission`, `matching_seconds`, `analysis_seconds`, `sampling_seconds`, períodos de apresentação, p95/p99, latência e temperatura. Verificar HUD, cortes de câmera, pausa e retomada. Medir separadamente a taxa de simulação e a de apresentação.

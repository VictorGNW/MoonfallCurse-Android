# Pipeline cache

- Distinguir cache de driver, cache de shaders, artefatos PICA e pipeline NRI.
- Definir identidade de compatibilidade por GPU/driver, renderer, versão de shader e configurações relevantes.
- Persistir de modo atômico e com limites de tamanho; não aceitar dados corruptos.
- Evitar flush excessivo ou serialização bloqueante durante frames.
- Medir misses a frio/quente e custos de preparação.
- Não afirmar benefício sem resultados; manter fallback após invalidação.

## Gravação após trocar de driver

Na branch após a 0.5.2, o jogo reaproveita o marcador do último driver somente quando o NRI aceitou dados de cache. Após preparar pelo menos uma receita, a tarefa de inicialização libera o pacote temporário e solicita uma gravação assíncrona, sem esperar o intervalo periódico de 60 segundos. O limite de memória da cópia periódica continua valendo. Uma gravação iniciada antes do pedido não pode confirmar essa preparação. A gravação final bem-sucedida também pode confirmá-la.

No diagnóstico, `driver_warmup_result` informa a quantidade preparada e o motivo da parada. `complete` indica o fim da lista e pode incluir receitas recusadas. `deadline`, `memory` e `thermal` indicam que parte do trabalho ficou para o uso normal. `driver_warmup_saved` confirma a gravação do marcador após o cache. Se o Android interromper o processo antes disso, ou se o cache for rejeitado, a próxima abertura volta a tentar. O controle térmico pode adiar a preparação opcional.

## Diagnóstico Android e Forge na principal

Use duas execuções da mesma versão, perfil, driver, preset e cena. Guarde o `native-stderr.log` de cada uma antes de reiniciar. Preserve o cache entre elas. A [ferramenta de comparação](../../tools/android/shader_cache_report.py) funciona sem SDK.

```sh
python3 tools/android/shader_cache_report.py primeira.log segunda.log
```

| Registro | Interpretação |
|---|---|
| `TRIAEVUM_FRAGMENT_ARTIFACT_MISS` ou `TRIAEVUM_PASS_ARTIFACT_MISS` | Ausência no catálogo embutido. Ainda pode haver um binário no pacote ou no disco. |
| `TRIAEVUM_SPIRV_CACHE_CONFIG` | Diretório, identidade do compilador e disponibilidade do cache. O identificador resumido do contrato serve para comparar sessões. A chave em disco continua usando o contrato completo. |
| `TRIAEVUM_SPIRV_COMPILED` | Compilação efetiva concluída no caminho Vulkan de compatibilidade/PICA. Amostragem das oito primeiras e potências de dois. Omissão de uma amostra não demonstra reutilização. |
| `TRIAEVUM_SPIRV_CACHE`, `TRIAEVUM_PASS_SHADER_CACHE` e `TRIAEVUM_SHADERC_AUDIT` | Totais no encerramento. Conferir compilações, rejeições, erros de escrita e tempo. Encerramento forçado pode impedir o resumo. |
| `TRIAEVUM_SHADER_REUSE` | Pedidos simultâneos agrupados por instância, estágio e fonte completa. São contabilizados separadamente dos hits em disco. Pedidos diferentes continuam paralelos. |
| `TRIAEVUM_NRI_CACHE_LOAD` | `loaded` indica validação do arquivo. `accepted_bytes` informa o tamanho fornecido na inicialização bem-sucedida. Não garante cobertura de cada pipeline. |
| `TRIAEVUM_NRI_PIPELINE_CACHE_STORE` | Resultado da gravação final. Snapshot indisponível ou maior que 512 MiB conserva o último arquivo. Os pipelines novos podem continuar ausentes na sessão seguinte. |

Se o contrato mudar, conferir a compilação do APK. O Android pode mapear bibliotecas diretamente do APK, e a identificação do compilador nesse caso inclui o contêiner. Não reutilizar entradas incompatíveis. Se o contrato se mantiver, comparar `repeated_compile_samples`, erros de gravação, hits e rejeições. Mesmo com zero chamadas ao Shaderc, o driver pode gastar tempo criando pipelines. Correlacionar com [tempos de frame](FRAME_TIME_TRIAGE.md) antes de atribuir os travamentos a uma causa.

### Alterações e validação em Linux

- O Forge libera o conteúdo de entrada depois que o driver cria o cache. As capturas periódica e final verificam o limite antes de alocar a cópia. Uma falha temporária da captura periódica permite mais uma tentativa no intervalo seguinte.
- O compilador AOT verifica o pacote temporário antes de substituir o anterior. Pacote, manifesto e relatório de preparação são publicados individualmente de forma atômica. Não há transação conjunta dos três arquivos.
- Os testes com Shaderc real resolveram as 72 entradas modernas da revisão de 18/12 pelo catálogo embutido. O teste com fontes sintéticas recompilou zero módulos na segunda execução e um após corromper uma entrada. Uma compilação inválida preservou o pacote e o manifesto anteriores. Variantes de macro distintas mantiveram bytecode separado.
- As verificações locais cobrem arquivos, contratos, concorrência, compilação e análise de logs. Não medem stutter em hardware Android. O limite histórico de 128 MiB visto em um log antigo já era de 512 MiB na base desta alteração.

### Catálogo fixo e preparação no Forge em 18/12

Na base anterior, a preparação com diretório vazio encontrou 65 das 70 entradas modernas no catálogo. Quatro compilações atenderam às cinco consultas restantes porque uma delas reutilizou o cache. O pacote atualizado inclui as variantes SGSR com e sem FXAA. São 72 entradas modernas e 35 de compatibilidade, com 106 chaves distintas. A validação de SPIR-V cobriu os alvos Vulkan 1.2 e 1.1. A preparação das 72 entradas modernas terminou com zero compilações, leituras de módulos em disco ou gravações. Shaders dependentes da cena e pipelines de driver têm cobertura própria.

O compilador libera os dados temporários após a serialização de cada item. O preparador de pipelines referencia as receitas no mapa original e libera o mapa antes de capturar o cache do driver. Se o sistema recusar novas threads, o Forge usa as disponíveis ou passa à execução sequencial. A indisponibilidade da thread de gravação periódica preserva a tentativa final de gravação no encerramento normal.

A [verificação do catálogo](../../.github/workflows/forge-shaders.yml) configura o projeto CMake de `tools/renderer/pass_shader_prepare` com `TRIAEVUM_VERIFY_PASS_CATALOGUE=ON`. O teste `embedded_pass_catalogue` compila as fontes e confere a resolução de cada entrada. Para atualizar apenas as chaves alteradas, execute `build_pass_artifacts --refresh <arquivo.spvpack>` com o catálogo anterior embutido. A geração completa continua disponível sem `--refresh`. Recompile e rode `ctest` após atualizar o pacote.

## Esperas longas no modo Complete

Quando o programa especializado ainda está pendente e não existe uma alternativa pronta, a thread de renderização precisa concluir o trabalho. A fila por si só não elimina essa espera. A implementação experimental preserva o draw e a ordem de submissão.

- O cache SPIR-V do caminho PICA mantém até 32 entradas recentes em RAM, com orçamento de 4 MiB para fontes e palavras SPIR-V. Compara estágio e fonte completa. A reconfiguração descarta essas entradas. A gravação em disco continua imediata. O campo `memory_hits` em `TRIAEVUM_SHADER_REUSE` conta os acessos em RAM.
- Em títulos preparados com NRI ativo e modo `Complete`, o renderizador registra até 24 combinações distintas com maior espera de pipeline a partir de 16 ms. O encerramento normal publica o manifesto local `*.slow-v1.json` por título. Receitas anteriores preenchem as vagas restantes. Sem novas observações o arquivo permanece intacto.
- Na abertura, o renderizador ignora arquivos inválidos ou maiores que 256 KiB. Resolve os fragmentos embutidos e módulos disponíveis no pacote AOT. O histórico contém descrições, sem bytecode ou objetos do driver. Se faltar algum estágio, uma única busca em segundo plano procura os fragmentos e vértices ausentes. Ela lê até 2.048 arquivos ou 8 MiB, valida o conteúdo e compartilha módulos iguais. Em `TRIAEVUM_PIPELINE_REPLAY`, `missing` conta os fragmentos ausentes e `missing_vertices` conta os vértices antes da busca. Pares já residentes podem avançar enquanto a busca continua.
- A cada frame com draws, tenta uma receita, com no máximo uma criação especulativa pendente e somente se houver capacidade na fila. Confere esquema, perfil, amostras, anexos e módulos. Usa o mesmo conversor de estado do Forge. O pedido real só compartilha um objeto com a mesma identidade NRI, incluindo SPIR-V e estado de rasterização. O pool mantém seu limite normal de objetos ociosos.
- O histórico fica fora dos modos Hybrid, Uber, síncrono, AOT estrito e prewarm explícito. A seleção reproduzível não coleta nem solicita receitas. Para comparar sem antecipação, use `TRIAEVUM_PIPELINE_HISTORY=0`. O primeiro uso, uma mudança de perfil ou um driver ocupado ainda podem causar esperas.

### Reavaliação e persistência

Uma receita de outra configuração de attachments, perfil ou amostragem pode voltar a ser elegível. A fila pula receitas incompatíveis na mesma rodada sem gastar a única solicitação especulativa do quadro. Mantém a ordem de custo e permite três rodadas adicionais com pausas de 30, 120 e 480 quadros, sem guardar referências aos desenhos. Um fragmento ausente após a leitura do cache é descartado. Uma falha de gravação mantém o histórico pendente para o próximo intervalo de 240 quadros. O encerramento reaproveita o último checkpoint confirmado se o histórico não mudou.

### Como interpretar a comparação

O relatório de duas sessões inclui os campos abaixo. A duração cobre a conclusão bloqueante de programas especializados, incluindo a aquisição da pipeline nessa etapa. A adoção do shader era somada em dois pontos e agora entra uma única vez. Valores antigos de `complete_ms` podem estar inflados.

| Sinal | Interpretação |
|---|---|
| `TRIAEVUM_PIPELINE_STALL` | Frame e tempos separados de adoção do shader e aquisição da pipeline. Amostra das oito primeiras esperas a partir de 16 ms e das quatro primeiras a partir de 1 s. |
| `TRIAEVUM_PIPELINE_WAITS` | `over16`, `over100` e `over1000` contam draws que atingiram cada limite em ms. `frames_over100` e `frames_over1000` contam frames pela soma dessas esperas, inclusive as menores que 16 ms. |
| `max_frame_wait_ms` e `worst_frame` | Maior soma e frame correspondente. Confrontar com o tempo total de frame, que também inclui outras tarefas. |
| `loaded`, `requested`, `ready`, `failed`, `observed`, `save_failed` | Receitas lidas, pedidos de antecipação, objetos prontos, falhas, receitas lentas retidas na sessão e erro de publicação. Um objeto pronto pode nunca ser usado. |
| `TRIAEVUM_HYBRID_PREPARATION` | Comparar conclusões bloqueantes e a aquisição de programas alternativos, registrada separadamente em `uber_acquire_ms`. |

O [comparador](../../tools/android/shader_cache_report.py) mostra `wait_delta_second_minus_first` somente para métricas presentes nas duas sessões. Uma diferença negativa indica redução na segunda. Compare percursos de duração semelhante. `repeated_stall_fragment_samples` conta chaves distintas de fragmentos que aparecem nas amostras de espera de ambas as sessões. Uma mesma chave pode participar de vários pipelines.

Use `flush_events` para separar gravações, falhas e adiamentos por memória. `flush_summary` contém os totais de encerramento e pode contar os mesmos eventos. Evite somá-los. `worker_unavailable` indica que a gravação periódica ficou indisponível. Em um log interrompido, `incomplete_pipeline_receipt` indica um registro inválido ou truncado.

Se o congelamento durar 1–2 s com pouca espera registrada, investigar criação síncrona fora dessa etapa, uploads, fences, apresentação e I/O. O teste de host cobre equivalência de descritores, limites, recuperação de arquivo, identidade de módulos, concorrência e contagem por frame. Não há medição de ganho em GPU Android nesta rodada.

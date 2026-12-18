# Pipeline cache

- Distinguir cache de driver, cache de shaders, artefatos PICA e pipeline NRI.
- Definir identidade de compatibilidade por GPU/driver, renderer, versão de shader e configurações relevantes.
- Persistir de modo atômico e com limites de tamanho; não aceitar dados corruptos.
- Evitar flush excessivo ou serialização bloqueante durante frames.
- Medir misses a frio/quente e custos de preparação.
- Não afirmar benefício sem resultados; manter fallback após invalidação.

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
- Os testes com Shaderc real resolveram os 69 módulos fixos pelo catálogo embutido. O teste com fontes sintéticas recompilou zero módulos na segunda execução e um após corromper uma entrada. Uma compilação inválida preservou o pacote e o manifesto anteriores. Variantes de macro distintas mantiveram bytecode separado.
- As verificações locais cobrem arquivos, contratos, concorrência, compilação e análise de logs. Não medem stutter em hardware Android. O limite histórico de 128 MiB visto em um log antigo já era de 512 MiB na base desta alteração.

## Esperas longas no modo Complete

Quando o programa especializado ainda está pendente e não existe uma alternativa pronta, a thread de renderização precisa concluir o trabalho. A fila por si só não elimina essa espera. A implementação experimental preserva o draw e a ordem de submissão.

- O cache SPIR-V do caminho PICA mantém até 32 entradas recentes em RAM, com orçamento de 4 MiB para fontes e palavras SPIR-V. Compara estágio e fonte completa. A reconfiguração descarta essas entradas. A gravação em disco continua imediata. O campo `memory_hits` em `TRIAEVUM_SHADER_REUSE` conta os acessos em RAM.
- Em títulos preparados com NRI ativo e modo `Complete`, o renderizador registra até oito combinações distintas com maior espera de pipeline a partir de 16 ms. O encerramento normal publica o manifesto local `*.slow-v1.json` por título. Receitas anteriores preenchem as vagas restantes. Sem novas observações o arquivo permanece intacto.
- Na abertura, o renderizador ignora arquivos inválidos ou maiores que 256 KiB. Resolve os fragmentos embutidos e módulos disponíveis no pacote AOT. O histórico contém descrições, sem bytecode ou objetos do driver. Um shader disponível apenas no cache de compilação em disco ainda depende da resolução normal.
- A cada frame com draws, tenta uma receita, com no máximo uma criação especulativa pendente e somente se houver capacidade na fila. Confere esquema, perfil, amostras, anexos e módulos. Usa o mesmo conversor de estado do Forge. O pedido real só compartilha um objeto com a mesma identidade NRI, incluindo SPIR-V e estado de rasterização. O pool mantém seu limite normal de objetos ociosos.
- O histórico fica fora dos modos Hybrid, Uber, síncrono, AOT estrito e prewarm explícito. A seleção reproduzível não coleta nem solicita receitas. Para comparar sem antecipação, use `TRIAEVUM_PIPELINE_HISTORY=0`. O primeiro uso, uma mudança de perfil ou um driver ocupado ainda podem causar esperas.

### Reavaliação e persistência

Uma receita de outra configuração de attachments, perfil ou amostragem pode voltar a ser elegível. A fila mantém a ordem de custo e permite três rodadas adicionais com pausas de 30, 120 e 480 quadros, sem guardar referências aos desenhos. Um fragmento ausente após a leitura do cache é descartado. Uma falha de gravação mantém o histórico pendente para o próximo intervalo de 240 quadros. O encerramento reaproveita o último checkpoint confirmado se o histórico não mudou.

### Como interpretar a comparação

O relatório de duas sessões inclui os campos abaixo. A duração cobre a conclusão bloqueante de programas especializados, incluindo a aquisição da pipeline nessa etapa. A adoção do shader era somada em dois pontos e agora entra uma única vez. Valores antigos de `complete_ms` podem estar inflados.

| Sinal | Interpretação |
|---|---|
| `TRIAEVUM_PIPELINE_STALL` | Frame e tempos separados de adoção do shader e aquisição da pipeline. Amostra das oito primeiras esperas a partir de 16 ms e das quatro primeiras a partir de 1 s. |
| `TRIAEVUM_PIPELINE_WAITS` | `over16`, `over100` e `over1000` contam draws que atingiram cada limite em ms. `frames_over100` e `frames_over1000` contam frames pela soma dessas esperas, inclusive as menores que 16 ms. |
| `max_frame_wait_ms` e `worst_frame` | Maior soma e frame correspondente. Confrontar com o tempo total de frame, que também inclui outras tarefas. |
| `loaded`, `requested`, `ready`, `failed`, `observed`, `save_failed` | Receitas lidas, pedidos de antecipação, objetos prontos, falhas, receitas lentas retidas na sessão e erro de publicação. Um objeto pronto pode nunca ser usado. |
| `TRIAEVUM_HYBRID_PREPARATION` | Comparar conclusões bloqueantes e a aquisição de programas alternativos, registrada separadamente em `uber_acquire_ms`. |

Se o congelamento durar 1–2 s com pouca espera registrada, investigar criação síncrona fora dessa etapa, uploads, fences, apresentação e I/O. O teste de host cobre equivalência de descritores, limites, recuperação de arquivo, identidade de módulos, concorrência e contagem por frame. Não há medição de ganho em GPU Android nesta rodada.

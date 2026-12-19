# Medição do Frame Gen no Vulkan

Em uma compilação com o diagnóstico, defina `TRIAEVUM_FRAME_GEN_PROFILE=1` antes de iniciar o processo. No Android a opção entra no objeto `environment` do arquivo de configuração do host. Colete `native-stderr.log` com uma cena estável por arquivo. Execute `python3 scripts/hnr/frame_gen_report.py native-stderr.log`. Remova a opção ao terminar. Consultas de GPU em todos os quadros e gravação no log podem afetar a cadência.

O relatório separa as apresentações por imagem visível, número de execuções nativas e uso de um novo instante da mesma transição. A CPU calcula a interpolação e a GPU desenha a amostra. Em 2×, uma apresentação pode combinar a execução nativa com a imagem intermediária. A seguinte pode redesenhar a transição em alfa 1. Em 3× também pode haver uma segunda amostra intermediária.

| Campo | Interpretação |
| --- | --- |
| `frame`, `source` | Quadro Vulkan e sequência de origem da amostra visível. A sequência fica em zero quando não há amostra nova. |
| `kind` | `direct` para imagem corrente, `resync` na retomada, `intermediate` entre os extremos, `endpoint` no extremo, `snapshot` para imagem pronta e `none` sem apresentação superior selecionada. |
| `repeated` | O agendador executou outra amostra da transição. Ela pode ser visualmente diferente. |
| `native_draws`, `visual_draws` | Chamadas de desenho executadas pelo agendador nas duas etapas. Com `repeated=1`, `visual_draws` quantifica o redesenho. O contador não demonstra que todos os pixels seriam idênticos. |
| `match_ms`, `analysis_ms`, `sample_ms` | Tempo decorrido na CPU para correspondência, análise e amostragem. |
| `gpu_ms` | Intervalo de GPU do quadro Vulkan inteiro, incluindo trabalho fora das duas execuções medidas. |
| `native_ms`, `visual_ms` | Intervalos de GPU das execuções de origem e da amostra visível. A origem pode incluir quadros anteriores acumulados. |
| `pica_ms`, `transfer_ms`, `capture_ms`, `derive_ms`, `scanout_ms`, `overlay_ms` | Passes no quadro completo. Os intervalos podem se sobrepor entre si e às execuções. Evite somá-los. |

O resultado é lido quando o slot volta após a sinalização da cerca. Os últimos quadros podem ficar pendentes no encerramento. O relatório ignora durações indisponíveis (-1) e descarta registros incompletos ou com perda de consultas. Sem suporte a timestamps não há amostras.

Compare a mesma cena em modo direto e 2×, mantendo driver, resolução e efeitos. Em especial, compare o custo dos passes de captura e derivação nas amostras sem execução nativa e nas apresentações com execução nativa. Antes de reutilizar um resultado, verifique se os recursos de entrada, o estado de renderização e as dependências permaneceram iguais. Valide a cadência final sem o diagnóstico.

## Capturas e derivações por amostra

Os prefixos `native_` e `visual_` separam a gravação de comandos de cada etapa. Os campos `captures` e `derived` contam capturas e imagens derivadas geradas. Os campos `capture_hits` e `derive_hits` contam reaproveitamentos. Uma derivação pode gravar várias regiões. Esses contadores medem operações e os intervalos de GPU medem duração. Logs antigos sem o conjunto de campos continuam válidos. Um conjunto parcial é descartado.

O atalho entre produtores exige uma captura compartilhada ainda viva, imagem e versão idênticas, mapeamento integral e chave de textura compatível. Mudanças de escrita, quadro ou limite de desenho invalidam a equivalência. Para avaliar o resultado, compare `visual_derived` e `visual_derive_hits` com a mesma quantidade de replays e confira os tempos de GPU.

No resumo acumulado `TRIAEVUM_COPY_REUSE`, os nomes históricos `captures` e `derived` representam acertos de reutilização. As novas capturas são a soma de `transfer_captures` e `compute_captures`. O campo `derived_images` conta imagens geradas. Use a diferença entre duas leituras da mesma sessão.

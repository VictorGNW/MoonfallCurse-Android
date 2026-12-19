# Estado do Moonfall Curse Android

## Versão publicada em 19/12/2026

A [versão 0.5.2](https://github.com/VictorGNW/MoonfallCurse-Android/releases/tag/v0.5.2) corresponde ao [commit 5a886203](https://github.com/VictorGNW/MoonfallCurse-Android/commit/5a886203a802906e49e888486e95d23461e6e7d1). O port continua experimental. Os testes de jogo cobriram o início da história. Faltam sessões prolongadas e validação das áreas posteriores.

| Distribuição | Identificação | Dados |
|---|---|---|
| Moonfall Curse oficial | `org.triaevum.moonfallcurse`, variante `mcRelease`, código 502900 | Mesma assinatura da 0.5.1. Faça backup antes de atualizar. |
| Teste do Actions | `org.triaevum.moonfallcurse.test` | Instalação separada com certificado de depuração que pode variar. |
| Moonfall FG | `org.triaevum.moonfallcurse.test.fg` | Teste local do Edge 60. O modo 2× forçado e o diagnóstico dessa sessão eram ajustes de teste. |

O APK oficial requer Android 10 ou superior e ARM64. O caminho moderno solicita Vulkan 1.2. Confira os [drivers disponíveis](GPU_COMPATIBILITY.md) e as [configurações recomendadas](../README.pt-BR.md#configuração-gráfica-recomendada).

### Evidências da versão

- O APK passou pela auditoria de distribuição. A assinatura do Forge foi verificada e a conferência do APK cobriu 72 registros do inventário e 15 referências do catálogo. O SHA-256 publicado é `49ce993146b55d0ebfb76058069f66280ea936b2a30ff6b5d5606e9c2b68015d`.
- Passaram as verificações de [política de release](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50512232568), [drivers](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50512232560) e [renderizador](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50512232633).
- O [teste no Edge 60](PROGRESSO.md) usou o Moonfall FG. A atualização da 0.5.1 em aparelho, a estabilidade em jogo e o resultado visual da tradução com o APK final continuam pendentes.

## Integração atual

| Componente | Evidência | Verificação pendente |
|---|---|---|
| Preparação de shaders | O [catálogo](optimization/PIPELINE_CACHE.md) cobre 72 entradas modernas e 35 de compatibilidade. Os pedidos do quadro atual têm prioridade sobre a antecipação. | Conferir a recorrência das mesmas esperas em sessões de duração semelhante. |
| Energia e memória | O [limitador](optimization/ANDROID_FRAME_PACING.md) pode reduzir a espera ativa sob pressão térmica severa. Os avisos de memória baixa alimentam a [limpeza de recursos ociosos](optimization/MOBILE_UMA.md). | Medir a resposta térmica, os intervalos de apresentação, a memória e a energia em hardware. |
| Renderizador | O [PR #13](https://github.com/VictorGNW/MoonfallCurse-Android/pull/13) integrou os materiais diretos, a geometria nativa, UMA, SGSR e as otimizações de cópia. | As [medições de dezembro](PROGRESSO.md) são anteriores a esta revisão. Comparar a imagem e os tempos na mesma cena. |
| Pipelines | O histórico mantém até 24 receitas. Reavalia perfis temporariamente incompatíveis após 30, 120 e 480 quadros, mantendo um pedido especulativo por vez. O checkpoint falho volta à fila após o intervalo de gravação. | Medir se a espera de 1,12 s se repete com cache aquecido. O primeiro uso de uma combinação inédita ainda pode bloquear. |
| Cópias | A cobertura considera a união das regiões antes de excluir bytes da CPU da chave. Até 32 regiões usam uma varredura por faixas. Imagens livres sob pressão seguem a política existente de 30 quadros. | Verificar efeitos com áreas parcialmente atualizadas e o pico de memória em sessões longas. |
| CPU | Grupos de 16, 32 ou 64 desenhos conforme o tamanho da lista. Se uma thread de preparação não iniciar, o sistema usa as demais ou o caminho síncrono. | Medir uso das auxiliares, latência e temperatura com 2 e 4 núcleos rápidos. |
| Forge | O catálogo Android reúne EUR e USA v1.1. O teste verifica o módulo compartilhado, o inventário e a rejeição de código incompatível. A verificação de assinatura cobre reuso do corpus e recópia. | Instalar uma atualização assinada, conferir idiomas, saves, retomada e recuperação em caso de erro. |
| Drivers | Automático tenta Turnip na série Adreno 600 e [PanVK faux123 2.0.0 nas Mali-G57, G68 e G78 com páginas de 4 KiB](renderer/MOBILE_VALIDATION.md). O caminho Android Vulkan 1.1 é experimental. O conversor ASTC exige Vulkan 1.2 e capacidades adicionais. | Testar compatibilidade em aparelhos reais e conferir `TRIAEVUM_BCN_ASTC result=recorded`. |

## Referências

- [Testes do Linux e Windows após ajustar o toolchain](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50204962228).
- [Como validar esta revisão](renderer/MOBILE_VALIDATION.md) e [como compilar o APK](ANDROID_ACTIONS_BUILD.md).
- A revisão de código de 13/12, [b6901a47](https://github.com/VictorGNW/MoonfallCurse-Android/commit/b6901a47af680636ddc514aeedca09de82e3633c), foi instalada no Edge 60. A marca da versão Android pode se repetir entre builds.

## Diagnóstico histórico de 22/11/2026
- Motorola Edge 60, Android 17, Dimensity 7300, Mali-G615 MC2, Vulkan 1.3.247, driver r44p1.
- Build 0.5.0-alpha.2 (500102), Forge instalado, primeiro frame em ~4,8 s.
- Sessões de ~126 e ~250 s terminadas pelo usuário, sem crash registrado nesses logs.
- Misses TRIAEVUM_FRAGMENT_ARTIFACT_MISS e Native PICA AOT.
- Frame pacing ~33,33 ms, hitches de até ~114,9 ms e submit máximo ~275 ms.
- Flush NRI adiado ~171 MB acima de limite ~134 MB; RSS ~1,7–2,1 GiB.
- Avisos guest patch, fullscreen SDL, máscaras de grama e materiais de reflexo.
- Adreno 619 (Vulkan 1.1.128): teste planejado, sem resultado confirmado.
- Xclipse 540: crash reportado, causa não estabelecida.

## Revisão estática do runtime Vulkan

- A principal já grava o cache NRI em segundo plano. A gravação periódica consulta o tamanho antes de copiar o cache para a RAM e pula snapshots acima
  do limite de persistência atual. O fechamento continua inspecionando o
  snapshot para decidir se deve descartar um cache antigo.
- Misses de artefatos fragment PICA são registrados uma vez por identidade de
  shader e estágio em cada sessão do renderizador. A resolução via pack e o
  fallback de compilação continuam iguais.
- O aviso histórico de ~171 MB usava outro limite. Ainda faltam medições de RSS, latência de submit e frame pacing no Android após a alteração.

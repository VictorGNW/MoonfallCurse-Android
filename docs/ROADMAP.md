# Prioridades de desenvolvimento do Android

A primeira prioridade está em andamento. As quatro seguintes orientam a próxima rodada de trabalho na branch experimental.

| Ordem | Área | Próxima entrega e critério de validação |
|---|---|---|
| 1 | [Shaders e pipelines](optimization/PIPELINE_CACHE.md) | Reduzir esperas de 1–2 s. Comparar os mesmos trechos com caches frio e aquecido, distinguindo Shaderc, criação de pipelines e tempo de frame. |
| 2 | [Renderizador híbrido](renderer/HNR.md) | Validar classificação, ordem e equivalência visual dos draws antes de ampliar o caminho nativo. Manter o fallback PICA e o HNR desligado por padrão. |
| 3 | Forge e instalação | Verificar atualização e retomada após interrupção. Reutilizar pacotes compatíveis, recuperar arquivos incompletos e preservar assinatura, instalação e saves. |
| 4 | Desempenho geral | Medir alocações por frame, contenção de mutex, esperas CPU/GPU, uploads e picos de memória. Corrigir os maiores custos reproduzíveis e comparar latência e estabilidade. |
| 5 | APK experimental e diagnóstico | Fixar o SHA em `source_ref` nas builds de teste. Os workflows ainda usam `v0.5.0-alpha.2` por padrão. Identificar commit e perfil no diagnóstico e comparar p50, p95, p99 e pausas longas. |

## Trabalho posterior

Manter a negociação Vulkan por capacidades e a validação em Mali, Adreno e Xclipse. Acompanhar ciclo de vida do Android, bateria, aquecimento, recuperação de configurações, SGSR v1 EdgeDir, preset Enhanced for Mobile e Turnip opcional. Desenvolver o Legacy Vulkan 1.1 separadamente. Continuar os ajustes de touch, HUD, tradução e acessibilidade.

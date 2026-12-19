# Moonfall Curse Android · documentação

Para instalar, consulte o [README](../README.md). Para investigar um problema, identifique a versão em [Estado por revisão](DEVELOPMENT_STATUS.md) e consulte os [problemas conhecidos](KNOWN_ISSUES.md). Para contribuir, leia as [orientações para colaboradores](../CONTRIBUTING.md).

Comece por [Progresso, testes e limitações](PROGRESSO.md) para entender o que já funciona, como ler os números e quais problemas ainda estão em investigação.

## Versão 0.5.2

- [Instalar e configurar os gráficos](../README.pt-BR.md#instalação) · [Notas da versão](../CHANGELOG.md) · [Identificar o APK](DEVELOPMENT_STATUS.md)
- [Selecionar o driver](GPU_COMPATIBILITY.md) · [Combinar tradução e HD](TRIAEVUM_ENHANCEMENTS.md#custom-romfs-folder-unsupported-decision-6) · [Investigar o Frame Gen](optimization/FRAME_GEN_PROFILE.md)
- [Relatar um bug](../README.pt-BR.md#como-relatar-um-bug) · [Testes pendentes](ROADMAP.md)

## Guias por tarefa

| Tarefa | Onde começar |
|---|---|
| Compilar e verificar um APK | [Escolha da build](BUILD_ANDROID.md) · [Actions](ANDROID_ACTIONS_BUILD.md) · [Receita local](../ports/android/MM3D.md) · [Assinatura e auditoria](TRIAEVUM_ANDROID_RELEASE.md) |
| Testar a base móvel ou iniciar um fork | [Validação, métricas e integração](renderer/MOBILE_VALIDATION.md) · [Renderizador híbrido](renderer/HNR.md) · [Memória UMA](optimization/MOBILE_UMA.md) |
| Entender o port | [Arquitetura](ARCHITECTURE.md) · [Plataforma Android](../ports/android/README.md) · [Prioridades](ROADMAP.md) |
| Investigar pausas | [Shaders e pipelines](optimization/PIPELINE_CACHE.md) · [Tempo de quadro](optimization/FRAME_TIME_TRIAGE.md) · [Metas](PERFORMANCE_BUDGET.md) |
| Investigar uso de CPU | [Interpolação e threads](optimization/FRAME_GENERATION_SAFETY.md) · [Apresentação paralela](TRIAEVUM_PARALLEL_PRESENTATION.md) |
| Avaliar uma GPU | [Compatibilidade](GPU_COMPATIBILITY.md) · [Vulkan moderno](renderer/MODERN_VULKAN.md) · [Legacy 1.1](renderer/LEGACY_VULKAN_1_1.md) |
| Comparar a imagem | [Diagnóstico híbrido](renderer/HNR.md) · [SGSR EdgeDir](optimization/GSR_EDGEDIR.md) · [Enhanced for Mobile](presets/ENHANCED_MOBILE.md) |
| Revisar uma contribuição | [Registro de forks](upstream/FORK_REGISTRY.md) · [Bugs upstream](upstream/UPSTREAM_BUGS.md) · [Fontes](references/SOURCES.md) |

## Referências adicionais

Os documentos herdados do TriAevum também cobrem desktop, outros títulos e protótipos. Para decidir se uma opção existe no APK, confira a revisão e a variante Android.

- [Estratégia de testes](TESTING.md), [matriz de testes](TEST_MATRIX.md) e [decisões](DECISIONS.md).
- Otimização: [memória](optimization/MEMORY.md), [alocações Vulkan](optimization/GPU_RESOURCE_LIFETIME.md), [warmup](optimization/SHADER_WARMUP.md), [ciclo de vida Android](optimization/ANDROID_LIFECYCLE.md), [energia](optimization/ENERGY_TEST_PROTOCOL.md), [pacing](optimization/ANDROID_FRAME_PACING.md) e [validação do EdgeDir](optimization/GSR_VALIDATION.md).
- Confiabilidade: [saves](reliability/SAVE_INTEGRITY.md), [configuração](reliability/CONFIG_MIGRATION.md), [triagem de crashes](reliability/CRASH_TRIAGE.md) e [checklist de regressão](reliability/REGRESSION_CHECKLIST.md).
- Upstream: [fila de revisão](upstream/REVIEW_QUEUE.md) e [política de importação](upstream/REVIEW_POLICY.md).
- [Modelo de relatório](templates/CHANGE_REPORT.md) e [histórico documental](CHANGELOG_DOCS.md).

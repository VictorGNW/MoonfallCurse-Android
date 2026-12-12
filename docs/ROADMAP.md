# Próximas etapas do Android

O [estado por revisão](DEVELOPMENT_STATUS.md) registra o que já entrou na principal. A tabela abaixo descreve o que ainda precisa de verificação.

| Prioridade | Trabalho | Critério de conclusão |
|---|---|---|
| 1 | [Pausas e pipelines](optimization/PIPELINE_CACHE.md) | Comparar a primeira e a segunda execução. Correlacionar pausas de 1–2 s com Shaderc, criação de pipelines, submit e espera de apresentação. |
| 2 | [Renderização híbrida](renderer/HNR.md) | Demonstrar equivalência de cor, profundidade, stencil e ordem dos desenhos. Preservar PICA quando faltar evidência. |
| 3 | Forge e atualizações | Combinar a receita USA com os testes de revisão e região. Verificar EUR, rejeição de dados incompatíveis, retomada, certificado e preservação dos saves. |
| 4 | [CPU e interpolação](optimization/FRAME_GENERATION_SAFETY.md) | Comparar o modo automático com zero auxiliares. Registrar tempos de simulação, apresentação, p95/p99, memória e aquecimento em CPUs com dois e quatro núcleos rápidos. |
| 5 | Distribuição | Revisar o padrão de `source_ref` e o filtro de push obsoleto. Conferir versão do manifesto, SHA, assinatura do APK e assinatura do Forge antes de publicar. |

## Integração gráfica

Revisar as alterações do PR #10 por componente. Verificar o driver do sistema e a recuperação após falha do Turnip, a saída convencional quando SGSR estiver indisponível e o envio RGBA8 quando a conversão para ASTC não for possível. Qualificar Vulkan 1.1 separadamente. Registrar resultados em Mali, Adreno e Xclipse com o driver e a build usados em cada teste.

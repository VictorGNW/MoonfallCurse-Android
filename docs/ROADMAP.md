# Próximas etapas do Android

A [integração de 17 de dezembro](DEVELOPMENT_STATUS.md) inclui a linha móvel do PR #13, os testes USA e os guias de compilação com Turnip. O APK e as medições anteriores não certificam esta revisão.

| Prioridade | Verificação | Evidência para decidir |
|---|---|---|
| 1 | [Distribuição](ANDROID_ACTIONS_BUILD.md) | Mesma assinatura do APK e do Forge, SHA conferido, atualização preservando saves. |
| 2 | [Pipelines](optimization/PIPELINE_CACHE.md) | Repetir o trecho após reiniciar com o cache preservado. Comparar pausas acima de 100 e 1.000 ms, pedidos antecipados, adiamentos e gravações. |
| 3 | [Renderização](renderer/MOBILE_VALIDATION.md) | Conferir transparência, iluminação, sombras, recorte e HUD. Comparar os percentis da GPU e as cópias sem mudar a câmera ou a resolução. |
| 4 | [Interpolação](optimization/FRAME_GENERATION_SAFETY.md) | Comparar o modo automático e zero auxiliares em CPUs com dois e quatro núcleos rápidos. Registrar latência, memória, aquecimento e estabilidade. |
| 5 | Compatibilidade | Verificar Adreno com driver de sistema e Turnip, Mali, Xclipse 540 e Vulkan 1.1. Testar retomada, recriação da superfície e fallback RGBA8. |
| 6 | Forge | Confirmar instalação e idiomas de cada revisão compatível, rejeição de dados inconsistentes e recuperação após interrupção. |

Revisar novos caminhos de materiais e pré-aquecimento com base nas capturas. Preservar a ordem dos desenhos e o caminho geral quando não houver equivalência comprovada.

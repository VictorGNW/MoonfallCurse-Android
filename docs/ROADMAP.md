# Próximas etapas do Android

A [0.5.2](DEVELOPMENT_STATUS.md) foi publicada. A prioridade é validar a atualização oficial, a progressão da história e o comportamento em sessões longas. Registre a revisão do jogo, os mods e o local exato de cada falha.

## Depois da 0.5.2

A branch já confere os arquivos do Forge no APK montado, vincula o marcador do driver à gravação do cache e espaça as tentativas de interpolação que falham. Essas mudanças ainda precisam de medição no Android. A versão publicada continua sendo a 0.5.2.

1. Validar uma atualização assinada em aparelho com saves existentes. Conferir os dados antes e depois e preservar o backup.
2. Comparar duas aberturas com o mesmo driver, depois a troca e o retorno. Medir tempo até o primeiro quadro de jogo, memória máxima e pausas. Se a gravação inicial causar picos, correlacionar os intervalos com `snapshot_ms` e `store_ms` antes de alterar o orçamento.
3. Comparar Original, 2× e 3× na mesma cena. Se o redesenho pesar, identificar capturas e derivações repetidas com entradas idênticas. Só reutilizar resultados após validar dependências, ordem de execução e equivalência visual.
4. Repetir em Mali, Adreno e Xclipse. Registrar aquecimento e estabilidade em sessões longas. Manter a validação do Vulkan 1.1 separada.

## Critérios de validação

| Prioridade | Verificação | Evidência para decidir |
|---|---|---|
| 1 | [Distribuição](ANDROID_ACTIONS_BUILD.md) | Certificado do APK compatível com a versão anterior, assinatura do Forge validada, SHA conferido, atualização preservando saves. |
| 2 | [Pipelines](optimization/PIPELINE_CACHE.md) | Repetir o trecho após reiniciar com o cache preservado. Comparar pausas acima de 100 e 1.000 ms, pedidos antecipados, adiamentos e gravações. |
| 3 | [Renderização](renderer/MOBILE_VALIDATION.md) | Conferir transparência, iluminação, sombras, recorte e HUD. Comparar os percentis da GPU e as cópias sem mudar a câmera ou a resolução. |
| 4 | [Interpolação](optimization/FRAME_GENERATION_SAFETY.md) | Comparar o modo automático e zero auxiliares em CPUs com dois e quatro núcleos rápidos. Registrar latência, memória, aquecimento e estabilidade. |
| 5 | Compatibilidade | Verificar Adreno com driver de sistema e Turnip, Mali, Xclipse 540 e Vulkan 1.1. Testar retomada, recriação da superfície e fallback RGBA8. |
| 6 | Forge | Confirmar instalação e idiomas de cada revisão compatível, rejeição de dados inconsistentes e recuperação após interrupção. |

Revisar novos caminhos de materiais e pré-aquecimento com base nas capturas. Preservar a ordem dos desenhos e o caminho geral quando não houver equivalência comprovada.

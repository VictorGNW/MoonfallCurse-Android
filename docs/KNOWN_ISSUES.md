# Problemas conhecidos e triagem

| Sintoma | O que se sabe | Próxima verificação |
|---|---|---|
| O APK não contém uma mudança recente | O workflow da principal em `3654d34` fixa uma revisão anterior à integração multicore. | Comparar `BUILD_INFO.txt` com o SHA solicitado em [Actions](ANDROID_ACTIONS_BUILD.md). |
| O Android recusa a atualização | A versão declarada pela fonte pode ser anterior à instalada. | Registrar o erro e comparar application ID, versionCode e certificado. Preservar dados e saves. |
| O Forge recusa USA v1.1 | A receita da principal analisada reconhece EUR. | Conferir a [revisão do pacote](DEVELOPMENT_STATUS.md) e os dados do cartucho. |
| Pausas na primeira execução | O [diagnóstico histórico](DEVELOPMENT_STATUS.md) registrou misses PICA e atraso ao persistir o cache. O limite de tamanho mudou desde então. | [Comparar duas execuções](optimization/PIPELINE_CACHE.md) e correlacionar tempos de CPU e GPU. |
| Crash em Xclipse 540 | Há relato sem causa confirmada. | Obter versão do driver, log nativo e última etapa concluída. |
| Inicialização em Vulkan 1.1 | O [caminho moderno](renderer/MODERN_VULKAN.md) solicita Vulkan 1.2. | Identificar se o APK inclui o [protótipo de compatibilidade](renderer/LEGACY_VULKAN_1_1.md). |

## CI das revisões de integração

Na [execução de 43bf8fe](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/48885973920), falhou `test_flavors` e houve erro adicional no Windows. Na [execução de 36fe5d3](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/44889432291), apareceram falhas de dependência Python, caminhos do Windows e loader. Reproduza o teste relevante no mesmo ambiente antes de atribuir a causa à alteração de uma branch.

# Problemas conhecidos e triagem

| Sintoma | O que se sabe | Próxima verificação |
|---|---|---|
| O APK não contém uma mudança recente | O padrão atual acompanha o commit selecionado. Workflows antigos e refs informadas manualmente podem compilar outra revisão. | Comparar `BUILD_INFO.txt` com o SHA solicitado em [Actions](ANDROID_ACTIONS_BUILD.md). |
| O Android recusa a atualização | A versão declarada pela fonte pode ser anterior à instalada. | Registrar o erro e comparar application ID, versionCode e certificado. Preservar dados e saves. |
| O Forge recusa USA v1.1 | O empacotador atual acrescenta USA v1.1 ao catálogo EUR. Builds anteriores podem ter apenas EUR. | Conferir a [revisão do pacote](DEVELOPMENT_STATUS.md) e os dados do cartucho. |
| Pausas na primeira execução | O [diagnóstico histórico](DEVELOPMENT_STATUS.md) registrou misses PICA e atraso ao persistir o cache. O limite de tamanho mudou desde então. | [Comparar duas execuções](optimization/PIPELINE_CACHE.md) e correlacionar tempos de CPU e GPU. |
| PanVK faux123 2.0.0 pisca em “First frames” | Relato na Mali-G615 MC2 com Android 17. O log anterior registrou o primeiro quadro em 1,787 s e encerramento pelo usuário, sem distinguir a tela de preparação do jogo. A causa da cintilação continua em investigação. | Comparar o driver do sistema com o PanVK e verificar os [marcos de apresentação](renderer/MOBILE_VALIDATION.md). |
| Crash em Xclipse 540 | Há relato sem causa confirmada. | Obter versão do driver, log nativo e última etapa concluída. |
| Inicialização em Vulkan 1.1 | O [caminho moderno](renderer/MODERN_VULKAN.md) solicita Vulkan 1.2. | Confirmar a seleção do [caminho de compatibilidade](renderer/LEGACY_VULKAN_1_1.md) e a criação da swapchain. |

## Histórico do CI

Em 18/12, a [verificação ARM64 do Forge](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50297935179) falhou ao compilar uma referência a `std::stop_token` com o NDK padrão do executor. A [verificação com NDK r29](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50298168879) passou. O workflow usa a mesma versão do NDK que a compilação nativa do renderizador.

Em 17/12, os testes de variantes, assinatura e o teste de sinais passaram no [Actions para Linux e Windows](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50204962228). Para uma atualização da instalação oficial, o APK e o pacote Forge ainda precisam das assinaturas originais.

Na [execução de 43bf8fe](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/48885973920), falhou `test_flavors` e houve erro adicional no Windows. Na [execução de 36fe5d3](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/44889432291), apareceram falhas de dependência Python, caminhos do Windows e loader. Reproduza o teste relevante no mesmo ambiente antes de atribuir a causa à alteração de uma branch.
